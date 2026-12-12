"""Non-blocking CSV session recorder with SHA-256 integrity & metadata sidecar."""

import csv
import hashlib
import json
import os
from datetime import datetime, timezone
from queue import Empty, Queue
from PySide6.QtCore import QThread, Signal

from acquisition.frame import MagFrame, SENSOR_NAMES


def _compute_file_sha256(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        while chunk := fh.read(65536):
            h.update(chunk)
    return h.hexdigest()


class SessionRecorder(QThread):
    """Logs raw unmodified MagFrame telemetry asynchronously to timestamped CSV + .meta.json."""

    recording_state_changed = Signal(bool, str, int)  # (active, filepath, row_count)

    def __init__(self, output_dir: str = "recordings", parent=None):
        super().__init__(parent)
        self.output_dir = output_dir
        self._queue: Queue[MagFrame] = Queue()
        self._active = False
        self._filepath = ""
        self._meta_path = ""
        self._row_count = 0
        self._first_ts: float | None = None
        self._last_ts: float | None = None
        self._session_meta: dict = {}

    @property
    def is_recording(self) -> bool:
        return self._active

    @property
    def last_meta_path(self) -> str:
        return self._meta_path

    def start_recording(self, session_meta: dict | None = None) -> str:
        if self._active:
            return self._filepath
        os.makedirs(self.output_dir, exist_ok=True)
        stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
        self._filepath = os.path.join(self.output_dir, f"megnito_session_{stamp}.csv")
        self._meta_path = f"{self._filepath}.meta.json"
        self._row_count = 0
        self._first_ts = None
        self._last_ts = None
        self._session_meta = dict(session_meta or {})
        while not self._queue.empty():
            self._queue.get_nowait()
        self._active = True
        self.recording_state_changed.emit(True, self._filepath, 0)
        self.start()
        return self._filepath

    def stop_recording(self) -> None:
        if not self._active:
            return
        self._active = False
        self.wait(2000)
        self._write_metadata_sidecar()
        self.recording_state_changed.emit(False, self._filepath, self._row_count)

    def enqueue(self, frame: MagFrame) -> None:
        if self._active:
            self._queue.put(frame)

    def _write_metadata_sidecar(self) -> None:
        if not self._filepath or not os.path.exists(self._filepath):
            return
        dur = 0.0
        if self._first_ts is not None and self._last_ts is not None:
            dur = max(0.0, self._last_ts - self._first_ts)
        meta = {
            "schema_version": "1.0",
            "csv_filename": os.path.basename(self._filepath),
            "recorded_at_iso": datetime.now(timezone.utc).isoformat(),
            "data_provenance": "DIRECT_RAW_UNMODIFIED",
            "calibration_applied_to_csv": False,
            "row_count": int(self._row_count),
            "first_timestamp_s": self._first_ts,
            "last_timestamp_s": self._last_ts,
            "duration_s": round(dur, 6),
            "csv_sha256": _compute_file_sha256(self._filepath),
        }
        meta.update(self._session_meta)
        try:
            with open(self._meta_path, "w", encoding="utf-8") as mf:
                json.dump(meta, mf, indent=2)
        except OSError:
            pass

    def run(self) -> None:
        header = ["Timestamp_s", "Seq", "BoardTemp_C", "McuTemp_C", "Source", "SampleRate_Hz"]
        for name in SENSOR_NAMES:
            header.extend([f"{name}_X_uT", f"{name}_Y_uT", f"{name}_Z_uT"])
        header.append("ActiveMask")

        with open(self._filepath, "w", newline="", encoding="utf-8") as fh:
            writer = csv.writer(fh)
            writer.writerow(header)
            while self._active or not self._queue.empty():
                try:
                    f = self._queue.get(timeout=0.1)
                except Empty:
                    continue
                if self._first_ts is None:
                    self._first_ts = float(f.timestamp_s)
                self._last_ts = float(f.timestamp_s)
                row = [
                    f"{f.timestamp_s:.6f}",
                    f.seq,
                    f"{f.board_temp_c:.2f}",
                    f"{f.mcu_temp_c:.2f}",
                    f.source_mode,
                    f.sample_rate_hz,
                ]
                for i in range(5):
                    row.extend([f"{f.mag_xyz_ut[i, 0]:.4f}", f"{f.mag_xyz_ut[i, 1]:.4f}", f"{f.mag_xyz_ut[i, 2]:.4f}"])
                row.append(f.active_mask)
                writer.writerow(row)
                self._row_count += 1
                if self._row_count % 25 == 0:
                    self.recording_state_changed.emit(True, self._filepath, self._row_count)
            fh.flush()
