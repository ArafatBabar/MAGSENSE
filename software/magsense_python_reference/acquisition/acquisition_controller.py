"""Central acquisition orchestrator separating transport, buffering, DSP, and UI."""

import csv
import os
import time
from datetime import datetime
import numpy as np
from PySide6.QtCore import QObject, QTimer, Signal, Slot

from acquisition.frame import MagFrame, SENSOR_NAMES
from acquisition.ring_buffer import MultiChannelRingBuffer
from comm.csv_replay_source import CsvReplaySource
from comm.simulated_source import SimulatedSensorSource
from comm.usb_serial_source import UsbSerialSource, list_available_ports
from processing.calibration import CalibrationProcessor
from storage.session_recorder import SessionRecorder


class AcquisitionController(QObject):
    """Owns active data source, ring buffer, calibration, and session recording."""

    frame_processed = Signal(object)       # Calibrated MagFrame
    ui_refresh_tick = Signal()             # Throttled 30 Hz UI/plot refresh
    source_status_changed = Signal(bool, str)
    calibration_changed = Signal(bool)
    link_stats_changed = Signal(int, int)
    usb_diagnostics_changed = Signal(dict)
    replay_progress_changed = Signal(int, int)
    error_occurred = Signal(str)

    def __init__(self, history_capacity: int = 2000, parent=None):
        super().__init__(parent)
        self.ring_buffer = MultiChannelRingBuffer(capacity=history_capacity, num_sensors=5)
        self.calibration = CalibrationProcessor()
        self.recorder = SessionRecorder(output_dir="magsense_app/recordings", parent=self)

        self.sim_source = SimulatedSensorSource(sample_rate_hz=100, parent=self)
        self.usb_source = UsbSerialSource(parent=self)
        self.replay_source = CsvReplaySource(parent=self)
        self._active_source = self.sim_source
        self._mode_name = "SIM"

        self.latest_frame: MagFrame | None = None
        self.latest_raw_frame: MagFrame | None = None
        self._frames_in_window = 0
        self._rate_window_start = time.perf_counter()
        self.measured_hz = 0.0
        self.total_frames = 0
        self._scrub_index = -1  # -1 = Live Sync; >=0 = ring buffer index
        self._stream_paused = False

        for src in (self.sim_source, self.usb_source, self.replay_source):
            src.frame_ready.connect(self._on_raw_frame)
            src.status_changed.connect(self.source_status_changed.emit)
            src.error_occurred.connect(self.error_occurred.emit)

        self.usb_source.link_stats_changed.connect(self.link_stats_changed.emit)
        self.usb_source.diagnostics_changed.connect(self.usb_diagnostics_changed.emit)
        self.replay_source.playback_progress.connect(self.replay_progress_changed.emit)

        self._ui_timer = QTimer(self)
        self._ui_timer.timeout.connect(self._on_ui_timer)
        self._ui_timer.start(33)  # ~30 FPS synchronized UI & PyQtGraph refresh

    @Slot()
    def start(self) -> None:
        self._stream_paused = False
        self._scrub_index = -1
        self._active_source.start_stream()

    @Slot()
    def stop(self) -> None:
        self._stream_paused = True
        self._active_source.stop_stream()

    @Slot(int)
    def set_scrub_index(self, idx: int) -> None:
        cnt = self.ring_buffer.count
        if idx < 0 or cnt == 0:
            self._scrub_index = -1
        else:
            self._scrub_index = max(0, min(cnt - 1, int(idx)))
        self.ui_refresh_tick.emit()

    @property
    def scrub_index(self) -> int:
        return self._scrub_index

    def active_display_frame(self) -> MagFrame | None:
        """Return either the scrubbed historical frame or the live latest frame."""
        if self._scrub_index >= 0:
            t, mag, temp = self.ring_buffer.get_chronological()
            if 0 <= self._scrub_index < len(t):
                base = self.latest_frame
                return MagFrame(
                    timestamp_s=float(t[self._scrub_index]),
                    seq=self._scrub_index,
                    mag_xyz_ut=mag[self._scrub_index],
                    board_temp_c=float(temp[self._scrub_index]),
                    mcu_temp_c=base.mcu_temp_c if base else 0.0,
                    active_mask=base.active_mask if base else 0x1F,
                    sample_rate_hz=base.sample_rate_hz if base else 100,
                    source_mode="BUFFER-SCRUB",
                )
        return self.latest_frame

    def export_current_frame_csv(self, output_dir: str = "magsense_app/recordings") -> str:
        """Save an immediate snapshot of the 5 measured sensors to CSV."""
        f = self.active_display_frame()
        if f is None:
            return ""
        os.makedirs(output_dir, exist_ok=True)
        stamp = datetime.now().strftime("%Y%m%d_%H%M%S_%f")[:-3]
        path = os.path.join(output_dir, f"megnito_snapshot_{stamp}.csv")
        with open(path, "w", newline="", encoding="utf-8") as fh:
            w = csv.writer(fh)
            w.writerow(["Sensor", "X_mm", "Y_mm", "Bx_uT", "By_uT", "Bz_uT", "Mag_uT", "Timestamp_s", "BoardTemp_C"])
            coords = [(0.0, 0.0), (0.0, -20.0), (0.0, 20.0), (20.0, 0.0), (-20.0, 0.0)]
            mags = f.magnitudes_ut
            for i in range(5):
                w.writerow([
                    SENSOR_NAMES[i],
                    coords[i][0],
                    coords[i][1],
                    f"{f.mag_xyz_ut[i, 0]:.4f}",
                    f"{f.mag_xyz_ut[i, 1]:.4f}",
                    f"{f.mag_xyz_ut[i, 2]:.4f}",
                    f"{mags[i]:.4f}",
                    f"{f.timestamp_s:.6f}",
                    f"{f.board_temp_c:.2f}",
                ])
        return path.replace("\\", "/")

    @Slot(str, str)
    def switch_source(self, mode: str, arg: str = "") -> None:
        self._active_source.stop_stream()
        self.ring_buffer.clear()
        self.total_frames = 0
        self._frames_in_window = 0

        m = mode.upper()
        if m == "USB":
            if arg:
                self.usb_source.set_port(arg)
            self._active_source = self.usb_source
            self._mode_name = "USB"
        elif m == "REPLAY":
            if arg:
                self.replay_source.set_file(arg)
            self._active_source = self.replay_source
            self._mode_name = "REPLAY"
        else:
            self._active_source = self.sim_source
            self._mode_name = "SIM"

        self._active_source.start_stream()

    @Slot(int)
    def set_sample_rate(self, hz: int) -> None:
        self._active_source.set_sample_rate(hz)

    @Slot()
    def zero_baseline(self) -> None:
        _, mag, _ = self.ring_buffer.get_chronological(max_samples=25)
        if len(mag) > 0:
            # Capture raw baseline by adding back current offsets
            raw_est = mag + self.calibration.offsets_ut[None, :, :]
            self.calibration.capture_zero(raw_est)
            self.calibration_changed.emit(True)

    @Slot()
    def clear_zero(self) -> None:
        self.calibration.clear_zero()
        self.calibration_changed.emit(False)

    @Slot()
    def degauss_sensors(self) -> None:
        self._active_source.trigger_degauss()

    def available_usb_ports(self) -> list[dict]:
        return list_available_ports()

    def _on_raw_frame(self, raw_frame: MagFrame) -> None:
        self.latest_raw_frame = raw_frame
        cal_mag = self.calibration.apply(raw_frame.mag_xyz_ut)
        cal_frame = MagFrame(
            timestamp_s=raw_frame.timestamp_s,
            seq=raw_frame.seq,
            mag_xyz_ut=cal_mag,
            board_temp_c=raw_frame.board_temp_c,
            mcu_temp_c=raw_frame.mcu_temp_c,
            active_mask=raw_frame.active_mask,
            sample_rate_hz=raw_frame.sample_rate_hz,
            source_mode=raw_frame.source_mode,
            hw_flags=raw_frame.hw_flags,
        )
        self.ring_buffer.append(cal_frame.timestamp_s, cal_frame.mag_xyz_ut, cal_frame.board_temp_c)
        # Preserve raw directly-measured hardware values in session recordings (never overwrite raw data with transient software tare)
        self.recorder.enqueue(raw_frame)
        self.latest_frame = cal_frame
        self.total_frames += 1
        self._frames_in_window += 1
        self.frame_processed.emit(cal_frame)

    def _on_ui_timer(self) -> None:
        now = time.perf_counter()
        dt = now - self._rate_window_start
        if dt >= 0.5:
            self.measured_hz = self._frames_in_window / dt
            self._frames_in_window = 0
            self._rate_window_start = now
        self.ui_refresh_tick.emit()

    def shutdown(self) -> None:
        self._ui_timer.stop()
        self.sim_source.stop_stream()
        self.usb_source.stop_stream()
        self.replay_source.stop_stream()
        self.recorder.stop_recording()
