"""Real-time multi-channel PyQtGraph oscilloscope QML item (Chronos-DAQ workflow)."""

import numpy as np
from PySide6 import QtCore, QtGui
import pyqtgraph as pg

from acquisition.frame import SENSOR_NAMES
from visualization.pyqtgraph_item import PyQtGraphPlotItem

# Stitch oscilloscope trace palette (CH1 crisp white glow, CH2..CH5 steel-cyan-amber)
TRACE_COLORS = ("#FFFFFF", "#9ECAFF", "#5894D4", "#9BCCF2", "#FEB960")
XYZ_COLORS = {"X": "#9ECAFF", "Y": "#5894D4", "Z": "#9BCCF2", "M": "#FFFFFF"}


class WaveformPlotItem(PyQtGraphPlotItem):
    """
    Live PyQtGraph oscilloscope embedded in QML.
    Supports:
      - displayMode = 'array_mag' -> Synchronized 5-sensor traces (selected axisComponent: mag|x|y|z)
      - displayMode = 'xyz'       -> Bx, By, Bz, |B| of selected sensor
      - Per-channel enable mask, DC/AC coupling, FULL/LPF smoothing
      - Software Trigger Engine (auto | norm | single) + rising/falling edge + armSingle()
      - Interactive dual vertical cursors (cA, cB) with dT, 1/dT, dY, Y1/Y2 telemetry
      - Live per-channel statistics (MEAN, VPP, RMS, LAST) & array gradients
    """

    displayModeChanged = QtCore.Signal()
    sensorIndexChanged = QtCore.Signal()
    windowSecondsChanged = QtCore.Signal()
    axisComponentChanged = QtCore.Signal()
    channelMaskChanged = QtCore.Signal()
    conditioningChanged = QtCore.Signal()
    triggerChanged = QtCore.Signal()
    cursorsChanged = QtCore.Signal()
    statsChanged = QtCore.Signal()

    def __init__(self, parent=None):
        super().__init__(parent)
        self._display_mode = "xyz"
        self._axis_component = "mag"  # 'mag' | 'x' | 'y' | 'z'
        self._sensor_index = 0
        self._window_seconds = 6.0
        self._channel_mask = 0x1F     # 5-bit mask S0..S4

        # Signal conditioning (view-level, non-destructive)
        self._coupling_mode = "dc"    # 'dc' | 'ac'
        self._lpf_enabled = False
        self._auto_scale_y = True

        # Trigger state
        self._trigger_mode = "auto"   # 'auto' | 'norm' | 'single'
        self._trigger_channel = 0
        self._trigger_edge = "rising"
        self._trigger_level_ut = 50.0
        self._single_armed = False
        self._single_frozen = False
        self._frozen_payload: tuple | None = None

        # Cursors & readout metrics
        self._cursors_enabled = False
        self._cursor_a_frac = 0.28
        self._cursor_b_frac = 0.56
        self._last_t_start = 0.0
        self._last_t_end = 6.0
        self._last_plotted_traces: list[tuple[np.ndarray, np.ndarray]] = []
        self._cursor_ax_s = 0.0
        self._cursor_bx_s = 0.0
        self._cursor_delta_ms = 0.0
        self._cursor_freq_hz = 0.0
        self._cursor_delta_y_ut = 0.0
        self._cursor_y1_ut = 0.0
        self._cursor_y2_ut = 0.0
        self._window_center_s = 0.0
        self._channel_stats: list[dict] = [
            {"index": i, "name": f"CH{i+1}: S{i} {SENSOR_NAMES[i]}", "mean": 0.0, "vpp": 0.0, "rms": 0.0, "last": 0.0, "enabled": True}
            for i in range(5)
        ]
        self._grad_bz_dy = 0.0
        self._grad_bx_dx = 0.0
        self._array_mean_mag = 0.0
        self._noise_floor_ut_rthz = 0.06
        self._show_legend = True

        # Apply Stitch #07090d oscilloscope aesthetic over base PlotWidget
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
        pi.setLabel("bottom", "Time", units="s", color="#8b919b")
        pi.setLabel("left", "Flux Density", units="µT", color="#8b919b")

        self._legend = pi.addLegend(offset=(12, 10), labelTextColor="#c2c7d2")
        self._legend.setBrush(pg.mkBrush(16, 19, 25, 200))
        self._legend.setPen(pg.mkPen("#272a30"))

        # Soft outer glow under CH1/M primary curve
        self._primary_glow = pi.plot(pen=pg.mkPen(color=(158, 202, 255, 45), width=3.2))
        self._primary_glow.setDownsampling(auto=True, method="peak")
        self._primary_glow.setClipToView(True)

        self._xyz_curves = {
            "X": pi.plot(pen=pg.mkPen(XYZ_COLORS["X"], width=1.6), name="Bx (µT)"),
            "Y": pi.plot(pen=pg.mkPen(XYZ_COLORS["Y"], width=1.6), name="By (µT)"),
            "Z": pi.plot(pen=pg.mkPen(XYZ_COLORS["Z"], width=1.6), name="Bz (µT)"),
            "M": pi.plot(pen=pg.mkPen(XYZ_COLORS["M"], width=2.0), name="|B| (µT)"),
        }
        for c in self._xyz_curves.values():
            c.setDownsampling(auto=True, method="peak")
            c.setClipToView(True)

        self._array_curves = [
            pi.plot(pen=pg.mkPen(TRACE_COLORS[i], width=2.0 if i == 0 else 1.5), name=f"S{i} {SENSOR_NAMES[i]}")
            for i in range(5)
        ]
        for c in self._array_curves:
            c.setDownsampling(auto=True, method="peak")
            c.setClipToView(True)

        # Dual Interactive Vertical Cursors (cA, cB)
        c_pen = pg.mkPen(color="#feb960", width=1.2, style=QtCore.Qt.DashLine)
        h_pen = pg.mkPen(color=(254, 185, 96, 110), width=1.0, style=QtCore.Qt.DotLine)
        self._cur_a = pg.InfiniteLine(pos=1.5, angle=90, movable=True, pen=c_pen)
        self._cur_b = pg.InfiniteLine(pos=3.5, angle=90, movable=True, pen=c_pen)
        self._cur_y1 = pg.InfiniteLine(pos=0.0, angle=0, movable=False, pen=h_pen)
        self._cur_y2 = pg.InfiniteLine(pos=0.0, angle=0, movable=False, pen=h_pen)
        self._trig_line = pg.InfiniteLine(
            pos=self._trigger_level_ut,
            angle=0,
            movable=False,
            pen=pg.mkPen(color=(254, 185, 96, 85), width=1.0, style=QtCore.Qt.DashDotLine),
        )
        self._lbl_ca = pg.TextItem(
            text="cA",
            color="#07090d",
            fill=pg.mkBrush("#feb960"),
            border=pg.mkPen("#feb960"),
            anchor=(0.0, 0.0),
        )
        self._lbl_cb = pg.TextItem(
            text="cB",
            color="#07090d",
            fill=pg.mkBrush("#feb960"),
            border=pg.mkPen("#feb960"),
            anchor=(0.0, 0.0),
        )
        lbl_font = QtGui.QFont("Consolas", 8, QtGui.QFont.Weight.Bold)
        self._lbl_ca.setFont(lbl_font)
        self._lbl_cb.setFont(lbl_font)

        for item in (self._cur_a, self._cur_b, self._cur_y1, self._cur_y2, self._trig_line, self._lbl_ca, self._lbl_cb):
            pi.addItem(item, ignoreBounds=True)

        self._cur_a.sigPositionChanged.connect(self._on_cursor_dragged)
        self._cur_b.sigPositionChanged.connect(self._on_cursor_dragged)

        self._sync_curve_visibility()
        self._sync_cursor_visibility()

    # ------------------------------------------------------------------
    # Properties
    # ------------------------------------------------------------------
    @QtCore.Property(str, notify=displayModeChanged)
    def displayMode(self) -> str:
        return self._display_mode

    @displayMode.setter
    def displayMode(self, val: str) -> None:
        if val != self._display_mode:
            self._display_mode = val
            self._sync_curve_visibility()
            self.displayModeChanged.emit()
            self.refresh_data()

    @QtCore.Property(str, notify=axisComponentChanged)
    def axisComponent(self) -> str:
        return self._axis_component

    @axisComponent.setter
    def axisComponent(self, val: str) -> None:
        if val in ("mag", "x", "y", "z") and val != self._axis_component:
            self._axis_component = val
            self.axisComponentChanged.emit()
            self.refresh_data()

    @QtCore.Property(int, notify=sensorIndexChanged)
    def sensorIndex(self) -> int:
        return self._sensor_index

    @sensorIndex.setter
    def sensorIndex(self, val: int) -> None:
        if 0 <= val < 5 and val != self._sensor_index:
            self._sensor_index = val
            self.sensorIndexChanged.emit()
            self.refresh_data()

    @QtCore.Property(float, notify=windowSecondsChanged)
    def windowSeconds(self) -> float:
        return self._window_seconds

    @windowSeconds.setter
    def windowSeconds(self, val: float) -> None:
        self._window_seconds = max(0.5, min(30.0, float(val)))
        self.windowSecondsChanged.emit()
        self.refresh_data()

    @QtCore.Property(int, notify=channelMaskChanged)
    def channelMask(self) -> int:
        return self._channel_mask

    @QtCore.Slot(int, bool)
    def setChannelEnabled(self, idx: int, enabled: bool) -> None:
        if 0 <= idx < 5:
            if enabled:
                new_mask = self._channel_mask | (1 << idx)
            else:
                new_mask = self._channel_mask & ~(1 << idx)
            if new_mask != self._channel_mask:
                self._channel_mask = new_mask
                self._sync_curve_visibility()
                self.channelMaskChanged.emit()
                self.refresh_data()

    @QtCore.Property(bool, notify=conditioningChanged)
    def showLegend(self) -> bool:
        return self._show_legend

    @showLegend.setter
    def showLegend(self, val: bool) -> None:
        if bool(val) != self._show_legend:
            self._show_legend = bool(val)
            self._legend.setVisible(self._show_legend)
            self.conditioningChanged.emit()
            self._mark_dirty()

    @QtCore.Property(str, notify=conditioningChanged)
    def couplingMode(self) -> str:
        return self._coupling_mode

    @couplingMode.setter
    def couplingMode(self, val: str) -> None:
        if val in ("dc", "ac") and val != self._coupling_mode:
            self._coupling_mode = val
            self.conditioningChanged.emit()
            self.refresh_data()

    @QtCore.Property(bool, notify=conditioningChanged)
    def lpfEnabled(self) -> bool:
        return self._lpf_enabled

    @lpfEnabled.setter
    def lpfEnabled(self, val: bool) -> None:
        if bool(val) != self._lpf_enabled:
            self._lpf_enabled = bool(val)
            self.conditioningChanged.emit()
            self.refresh_data()

    @QtCore.Property(bool, notify=conditioningChanged)
    def autoScaleY(self) -> bool:
        return self._auto_scale_y

    @autoScaleY.setter
    def autoScaleY(self, val: bool) -> None:
        if bool(val) != self._auto_scale_y:
            self._auto_scale_y = bool(val)
            if self._auto_scale_y:
                self.plot_item.enableAutoRange(axis="y", enable=True)
            else:
                self.plot_item.enableAutoRange(axis="y", enable=False)
            self.conditioningChanged.emit()
            self.refresh_data()

    @QtCore.Property(str, notify=triggerChanged)
    def triggerMode(self) -> str:
        return self._trigger_mode

    @triggerMode.setter
    def triggerMode(self, val: str) -> None:
        if val in ("auto", "norm", "single") and val != self._trigger_mode:
            self._trigger_mode = val
            if val != "single":
                self._single_frozen = False
                self._frozen_payload = None
            else:
                self._single_armed = True
                self._single_frozen = False
            self._trig_line.setVisible(val != "auto" and self._cursors_enabled)
            self.triggerChanged.emit()
            self.refresh_data()

    @QtCore.Property(int, notify=triggerChanged)
    def triggerChannel(self) -> int:
        return self._trigger_channel

    @triggerChannel.setter
    def triggerChannel(self, val: int) -> None:
        v = max(0, min(4, int(val)))
        if v != self._trigger_channel:
            self._trigger_channel = v
            self.triggerChanged.emit()
            self.refresh_data()

    @QtCore.Property(str, notify=triggerChanged)
    def triggerEdge(self) -> str:
        return self._trigger_edge

    @triggerEdge.setter
    def triggerEdge(self, val: str) -> None:
        if val in ("rising", "falling") and val != self._trigger_edge:
            self._trigger_edge = val
            self.triggerChanged.emit()
            self.refresh_data()

    @QtCore.Property(float, notify=triggerChanged)
    def triggerLevelUt(self) -> float:
        return self._trigger_level_ut

    @triggerLevelUt.setter
    def triggerLevelUt(self, val: float) -> None:
        v = float(val)
        if abs(v - self._trigger_level_ut) > 1e-4:
            self._trigger_level_ut = v
            self._trig_line.setPos(v)
            self.triggerChanged.emit()
            self.refresh_data()

    @QtCore.Property(bool, notify=triggerChanged)
    def singleArmed(self) -> bool:
        return self._single_armed

    @QtCore.Property(bool, notify=triggerChanged)
    def singleFrozen(self) -> bool:
        return self._single_frozen

    @QtCore.Slot()
    def armSingle(self) -> None:
        self._trigger_mode = "single"
        self._single_armed = True
        self._single_frozen = False
        self._frozen_payload = None
        self._trig_line.setVisible(self._cursors_enabled)
        self.triggerChanged.emit()
        self.refresh_data()

    @QtCore.Property(bool, notify=cursorsChanged)
    def cursorsEnabled(self) -> bool:
        return self._cursors_enabled

    @cursorsEnabled.setter
    def cursorsEnabled(self, val: bool) -> None:
        if bool(val) != self._cursors_enabled:
            self._cursors_enabled = bool(val)
            self._sync_cursor_visibility()
            self.cursorsChanged.emit()
            self._mark_dirty()

    @QtCore.Slot()
    def resetCursors(self) -> None:
        self._cursor_a_frac = 0.28
        self._cursor_b_frac = 0.56
        self._place_cursors_in_window()
        self._recompute_cursor_metrics()
        self._mark_dirty()

    # Live cursor readout getters
    @QtCore.Property(float, notify=cursorsChanged)
    def cursorAxS(self) -> float:
        return self._cursor_ax_s

    @QtCore.Property(float, notify=cursorsChanged)
    def cursorBxS(self) -> float:
        return self._cursor_bx_s

    @QtCore.Property(float, notify=cursorsChanged)
    def cursorDeltaMs(self) -> float:
        return self._cursor_delta_ms

    @QtCore.Property(float, notify=cursorsChanged)
    def cursorFreqHz(self) -> float:
        return self._cursor_freq_hz

    @QtCore.Property(float, notify=cursorsChanged)
    def cursorDeltaYUt(self) -> float:
        return self._cursor_delta_y_ut

    @QtCore.Property(float, notify=cursorsChanged)
    def cursorY1Ut(self) -> float:
        return self._cursor_y1_ut

    @QtCore.Property(float, notify=cursorsChanged)
    def cursorY2Ut(self) -> float:
        return self._cursor_y2_ut

    @QtCore.Property(float, notify=cursorsChanged)
    def windowCenterS(self) -> float:
        return self._window_center_s

    # Live stats getters
    @QtCore.Property(list, notify=statsChanged)
    def channelStats(self) -> list[dict]:
        return self._channel_stats

    @QtCore.Property(float, notify=statsChanged)
    def gradBzDyUtMm(self) -> float:
        return self._grad_bz_dy

    @QtCore.Property(float, notify=statsChanged)
    def gradBxDxUtMm(self) -> float:
        return self._grad_bx_dx

    @QtCore.Property(float, notify=statsChanged)
    def arrayMeanMagUt(self) -> float:
        return self._array_mean_mag

    @QtCore.Property(float, notify=statsChanged)
    def noiseFloorUtRtHz(self) -> float:
        return self._noise_floor_ut_rthz

    # ------------------------------------------------------------------
    # Visibility & Helper Logic
    # ------------------------------------------------------------------
    def _sync_curve_visibility(self) -> None:
        is_xyz = self._display_mode == "xyz"
        for c in self._xyz_curves.values():
            c.setVisible(is_xyz)
        for i, c in enumerate(self._array_curves):
            enabled = bool((self._channel_mask >> i) & 1)
            c.setVisible((not is_xyz) and enabled)
        self._primary_glow.setVisible((not is_xyz) and bool(self._channel_mask & 1))

        self._legend.clear()
        if is_xyz:
            for c, lbl in zip(self._xyz_curves.values(), ("Bx", "By", "Bz", "|B|")):
                self._legend.addItem(c, lbl)
        else:
            for i, c in enumerate(self._array_curves):
                if (self._channel_mask >> i) & 1:
                    self._legend.addItem(c, f"S{i} {SENSOR_NAMES[i]}")

    def _sync_cursor_visibility(self) -> None:
        vis = self._cursors_enabled
        for item in (self._cur_a, self._cur_b, self._cur_y1, self._cur_y2, self._lbl_ca, self._lbl_cb):
            item.setVisible(vis)
        self._trig_line.setVisible(vis and self._trigger_mode != "auto")

    def _apply_dsp(self, y: np.ndarray) -> np.ndarray:
        out = y.astype(np.float64, copy=False)
        if self._coupling_mode == "ac" and len(out) > 1:
            out = out - np.mean(out)
        if self._lpf_enabled and len(out) >= 5:
            kernel = np.array([0.1, 0.2, 0.4, 0.2, 0.1], dtype=np.float64)
            out = np.convolve(np.pad(out, 2, mode="edge"), kernel, mode="valid")
        return out

    def _place_cursors_in_window(self) -> None:
        span = max(0.05, self._last_t_end - self._last_t_start)
        xa = self._last_t_start + self._cursor_a_frac * span
        xb = self._last_t_start + self._cursor_b_frac * span
        for line in (self._cur_a, self._cur_b):
            line.blockSignals(True)
        self._cur_a.setPos(xa)
        self._cur_b.setPos(xb)
        for line in (self._cur_a, self._cur_b):
            line.blockSignals(False)

    def _on_cursor_dragged(self) -> None:
        span = max(0.05, self._last_t_end - self._last_t_start)
        self._cursor_a_frac = float(np.clip((self._cur_a.value() - self._last_t_start) / span, 0.02, 0.98))
        self._cursor_b_frac = float(np.clip((self._cur_b.value() - self._last_t_start) / span, 0.02, 0.98))
        self._recompute_cursor_metrics()
        self._mark_dirty()

    def _recompute_cursor_metrics(self) -> None:
        xa = float(self._cur_a.value())
        xb = float(self._cur_b.value())
        dt_s = abs(xb - xa)
        self._cursor_ax_s = xa
        self._cursor_bx_s = xb
        self._cursor_delta_ms = dt_s * 1000.0
        self._cursor_freq_hz = (1.0 / dt_s) if dt_s > 1e-5 else 0.0

        y1, y2 = 0.0, 0.0
        if self._last_plotted_traces:
            tx, ty = self._last_plotted_traces[0]
            if len(tx) >= 2:
                y1 = float(np.interp(xa, tx, ty))
                y2 = float(np.interp(xb, tx, ty))

        self._cursor_y1_ut = y1
        self._cursor_y2_ut = y2
        self._cursor_delta_y_ut = y2 - y1
        self._cur_y1.setPos(y1)
        self._cur_y2.setPos(y2)

        yr = self.plot_item.getViewBox().viewRange()[1]
        data_ymax = max((float(np.max(ty)) for _, ty in self._last_plotted_traces if len(ty)), default=1.0)
        y_top = max(float(yr[1]) if len(yr) == 2 else data_ymax, data_ymax)
        self._lbl_ca.setText(f"cA: {xa:.3f}s")
        self._lbl_cb.setText(f"cB: {xb:.3f}s")
        self._lbl_ca.setPos(xa, y_top)
        self._lbl_cb.setPos(xb, y_top)
        self.cursorsChanged.emit()

    # ------------------------------------------------------------------
    # Refresh & Plot Update
    # ------------------------------------------------------------------
    @QtCore.Slot()
    def refresh_data(self) -> None:
        if self._controller is None or not self.isVisible():
            return

        if self._trigger_mode == "single" and self._single_frozen and self._frozen_payload is not None:
            tw, mw = self._frozen_payload
        else:
            t, mag, _ = self._controller.ring_buffer.get_chronological()
            if len(t) < 2:
                return
            t_end = float(t[-1])
            t_start = max(float(t[0]), t_end - self._window_seconds)
            mask = t >= t_start
            tw = t[mask]
            mw = mag[mask]
            if len(tw) < 2:
                return

            # Software Trigger Evaluation (NORM / SINGLE)
            if self._trigger_mode in ("norm", "single"):
                trig_sig = self._extract_channel_component(mw, self._trigger_channel)
                lvl = self._trigger_level_ut
                if self._coupling_mode == "ac" and len(trig_sig) > 1:
                    lvl = 0.0
                if self._trigger_edge == "rising":
                    hits = np.where((trig_sig[:-1] < lvl) & (trig_sig[1:] >= lvl))[0]
                else:
                    hits = np.where((trig_sig[:-1] > lvl) & (trig_sig[1:] <= lvl))[0]

                if len(hits) > 0:
                    if self._trigger_mode == "single" and self._single_armed:
                        self._frozen_payload = (tw.copy(), mw.copy())
                        self._single_armed = False
                        self._single_frozen = True
                        self.triggerChanged.emit()

        t_start_w = float(tw[0])
        t_end_w = float(tw[-1])
        self._last_t_start = max(t_start_w, t_end_w - self._window_seconds)
        self._last_t_end = max(self._last_t_start + 0.1, t_end_w)
        self._window_center_s = 0.5 * (self._last_t_start + self._last_t_end)
        self._last_plotted_traces.clear()

        if self._display_mode == "xyz":
            s = self._sensor_index
            bx = self._apply_dsp(mw[:, s, 0])
            by = self._apply_dsp(mw[:, s, 1])
            bz = self._apply_dsp(mw[:, s, 2])
            bm = self._apply_dsp(np.linalg.norm(mw[:, s, :], axis=1))
            self._xyz_curves["X"].setData(tw, bx)
            self._xyz_curves["Y"].setData(tw, by)
            self._xyz_curves["Z"].setData(tw, bz)
            self._xyz_curves["M"].setData(tw, bm)
            self._last_plotted_traces.append((tw, bm))
        else:
            primary_set = False
            for i in range(5):
                if (self._channel_mask >> i) & 1:
                    sig = self._apply_dsp(self._extract_channel_component(mw, i))
                    self._array_curves[i].setData(tw, sig)
                    self._last_plotted_traces.append((tw, sig))
                    if not primary_set:
                        self._primary_glow.setData(tw, sig)
                        primary_set = True

        # Vectorized 5-channel statistics across visible window (avoids redundant per-channel passes)
        if self._axis_component == "x":
            block = mw[:, :, 0]
        elif self._axis_component == "y":
            block = mw[:, :, 1]
        elif self._axis_component == "z":
            block = mw[:, :, 2]
        else:
            block = np.linalg.norm(mw, axis=2)
        if self._coupling_mode == "ac" and len(block) > 1:
            block = block - np.mean(block, axis=0, keepdims=True)
        means = np.mean(block, axis=0)
        vpps = np.ptp(block, axis=0)
        rmss = np.sqrt(np.mean(block * block, axis=0))
        lasts = block[-1]
        self._channel_stats = [
            {
                "index": i,
                "name": f"CH{i+1}: S{i} {SENSOR_NAMES[i]}",
                "mean": float(means[i]),
                "vpp": float(vpps[i]),
                "rms": float(rmss[i]),
                "last": float(lasts[i]),
                "enabled": bool((self._channel_mask >> i) & 1),
            }
            for i in range(5)
        ]

        # Physical cross gradients from latest sample: Top(2)-Bottom(1) over 40 mm, Right(3)-Left(4) over 40 mm
        last_xyz = mw[-1]
        self._grad_bz_dy = float((last_xyz[2, 2] - last_xyz[1, 2]) / 40.0)
        self._grad_bx_dx = float((last_xyz[3, 0] - last_xyz[4, 0]) / 40.0)
        mags_last = np.linalg.norm(last_xyz, axis=1)
        self._array_mean_mag = float(np.mean(mags_last))

        # High-frequency noise floor proxy from first difference / sqrt(2 * fs)
        s0_sig = self._extract_channel_component(mw, 0)
        if len(s0_sig) > 8:
            dt_mean = max(1e-4, float(np.mean(np.diff(tw))))
            fs = 1.0 / dt_mean
            sigma_hf = float(np.std(np.diff(s0_sig)) / np.sqrt(2.0))
            self._noise_floor_ut_rthz = float(sigma_hf / np.sqrt(max(1.0, fs * 0.5)))

        self.plot_item.setXRange(self._last_t_end - self._window_seconds, self._last_t_end, padding=0.01)
        if self._cursors_enabled:
            self._place_cursors_in_window()
            self._recompute_cursor_metrics()
        self.statsChanged.emit()
        self._mark_dirty()

    def _extract_channel_component(self, mw: np.ndarray, ch_idx: int) -> np.ndarray:
        if self._axis_component == "x":
            return mw[:, ch_idx, 0]
        if self._axis_component == "y":
            return mw[:, ch_idx, 1]
        if self._axis_component == "z":
            return mw[:, ch_idx, 2]
        return np.linalg.norm(mw[:, ch_idx, :], axis=1)
