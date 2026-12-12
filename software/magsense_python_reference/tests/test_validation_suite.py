"""Independent scientific, performance, memory, recording, and USB validation suite."""

import csv
import os
import struct
import sys
import tempfile
import time
import tracemalloc
import unittest
import numpy as np

APP_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
sys.path.insert(0, APP_ROOT)

from PySide6.QtCore import QSizeF, QUrl
from PySide6.QtGui import QImage, QPainter
from PySide6.QtQml import QQmlApplicationEngine, qmlRegisterType
from PySide6.QtQuickControls2 import QQuickStyle
from PySide6.QtWidgets import QApplication

from acquisition.acquisition_controller import AcquisitionController
from comm.csv_replay_source import CsvReplaySource, load_session_metadata
from comm.simulated_source import SimulatedSensorSource
from comm.usb_serial_source import (
    PACKET_V2_FORMAT,
    PACKET_V2_MAGIC,
    PACKET_V2_VERSION,
    UsbSerialSource,
    cobs_decode,
    crc16_ccitt,
    decode_hw_flags,
)
from processing.spatial_field import (
    estimate_3d_dipole_fit,
    evaluate_3d_field_volume,
    generate_magnetic_point_cloud,
    interpolate_cross_heatmap,
    sample_point_probe,
    sample_transect_slice,
)
from processing.spectrum import compute_fft_spectrum
from storage.session_recorder import SessionRecorder
from viewmodels.dashboard_vm import DashboardViewModel
from viewmodels.navigation_vm import NavigationViewModel
from visualization.field3d_plot_item import Field3DPlotItem
from visualization.heatmap_plot_item import HeatmapPlotItem
from visualization.spectrum_plot_item import SpectrumPlotItem
from visualization.waveform_plot_item import WaveformPlotItem


def _cobs_encode_ref(data: bytes) -> bytes:
    out = bytearray()
    code_idx = 0
    out.append(0)
    code = 1
    for b in data:
        if b == 0:
            out[code_idx] = code
            code_idx = len(out)
            out.append(0)
            code = 1
        else:
            out.append(b)
            code += 1
            if code == 0xFF:
                out[code_idx] = code
                code_idx = len(out)
                out.append(0)
                code = 1
    out[code_idx] = code
    return bytes(out)


class TestScientificAndSystemValidation(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        QQuickStyle.setStyle("Basic")
        cls.app = QApplication.instance() or QApplication(sys.argv)

    def test_dipole_maxwell_divergence_and_inverse_cube(self):
        """Independently verify simulator dipole satisfies div(B)=0, curl(B)=0, and 1/r^3 decay."""
        sim = SimulatedSensorSource()
        sim.set_dipole_params(enabled=True, orbit=False, x_mm=7.0, y_mm=-4.0, z_mm=25.0, strength=1.0)

        def eval_b_at(x: float, y: float, z_sensor: float) -> np.ndarray:
            r = np.array([x - 7.0, y - (-4.0), z_sensor - 25.0], dtype=np.float64)
            rn = np.linalg.norm(r)
            rh = r / rn
            m = np.array([0.25, 0.0, 1.0], dtype=np.float64)
            return 1.9e6 * (3.0 * np.dot(rh, m) * rh - m) / (rn ** 3)

        # Verify simulator matches analytical Center sensor at t=0
        b_sim = sim._compute_dipole_field_ut(0.0)[0]
        b_ref = eval_b_at(0.0, 0.0, 0.0)
        np.testing.assert_allclose(b_sim, b_ref, rtol=1e-5, atol=1e-4)

        # Finite-difference div(B) = 0 and curl(B) = 0
        h = 1e-3
        p = (3.0, 2.0, -1.0)
        dBdx = (eval_b_at(p[0] + h, p[1], p[2]) - eval_b_at(p[0] - h, p[1], p[2])) / (2 * h)
        dBdy = (eval_b_at(p[0], p[1] + h, p[2]) - eval_b_at(p[0], p[1] - h, p[2])) / (2 * h)
        dBdz = (eval_b_at(p[0], p[1], p[2] + h) - eval_b_at(p[0], p[1], p[2] - h)) / (2 * h)
        div_b = dBdx[0] + dBdy[1] + dBdz[2]
        curl_b = np.array([dBdy[2] - dBdz[1], dBdz[0] - dBdx[2], dBdx[1] - dBdy[0]])
        self.assertLess(abs(div_b), 1e-4)
        self.assertLess(np.linalg.norm(curl_b), 1e-4)

        # Verify 1/r^3 decay when doubling distance directly on axis (z=25mm vs z=50mm)
        sim.set_dipole_params(x_mm=0.0, y_mm=0.0, z_mm=25.0)
        b_25 = np.linalg.norm(sim._compute_dipole_field_ut(0.0)[0])
        sim.set_dipole_params(x_mm=0.0, y_mm=0.0, z_mm=50.0)
        b_50 = np.linalg.norm(sim._compute_dipole_field_ut(0.0)[0])
        self.assertAlmostEqual(b_25 / b_50, 8.0, places=4)

    def test_fft_amplitude_and_snr_accuracy(self):
        """Independently verify Hann FFT recovers exact tone amplitude and broadband SNR."""
        fs = 200.0
        n = 1024
        t = np.arange(n) / fs
        amp_true = 10.0
        sigma = 0.5
        rng = np.random.default_rng(7)
        sig = 40.0 + amp_true * np.sin(2.0 * np.pi * 18.75 * t) + rng.normal(0.0, sigma, n)

        spec = compute_fft_spectrum(t, sig)
        self.assertAlmostEqual(spec["peak_freq_hz"], 18.75, delta=0.25)
        self.assertAlmostEqual(spec["peak_amp_ut"], amp_true, delta=0.4)

        # Theoretical broadband SNR = 10*log10((A^2 / 2) / sigma^2) = 10*log10(50 / 0.25) = 23.01 dB
        expected_snr_db = 10.0 * np.log10((amp_true ** 2 / 2.0) / (sigma ** 2))
        self.assertAlmostEqual(spec["snr_db"], expected_snr_db, delta=1.5)

    def test_spatial_interpolation_coordinate_alignment(self):
        """Verify interpolated heatmap aligns cell centers exactly to (0,0), (0,+-20), (+-20,0) mm."""
        # Center=100, Bottom=20, Top=80, Right=60, Left=40
        vals = np.array([100.0, 20.0, 80.0, 60.0, 40.0], dtype=np.float32)
        surf, stats = interpolate_cross_heatmap(vals, upscale_factor=32)
        h, w = surf.shape  # 96 x 96 over [-30, +30] mm
        # Exact cell centers sit at midpoint indices (15.5, 47.5, 79.5) for 96x96 grid
        self.assertAlmostEqual(float(surf[47:49, 47:49].mean()), 100.0, delta=0.1)  # Center
        self.assertAlmostEqual(float(surf[15:17, 47:49].mean()), 80.0, delta=0.1)   # Top (row 0 = +20mm)
        self.assertAlmostEqual(float(surf[79:81, 47:49].mean()), 20.0, delta=0.1)   # Bottom (row 2 = -20mm)
        self.assertAlmostEqual(float(surf[47:49, 15:17].mean()), 40.0, delta=0.1)   # Left
        self.assertAlmostEqual(float(surf[47:49, 79:81].mean()), 60.0, delta=0.1)   # Right
        self.assertAlmostEqual(stats["grad_x_ut_mm"], 0.5, places=4)
        self.assertAlmostEqual(stats["grad_y_ut_mm"], 1.5, places=4)

        # Validate Point Probe distinguishes direct sensor vs interpolated regions
        p_center = sample_point_probe(surf, 0.0, 0.0)
        self.assertTrue(p_center["is_direct_sensor"])
        self.assertAlmostEqual(p_center["value_ut"], 100.0, delta=0.2)

        p_interp = sample_point_probe(surf, 10.0, 10.0)
        self.assertFalse(p_interp["is_direct_sensor"])
        self.assertGreater(p_interp["grad_ut_mm"], 0.0)

        # Validate Transect Slice A -> B returns 64 samples, correct Euclidean length, and valid FWHM
        tr = sample_transect_slice(surf, -20.0, 0.0, 20.0, 0.0, num_samples=64)
        self.assertEqual(len(tr["values"]), 64)
        self.assertAlmostEqual(tr["length_mm"], 40.0, places=3)
        self.assertGreater(tr["peak_ut"], 95.0)
        self.assertGreater(tr["fwhm_mm"], 5.0)

    def test_recording_and_replay_roundtrip(self):
        """Verify SessionRecorder CSV integrity, monotonic timestamps, and CsvReplaySource playback."""
        sent = []
        with tempfile.TemporaryDirectory() as tmp:
            rec = SessionRecorder(output_dir=tmp)
            path = rec.start_recording()
            sim = SimulatedSensorSource(sample_rate_hz=100)
            sim.frame_ready.connect(rec.enqueue)
            sim.frame_ready.connect(lambda f: sent.append(f))
            for _ in range(150):
                sim._emit_tick()
                self.app.processEvents()
            rec.stop_recording()

            with open(path, "r", encoding="utf-8") as fh:
                rows = list(csv.reader(fh))
            self.assertEqual(len(rows), 151)  # 1 header + 150 rows
            timestamps = [float(r[0]) for r in rows[1:]]
            self.assertTrue(all(timestamps[i] < timestamps[i + 1] for i in range(len(timestamps) - 1)))

            replay = CsvReplaySource(path)
            loaded = replay._load_rows()
            self.assertEqual(len(loaded), 150)
            np.testing.assert_allclose(loaded[-1].mag_xyz_ut, sent[-1].mag_xyz_ut, atol=1e-3)

            # Verify metadata sidecar & SHA-256 verification + raw preservation under active zero-tare
            ctrl = AcquisitionController(history_capacity=200)
            ctrl._ui_timer.stop()
            try:
                ctrl.recorder.output_dir = tmp
                for _ in range(30):
                    ctrl.sim_source._emit_tick()
                ctrl.zero_baseline()
                self.assertTrue(ctrl.calibration.is_zeroed)

                rec_path = ctrl.recorder.start_recording(
                    session_meta={"source_mode": "SIM", "sample_rate_hz": 100, "calibration_snapshot": ctrl.calibration.snapshot_dict()}
                )
                raw_captured = []
                ctrl.sim_source.frame_ready.connect(lambda f: raw_captured.append(f))
                for _ in range(40):
                    ctrl.sim_source._emit_tick()
                ctrl.recorder.stop_recording()

                meta = load_session_metadata(rec_path)
                self.assertEqual(meta["integrity_status"], "SHA256_VERIFIED")
                self.assertEqual(meta["provenance"], "DIRECT_RAW_UNMODIFIED")
                self.assertTrue(meta["was_zeroed"])
                self.assertEqual(meta["row_count"], 40)

                # Logged CSV matches unmodified raw sensor data even while software zero-tare was active
                replayed = CsvReplaySource(rec_path)._load_rows()
                np.testing.assert_allclose(replayed[-1].mag_xyz_ut, raw_captured[-1].mag_xyz_ut, atol=1e-3)

                # Tamper detection check: appending 1 byte invalidates SHA-256 checksum
                with open(rec_path, "a", encoding="utf-8") as tfh:
                    tfh.write(" ")
                tampered = load_session_metadata(rec_path)
                self.assertEqual(tampered["integrity_status"], "SHA256_MISMATCH")
            finally:
                ctrl.shutdown()

            # Also verify legacy studio CSV compatibility if present
            legacy_csv = os.path.join(APP_ROOT, "..", "studio", "recordings", "magsense_record_20260703_010456.csv")
            if os.path.exists(legacy_csv):
                leg_loaded = CsvReplaySource(legacy_csv)._load_rows()
                self.assertGreater(len(leg_loaded), 100)

    def test_usb_protocol_v2_and_drop_detection(self):
        """Verify UsbSerialSource parses STM32 Rev 2 frames, detects drops, and rejects bad CRC."""
        usb = UsbSerialSource()
        packets = []
        for seq in (10, 11, 14):  # Drop seq 12 and 13 -> 2 dropped frames
            body = struct.pack(
                "<BBHIff5f5f5fBBH",
                PACKET_V2_MAGIC, PACKET_V2_VERSION, seq, 100000 + seq * 10000,
                26.5, 33.1, *([1.0] * 5), *([2.0] * 5), *([3.0] * 5),
                0x1F, 0x50, 100,
            )
            raw = body + struct.pack("<H", crc16_ccitt(body))
            decoded = cobs_decode(_cobs_encode_ref(raw))
            f = usb._parse_frame(decoded)
            self.assertIsNotNone(f)
            packets.append(f)

        self.assertEqual(len(packets), 3)
        self.assertEqual(usb.dropped_frames, 2)
        self.assertEqual(usb.crc_errors, 0)

        # Corrupt one byte
        bad = bytearray(raw)
        bad[10] ^= 0xFF
        self.assertIsNone(usb._parse_frame(bytes(bad)))
        self.assertEqual(usb.crc_errors, 1)

    def test_usb_stage_a_rollover_ack_malformed_and_hw_flags(self):
        """Stage A: 32-bit timestamp rollover, seq wrap, ASCII ACKs, malformed frames & hwFlags."""
        def make_v2(seq: int, ts_us: int, hw_flags: int = 0x58, rate_hz: int = 200) -> bytes:
            body = struct.pack(
                "<BBHIff5f5f5fBBH",
                PACKET_V2_MAGIC, PACKET_V2_VERSION, seq & 0xFFFF, ts_us & 0xFFFFFFFF,
                27.1, 34.2, *([1.5] * 5), *([-2.0] * 5), *([45.0] * 5),
                0x1F, hw_flags, rate_hz,
            )
            raw = body + struct.pack("<H", crc16_ccitt(body))
            return _cobs_encode_ref(raw) + b"\x00"

        # 1. Hardware flag decoding
        hf_mmc = decode_hw_flags(0x58)  # AutoSR(0x10) | Continuous(0x08) | TempSrc=2 (0x40)
        self.assertFalse(hf_mmc["tmp112_present"])
        self.assertTrue(hf_mmc["continuous_mode"])
        self.assertTrue(hf_mmc["auto_sr_enabled"])
        self.assertEqual(hf_mmc["temp_source"], "MMC5983MA")
        hf_mcu = decode_hw_flags(0x61)  # Tmp112Present(0x01) | TempSrc=3 (0x60)
        self.assertTrue(hf_mcu["tmp112_present"])
        self.assertEqual(hf_mcu["temp_source"], "MCU Die")

        # 2. Pre-sync ASCII banner + 32-bit timestamp rollover + 16-bit seq rollover + interleaved ACK
        usb = UsbSerialSource()
        buf = bytearray()
        buf.extend(b"MEGNITO REV 2.0 BOOT\r\n" + make_v2(65534, 0xFFFFF000))
        buf.extend(make_v2(65535, 0x00000400))  # 0x1400 = 5120 us wrap delta
        buf.extend(make_v2(0, 0x00001800))      # +5120 us
        buf.extend(b"\n[ACK] Degauss (SET) completed on all active sensors.\r\n" + make_v2(1, 0x00002C00))
        frames = usb.process_raw_buffer(buf)

        self.assertEqual(len(frames), 4)
        self.assertEqual(usb.dropped_frames, 0)
        self.assertEqual(usb.crc_errors, 0)
        self.assertEqual(usb.cobs_errors, 0)
        self.assertGreaterEqual(usb.ascii_ack_count, 2)
        self.assertAlmostEqual(frames[0].timestamp_s, 0.0, places=6)
        self.assertAlmostEqual(frames[1].timestamp_s, 0.005120, places=6)
        self.assertAlmostEqual(frames[2].timestamp_s, 0.010240, places=6)
        self.assertAlmostEqual(frames[3].timestamp_s, 0.015360, places=6)

        # 3. Sequence gap detection + malformed COBS + malformed packet length
        buf.extend(make_v2(4, 0x00005000))       # Gap seq 2, 3 -> +2 drops
        buf.extend(b"\x09\x01\x02\x00")          # Truncated COBS -> +1 cobs_error
        buf.extend(_cobs_encode_ref(b"\x01\x02\x03\x04") + b"\x00")  # Bad len -> +1 malformed
        frames2 = usb.process_raw_buffer(buf)
        self.assertEqual(len(frames2), 1)
        self.assertEqual(usb.dropped_frames, 2)
        self.assertEqual(usb.cobs_errors, 1)
        self.assertEqual(usb.malformed_packets, 1)

    def test_usb_stage_a_reconnect_recovery(self):
        """Stage A: Simulate USB SerialException mid-stream and verify automatic reconnect recovery."""
        import serial as pyserial

        def make_v2(seq: int, ts_us: int) -> bytes:
            body = struct.pack(
                "<BBHIff5f5f5fBBH",
                PACKET_V2_MAGIC, PACKET_V2_VERSION, seq, ts_us,
                26.0, 32.0, *([1.0] * 5), *([2.0] * 5), *([3.0] * 5),
                0x1F, 0x58, 100,
            )
            return _cobs_encode_ref(body + struct.pack("<H", crc16_ccitt(body))) + b"\x00"

        open_calls = [0]

        class FakeSerial:
            def __init__(self, port, baudrate, timeout=0.1):
                open_calls[0] += 1
                if open_calls[0] == 2:
                    raise pyserial.SerialException("Transient USB port busy")
                self.is_open = True
                self.dtr = True
                self._payload = (
                    make_v2(1, 10000) + make_v2(2, 20000)
                    if open_calls[0] == 1
                    else make_v2(3, 30000) + make_v2(4, 40000)
                )
                self._offset = 0
                self._crash_on_eof = (open_calls[0] == 1)

            def reset_input_buffer(self):
                pass

            def write(self, data):
                return len(data)

            def flush(self):
                pass

            @property
            def in_waiting(self):
                if self._offset < len(self._payload):
                    return len(self._payload) - self._offset
                if self._crash_on_eof:
                    raise pyserial.SerialException("Simulated cable disconnect")
                return 0

            def read(self, n):
                chunk = self._payload[self._offset : self._offset + n]
                self._offset += len(chunk)
                return chunk

            def close(self):
                self.is_open = False

        usb = UsbSerialSource(port="COM_FAKE", auto_reconnect=True, serial_factory=FakeSerial)
        received = []
        usb.frame_ready.connect(lambda f: received.append(f))
        usb.start_stream()

        deadline = time.perf_counter() + 4.0
        while len(received) < 4 and time.perf_counter() < deadline:
            self.app.processEvents()
            time.sleep(0.02)

        usb.stop_stream()
        self.assertEqual(len(received), 4)
        self.assertEqual(usb.reconnect_count, 1)
        self.assertEqual(usb.crc_errors, 0)

    def test_continuous_acquisition_memory_and_render_performance(self):
        """Stress-test 10,000 frames for bounded memory, acquisition throughput, and plot render speed."""
        ctrl = AcquisitionController(history_capacity=2000)
        ctrl._ui_timer.stop()  # Drive deterministically without timer contention
        dash_vm = DashboardViewModel(ctrl)

        wf = WaveformPlotItem()
        wf.set_controller(ctrl)
        wf.setVisible(True)
        wf.setSize(QSizeF(800, 320))
        hm = HeatmapPlotItem()
        hm.set_controller(ctrl)
        hm.setVisible(True)
        hm.setSize(QSizeF(360, 320))
        sp = SpectrumPlotItem()
        sp.set_controller(ctrl)
        sp.setVisible(True)
        sp.setSize(QSizeF(800, 320))

        try:
            # Warm up 500 frames
            for _ in range(500):
                ctrl.sim_source._emit_tick()
            ctrl._on_ui_timer()

            tracemalloc.start()
            snap_before = tracemalloc.take_snapshot()
            t_start = time.perf_counter()

            # Pump 10,000 continuous frames + 150 UI/ViewModel refresh cycles
            for i in range(10000):
                ctrl.sim_source._emit_tick()
                if i % 67 == 0:
                    ctrl._on_ui_timer()

            elapsed_s = time.perf_counter() - t_start
            snap_after = tracemalloc.take_snapshot()
            tracemalloc.stop()

            diffs = snap_after.compare_to(snap_before, "lineno")
            net_growth_kb = sum(d.size_diff for d in diffs) / 1024.0

            # Measure direct PyQtGraph offscreen paint latency (Waveform + Heatmap + Spectrum)
            img = QImage(800, 320, QImage.Format_ARGB32_Premultiplied)
            t_paint0 = time.perf_counter()
            for _ in range(20):
                wf.refresh_data()
                hm.refresh_data()
                sp.refresh_data()
                p = QPainter(img)
                wf.paint(p)
                hm.paint(p)
                sp.paint(p)
                p.end()
            paint_ms_per_frame = ((time.perf_counter() - t_paint0) / 20.0) * 1000.0

            print(
                f"\n[STRESS REPORT] 10,000 frames in {elapsed_s:.2f}s ({10000/elapsed_s:.0f} frames/s) | "
                f"Net RAM growth: {net_growth_kb:.1f} KB | "
                f"3-Plot render cost: {paint_ms_per_frame:.2f} ms/frame"
            )

            # Assertions: bounded memory (<2 MB growth over 10k frames), fast render (<30 ms)
            self.assertLess(net_growth_kb, 2048.0)
            self.assertLess(paint_ms_per_frame, 30.0)
            self.assertEqual(ctrl.ring_buffer.count, 2000)
            self.assertGreater(dash_vm.centerMagUt, 0.0)
        finally:
            if tracemalloc.is_tracing():
                tracemalloc.stop()
            ctrl.shutdown()

    def test_field3d_and_scope_sustained_performance(self):
        """Sustained Phase 2 stress test: 3D Dipole Inversion + Render + 5-Ch Oscilloscope."""
        ctrl = AcquisitionController(history_capacity=1000)
        ctrl._ui_timer.stop()
        try:
            for _ in range(250):
                ctrl.sim_source._emit_tick()

            f3d = Field3DPlotItem()
            f3d.set_controller(ctrl)
            f3d.setVisible(True)
            f3d.setSize(QSizeF(960, 640))

            wf = WaveformPlotItem()
            wf.set_controller(ctrl)
            wf.setVisible(True)
            wf.displayMode = "array_mag"
            wf.axisComponent = "z"
            wf.setSize(QSizeF(960, 480))

            img = QImage(960, 640, QImage.Format_ARGB32_Premultiplied)
            wf.cursorsEnabled = True
            presets = ("iso", "top", "front", "side")
            tracemalloc.start()
            snap_before = tracemalloc.take_snapshot()
            for i in range(40):
                ctrl.sim_source._emit_tick()
                if i % 10 == 0:
                    f3d.setViewPreset(presets[(i // 10) % len(presets)])
                f3d.refresh_data()
                wf.refresh_data()
            snap_after = tracemalloc.take_snapshot()
            tracemalloc.stop()
            growth_kb = sum(d.size_diff for d in snap_after.compare_to(snap_before, "lineno")) / 1024.0

            t0 = time.perf_counter()
            for i in range(25):
                ctrl.sim_source._emit_tick()
                f3d.refresh_data()
                wf.refresh_data()
                p = QPainter(img)
                f3d.paint(p)
                wf.paint(p)
                p.end()
            dt_ms = ((time.perf_counter() - t0) / 25.0) * 1000.0

            print(f"\n[PHASE 2 STRESS] 3D+Scope avg frame: {dt_ms:.2f} ms/frame | Growth: {growth_kb:.1f} KB")
            self.assertLess(dt_ms, 30.0)
            self.assertLess(growth_kb, 1536.0)
            self.assertTrue(f3d.fitValid)
            self.assertGreater(f3d.quiverCount, 0)
        finally:
            if tracemalloc.is_tracing():
                tracemalloc.stop()
            ctrl.shutdown()

    def test_four_sensor_degraded_mask_0x1d(self):
        """Verify 2D heatmap, gradient, and 3D dipole inversion exclude offline Bottom sensor [1] (mask=0x1D)."""
        # Simulated dipole field across 5 sensors, then zero out offline Bottom [1]
        sim = SimulatedSensorSource(sample_rate_hz=100)
        captured = []
        sim.frame_ready.connect(captured.append)
        sim._emit_tick()
        frame = captured[-1]
        raw_5 = frame.mag_xyz_ut.copy()
        mags_full = np.linalg.norm(raw_5, axis=1)

        degraded_xyz = raw_5.copy()
        degraded_xyz[1] = 0.0  # Offline Bottom sensor emits 0.0
        degraded_mags = np.linalg.norm(degraded_xyz, axis=1)

        surf, stats = interpolate_cross_heatmap(degraded_mags, upscale_factor=8, active_mask=0x1D)
        # Minimum must reflect active sensors (>0), not 0.0 from offline Bottom [1]
        self.assertGreater(stats["min"], 10.0)
        self.assertGreater(stats["surface_min"], 10.0)
        expected_gy = float((mags_full[2] - mags_full[0]) / 20.0)
        self.assertAlmostEqual(stats["grad_y_ut_mm"], expected_gy, places=4)

        fit = estimate_3d_dipole_fit(degraded_xyz, active_mask=0x1D)
        self.assertTrue(fit["fit_valid"])
        self.assertGreater(fit["r2"], 0.90)
        vol = evaluate_3d_field_volume(fit, degraded_xyz, active_mask=0x1D)
        self.assertGreater(vol["meas_min_ut"], 10.0)

    def test_3d_magnetic_point_cloud_generation_and_ply_export(self):
        """Verify 3D magnetic point cloud works in both dipole and ambient regimes and exports valid ASCII PLY."""
        sim = SimulatedSensorSource(sample_rate_hz=100)
        captured = []
        sim.frame_ready.connect(captured.append)
        sim._emit_tick()
        meas = captured[-1].mag_xyz_ut.copy()
        meas[1] = 0.0  # Simulate offline Bottom [1] -> mask 0x1D

        fit = estimate_3d_dipole_fit(meas, active_mask=0x1D)
        cloud = generate_magnetic_point_cloud(fit, meas, density_pct=70.0, active_mask=0x1D)
        self.assertGreaterEqual(cloud["point_count"], 1800)
        self.assertEqual(cloud["points_mm"].shape, (cloud["point_count"], 3))
        self.assertEqual(cloud["vectors_ut"].shape, (cloud["point_count"], 3))
        self.assertTrue(np.all(np.isfinite(cloud["points_mm"])))
        self.assertTrue(np.all(np.isfinite(cloud["scalars_ut"])))

        # Ambient / weak-anomaly fallback must also synthesize a bounded non-trivial 3D cloud
        weak_meas = np.full((5, 3), [12.0, -4.0, 42.0], dtype=np.float64)
        weak_meas[1] = 0.0
        weak_fit = estimate_3d_dipole_fit(weak_meas, active_mask=0x1D)
        self.assertFalse(weak_fit["fit_valid"])
        weak_cloud = generate_magnetic_point_cloud(weak_fit, weak_meas, density_pct=50.0, active_mask=0x1D)
        self.assertGreaterEqual(weak_cloud["point_count"], 1000)

        ctrl = AcquisitionController(history_capacity=128)
        ctrl._ui_timer.stop()
        try:
            ctrl.sim_source._emit_tick()
            f3d = Field3DPlotItem()
            f3d.set_controller(ctrl)
            f3d.setVisible(True)
            f3d.setSize(QSizeF(800, 600))
            f3d.showPointCloud = True
            f3d.cloudScanActive = True
            f3d.refresh_data()
            self.assertGreater(f3d.pointCloudCount, 1500)

            f3d.captureCloudSnapshot()
            self.assertGreater(f3d.capturedCloudCount, 0)

            img = QImage(800, 600, QImage.Format_ARGB32_Premultiplied)
            p = QPainter(img)
            f3d.paint(p)
            p.end()

            with tempfile.TemporaryDirectory() as tmp:
                ply_path = f3d.exportPointCloudPly(output_dir=tmp)
                self.assertTrue(os.path.exists(ply_path))
                with open(ply_path, "r", encoding="utf-8") as fh:
                    lines = fh.readlines()
                self.assertEqual(lines[0].strip(), "ply")
                hdr_v = [ln for ln in lines[:15] if ln.startswith("element vertex ")]
                self.assertEqual(len(hdr_v), 1)
                n_verts = int(hdr_v[0].split()[-1])
                self.assertGreater(n_verts, 1500)
                end_idx = lines.index("end_header\n")
                self.assertEqual(len(lines) - (end_idx + 1), n_verts)

            f3d.clearCapturedCloud()
            self.assertEqual(f3d.capturedCloudCount, 0)
        finally:
            ctrl.shutdown()


if __name__ == "__main__":
    unittest.main()
