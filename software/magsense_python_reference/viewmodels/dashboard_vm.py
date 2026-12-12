"""QML ViewModel exposing live telemetry, array metrics, DSP stats, and controls."""

import glob
import math
import os
import time
import numpy as np
from PySide6.QtCore import QObject, Property, Signal, Slot

from acquisition.acquisition_controller import AcquisitionController
from acquisition.frame import SENSOR_NAMES
from comm.csv_replay_source import load_session_metadata
from comm.usb_serial_source import decode_hw_flags
from processing.spatial_field import interpolate_cross_heatmap
from processing.spectrum import compute_fft_spectrum


class DashboardViewModel(QObject):
    """Reactive ViewModel bound to QML views for instrument readouts and controls."""

    telemetry_updated = Signal()
    status_updated = Signal()
    ports_updated = Signal()
    recording_updated = Signal()

    def __init__(self, controller: AcquisitionController, parent=None):
        super().__init__(parent)
        self._ctrl = controller

        self._streaming = True
        self._status_text = "SIMULATOR ACTIVE (100 Hz)"
        self._source_mode = "SIM"
        self._sample_rate_hz = 100
        self._selected_sensor = 0
        self._zeroed = False

        # Live telemetry values
        self._center_mag_ut = 0.0
        self._peak_mag_ut = 0.0
        self._peak_sensor_name = "Center"
        self._grad_mag_ut_mm = 0.0
        self._board_temp_c = 26.4
        self._mcu_temp_c = 33.8
        self._measured_hz = 0.0
        self._active_count = 5
        self._active_mask = 0x1F
        self._heading_deg = 0.0
        self._inclination_deg = 0.0
        self._peak_freq_hz = 0.0
        self._snr_db = 0.0
        self._total_frames = 0

        # 5-sensor structured list for QML Repeater
        self._sensor_cards = [
            {"index": i, "name": SENSOR_NAMES[i], "x": 0.0, "y": 0.0, "z": 0.0, "mag": 0.0, "active": True}
            for i in range(5)
        ]
        self._offsets_list = [{"name": SENSOR_NAMES[i], "ox": 0.0, "oy": 0.0, "oz": 0.0} for i in range(5)]
        self._calib_matrix = [
            {
                "index": i,
                "name": SENSOR_NAMES[i],
                "raw_x": 0.0, "raw_y": 0.0, "raw_z": 0.0, "raw_mag": 0.0,
                "ox": 0.0, "oy": 0.0, "oz": 0.0,
                "std_x": 0.0, "std_y": 0.0, "std_z": 0.0,
                "gx": 1.0, "gy": 1.0, "gz": 1.0,
                "cal_x": 0.0, "cal_y": 0.0, "cal_z": 0.0, "cal_mag": 0.0,
            }
            for i in range(5)
        ]
        self._selected_replay_meta = load_session_metadata("")

        # Simulator parameters
        self._dipole_enabled = True
        self._dipole_orbit = True
        self._dipole_strength = 1.0
        self._ac_amp_ut = 8.5

        # Recording & Replay state
        self._recording = False
        self._rec_file = ""
        self._rec_rows = 0
        self._rec_start_s = 0.0
        self._rec_elapsed_text = "00:00:00.00"
        self._crc_errors = 0
        self._cobs_errors = 0
        self._malformed_packets = 0
        self._dropped_frames = 0
        self._ascii_ack_count = 0
        self._reconnect_count = 0
        self._hw_flags_summary = "N/A (Simulated)"
        self._board_led_state = "SIMULATED (Host Mock)"
        self._replay_progress = "Idle"
        self._recording_files = []
        self._buffer_count = 0
        self._buffer_fill_pct = 0.0
        self._scrub_index = -1
        self._display_time_text = "00:00:00.000"
        self._snapshot_notice = ""

        self._usb_ports = []
        self._fft_tick_div = 0

        self._ctrl.ui_refresh_tick.connect(self._refresh_from_controller)
        self._ctrl.source_status_changed.connect(self._on_status_changed)
        self._ctrl.calibration_changed.connect(self._on_calib_changed)
        self._ctrl.recorder.recording_state_changed.connect(self._on_recording_changed)
        self._ctrl.link_stats_changed.connect(self._on_link_stats_changed)
        self._ctrl.usb_diagnostics_changed.connect(self._on_usb_diagnostics_changed)
        self._ctrl.replay_progress_changed.connect(self._on_replay_progress)
        self.refresh_ports()
        self.refresh_recordings()

    # ---- Properties for QML ----
    @Property(bool, notify=status_updated)
    def streaming(self) -> bool:
        return self._streaming

    @Property(str, notify=status_updated)
    def statusText(self) -> str:
        return self._status_text

    @Property(str, notify=status_updated)
    def sourceMode(self) -> str:
        return self._source_mode

    @Property(int, notify=status_updated)
    def sampleRateHz(self) -> int:
        return self._sample_rate_hz

    @Property(int, notify=telemetry_updated)
    def selectedSensor(self) -> int:
        return self._selected_sensor

    @Property(bool, notify=status_updated)
    def zeroed(self) -> bool:
        return self._zeroed

    @Property(float, notify=telemetry_updated)
    def centerMagUt(self) -> float:
        return self._center_mag_ut

    @Property(float, notify=telemetry_updated)
    def peakMagUt(self) -> float:
        return self._peak_mag_ut

    @Property(str, notify=telemetry_updated)
    def peakSensorName(self) -> str:
        return self._peak_sensor_name

    @Property(float, notify=telemetry_updated)
    def gradMagUtMm(self) -> float:
        return self._grad_mag_ut_mm

    @Property(float, notify=telemetry_updated)
    def boardTempC(self) -> float:
        return self._board_temp_c

    @Property(float, notify=telemetry_updated)
    def mcuTempC(self) -> float:
        return self._mcu_temp_c

    @Property(float, notify=telemetry_updated)
    def measuredHz(self) -> float:
        return self._measured_hz

    @Property(int, notify=telemetry_updated)
    def activeCount(self) -> int:
        return self._active_count

    @Property(float, notify=telemetry_updated)
    def headingDeg(self) -> float:
        return self._heading_deg

    @Property(float, notify=telemetry_updated)
    def inclinationDeg(self) -> float:
        return self._inclination_deg

    @Property(float, notify=telemetry_updated)
    def peakFreqHz(self) -> float:
        return self._peak_freq_hz

    @Property(float, notify=telemetry_updated)
    def snrDb(self) -> float:
        return self._snr_db

    @Property(int, notify=telemetry_updated)
    def totalFrames(self) -> int:
        return self._total_frames

    @Property("QVariantList", notify=telemetry_updated)
    def sensorCards(self):
        return self._sensor_cards

    @Property("QVariantList", notify=status_updated)
    def calibrationOffsets(self):
        return self._offsets_list

    @Property("QVariantList", notify=telemetry_updated)
    def calibrationMatrix(self):
        return self._calib_matrix

    @Property(int, notify=status_updated)
    def baselineSamples(self) -> int:
        return int(self._ctrl.calibration.baseline_samples)

    @Property("QVariantMap", notify=recording_updated)
    def selectedReplayMeta(self):
        return self._selected_replay_meta

    @Property(bool, notify=status_updated)
    def dipoleEnabled(self) -> bool:
        return self._dipole_enabled

    @Property(bool, notify=status_updated)
    def dipoleOrbit(self) -> bool:
        return self._dipole_orbit

    @Property(float, notify=status_updated)
    def dipoleStrength(self) -> float:
        return self._dipole_strength

    @Property(float, notify=status_updated)
    def acAmpUt(self) -> float:
        return self._ac_amp_ut

    @Property("QVariantList", notify=ports_updated)
    def usbPorts(self):
        return self._usb_ports

    @Property(bool, notify=recording_updated)
    def recording(self) -> bool:
        return self._recording

    @Property(str, notify=recording_updated)
    def recordingFile(self) -> str:
        return self._rec_file

    @Property(int, notify=recording_updated)
    def recordingRows(self) -> int:
        return self._rec_rows

    @Property(int, notify=status_updated)
    def crcErrors(self) -> int:
        return self._crc_errors

    @Property(int, notify=status_updated)
    def cobsErrors(self) -> int:
        return self._cobs_errors

    @Property(int, notify=status_updated)
    def malformedPackets(self) -> int:
        return self._malformed_packets

    @Property(int, notify=status_updated)
    def droppedFrames(self) -> int:
        return self._dropped_frames

    @Property(int, notify=status_updated)
    def asciiAckCount(self) -> int:
        return self._ascii_ack_count

    @Property(int, notify=status_updated)
    def reconnectCount(self) -> int:
        return self._reconnect_count

    @Property(str, notify=status_updated)
    def hwFlagsSummary(self) -> str:
        return self._hw_flags_summary

    @Property(str, notify=status_updated)
    def boardLedStateText(self) -> str:
        return self._board_led_state

    @Property(str, notify=recording_updated)
    def replayProgressText(self) -> str:
        return self._replay_progress

    @Property("QVariantList", notify=recording_updated)
    def recordingFiles(self):
        return self._recording_files

    @Property(str, notify=telemetry_updated)
    def recElapsedText(self) -> str:
        return self._rec_elapsed_text

    @Property(int, notify=telemetry_updated)
    def bufferCapacity(self) -> int:
        return self._ctrl.ring_buffer.capacity

    @Property(int, notify=telemetry_updated)
    def bufferCount(self) -> int:
        return self._buffer_count

    @Property(float, notify=telemetry_updated)
    def bufferFillPct(self) -> float:
        return self._buffer_fill_pct

    @Property(bool, notify=telemetry_updated)
    def liveSync(self) -> bool:
        return self._ctrl.scrub_index < 0

    @Property(int, notify=telemetry_updated)
    def scrubIndex(self) -> int:
        if self._ctrl.scrub_index < 0:
            return max(0, self._buffer_count - 1)
        return self._ctrl.scrub_index

    @Property(str, notify=telemetry_updated)
    def displayTimeText(self) -> str:
        return self._display_time_text

    @Property(str, notify=recording_updated)
    def snapshotNotice(self) -> str:
        return self._snapshot_notice

    # ---- Slots invoked from QML ----
    @Slot()
    def toggleStreaming(self) -> None:
        if self._streaming:
            self._ctrl.stop()
        else:
            self._ctrl.start()

    @Slot(int)
    def setSampleRate(self, hz: int) -> None:
        self._sample_rate_hz = hz
        self._ctrl.set_sample_rate(hz)
        self.status_updated.emit()

    @Slot(int)
    def selectSensor(self, idx: int) -> None:
        if 0 <= idx < 5:
            self._selected_sensor = idx
            self.telemetry_updated.emit()

    @Slot(str, str)
    def selectSource(self, mode: str, port: str = "") -> None:
        self._source_mode = mode.upper()
        self._ctrl.switch_source(mode, port)
        self.status_updated.emit()

    @Slot()
    def refresh_ports(self) -> None:
        ports = self._ctrl.available_usb_ports()
        self._usb_ports = [f"{p['device']} — {p['description']}" for p in ports]
        if not self._usb_ports:
            self._usb_ports = ["No Hardware Detected (Use Simulator)"]
        self.ports_updated.emit()

    @Slot()
    def zeroBaseline(self) -> None:
        self._ctrl.zero_baseline()

    @Slot()
    def clearZero(self) -> None:
        self._ctrl.clear_zero()

    @Slot()
    def degaussSensors(self) -> None:
        self._ctrl.degauss_sensors()

    @Slot()
    def injectResidualOffset(self) -> None:
        self._ctrl.sim_source.inject_residual_offset()

    @Slot(bool)
    def setDipoleEnabled(self, enabled: bool) -> None:
        self._dipole_enabled = enabled
        self._ctrl.sim_source.set_dipole_params(enabled=enabled)
        self.status_updated.emit()

    @Slot(bool)
    def setDipoleOrbit(self, orbit: bool) -> None:
        self._dipole_orbit = orbit
        self._ctrl.sim_source.set_dipole_params(orbit=orbit)
        self.status_updated.emit()

    @Slot(float)
    def setDipoleStrength(self, val: float) -> None:
        self._dipole_strength = val
        self._ctrl.sim_source.set_dipole_params(strength=val)
        self.status_updated.emit()

    @Slot(float)
    def setAcAmplitude(self, val: float) -> None:
        self._ac_amp_ut = val
        self._ctrl.sim_source.set_dipole_params(ac_amp_ut=val)
        self.status_updated.emit()

    @Slot()
    def toggleRecording(self) -> None:
        if self._recording:
            self._ctrl.recorder.stop_recording()
            self.refresh_recordings()
        else:
            self._rec_start_s = time.perf_counter()
            self._ctrl.recorder.start_recording(
                session_meta={
                    "source_mode": self._source_mode,
                    "sample_rate_hz": int(self._sample_rate_hz),
                    "calibration_snapshot": self._ctrl.calibration.snapshot_dict(),
                    "hw_flags_decoded": self._ctrl.usb_source.last_hw_flags if self._source_mode == "USB" else {},
                }
            )

    @Slot(int)
    def scrubTo(self, idx: int) -> None:
        self._ctrl.set_scrub_index(idx)
        self.telemetry_updated.emit()

    @Slot(int)
    def stepFrame(self, delta: int) -> None:
        cnt = self._ctrl.ring_buffer.count
        if cnt == 0:
            return
        cur = (cnt - 1) if self._ctrl.scrub_index < 0 else self._ctrl.scrub_index
        nxt = max(0, min(cnt - 1, cur + delta))
        self._ctrl.set_scrub_index(nxt)
        self.telemetry_updated.emit()

    @Slot()
    def returnToLiveSync(self) -> None:
        self._ctrl.set_scrub_index(-1)
        if not self._streaming:
            self._ctrl.start()
        self.telemetry_updated.emit()

    @Slot()
    def exportFrameSnapshot(self) -> None:
        path = self._ctrl.export_current_frame_csv()
        if path:
            self._snapshot_notice = f"Saved: {os.path.basename(path)}"
            self.refresh_recordings()
            self.recording_updated.emit()

    @Slot()
    def refresh_recordings(self) -> None:
        files = []
        for folder in ("magsense_app/recordings", "studio/recordings"):
            if os.path.isdir(folder):
                files.extend(glob.glob(os.path.join(folder, "*.csv")))
        files.sort(key=os.path.getmtime, reverse=True)
        self._recording_files = [f.replace("\\", "/") for f in files]
        if not self._recording_files:
            self._recording_files = ["No CSV recordings found"]
            self._selected_replay_meta = load_session_metadata("")
        else:
            self._selected_replay_meta = load_session_metadata(self._recording_files[0])
        self.recording_updated.emit()

    @Slot(str)
    def inspectReplayFile(self, filepath: str) -> None:
        self._selected_replay_meta = load_session_metadata(filepath)
        self.recording_updated.emit()

    @Slot(str)
    def startReplay(self, filepath: str) -> None:
        if filepath and os.path.exists(filepath):
            self._source_mode = "REPLAY"
            self._ctrl.switch_source("REPLAY", filepath)
            self.status_updated.emit()

    # ---- Internal Signal Handlers ----
    def _on_link_stats_changed(self, total_err: int, drops: int) -> None:
        self._crc_errors = self._ctrl.usb_source.crc_errors if self._source_mode == "USB" else total_err
        self._dropped_frames = drops
        self.status_updated.emit()

    def _on_usb_diagnostics_changed(self, snap: dict) -> None:
        self._crc_errors = int(snap.get("crc_errors", 0))
        self._cobs_errors = int(snap.get("cobs_errors", 0))
        self._malformed_packets = int(snap.get("malformed_packets", 0))
        self._dropped_frames = int(snap.get("dropped_frames", 0))
        self._ascii_ack_count = int(snap.get("ascii_ack_count", 0))
        self._reconnect_count = int(snap.get("reconnect_count", 0))
        hf = snap.get("hw_flags", {})
        mode = "Cont" if hf.get("continuous_mode") else "Trig"
        sr = "AutoSR" if hf.get("auto_sr_enabled") else "NoSR"
        t_src = hf.get("temp_source", "None")
        tmp = "TMP112" if hf.get("tmp112_present") else "NoTMP112"
        self._hw_flags_summary = f"{mode} | {sr} | Temp:{t_src} ({tmp})"
        self._update_inferred_led_state()
        self.status_updated.emit()

    def _on_replay_progress(self, row: int, total: int) -> None:
        self._replay_progress = f"Frame {row} / {total}"
        self.recording_updated.emit()
    def _update_inferred_led_state(self) -> None:
        if self._source_mode != "USB":
            self._board_led_state = f"{self._source_mode} (No Physical PCB Linked)"
            return
        usb = self._ctrl.usb_source
        if not usb._running and not self._streaming:
            self._board_led_state = "USB DISCONNECTED"
        elif "RECONNECTING" in self._status_text:
            self._board_led_state = "RECONNECTING (D4: Amber Pulse | D3: 4Hz)"
        elif "ERROR" in self._status_text or (self._crc_errors + self._cobs_errors + self._malformed_packets) > 0:
            self._board_led_state = "COMM_WARNING (D4: Red if TX stall | D3: Dbl-Flash)"
        elif usb.last_rx_mask_missing() if hasattr(usb, "last_rx_mask_missing") else (usb.rx_frames > 0 and usb.last_active_mask != 0x1F):
            self._board_led_state = "SENSOR_WARNING (D4: Amber | <5 Sensors)"
        elif usb._paused or not self._streaming:
            self._board_led_state = "PAUSED / READY (D4: Blue/Soft Green | D3: Blip)"
        else:
            self._board_led_state = "STREAMING (D4: Green | D3: Activity | D2: 1Hz)"

    def _on_status_changed(self, active: bool, label: str) -> None:
        self._streaming = active
        self._status_text = label
        if hasattr(self._ctrl, "_mode_name"):
            self._source_mode = self._ctrl._mode_name
        self._update_inferred_led_state()
        self.status_updated.emit()

    def _on_calib_changed(self, zeroed: bool) -> None:
        self._zeroed = zeroed
        offs = self._ctrl.calibration.offsets_ut
        self._offsets_list = [
            {
                "name": SENSOR_NAMES[i],
                "ox": round(float(offs[i, 0]), 2),
                "oy": round(float(offs[i, 1]), 2),
                "oz": round(float(offs[i, 2]), 2),
            }
            for i in range(5)
        ]
        self.status_updated.emit()

    def _on_recording_changed(self, active: bool, path: str, rows: int) -> None:
        self._recording = active
        self._rec_file = path
        self._rec_rows = rows
        self.recording_updated.emit()

    def _refresh_from_controller(self) -> None:
        f = self._ctrl.active_display_frame()
        if f is None:
            return

        self._buffer_count = self._ctrl.ring_buffer.count
        self._buffer_fill_pct = (self._buffer_count / max(1, self._ctrl.ring_buffer.capacity)) * 100.0
        self._scrub_index = self._ctrl.scrub_index

        ts = max(0.0, f.timestamp_s)
        hrs = int(ts // 3600)
        mins = int((ts % 3600) // 60)
        secs = ts % 60.0
        self._display_time_text = f"{hrs:02d}:{mins:02d}:{secs:06.3f}"

        if self._recording:
            el = max(0.0, time.perf_counter() - self._rec_start_s)
            rh = int(el // 3600)
            rm = int((el % 3600) // 60)
            rs = el % 60.0
            self._rec_elapsed_text = f"{rh:02d}:{rm:02d}:{rs:05.2f}"
        else:
            self._rec_elapsed_text = self._display_time_text[:-1]

        mags = f.magnitudes_ut
        _, spatial_stats = interpolate_cross_heatmap(mags, upscale_factor=8, active_mask=f.active_mask)

        self._center_mag_ut = float(mags[0])
        self._peak_mag_ut = spatial_stats["max"]
        self._peak_sensor_name = SENSOR_NAMES[spatial_stats["peak_sensor_idx"]]
        self._grad_mag_ut_mm = spatial_stats["grad_mag_ut_mm"]
        self._board_temp_c = f.board_temp_c
        self._mcu_temp_c = f.mcu_temp_c
        self._measured_hz = self._ctrl.measured_hz
        self._active_mask = f.active_mask
        self._active_count = int(f.active_mask & 0x1F).bit_count()
        self._total_frames = self._ctrl.total_frames
        if f.hw_flags:
            hf = decode_hw_flags(f.hw_flags)
            mode = "Cont" if hf["continuous_mode"] else "Trig"
            sr = "AutoSR" if hf["auto_sr_enabled"] else "NoSR"
            tmp = "TMP112" if hf["tmp112_present"] else "NoTMP112"
            self._hw_flags_summary = f"{mode} | {sr} | Temp:{hf['temp_source']} ({tmp})"

        bx, by, bz = float(f.mag_xyz_ut[0, 0]), float(f.mag_xyz_ut[0, 1]), float(f.mag_xyz_ut[0, 2])
        heading = math.degrees(math.atan2(by, bx))
        if heading < 0:
            heading += 360.0
        self._heading_deg = heading
        self._inclination_deg = math.degrees(math.atan2(bz, math.hypot(bx, by)))

        cards = []
        for i in range(5):
            cards.append(
                {
                    "index": i,
                    "name": SENSOR_NAMES[i],
                    "x": float(f.mag_xyz_ut[i, 0]),
                    "y": float(f.mag_xyz_ut[i, 1]),
                    "z": float(f.mag_xyz_ut[i, 2]),
                    "mag": float(mags[i]),
                    "active": bool(f.active_mask & (1 << i)),
                }
            )
        self._sensor_cards = cards

        raw_f = self._ctrl.latest_raw_frame if self._ctrl.scrub_index < 0 else None
        cal = self._ctrl.calibration
        if raw_f is not None:
            raw_xyz = raw_f.mag_xyz_ut
        else:
            raw_xyz = f.mag_xyz_ut / np.maximum(cal.gains, 1e-6) + cal.offsets_ut
        raw_mags = np.linalg.norm(raw_xyz, axis=1)
        cmat = []
        for i in range(5):
            cmat.append(
                {
                    "index": i,
                    "name": SENSOR_NAMES[i],
                    "raw_x": float(raw_xyz[i, 0]),
                    "raw_y": float(raw_xyz[i, 1]),
                    "raw_z": float(raw_xyz[i, 2]),
                    "raw_mag": float(raw_mags[i]),
                    "ox": float(cal.offsets_ut[i, 0]),
                    "oy": float(cal.offsets_ut[i, 1]),
                    "oz": float(cal.offsets_ut[i, 2]),
                    "std_x": float(cal.offset_std_ut[i, 0]),
                    "std_y": float(cal.offset_std_ut[i, 1]),
                    "std_z": float(cal.offset_std_ut[i, 2]),
                    "gx": float(cal.gains[i, 0]),
                    "gy": float(cal.gains[i, 1]),
                    "gz": float(cal.gains[i, 2]),
                    "cal_x": float(f.mag_xyz_ut[i, 0]),
                    "cal_y": float(f.mag_xyz_ut[i, 1]),
                    "cal_z": float(f.mag_xyz_ut[i, 2]),
                    "cal_mag": float(mags[i]),
                }
            )
        self._calib_matrix = cmat

        # Update FFT metrics every ~10 UI frames (~3 Hz)
        self._fft_tick_div = (self._fft_tick_div + 1) % 10
        if self._fft_tick_div == 0:
            t_arr, mag_arr, _ = self._ctrl.ring_buffer.get_chronological(max_samples=512)
            if len(t_arr) >= 64:
                sig = np.linalg.norm(mag_arr[:, self._selected_sensor, :], axis=1)
                spec = compute_fft_spectrum(t_arr, sig)
                self._peak_freq_hz = spec["peak_freq_hz"]
                self._snr_db = spec["snr_db"]

        self.telemetry_updated.emit()
