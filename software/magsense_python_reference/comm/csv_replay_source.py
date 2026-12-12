"""CSV session playback source implementing SensorDataSource for offline analysis."""

import csv
import hashlib
import json
import os
import time
import numpy as np
from PySide6.QtCore import QThread, Signal

from acquisition.frame import MagFrame
from comm.base_source import SensorDataSource


class _CsvReplayThread(QThread):
    def __init__(self, source: "CsvReplaySource"):
        super().__init__(source)
        self._src = source

    def run(self) -> None:
        self._src._replay_loop()


class CsvReplaySource(SensorDataSource):
    """Replays recorded MagSense CSV sessions (both magsense_app and legacy studio formats)."""

    playback_progress = Signal(int, int)  # (current_row, total_rows)

    def __init__(self, filepath: str = "", parent=None):
        super().__init__(parent)
        self._filepath = filepath
        self._speed = 1.0
        self._loop = True
        self._running = False
        self._thread: _CsvReplayThread | None = None

    def set_file(self, filepath: str) -> None:
        self._filepath = filepath

    def set_speed(self, speed: float) -> None:
        self._speed = max(0.1, min(10.0, float(speed)))

    def set_sample_rate(self, hz: int) -> None:
        # Playback follows recorded timestamps; rate buttons adjust speed multiplier relative to 100 Hz
        self.set_speed(max(0.25, hz / 100.0))

    def start_stream(self) -> None:
        if self._running or not self._filepath or not os.path.exists(self._filepath):
            if not self._filepath or not os.path.exists(self._filepath):
                self.error_occurred.emit("Select a valid CSV recording file first.")
            return
        self._running = True
        self._thread = _CsvReplayThread(self)
        self._thread.start()

    def stop_stream(self) -> None:
        self._running = False
        if self._thread and self._thread.isRunning():
            self._thread.wait(1000)
        self._thread = None

    def _load_rows(self) -> list[MagFrame]:
        frames: list[MagFrame] = []
        with open(self._filepath, "r", encoding="utf-8") as fh:
            reader = csv.reader(fh)
            header = next(reader, None)
            if not header:
                return frames

            is_new_fmt = "Timestamp_s" in header[0]
            first_ts = None

            for idx, row in enumerate(reader):
                try:
                    if is_new_fmt:
                        # Timestamp_s, Seq, BoardTemp_C, McuTemp_C, Source, SampleRate_Hz, 15*mag, ActiveMask
                        ts_s = float(row[0])
                        seq = int(row[1])
                        btemp = float(row[2])
                        mtemp = float(row[3])
                        rate_hz = int(row[5])
                        vals = [float(row[6 + k]) for k in range(15)]
                        mask = int(row[21])
                    else:
                        # Legacy: Timestamp_us, Temperature_C, 15*mag, ActiveMask, ...
                        raw_us = int(row[0])
                        if first_ts is None:
                            first_ts = raw_us
                        ts_s = ((raw_us - first_ts) & 0xFFFFFFFF) / 1e6
                        seq = idx
                        btemp = float(row[1])
                        mtemp = float(row[18]) if len(row) >= 22 else 0.0
                        rate_hz = int(row[21]) if len(row) >= 22 else 100
                        vals = [float(row[2 + k]) for k in range(15)]
                        mask = int(row[17])

                    mag = np.array(vals, dtype=np.float32).reshape(5, 3)
                    frames.append(
                        MagFrame(
                            timestamp_s=ts_s,
                            seq=seq,
                            mag_xyz_ut=mag,
                            board_temp_c=btemp,
                            mcu_temp_c=mtemp,
                            active_mask=mask,
                            sample_rate_hz=rate_hz,
                            source_mode="REPLAY",
                        )
                    )
                except (ValueError, IndexError):
                    continue
        return frames

    def _replay_loop(self) -> None:
        try:
            frames = self._load_rows()
        except Exception as exc:
            self.error_occurred.emit(f"CSV load error: {exc}")
            self.status_changed.emit(False, "REPLAY ERROR")
            return

        if not frames:
            self.error_occurred.emit("CSV file contains no valid sensor frames.")
            self.status_changed.emit(False, "REPLAY EMPTY")
            return

        total = len(frames)
        self.status_changed.emit(True, f"REPLAY ({os.path.basename(self._filepath)})")
        while self._running:
            prev_ts = frames[0].timestamp_s
            for i, f in enumerate(frames):
                if not self._running:
                    break
                dt = max(0.001, min(0.25, (f.timestamp_s - prev_ts) if i > 0 else 0.01))
                prev_ts = f.timestamp_s
                time.sleep(dt / self._speed)
                self.frame_ready.emit(f)
                if i % 10 == 0 or i == total - 1:
                    self.playback_progress.emit(i + 1, total)
            if not self._loop:
                break
        self._running = False
        self.status_changed.emit(False, "REPLAY STOPPED")


def load_session_metadata(filepath: str) -> dict:
    """Inspect a CSV recording and verify optional .meta.json sidecar + SHA-256 digest."""
    if not filepath or not os.path.exists(filepath):
        return {
            "exists": False,
            "filename": "",
            "format": "None",
            "row_count": 0,
            "duration_s": 0.0,
            "sample_rate_hz": 0,
            "source_mode": "N/A",
            "provenance": "N/A",
            "integrity_status": "MISSING",
            "sha256_short": "-",
            "was_zeroed": False,
        }

    meta_path = f"{filepath}.meta.json"
    sidecar: dict = {}
    if os.path.exists(meta_path):
        try:
            with open(meta_path, "r", encoding="utf-8") as mf:
                sidecar = json.load(mf)
        except Exception:
            sidecar = {}

    h = hashlib.sha256()
    with open(filepath, "rb") as fh:
        while chunk := fh.read(65536):
            h.update(chunk)
    actual_sha = h.hexdigest()

    if sidecar and "csv_sha256" in sidecar:
        expected_sha = str(sidecar.get("csv_sha256", ""))
        integrity = "SHA256_VERIFIED" if actual_sha == expected_sha else "SHA256_MISMATCH"
    else:
        integrity = "NO_SIDECAR"

    loader = CsvReplaySource(filepath)
    frames = loader._load_rows()
    with open(filepath, "r", encoding="utf-8") as fh:
        hdr = fh.readline()
    is_new_fmt = "Timestamp_s" in hdr

    dur = float(frames[-1].timestamp_s - frames[0].timestamp_s) if len(frames) >= 2 else 0.0
    rate = int(sidecar.get("sample_rate_hz", frames[0].sample_rate_hz if frames else 0))
    cal_snap = sidecar.get("calibration_snapshot", {})
    return {
        "exists": True,
        "filename": os.path.basename(filepath),
        "format": "Rev 2 CSV (Timestamp_s)" if is_new_fmt else "Legacy Studio CSV (Timestamp_us)",
        "row_count": len(frames),
        "duration_s": round(max(0.0, dur), 3),
        "sample_rate_hz": rate,
        "source_mode": str(sidecar.get("source_mode", "LEGACY_CSV")),
        "provenance": str(sidecar.get("data_provenance", "DIRECT_OR_LEGACY_CSV")),
        "integrity_status": integrity,
        "sha256_short": actual_sha[:16],
        "was_zeroed": bool(cal_snap.get("is_zeroed", False)),
        "recorded_at_iso": str(sidecar.get("recorded_at_iso", "")),
        "calibration_snapshot": cal_snap,
    }
