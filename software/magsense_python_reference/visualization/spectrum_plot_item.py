"""Real-time PyQtGraph windowed FFT spectrum QML item with transparent scaling & window metadata."""

import numpy as np
from PySide6 import QtCore, QtGui
import pyqtgraph as pg

from processing.spectrum import compute_fft_spectrum
from visualization.pyqtgraph_item import PyQtGraphPlotItem


class SpectrumPlotItem(PyQtGraphPlotItem):
    """Displays real-time windowed FFT spectrum, noise floor, and spectral scaling metadata."""

    sensorIndexChanged = QtCore.Signal()
    settingsChanged = QtCore.Signal()
    metricsChanged = QtCore.Signal()

    def __init__(self, parent=None):
        super().__init__(parent)
        self._sensor_index = 0
        self._component_mode = "mag"     # 'mag' | 'x' | 'y' | 'z'
        self._window_type = "hann"       # 'hann' | 'blackman' | 'hamming' | 'rect'
        self._amplitude_scale = "peak"   # 'peak' | 'rms' | 'asd'
        self._log_db = False

        self._peak_freq_hz = 0.0
        self._peak_amp_ut = 0.0
        self._snr_db = 0.0
        self._noise_floor_ut = 0.0
        self._freq_res_hz = 0.0
        self._enbw_hz = 0.0
        self._sample_rate_hz = 0.0
        self._nyquist_hz = 0.0
        self._window_name = "Hann"
        self._sample_count = 0

        self.plot_widget.setBackground("#07090d")
        pi = self.plot_item
        pi.showGrid(x=True, y=True, alpha=0.18)
        axis_pen = pg.mkPen("#272a30", width=1)
        tick_font = QtGui.QFont("Consolas", 8)
        for side in ("bottom", "left"):
            ax = pi.getAxis(side)
            ax.setPen(axis_pen)
            ax.setTextPen("#8b919b")
            ax.setTickFont(tick_font)
        pi.setLabel("bottom", "Frequency", units="Hz", color="#8b919b")
        pi.setLabel("left", "Amplitude (0-Pk)", units="µT", color="#8b919b")

        self._curve = pi.plot(
            pen=pg.mkPen("#9ECAFF", width=1.8),
            fillLevel=0.0,
            brush=pg.mkBrush(88, 148, 212, 42),
        )
        self._noise_line = pg.InfiniteLine(
            angle=0,
            movable=False,
            pen=pg.mkPen(color=(139, 145, 155, 130), width=1.0, style=QtCore.Qt.DotLine),
        )
        self._peak_line = pg.InfiniteLine(
            angle=90,
            movable=False,
            pen=pg.mkPen("#FEB960", width=1.3, style=QtCore.Qt.DashLine),
        )
        self._peak_label = pg.TextItem(
            "",
            color="#07090d",
            fill=pg.mkBrush("#FEB960"),
            border=pg.mkPen("#FEB960"),
            anchor=(0.0, 1.0),
        )
        self._peak_label.setFont(QtGui.QFont("Consolas", 8, QtGui.QFont.Weight.Bold))
        pi.addItem(self._noise_line, ignoreBounds=True)
        pi.addItem(self._peak_line, ignoreBounds=True)
        pi.addItem(self._peak_label, ignoreBounds=True)

    @QtCore.Property(int, notify=sensorIndexChanged)
    def sensorIndex(self) -> int:
        return self._sensor_index

    @sensorIndex.setter
    def sensorIndex(self, val: int) -> None:
        if 0 <= val < 5 and val != self._sensor_index:
            self._sensor_index = val
            self.sensorIndexChanged.emit()
            self.refresh_data()

    @QtCore.Property(str, notify=settingsChanged)
    def componentMode(self) -> str:
        return self._component_mode

    @componentMode.setter
    def componentMode(self, val: str) -> None:
        if val in ("mag", "x", "y", "z") and val != self._component_mode:
            self._component_mode = val
            self.settingsChanged.emit()
            self.refresh_data()

    @QtCore.Property(str, notify=settingsChanged)
    def windowType(self) -> str:
        return self._window_type

    @windowType.setter
    def windowType(self, val: str) -> None:
        v = str(val).lower()
        if v in ("hann", "blackman", "hamming", "rect") and v != self._window_type:
            self._window_type = v
            self.settingsChanged.emit()
            self.refresh_data()

    @QtCore.Property(str, notify=settingsChanged)
    def amplitudeScale(self) -> str:
        return self._amplitude_scale

    @amplitudeScale.setter
    def amplitudeScale(self, val: str) -> None:
        v = str(val).lower()
        if v in ("peak", "rms", "asd") and v != self._amplitude_scale:
            self._amplitude_scale = v
            self._update_axis_label()
            self.settingsChanged.emit()
            self.refresh_data()

    @QtCore.Property(bool, notify=settingsChanged)
    def logDb(self) -> bool:
        return self._log_db

    @logDb.setter
    def logDb(self, val: bool) -> None:
        if bool(val) != self._log_db:
            self._log_db = bool(val)
            self._update_axis_label()
            self._curve.setFillLevel(-60.0 if self._log_db else 0.0)
            self.settingsChanged.emit()
            self.refresh_data()

    def _update_axis_label(self) -> None:
        if self._log_db:
            self.plot_item.setLabel("left", "Magnitude", units="dBµT", color="#8b919b")
        elif self._amplitude_scale == "asd":
            self.plot_item.setLabel("left", "ASD", units="µT/√Hz", color="#8b919b")
        elif self._amplitude_scale == "rms":
            self.plot_item.setLabel("left", "Amplitude (RMS)", units="µT", color="#8b919b")
        else:
            self.plot_item.setLabel("left", "Amplitude (0-Pk)", units="µT", color="#8b919b")

    @QtCore.Property(str, notify=settingsChanged)
    def scaleUnit(self) -> str:
        if self._log_db:
            return "dBµT"
        if self._amplitude_scale == "asd":
            return "µT/√Hz"
        return "µT rms" if self._amplitude_scale == "rms" else "µT pk"

    @QtCore.Property(float, notify=metricsChanged)
    def peakFreqHz(self) -> float:
        return self._peak_freq_hz

    @QtCore.Property(float, notify=metricsChanged)
    def peakAmpUt(self) -> float:
        return self._peak_amp_ut

    @QtCore.Property(float, notify=metricsChanged)
    def snrDb(self) -> float:
        return self._snr_db

    @QtCore.Property(float, notify=metricsChanged)
    def noiseFloorUt(self) -> float:
        return self._noise_floor_ut

    @QtCore.Property(float, notify=metricsChanged)
    def freqResHz(self) -> float:
        return self._freq_res_hz

    @QtCore.Property(float, notify=metricsChanged)
    def enbwHz(self) -> float:
        return self._enbw_hz

    @QtCore.Property(float, notify=metricsChanged)
    def sampleRateHz(self) -> float:
        return self._sample_rate_hz

    @QtCore.Property(float, notify=metricsChanged)
    def nyquistHz(self) -> float:
        return self._nyquist_hz

    @QtCore.Property(str, notify=metricsChanged)
    def windowName(self) -> str:
        return self._window_name

    @QtCore.Property(int, notify=metricsChanged)
    def sampleCount(self) -> int:
        return self._sample_count

    @QtCore.Slot()
    def refresh_data(self) -> None:
        if self._controller is None or not self.isVisible():
            return
        t, mag, _ = self._controller.ring_buffer.get_chronological(max_samples=512)
        if len(t) < 64:
            return

        s = self._sensor_index
        if self._component_mode == "x":
            sig = mag[:, s, 0]
        elif self._component_mode == "y":
            sig = mag[:, s, 1]
        elif self._component_mode == "z":
            sig = mag[:, s, 2]
        else:
            sig = np.linalg.norm(mag[:, s, :], axis=1)

        spec = compute_fft_spectrum(
            t,
            sig,
            window_type=self._window_type,
            scaling=self._amplitude_scale,
        )
        freqs = spec["freqs_hz"]
        amps = spec["amplitudes_ut"]
        if len(freqs) < 2:
            return

        noise_med = float(np.median(amps[1:])) if len(amps) > 2 else 0.0
        self._peak_freq_hz = spec["peak_freq_hz"]
        self._peak_amp_ut = spec["peak_amp_ut"]
        self._snr_db = spec["snr_db"]
        self._noise_floor_ut = noise_med
        self._freq_res_hz = spec["freq_res_hz"]
        self._enbw_hz = spec["enbw_hz"]
        self._sample_rate_hz = spec["sample_rate_hz"]
        self._nyquist_hz = spec["nyquist_hz"]
        self._window_name = spec["window_name"]
        self._sample_count = spec["n_fft"]

        if self._log_db:
            y_plot = 20.0 * np.log10(np.maximum(amps, 1e-4))
            y_noise = 20.0 * np.log10(max(noise_med, 1e-4))
            y_peak_top = float(np.max(y_plot)) if len(y_plot) else 0.0
        else:
            y_plot = amps
            y_noise = noise_med
            y_peak_top = float(np.max(amps)) * 0.94 if len(amps) else 1.0

        self._curve.setData(freqs, y_plot)
        self._noise_line.setPos(y_noise)

        pk_f = self._peak_freq_hz
        f_max = float(freqs[-1])
        self._peak_line.setPos(pk_f)
        self._peak_label.setAnchor((1.05, 1.0) if pk_f > 0.7 * f_max else (-0.05, 1.0))
        unit_s = "µT/√Hz" if self._amplitude_scale == "asd" else ("µT rms" if self._amplitude_scale == "rms" else "µT")
        self._peak_label.setText(f"{pk_f:.2f} Hz | {self._peak_amp_ut:.2f} {unit_s}")
        self._peak_label.setPos(pk_f, y_peak_top)

        self.metricsChanged.emit()
        self._mark_dirty()
