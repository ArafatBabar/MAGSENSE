"""2D Magnetic Field Imaging PyQtGraph QML item (FLIR metrology workflow)."""

import math
import numpy as np
from PySide6 import QtCore, QtGui
import pyqtgraph as pg

from acquisition.frame import SENSOR_POSITIONS_MM
from processing.spatial_field import (
    ARRAY_HALF_EXTENT_MM,
    interpolate_cross_heatmap,
    sample_point_probe,
    sample_transect_slice,
)
from visualization.pyqtgraph_item import PyQtGraphPlotItem


def _build_lut(palette_id: str) -> np.ndarray:
    if palette_id == "iron":
        pos = np.array([0.0, 0.22, 0.45, 0.68, 0.86, 1.0])
        colors = np.array(
            [
                [7, 9, 13, 255],
                [59, 15, 112, 255],
                [140, 41, 129, 255],
                [222, 73, 104, 255],
                [254, 159, 109, 255],
                [252, 253, 191, 255],
            ],
            dtype=np.ubyte,
        )
    elif palette_id == "cyan":
        pos = np.array([0.0, 0.25, 0.55, 0.82, 1.0])
        colors = np.array(
            [
                [0, 20, 40, 255],
                [0, 72, 112, 255],
                [0, 178, 224, 255],
                [158, 202, 255, 255],
                [255, 255, 255, 255],
            ],
            dtype=np.ubyte,
        )
    else:
        # Monochrome Steel ("Steel-Slate Radiance" from Stitch FLIR reference)
        pos = np.array([0.0, 0.20, 0.44, 0.68, 0.88, 1.0])
        colors = np.array(
            [
                [7, 9, 13, 255],
                [10, 22, 36, 255],
                [34, 64, 98, 255],
                [82, 142, 206, 255],
                [158, 202, 255, 255],
                [255, 255, 255, 255],
            ],
            dtype=np.ubyte,
        )
    return pg.ColorMap(pos, colors).getLookupTable(0.0, 1.0, 256)


class _SmoothImageItem(pg.ImageItem):
    """ImageItem with hardware/bilinear pixmap smoothing for block-free gradients."""

    def paint(self, p, *args):
        p.setRenderHint(QtGui.QPainter.RenderHint.SmoothPixmapTransform, True)
        super().paint(p, *args)


class HeatmapPlotItem(PyQtGraphPlotItem):
    """
    Immersive 2D magnetic field imaging viewport with:
      - Selectable LUT palettes ('steel', 'iron', 'cyan')
      - Real iso-flux contours (pg.IsocurveItem)
      - 2D interpolated (Bx, By) flux vector quiver grid
      - Clear measured-sensor fiducials S0..S4 with live uT plaques
      - Interactive Point Probe P1 & Transect A->B slice tool
    """

    autoScaleChanged = QtCore.Signal()
    componentModeChanged = QtCore.Signal()
    paletteIdChanged = QtCore.Signal()
    toolModeChanged = QtCore.Signal()
    layersChanged = QtCore.Signal()
    lutRangeChanged = QtCore.Signal()
    metrologyChanged = QtCore.Signal()

    def __init__(self, parent=None):
        super().__init__(parent)
        self._auto_scale = True
        self._component_mode = "mag"  # 'mag' | 'z' | 'x' | 'y'
        self._palette_id = "steel"    # 'steel' | 'iron' | 'cyan'
        self._tool_mode = "probe"     # 'probe' | 'transect' | 'pan'

        self._show_contours = True
        self._show_vectors = True
        self._show_sensors = True
        self._show_grid = True

        self._lut_min = -50.0
        self._lut_max = 150.0

        # Interactive Point Probe P1 (mm)
        self._probe_x_mm = 10.0
        self._probe_y_mm = 8.0
        self._probe_val_ut = 0.0
        self._probe_grad_ut_mm = 0.0
        self._probe_is_direct = False
        self._probe_provenance = "INTERP_HULL"
        self._probe_conf_pct = 90.0
        self._probe_uncert_ut = 0.25

        # Interactive Transect A -> B (mm)
        self._transect_ax_mm = -16.0
        self._transect_ay_mm = -12.0
        self._transect_bx_mm = 18.0
        self._transect_by_mm = 14.0
        self._transect_values: list[float] = []
        self._transect_len_mm = 0.0
        self._transect_peak_ut = 0.0
        self._transect_fwhm_mm = 0.0
        self._dragging_tool = False

        # Scene metrology stats
        self._scene_peak_ut = 0.0
        self._scene_min_ut = 0.0
        self._scene_grad_max_ut_mm = 0.0
        self._sensor_spread_ut = 0.0
        self._last_surface: np.ndarray | None = None

        self._setup_plot_layers()

    def _setup_plot_layers(self) -> None:
        pi = self.plot_item
        self.plot_widget.setBackground("#07090d")
        pi.setAspectLocked(True)
        pi.getAxis("bottom").setStyle(showValues=False)
        pi.getAxis("left").setStyle(showValues=False)
        pi.showGrid(x=True, y=True, alpha=0.14)
        pi.setXRange(-ARRAY_HALF_EXTENT_MM, ARRAY_HALF_EXTENT_MM, padding=0.02)
        pi.setYRange(-ARRAY_HALF_EXTENT_MM, ARRAY_HALF_EXTENT_MM, padding=0.02)

        # 1. Interpolated scalar heatmap surface
        self._img = _SmoothImageItem()
        self._img.setLookupTable(_build_lut(self._palette_id))
        pi.addItem(self._img)

        # 2. Concentric aperture reference rings (r=10, 20mm measured cross, 30mm boundary)
        self._guide_items = []
        for rad, dash in ((10.0, QtCore.Qt.DotLine), (20.0, QtCore.Qt.DashLine), (28.5, QtCore.Qt.SolidLine)):
            circle = pg.QtWidgets.QGraphicsEllipseItem(-rad, -rad, 2 * rad, 2 * rad)
            pen = pg.mkPen(color=(139, 145, 155, 55), width=0.9, style=dash)
            circle.setPen(pen)
            pi.addItem(circle)
            self._guide_items.append(circle)

        # Center origin crosshair lines
        orig_pen = pg.mkPen(color=(65, 71, 80, 140), width=1.0)
        self._orig_v = pg.InfiniteLine(pos=0, angle=90, movable=False, pen=orig_pen)
        self._orig_h = pg.InfiniteLine(pos=0, angle=0, movable=False, pen=orig_pen)
        pi.addItem(self._orig_v)
        pi.addItem(self._orig_h)

        # 3. Iso-flux contour curves (6 stepped levels)
        contour_colors = ["#5894d4", "#5894d4", "#9ecaff", "#9ecaff", "#d1e4ff", "#ffffff"]
        self._contours: list[pg.IsocurveItem] = []
        for c_hex in contour_colors:
            iso = pg.IsocurveItem(pen=pg.mkPen(c_hex, width=1.1))
            iso.setParentItem(self._img)
            iso.setScale(2.0)
            self._contours.append(iso)

        # 4. 2D Flux Vector Field arrows (5x5 grid)
        self._vec_lines = pg.PlotCurveItem(pen=pg.mkPen(color=(158, 202, 255, 145), width=1.2), connect="pairs")
        pi.addItem(self._vec_lines)
        self._vec_tips = pg.ScatterPlotItem(
            size=4,
            pen=None,
            brush=pg.mkBrush(158, 202, 255, 190),
            symbol="o",
        )
        pi.addItem(self._vec_tips)

        # 4b. Convex Support Hull Diamond connecting outer 4 measured sensors (Interior = Interp, Exterior = Extrap)
        hull_pts = np.array([[0.0, 20.0], [20.0, 0.0], [0.0, -20.0], [-20.0, 0.0], [0.0, 20.0]], dtype=np.float64)
        self._hull_outline = pg.PlotCurveItem(
            hull_pts[:, 0],
            hull_pts[:, 1],
            pen=pg.mkPen(color=(88, 148, 212, 130), width=1.1, style=QtCore.Qt.DashLine),
        )
        pi.addItem(self._hull_outline)

        # 5. Measured Sensor Fiducials S0..S4 (clearly distinct from interpolated surface)
        self._sensor_scatter = pg.ScatterPlotItem(
            pos=SENSOR_POSITIONS_MM,
            size=13,
            pen=pg.mkPen("#9ecaff", width=1.6),
            brush=pg.mkBrush(11, 14, 20, 215),
            symbol="+",
        )
        self._sensor_rings = pg.ScatterPlotItem(
            pos=SENSOR_POSITIONS_MM,
            size=14,
            pen=pg.mkPen("#9ecaff", width=1.3),
            brush=pg.mkBrush(158, 202, 255, 30),
            symbol="o",
        )
        pi.addItem(self._sensor_rings)
        pi.addItem(self._sensor_scatter)

        self._sensor_labels: list[pg.TextItem] = []
        sensor_tags = ("S0 (0,0)", "S2 (0,-20)", "S1 (0,+20)", "S4 (+20,0)", "S3 (-20,0)")
        anchors = ((0.0, 0.5), (0.0, 0.5), (0.0, 0.5), (0.0, 0.5), (1.0, 0.5))
        offsets = ((1.8, 0.0), (1.8, 0.0), (1.8, 0.0), (1.8, 0.0), (-1.8, 0.0))
        for idx, (x, y) in enumerate(SENSOR_POSITIONS_MM):
            txt = pg.TextItem(
                sensor_tags[idx],
                color="#e1e2eb",
                anchor=anchors[idx],
                fill=pg.mkBrush(11, 14, 20, 225),
                border=pg.mkPen("#414750", width=0.8),
            )
            txt.setFont(QtGui.QFont("Consolas", 8))
            txt.setPos(float(x) + offsets[idx][0], float(y) + offsets[idx][1])
            pi.addItem(txt)
            self._sensor_labels.append(txt)

        # 6. Transect A -> B line & terminals
        self._transect_line = pg.PlotCurveItem(
            pen=pg.mkPen("#feb960", width=2.0, style=QtCore.Qt.DashLine)
        )
        self._transect_pts = pg.ScatterPlotItem(
            size=9,
            pen=pg.mkPen("#feb960", width=1.8),
            brush=pg.mkBrush("#0b0e14"),
            symbol="o",
        )
        self._lbl_pt_a = pg.TextItem(
            "Pt A",
            color="#feb960",
            anchor=(0.5, -0.35),
            fill=pg.mkBrush(11, 14, 20, 235),
            border=pg.mkPen("#feb960", width=0.8),
        )
        self._lbl_pt_b = pg.TextItem(
            "Pt B",
            color="#feb960",
            anchor=(0.0, 1.25),
            fill=pg.mkBrush(11, 14, 20, 235),
            border=pg.mkPen("#feb960", width=0.8),
        )
        for item in (self._transect_line, self._transect_pts, self._lbl_pt_a, self._lbl_pt_b):
            pi.addItem(item)

        # 7. Peak Hotspot Marker
        self._peak_marker = pg.ScatterPlotItem(
            size=11,
            pen=pg.mkPen("#ffb4ab", width=1.4),
            brush=pg.mkBrush("#ffb4ab"),
            symbol="t1",
        )
        self._peak_label = pg.TextItem(
            "PEAK",
            color="#ffb4ab",
            anchor=(0.0, 0.5),
            fill=pg.mkBrush(11, 14, 20, 235),
            border=pg.mkPen("#ffb4ab", width=0.8),
        )
        self._peak_label.setFont(QtGui.QFont("Consolas", 8, QtGui.QFont.Bold))
        pi.addItem(self._peak_marker)
        pi.addItem(self._peak_label)

        # 8. Active Point Probe P1 Reticle & Floating Plaque
        self._probe_outer = pg.ScatterPlotItem(
            size=20,
            pen=pg.mkPen("#ffffff", width=1.4),
            brush=pg.mkBrush(158, 202, 255, 25),
            symbol="o",
        )
        self._probe_cross = pg.ScatterPlotItem(
            size=14,
            pen=pg.mkPen("#9ecaff", width=1.4),
            symbol="+",
        )
        self._probe_label = pg.TextItem(
            "P1",
            color="#9ecaff",
            anchor=(0.0, 1.15),
            fill=pg.mkBrush(11, 14, 20, 242),
            border=pg.mkPen("#9ecaff", width=1.1),
        )
        self._probe_label.setFont(QtGui.QFont("Consolas", 8, QtGui.QFont.Bold))
        pi.addItem(self._probe_outer)
        pi.addItem(self._probe_cross)
        pi.addItem(self._probe_label)

        self._update_transect_graphics()
        self._update_probe_graphics()

    # ---- QML Properties ----
    @QtCore.Property(bool, notify=autoScaleChanged)
    def autoScale(self) -> bool:
        return self._auto_scale

    @autoScale.setter
    def autoScale(self, val: bool) -> None:
        if val != self._auto_scale:
            self._auto_scale = bool(val)
            self.autoScaleChanged.emit()
            self.refresh_data()

    @QtCore.Property(str, notify=componentModeChanged)
    def componentMode(self) -> str:
        return self._component_mode

    @componentMode.setter
    def componentMode(self, val: str) -> None:
        if val != self._component_mode:
            self._component_mode = val
            self.componentModeChanged.emit()
            self.refresh_data()

    @QtCore.Property(str, notify=paletteIdChanged)
    def paletteId(self) -> str:
        return self._palette_id

    @paletteId.setter
    def paletteId(self, val: str) -> None:
        if val != self._palette_id and val in ("steel", "iron", "cyan"):
            self._palette_id = val
            self._img.setLookupTable(_build_lut(val))
            self.paletteIdChanged.emit()
            self._mark_dirty()

    @QtCore.Property(str, notify=toolModeChanged)
    def toolMode(self) -> str:
        return self._tool_mode

    @toolMode.setter
    def toolMode(self, val: str) -> None:
        if val != self._tool_mode and val in ("probe", "transect", "pan"):
            self._tool_mode = val
            self.toolModeChanged.emit()

    @QtCore.Property(bool, notify=layersChanged)
    def showContours(self) -> bool:
        return self._show_contours

    @showContours.setter
    def showContours(self, val: bool) -> None:
        self._show_contours = bool(val)
        for iso in self._contours:
            iso.setVisible(self._show_contours)
        self.layersChanged.emit()
        self._mark_dirty()

    @QtCore.Property(bool, notify=layersChanged)
    def showVectors(self) -> bool:
        return self._show_vectors

    @showVectors.setter
    def showVectors(self, val: bool) -> None:
        self._show_vectors = bool(val)
        self._vec_lines.setVisible(self._show_vectors)
        self._vec_tips.setVisible(self._show_vectors)
        self.layersChanged.emit()
        self.refresh_data()

    @QtCore.Property(bool, notify=layersChanged)
    def showSensors(self) -> bool:
        return self._show_sensors

    @showSensors.setter
    def showSensors(self, val: bool) -> None:
        self._show_sensors = bool(val)
        self._sensor_scatter.setVisible(self._show_sensors)
        self._sensor_rings.setVisible(self._show_sensors)
        for lbl in self._sensor_labels:
            lbl.setVisible(self._show_sensors)
        self.layersChanged.emit()
        self._mark_dirty()

    @QtCore.Property(bool, notify=layersChanged)
    def showGrid(self) -> bool:
        return self._show_grid

    @showGrid.setter
    def showGrid(self, val: bool) -> None:
        self._show_grid = bool(val)
        self.plot_item.showGrid(x=self._show_grid, y=self._show_grid, alpha=0.14 if self._show_grid else 0.0)
        for g in self._guide_items:
            g.setVisible(self._show_grid)
        self._orig_v.setVisible(self._show_grid)
        self._orig_h.setVisible(self._show_grid)
        self.layersChanged.emit()
        self._mark_dirty()

    @QtCore.Property(float, notify=lutRangeChanged)
    def lutMin(self) -> float:
        return self._lut_min

    @QtCore.Property(float, notify=lutRangeChanged)
    def lutMax(self) -> float:
        return self._lut_max

    @QtCore.Property(float, notify=metrologyChanged)
    def probeXmm(self) -> float:
        return self._probe_x_mm

    @QtCore.Property(float, notify=metrologyChanged)
    def probeYmm(self) -> float:
        return self._probe_y_mm

    @QtCore.Property(float, notify=metrologyChanged)
    def probeValueUt(self) -> float:
        return self._probe_val_ut

    @QtCore.Property(float, notify=metrologyChanged)
    def probeGradUtMm(self) -> float:
        return self._probe_grad_ut_mm

    @QtCore.Property(bool, notify=metrologyChanged)
    def probeIsDirect(self) -> bool:
        return self._probe_is_direct

    @QtCore.Property(str, notify=metrologyChanged)
    def probeProvenance(self) -> str:
        return self._probe_provenance

    @QtCore.Property(float, notify=metrologyChanged)
    def probeConfidencePct(self) -> float:
        return self._probe_conf_pct

    @QtCore.Property(float, notify=metrologyChanged)
    def probeUncertaintyUt(self) -> float:
        return self._probe_uncert_ut

    @QtCore.Property("QVariantList", notify=metrologyChanged)
    def transectValues(self):
        return self._transect_values

    @QtCore.Property(float, notify=metrologyChanged)
    def transectLengthMm(self) -> float:
        return self._transect_len_mm

    @QtCore.Property(float, notify=metrologyChanged)
    def transectPeakUt(self) -> float:
        return self._transect_peak_ut

    @QtCore.Property(float, notify=metrologyChanged)
    def transectFwhmMm(self) -> float:
        return self._transect_fwhm_mm

    @QtCore.Property(float, notify=metrologyChanged)
    def transectAxMm(self) -> float:
        return self._transect_ax_mm

    @QtCore.Property(float, notify=metrologyChanged)
    def transectAyMm(self) -> float:
        return self._transect_ay_mm

    @QtCore.Property(float, notify=metrologyChanged)
    def transectBxMm(self) -> float:
        return self._transect_bx_mm

    @QtCore.Property(float, notify=metrologyChanged)
    def transectByMm(self) -> float:
        return self._transect_by_mm

    @QtCore.Property(float, notify=metrologyChanged)
    def scenePeakUt(self) -> float:
        return self._scene_peak_ut

    @QtCore.Property(float, notify=metrologyChanged)
    def sceneMinUt(self) -> float:
        return self._scene_min_ut

    @QtCore.Property(float, notify=metrologyChanged)
    def sceneMaxGradUtMm(self) -> float:
        return self._scene_grad_max_ut_mm

    @QtCore.Property(float, notify=metrologyChanged)
    def sensorSpreadUt(self) -> float:
        return self._sensor_spread_ut

    @QtCore.Slot()
    def resetView(self) -> None:
        self.plot_item.setXRange(-ARRAY_HALF_EXTENT_MM, ARRAY_HALF_EXTENT_MM, padding=0.02)
        self.plot_item.setYRange(-ARRAY_HALF_EXTENT_MM, ARRAY_HALF_EXTENT_MM, padding=0.02)
        self._mark_dirty()

    # ---- Interactive Mouse Handling for Point Probe & Transect ----
    def _scene_to_mm(self, pos: QtCore.QPointF) -> tuple[float, float]:
        vb = self.plot_item.getViewBox()
        pt = vb.mapSceneToView(self.plot_widget.mapToScene(pos.toPoint()))
        x = float(np.clip(pt.x(), -ARRAY_HALF_EXTENT_MM, ARRAY_HALF_EXTENT_MM))
        y = float(np.clip(pt.y(), -ARRAY_HALF_EXTENT_MM, ARRAY_HALF_EXTENT_MM))
        return x, y

    def mousePressEvent(self, event: QtGui.QMouseEvent) -> None:
        if event.button() == QtCore.Qt.LeftButton and self._tool_mode in ("probe", "transect"):
            x, y = self._scene_to_mm(event.position())
            self._dragging_tool = True
            if self._tool_mode == "probe":
                self._probe_x_mm, self._probe_y_mm = x, y
                self._recompute_probe_and_transect()
            else:
                self._transect_ax_mm, self._transect_ay_mm = x, y
                self._transect_bx_mm, self._transect_by_mm = x + 0.5, y + 0.5
                self._recompute_probe_and_transect()
            event.accept()
            return
        super().mousePressEvent(event)

    def mouseMoveEvent(self, event: QtGui.QMouseEvent) -> None:
        if self._dragging_tool and self._tool_mode in ("probe", "transect"):
            x, y = self._scene_to_mm(event.position())
            if self._tool_mode == "probe":
                self._probe_x_mm, self._probe_y_mm = x, y
            else:
                self._transect_bx_mm, self._transect_by_mm = x, y
            self._recompute_probe_and_transect()
            event.accept()
            return
        super().mouseMoveEvent(event)

    def mouseReleaseEvent(self, event: QtGui.QMouseEvent) -> None:
        if self._dragging_tool and event.button() == QtCore.Qt.LeftButton:
            self._dragging_tool = False
            event.accept()
            return
        super().mouseReleaseEvent(event)

    def _update_probe_graphics(self) -> None:
        self._probe_outer.setData(pos=[[self._probe_x_mm, self._probe_y_mm]])
        self._probe_cross.setData(pos=[[self._probe_x_mm, self._probe_y_mm]])
        tag = "MEAS" if self._probe_provenance == "DIRECT" else ("EXTRAP" if self._probe_provenance == "EXTRAPOLATED" else "INTERP")
        self._probe_label.setText(
            f"P1: {self._probe_val_ut:+.2f} µT [{tag}]\nΔX {self._probe_x_mm:+.1f}, ΔY {self._probe_y_mm:+.1f} mm"
        )
        self._probe_label.setAnchor((1.05, 1.15) if self._probe_x_mm > 12.0 else (-0.08, 1.15))
        self._probe_label.setPos(self._probe_x_mm, self._probe_y_mm)

    def _update_transect_graphics(self) -> None:
        xs = [self._transect_ax_mm, self._transect_bx_mm]
        ys = [self._transect_ay_mm, self._transect_by_mm]
        self._transect_line.setData(xs, ys)
        self._transect_pts.setData(pos=[[xs[0], ys[0]], [xs[1], ys[1]]])
        self._lbl_pt_a.setPos(xs[0], ys[0])
        self._lbl_pt_b.setPos(xs[1], ys[1])

    def _recompute_probe_and_transect(self) -> None:
        if self._last_surface is not None:
            p = sample_point_probe(self._last_surface, self._probe_x_mm, self._probe_y_mm)
            self._probe_val_ut = p["value_ut"]
            self._probe_grad_ut_mm = p["grad_ut_mm"]
            self._probe_is_direct = p["is_direct_sensor"]
            self._probe_provenance = p["provenance"]
            self._probe_conf_pct = p["confidence_pct"]
            self._probe_uncert_ut = p["est_uncertainty_ut"]

            tr = sample_transect_slice(
                self._last_surface,
                self._transect_ax_mm,
                self._transect_ay_mm,
                self._transect_bx_mm,
                self._transect_by_mm,
                num_samples=64,
            )
            self._transect_values = tr["values"]
            self._transect_len_mm = tr["length_mm"]
            self._transect_peak_ut = tr["peak_ut"]
            self._transect_fwhm_mm = tr["fwhm_mm"]

        self._update_probe_graphics()
        self._update_transect_graphics()
        self.metrologyChanged.emit()
        self._mark_dirty()

    @QtCore.Slot()
    def refresh_data(self) -> None:
        if self._controller is None or not self.isVisible():
            return
        f = self._controller.active_display_frame()
        if f is None:
            return

        if self._component_mode == "z":
            vals = f.mag_xyz_ut[:, 2]
        elif self._component_mode == "x":
            vals = f.mag_xyz_ut[:, 0]
        elif self._component_mode == "y":
            vals = f.mag_xyz_ut[:, 1]
        else:
            vals = f.magnitudes_ut

        surface, stats = interpolate_cross_heatmap(vals, upscale_factor=24, active_mask=f.active_mask)
        self._last_surface = surface
        img_data = np.flipud(surface).T

        if self._auto_scale:
            lo = float(np.min(img_data))
            hi = float(np.max(img_data))
            if hi - lo < 1e-3:
                hi = lo + 1.0
        else:
            lo, hi = (0.0, 200.0) if self._component_mode == "mag" else (-150.0, 150.0)

        self._img.setImage(
            img_data,
            levels=(lo, hi),
            rect=QtCore.QRectF(-ARRAY_HALF_EXTENT_MM, -ARRAY_HALF_EXTENT_MM, 2.0 * ARRAY_HALF_EXTENT_MM, 2.0 * ARRAY_HALF_EXTENT_MM),
        )
        if abs(lo - self._lut_min) > 0.05 or abs(hi - self._lut_max) > 0.05:
            self._lut_min = lo
            self._lut_max = hi
            self.lutRangeChanged.emit()

        # Update iso-flux contours
        if self._show_contours:
            levels = np.linspace(lo + 0.12 * (hi - lo), hi - 0.06 * (hi - lo), len(self._contours))
            c_grid = img_data[::2, ::2]
            for iso, lvl in zip(self._contours, levels):
                iso.setData(c_grid, level=float(lvl))

        # Update 2D Flux Vector Arrows (interpolated Bx, By over 5x5 grid)
        if self._show_vectors:
            bx_surf, _ = interpolate_cross_heatmap(f.mag_xyz_ut[:, 0], upscale_factor=5, active_mask=f.active_mask)
            by_surf, _ = interpolate_cross_heatmap(f.mag_xyz_ut[:, 1], upscale_factor=5, active_mask=f.active_mask)
            xs_pts, ys_pts = [], []
            tip_pts = []
            grid_coords = np.linspace(-22.0, 22.0, 5)
            b_xy_max = max(25.0, float(np.max(np.hypot(bx_surf, by_surf))))
            for r_idx, y_mm in enumerate(reversed(grid_coords)):
                for c_idx, x_mm in enumerate(grid_coords):
                    sr = min(bx_surf.shape[0] - 1, int(r_idx * bx_surf.shape[0] / 5 + 1))
                    sc = min(bx_surf.shape[1] - 1, int(c_idx * bx_surf.shape[1] / 5 + 1))
                    vx = float(bx_surf[sr, sc])
                    vy = float(by_surf[sr, sc])
                    mag_xy = math.hypot(vx, vy)
                    if mag_xy > 1e-3:
                        scale = (5.2 * min(1.0, mag_xy / b_xy_max)) / mag_xy
                        ex = x_mm + vx * scale
                        ey = y_mm + vy * scale
                        xs_pts.extend([x_mm, ex])
                        ys_pts.extend([y_mm, ey])
                        tip_pts.append([ex, ey])
            self._vec_lines.setData(xs_pts, ys_pts)
            self._vec_tips.setData(pos=tip_pts)

        # Update actual measured sensor plaques
        if self._show_sensors:
            names = ("S0", "S2", "S1", "S4", "S3")
            for idx, lbl in enumerate(self._sensor_labels):
                if f.active_mask & (1 << idx):
                    lbl.setColor("#e1e2eb")
                    lbl.setText(f"{names[idx]}: {vals[idx]:+.1f} µT")
                else:
                    lbl.setColor("#ffb4ab")
                    lbl.setText(f"{names[idx]}: OFFLINE")

        # Update Peak Hotspot Tracker
        pk_x = stats["peak_x_mm"]
        pk_y = stats["peak_y_mm"]
        self._peak_marker.setData(pos=[[pk_x, pk_y]])
        self._peak_label.setAnchor((1.05, 0.5) if pk_x > 10.0 else (-0.08, 0.5))
        self._peak_label.setText(f"PEAK {stats['surface_max']:+.2f} µT")
        self._peak_label.setPos(pk_x, pk_y + 1.8)

        self._scene_peak_ut = stats["surface_max"]
        self._scene_min_ut = stats["surface_min"]
        self._scene_grad_max_ut_mm = stats["grad_mag_ut_mm"]
        self._sensor_spread_ut = stats["max"] - stats["min"]

        self._recompute_probe_and_transect()
