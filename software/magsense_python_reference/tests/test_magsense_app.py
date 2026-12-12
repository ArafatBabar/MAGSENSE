import gc
import os
import sys
import unittest
import numpy as np

APP_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
sys.path.insert(0, APP_ROOT)

from PySide6.QtCore import QUrl
from PySide6.QtQml import QQmlApplicationEngine, qmlRegisterType
from PySide6.QtQuickControls2 import QQuickStyle
from PySide6.QtWidgets import QApplication

from acquisition.acquisition_controller import AcquisitionController
from acquisition.ring_buffer import MultiChannelRingBuffer
from comm.usb_serial_source import cobs_decode, CobsDecodeError
from processing.calibration import CalibrationProcessor
from processing.spatial_field import (
    estimate_3d_dipole_fit,
    evaluate_3d_field_volume,
    interpolate_cross_heatmap,
    sample_point_probe,
    sample_transect_slice,
)
from processing.spectrum import compute_fft_spectrum
from viewmodels.dashboard_vm import DashboardViewModel
from viewmodels.navigation_vm import NavigationViewModel
from visualization.field3d_plot_item import Field3DPlotItem
from visualization.heatmap_plot_item import HeatmapPlotItem
from visualization.spectrum_plot_item import SpectrumPlotItem
from visualization.waveform_plot_item import WaveformPlotItem


class TestMagSenseQmlApp(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        QQuickStyle.setStyle("Basic")
        cls.app = QApplication.instance() or QApplication(sys.argv)

    def test_ring_buffer_wrap(self):
        rb = MultiChannelRingBuffer(capacity=5, num_sensors=5)
        for k in range(8):
            rb.append(float(k) * 0.01, np.full((5, 3), float(k), dtype=np.float32), 25.0)
        t, mag, _ = rb.get_chronological()
        self.assertEqual(len(t), 5)
        self.assertAlmostEqual(float(t[0]), 0.03, places=5)
        self.assertAlmostEqual(float(t[-1]), 0.07, places=5)
        self.assertAlmostEqual(float(mag[-1, 0, 0]), 7.0, places=4)

    def test_fft_detects_12hz_tone(self):
        t = np.linspace(0.0, 5.11, 512)
        sig = 50.0 + 10.0 * np.sin(2.0 * np.pi * 12.0 * t)
        res = compute_fft_spectrum(t, sig)
        self.assertAlmostEqual(res["peak_freq_hz"], 12.0, delta=0.4)
        self.assertGreater(res["snr_db"], 15.0)

    def test_spatial_interpolation_and_gradient(self):
        # Center=50, Bottom=40, Top=60, Right=70, Left=30 -> grad_x = (70-30)/40 = 1.0, grad_y = (60-40)/40 = 0.5
        vals = np.array([50.0, 40.0, 60.0, 70.0, 30.0], dtype=np.float32)
        surf, stats = interpolate_cross_heatmap(vals, upscale_factor=16)
        self.assertEqual(surf.shape, (48, 48))
        self.assertAlmostEqual(stats["grad_x_ut_mm"], 1.0, places=4)
        self.assertAlmostEqual(stats["grad_y_ut_mm"], 0.5, places=4)

        p_dir = sample_point_probe(surf, 0.0, 0.0)
        p_hull = sample_point_probe(surf, 6.0, 6.0)
        p_ext = sample_point_probe(surf, 24.0, 24.0)
        self.assertEqual(p_dir["provenance"], "DIRECT")
        self.assertEqual(p_hull["provenance"], "INTERP_HULL")
        self.assertEqual(p_ext["provenance"], "EXTRAPOLATED")
        self.assertGreater(p_dir["confidence_pct"], p_hull["confidence_pct"])
        self.assertGreater(p_hull["confidence_pct"], p_ext["confidence_pct"])
        self.assertLess(p_dir["est_uncertainty_ut"], p_ext["est_uncertainty_ut"])

    def test_calibration_zero_and_clear(self):
        cal = CalibrationProcessor()
        rng = np.random.default_rng(12)
        raw = 25.0 + rng.normal(0.0, 0.25, size=(30, 5, 3)).astype(np.float32)
        cal.capture_zero(raw)
        self.assertTrue(cal.is_zeroed)
        self.assertEqual(cal.baseline_samples, 30)
        self.assertGreater(float(np.mean(cal.offset_std_ut)), 0.1)
        out = cal.apply(cal.offsets_ut)
        self.assertAlmostEqual(float(np.max(np.abs(out))), 0.0, places=5)
        snap = cal.snapshot_dict()
        self.assertTrue(snap["is_zeroed"])
        self.assertEqual(snap["baseline_samples"], 30)
        cal.clear_zero()
        self.assertFalse(cal.is_zeroed)
        self.assertEqual(cal.baseline_samples, 0)

    def test_spectral_windows_scaling_and_metadata(self):
        fs = 100.0
        n = 500
        t = np.arange(n) / fs
        sig = 40.0 + 12.0 * np.sin(2.0 * np.pi * 15.0 * t)
        for win in ("hann", "blackman", "hamming", "rect"):
            res = compute_fft_spectrum(t, sig, window_type=win, scaling="peak")
            self.assertAlmostEqual(res["sample_rate_hz"], 100.0, places=2)
            self.assertAlmostEqual(res["nyquist_hz"], 50.0, places=2)
            self.assertAlmostEqual(res["freq_res_hz"], 100.0 / n, places=4)
            self.assertAlmostEqual(res["peak_freq_hz"], 15.0, delta=0.25)
            self.assertAlmostEqual(res["peak_amp_ut"], 12.0, delta=0.25)
        res_rms = compute_fft_spectrum(t, sig, window_type="hann", scaling="rms")
        self.assertAlmostEqual(res_rms["peak_amp_ut"], 12.0 / np.sqrt(2.0), delta=0.25)
        res_asd = compute_fft_spectrum(t, sig, window_type="hann", scaling="asd")
        expected_asd = (12.0 / np.sqrt(2.0)) / np.sqrt(res_asd["enbw_hz"])
        self.assertAlmostEqual(res_asd["peak_amp_ut"], expected_asd, delta=0.15)

    def test_cobs_decode_builtin(self):
        # Payload [0x11, 0x00, 0x22, 0x33] -> COBS [0x02, 0x11, 0x03, 0x22, 0x33]
        self.assertEqual(cobs_decode(b"\x02\x11\x03\x22\x33"), b"\x11\x00\x22\x33")
        with self.assertRaises(CobsDecodeError):
            cobs_decode(b"\x05\x01")

    def test_3d_dipole_inversion_and_volume_provenance(self):
        from acquisition.frame import SENSOR_POSITIONS_MM

        true_pos = np.array([9.5, -6.2, 24.0], dtype=np.float64)
        m_vec = np.array([0.2, -0.15, 1.0], dtype=np.float64)
        earth = np.array([19.5, 4.2, -44.0], dtype=np.float64)
        pts3 = np.column_stack([SENSOR_POSITIONS_MM.astype(np.float64), np.zeros(5)])
        r = pts3 - true_pos[None, :]
        rn = np.linalg.norm(r, axis=1, keepdims=True)
        rhat = r / rn
        mdr = np.sum(rhat * m_vec[None, :], axis=1, keepdims=True)
        meas = 1.9e6 * (3.0 * mdr * rhat - m_vec[None, :]) / (rn ** 3) + earth[None, :]

        fit = estimate_3d_dipole_fit(meas)
        self.assertTrue(fit["fit_valid"])
        self.assertTrue(fit["is_model_estimate"])
        self.assertGreater(fit["r2"], 0.99)
        self.assertLess(float(np.linalg.norm(fit["pos_mm"] - true_pos)), 2.0)

        vol = evaluate_3d_field_volume(fit, meas, component_mode="mag", density_pct=70.0)
        self.assertEqual(len(vol["hist_counts"]), 16)
        self.assertEqual(vol["measured_pos_mm"].shape, (5, 3))
        self.assertTrue(np.any(vol["in_slice"]))

        # Guard: uniform background without spatial anomaly must not hallucinate a confident dipole
        weak_fit = estimate_3d_dipole_fit(np.tile(earth, (5, 1)))
        self.assertFalse(weak_fit["fit_valid"])

    def test_oscilloscope_cursors_conditioning_and_trigger(self):
        ctrl = AcquisitionController(history_capacity=400)
        ctrl._ui_timer.stop()
        for _ in range(120):
            ctrl.sim_source._emit_tick()
        wf = WaveformPlotItem()
        wf.set_controller(ctrl)
        wf.setVisible(True)
        wf.displayMode = "array_mag"
        wf.axisComponent = "z"
        wf.cursorsEnabled = True
        wf.refresh_data()

        self.assertGreater(wf.cursorDeltaMs, 0.0)
        self.assertGreater(wf.cursorFreqHz, 0.0)
        self.assertEqual(len(wf.channelStats), 5)

        # AC coupling removes DC mean cleanly
        wf.couplingMode = "ac"
        self.assertAlmostEqual(abs(wf.channelStats[0]["mean"]), 0.0, places=3)

        # Channel mask bitmask toggle
        wf.setChannelEnabled(4, False)
        self.assertFalse(wf.channelStats[4]["enabled"])
        ctrl.shutdown()

    def test_qml_main_loads_cleanly_with_simulated_ticks(self):
        qmlRegisterType(WaveformPlotItem, "MagSense.Charts", 1, 0, "WaveformPlotItem")
        qmlRegisterType(HeatmapPlotItem, "MagSense.Charts", 1, 0, "HeatmapPlotItem")
        qmlRegisterType(SpectrumPlotItem, "MagSense.Charts", 1, 0, "SpectrumPlotItem")
        qmlRegisterType(Field3DPlotItem, "MagSense.Charts", 1, 0, "Field3DPlotItem")

        ctrl = AcquisitionController(history_capacity=500)
        dash_vm = DashboardViewModel(ctrl)
        nav_vm = NavigationViewModel()

        warnings = []
        engine = QQmlApplicationEngine()
        engine.warnings.connect(lambda errs: warnings.extend([e.toString() for e in errs]))

        ctx = engine.rootContext()
        ctx.setContextProperty("acqController", ctrl)
        ctx.setContextProperty("dashboardVM", dash_vm)
        ctx.setContextProperty("navVM", nav_vm)

        engine.load(QUrl.fromLocalFile(os.path.join(APP_ROOT, "ui", "Main.qml")))
        self.assertEqual(warnings, [], f"QML warnings encountered: {warnings}")
        self.assertGreater(len(engine.rootObjects()), 0)

        # Pump simulated ticks & page switches
        for _ in range(70):
            ctrl.sim_source._emit_tick()
        ctrl._on_ui_timer()
        self.app.processEvents()

        self.assertEqual(ctrl.total_frames, 70)
        self.assertGreater(dash_vm.centerMagUt, 0.0)
        self.assertEqual(nav_vm.currentIndex, 0)  # Default landing = Magnetic Imaging

        # Verify scrubbing backward & returning to live sync
        dash_vm.scrubTo(10)
        self.assertFalse(dash_vm.liveSync)
        self.assertEqual(dash_vm.scrubIndex, 10)
        dash_vm.returnToLiveSync()
        self.assertTrue(dash_vm.liveSync)

        for idx in range(len(nav_vm.pages)):
            nav_vm.setPage(idx)
            self.app.processEvents()

        for obj in engine.rootObjects():
            obj.close()
            obj.deleteLater()
        engine.deleteLater()
        del engine
        self.app.processEvents()
        gc.collect()
        ctrl.shutdown()


if __name__ == "__main__":
    unittest.main()
