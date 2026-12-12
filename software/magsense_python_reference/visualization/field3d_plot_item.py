"""Interactive 3D magnetic field reconstruction & dipole inspection viewport (QML item)."""

import math
import os
import time
from datetime import datetime
import numpy as np
from PySide6 import QtCore, QtGui, QtQuick

from acquisition.frame import SENSOR_NAMES, SENSOR_POSITIONS_MM
from processing.spatial_field import (
    ARRAY_HALF_EXTENT_MM,
    estimate_3d_dipole_fit,
    evaluate_3d_field_volume,
    generate_magnetic_point_cloud,
    interpolate_cross_heatmap,
)


def _scalar_to_qcolor(frac: float, alpha: int = 230) -> QtGui.QColor:
    """Map normalized scalar intensity [0..1] across Stitch steel-cyan-amber palette."""
    t = max(0.0, min(1.0, float(frac)))
    # Stops: 0.0=#3b82f6 -> 0.30=#9ecaff -> 0.62=#e2e8f0 -> 0.84=#feb960 -> 1.0=#ff7b6b
    stops = (
        (0.00, (66, 135, 214)),
        (0.32, (158, 202, 255)),
        (0.62, (230, 240, 255)),
        (0.84, (254, 185, 96)),
        (1.00, (255, 118, 102)),
    )
    for i in range(len(stops) - 1):
        p0, c0 = stops[i]
        p1, c1 = stops[i + 1]
        if t <= p1:
            u = (t - p0) / max(1e-6, p1 - p0)
            r = int(c0[0] + u * (c1[0] - c0[0]))
            g = int(c0[1] + u * (c1[1] - c0[1]))
            b = int(c0[2] + u * (c1[2] - c0[2]))
            return QtGui.QColor(r, g, b, alpha)
    return QtGui.QColor(255, 118, 102, alpha)


_LUT_BUCKETS = 16
_COLORS_IN = [_scalar_to_qcolor(i / 15.0, 225) for i in range(_LUT_BUCKETS)]
_COLORS_OUT = [_scalar_to_qcolor(i / 15.0, 34) for i in range(_LUT_BUCKETS)]
_COLORS_GLOW = [_scalar_to_qcolor(i / 15.0, 62) for i in range(_LUT_BUCKETS)]
_COLORS_BASE = [_scalar_to_qcolor(i / 15.0, 88) for i in range(_LUT_BUCKETS)]
_BRUSH_BASE = [QtGui.QBrush(_COLORS_BASE[i]) for i in range(_LUT_BUCKETS)]
_PEN_IN = [QtGui.QPen(_COLORS_IN[i], 1.45) for i in range(_LUT_BUCKETS)]
_PEN_OUT = [QtGui.QPen(_COLORS_OUT[i], 0.8) for i in range(_LUT_BUCKETS)]
_BRUSH_IN = [QtGui.QBrush(_COLORS_IN[i]) for i in range(_LUT_BUCKETS)]
_BRUSH_OUT = [QtGui.QBrush(_COLORS_OUT[i]) for i in range(_LUT_BUCKETS)]
_FLUX_THETAS = np.linspace(0.18, math.pi - 0.18, 24)
_FLUX_SIN_T = np.sin(_FLUX_THETAS)
_FLUX_COS_T = np.cos(_FLUX_THETAS)


class Field3DPlotItem(QtQuick.QQuickPaintedItem):
    """
    Hardware-independent 3D volumetric magnetic field & dipole inspection canvas.

    Explicitly separates:
      - Direct 5-channel MMC5983MA coplanar measurements (z=0 cyan nodes & solid arrows)
      - Model-derived 3D field vectors, flux loops, and dipole inversion estimates
    """

    controllerChanged = QtCore.Signal()
    cameraChanged = QtCore.Signal()
    settingsChanged = QtCore.Signal()
    telemetryChanged = QtCore.Signal()

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setAcceptedMouseButtons(QtCore.Qt.AllButtons)
        self.setAcceptHoverEvents(True)
        self.setRenderTarget(QtQuick.QQuickPaintedItem.RenderTarget.Image)

        self._controller = None
        self._dirty = True
        self._cache_pixmap = QtGui.QPixmap()

        # Camera state (matches Stitch Ouster/CloudCompare camera framing)
        self._azimuth_deg = 45.0
        self._elevation_deg = 26.0
        self._distance_mm = 155.0
        self._pan_x_px = 0.0
        self._pan_y_px = 0.0
        self._projection_mode = "persp"  # 'persp' | 'ortho'
        self._tool_mode = "orbit"        # 'orbit' | 'pan' | 'zoom'
        self._active_preset = "iso"

        # Interactive dragging
        self._drag_btn = QtCore.Qt.NoButton
        self._drag_last_pos = QtCore.QPointF()

        # Scientific layers & slicing controls
        self._component_mode = "mag"     # 'mag' | 'z' | 'xy'
        self._show_quivers = True
        self._show_flux_loops = True
        self._show_iso_cloud = True
        self._show_slice_plane = True
        self._show_dipole = True
        self._show_sensors = True
        self._show_base_heatmap = True
        self._show_anomaly_only = False

        self._point_size_px = 2.4
        self._quiver_density = 70.0
        self._cut_nx = 0.71
        self._cut_ny = 0.00
        self._cut_nz = 0.71
        self._slice_thickness_mm = 18.0
        self._filter_min_frac = 0.0
        self._filter_max_frac = 1.0

        # Cached model, point-cloud & telemetry state
        self._warm_dipole_pos: np.ndarray | None = None
        self._last_dipole: dict | None = None
        self._last_volume: dict | None = None
        self._last_point_cloud: dict | None = None
        self._cloud_scan_active = False
        self._scan_cloud_pts: list[tuple[float, float, float, float, float, float, float]] = []
        self._cloud_notice = ""
        self._point_cloud_count = 0
        self._render_ms = 0.0
        self._quiver_count = 0
        self._flux_loop_count = 6
        self._hist_bins: list[float] = [0.1] * 16
        self._min_ut = 0.0
        self._max_ut = 100.0
        self._meas_min_ut = 0.0
        self._meas_max_ut = 100.0
        self._dipole_x_mm = 0.0
        self._dipole_y_mm = 0.0
        self._dipole_z_mm = 26.0
        self._dipole_conf_pct = 0.0
        self._dipole_uncert_mm = 0.0
        self._dipole_r2 = 0.0
        self._dipole_residual_ut = 0.0
        self._dipole_moment_mam2 = 0.0
        self._dipole_pole = "N/A"
        self._fit_valid = False

    # ------------------------------------------------------------------
    # Properties: Controller
    # ------------------------------------------------------------------
    @QtCore.Property(QtCore.QObject, notify=controllerChanged)
    def controller(self):
        return self._controller

    @controller.setter
    def controller(self, value) -> None:
        if value is not self._controller:
            self.set_controller(value)
            self.controllerChanged.emit()

    def set_controller(self, controller) -> None:
        if self._controller is not None:
            try:
                self._controller.ui_refresh_tick.disconnect(self.refresh_data)
            except RuntimeError:
                pass
        self._controller = controller
        if self._controller is not None:
            self._controller.ui_refresh_tick.connect(self.refresh_data)
            self.refresh_data()

    # ------------------------------------------------------------------
    # Properties: Camera & Interaction
    # ------------------------------------------------------------------
    @QtCore.Property(float, notify=cameraChanged)
    def azimuthDeg(self) -> float:
        return self._azimuth_deg

    @QtCore.Property(float, notify=cameraChanged)
    def elevationDeg(self) -> float:
        return self._elevation_deg

    @QtCore.Property(float, notify=cameraChanged)
    def distanceMm(self) -> float:
        return self._distance_mm

    @QtCore.Property(str, notify=cameraChanged)
    def projectionMode(self) -> str:
        return self._projection_mode

    @projectionMode.setter
    def projectionMode(self, val: str) -> None:
        if val in ("persp", "ortho") and val != self._projection_mode:
            self._projection_mode = val
            self.cameraChanged.emit()
            self._mark_dirty()

    @QtCore.Property(str, notify=cameraChanged)
    def toolMode(self) -> str:
        return self._tool_mode

    @toolMode.setter
    def toolMode(self, val: str) -> None:
        if val in ("orbit", "pan", "zoom") and val != self._tool_mode:
            self._tool_mode = val
            self.cameraChanged.emit()

    @QtCore.Property(str, notify=cameraChanged)
    def activePreset(self) -> str:
        return self._active_preset

    @QtCore.Slot(str)
    def setViewPreset(self, preset: str) -> None:
        presets = {
            "iso": (45.0, 26.0, 155.0),
            "top": (0.0, 89.0, 150.0),
            "front": (0.0, 4.0, 155.0),
            "side": (90.0, 4.0, 155.0),
        }
        if preset in presets:
            az, el, dist = presets[preset]
            self._azimuth_deg = az
            self._elevation_deg = el
            self._distance_mm = dist
            self._pan_x_px = 0.0
            self._pan_y_px = 0.0
            self._active_preset = preset
            self.cameraChanged.emit()
            self._mark_dirty()

    @QtCore.Slot()
    def resetView(self) -> None:
        self.setViewPreset("iso")

    # ------------------------------------------------------------------
    # Properties: Visualization & Slicing Controls
    # ------------------------------------------------------------------
    @QtCore.Property(str, notify=settingsChanged)
    def componentMode(self) -> str:
        return self._component_mode

    @componentMode.setter
    def componentMode(self, val: str) -> None:
        if val in ("mag", "z", "xy") and val != self._component_mode:
            self._component_mode = val
            self.settingsChanged.emit()
            self.refresh_data()

    @QtCore.Property(bool, notify=settingsChanged)
    def showQuivers(self) -> bool:
        return self._show_quivers

    @showQuivers.setter
    def showQuivers(self, val: bool) -> None:
        if bool(val) != self._show_quivers:
            self._show_quivers = bool(val)
            self.settingsChanged.emit()
            self._mark_dirty()

    @QtCore.Property(bool, notify=settingsChanged)
    def showFluxLoops(self) -> bool:
        return self._show_flux_loops

    @showFluxLoops.setter
    def showFluxLoops(self, val: bool) -> None:
        if bool(val) != self._show_flux_loops:
            self._show_flux_loops = bool(val)
            self.settingsChanged.emit()
            self._mark_dirty()

    @QtCore.Property(bool, notify=settingsChanged)
    def showIsoCloud(self) -> bool:
        return self._show_iso_cloud

    @showIsoCloud.setter
    def showIsoCloud(self, val: bool) -> None:
        if bool(val) != self._show_iso_cloud:
            self._show_iso_cloud = bool(val)
            self.settingsChanged.emit()
            self._mark_dirty()

    @QtCore.Property(bool, notify=settingsChanged)
    def showPointCloud(self) -> bool:
        return self._show_iso_cloud

    @showPointCloud.setter
    def showPointCloud(self, val: bool) -> None:
        self.showIsoCloud = val

    @QtCore.Property(bool, notify=settingsChanged)
    def cloudScanActive(self) -> bool:
        return self._cloud_scan_active

    @cloudScanActive.setter
    def cloudScanActive(self, val: bool) -> None:
        v = bool(val)
        if v != self._cloud_scan_active:
            self._cloud_scan_active = v
            if v:
                self._cloud_notice = "Scan recording active..."
            self.settingsChanged.emit()
            self.telemetryChanged.emit()

    @QtCore.Property(bool, notify=settingsChanged)
    def showSlicePlane(self) -> bool:
        return self._show_slice_plane

    @showSlicePlane.setter
    def showSlicePlane(self, val: bool) -> None:
        if bool(val) != self._show_slice_plane:
            self._show_slice_plane = bool(val)
            self.settingsChanged.emit()
            self.refresh_data()

    @QtCore.Property(bool, notify=settingsChanged)
    def showDipole(self) -> bool:
        return self._show_dipole

    @showDipole.setter
    def showDipole(self, val: bool) -> None:
        if bool(val) != self._show_dipole:
            self._show_dipole = bool(val)
            self.settingsChanged.emit()
            self._mark_dirty()

    @QtCore.Property(bool, notify=settingsChanged)
    def showSensors(self) -> bool:
        return self._show_sensors

    @showSensors.setter
    def showSensors(self, val: bool) -> None:
        if bool(val) != self._show_sensors:
            self._show_sensors = bool(val)
            self.settingsChanged.emit()
            self._mark_dirty()

    @QtCore.Property(bool, notify=settingsChanged)
    def showBaseHeatmap(self) -> bool:
        return self._show_base_heatmap

    @showBaseHeatmap.setter
    def showBaseHeatmap(self, val: bool) -> None:
        if bool(val) != self._show_base_heatmap:
            self._show_base_heatmap = bool(val)
            self.settingsChanged.emit()
            self._mark_dirty()

    @QtCore.Property(bool, notify=settingsChanged)
    def showAnomalyOnly(self) -> bool:
        return self._show_anomaly_only

    @showAnomalyOnly.setter
    def showAnomalyOnly(self, val: bool) -> None:
        if bool(val) != self._show_anomaly_only:
            self._show_anomaly_only = bool(val)
            self.settingsChanged.emit()
            self.refresh_data()

    @QtCore.Property(float, notify=settingsChanged)
    def pointSizePx(self) -> float:
        return self._point_size_px

    @pointSizePx.setter
    def pointSizePx(self, val: float) -> None:
        v = max(1.0, min(6.0, float(val)))
        if abs(v - self._point_size_px) > 1e-3:
            self._point_size_px = v
            self.settingsChanged.emit()
            self._mark_dirty()

    @QtCore.Property(float, notify=settingsChanged)
    def quiverDensity(self) -> float:
        return self._quiver_density

    @quiverDensity.setter
    def quiverDensity(self, val: float) -> None:
        v = max(20.0, min(100.0, float(val)))
        if abs(v - self._quiver_density) > 0.5:
            self._quiver_density = v
            self.settingsChanged.emit()
            self.refresh_data()

    @QtCore.Property(float, notify=settingsChanged)
    def sliceThicknessMm(self) -> float:
        return self._slice_thickness_mm

    @sliceThicknessMm.setter
    def sliceThicknessMm(self, val: float) -> None:
        v = max(4.0, min(50.0, float(val)))
        if abs(v - self._slice_thickness_mm) > 0.1:
            self._slice_thickness_mm = v
            self.settingsChanged.emit()
            self.refresh_data()

    @QtCore.Property(float, notify=settingsChanged)
    def cutNx(self) -> float:
        return self._cut_nx

    @QtCore.Property(float, notify=settingsChanged)
    def cutNy(self) -> float:
        return self._cut_ny

    @QtCore.Property(float, notify=settingsChanged)
    def cutNz(self) -> float:
        return self._cut_nz

    @QtCore.Slot(float, float, float)
    def setCutNormal(self, nx: float, ny: float, nz: float) -> None:
        norm = math.sqrt(nx * nx + ny * ny + nz * nz)
        if norm < 1e-5:
            nx, ny, nz = 0.0, 0.0, 1.0
        else:
            nx, ny, nz = nx / norm, ny / norm, nz / norm
        self._cut_nx = round(nx, 2)
        self._cut_ny = round(ny, 2)
        self._cut_nz = round(nz, 2)
        self.settingsChanged.emit()
        self.refresh_data()

    @QtCore.Property(float, notify=settingsChanged)
    def filterMinFrac(self) -> float:
        return self._filter_min_frac

    @filterMinFrac.setter
    def filterMinFrac(self, val: float) -> None:
        v = max(0.0, min(self._filter_max_frac - 0.05, float(val)))
        if abs(v - self._filter_min_frac) > 1e-3:
            self._filter_min_frac = v
            self.settingsChanged.emit()
            self._mark_dirty()

    @QtCore.Property(float, notify=settingsChanged)
    def filterMaxFrac(self) -> float:
        return self._filter_max_frac

    @filterMaxFrac.setter
    def filterMaxFrac(self, val: float) -> None:
        v = max(self._filter_min_frac + 0.05, min(1.0, float(val)))
        if abs(v - self._filter_max_frac) > 1e-3:
            self._filter_max_frac = v
            self.settingsChanged.emit()
            self._mark_dirty()

    # ------------------------------------------------------------------
    # Properties: Telemetry & Model Estimates
    # ------------------------------------------------------------------
    @QtCore.Property(float, notify=telemetryChanged)
    def renderMs(self) -> float:
        return self._render_ms

    @QtCore.Property(int, notify=telemetryChanged)
    def quiverCount(self) -> int:
        return self._quiver_count

    @QtCore.Property(int, notify=telemetryChanged)
    def pointCloudCount(self) -> int:
        return self._point_cloud_count

    @QtCore.Property(int, notify=telemetryChanged)
    def capturedCloudCount(self) -> int:
        return len(self._scan_cloud_pts)

    @QtCore.Property(str, notify=telemetryChanged)
    def cloudNotice(self) -> str:
        return self._cloud_notice

    @QtCore.Slot()
    def clearCapturedCloud(self) -> None:
        self._scan_cloud_pts.clear()
        self._cloud_notice = "Scan cloud cleared"
        self.telemetryChanged.emit()
        self._mark_dirty()

    @QtCore.Slot()
    def captureCloudSnapshot(self) -> None:
        cloud = self._last_point_cloud
        if cloud is None:
            return
        pts = cloud["points_mm"]
        vecs = cloud["vectors_ut"]
        sc = cloud["scalars_ut"]
        span = max(1e-3, cloud["max_ut"] - cloud["min_ut"])
        fracs = np.clip((sc - cloud["min_ut"]) / span, 0.0, 1.0)
        sel = np.where((fracs >= self._filter_min_frac) & (fracs <= self._filter_max_frac) & cloud["in_slice"])[0]
        if len(sel) > 250:
            step = max(1, len(sel) // 250)
            sel = sel[::step]
        for idx in sel:
            if len(self._scan_cloud_pts) >= 4096:
                self._scan_cloud_pts.pop(0)
            self._scan_cloud_pts.append((
                float(pts[idx, 0]), float(pts[idx, 1]), float(pts[idx, 2]),
                float(vecs[idx, 0]), float(vecs[idx, 1]), float(vecs[idx, 2]),
                float(sc[idx]),
            ))
        self._cloud_notice = f"Captured +{len(sel)} pts ({len(self._scan_cloud_pts)} total)"
        self.telemetryChanged.emit()
        self._mark_dirty()

    @QtCore.Slot(result=str)
    def exportPointCloudPly(self, output_dir: str = "magsense_app/recordings") -> str:
        """Export current 3D magnetic point cloud (and any captured scan points) to standard ASCII PLY."""
        cloud = self._last_point_cloud
        if cloud is None:
            return ""
        os.makedirs(output_dir, exist_ok=True)
        stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
        path = os.path.join(output_dir, f"megnito_point_cloud_{stamp}.ply")

        pts = cloud["points_mm"]
        vecs = cloud["vectors_ut"]
        sc = cloud["scalars_ut"]
        s_min = cloud["min_ut"]
        span = max(1e-3, cloud["max_ut"] - s_min)
        fracs = np.clip((sc - s_min) / span, 0.0, 1.0)
        keep = (fracs >= self._filter_min_frac) & (fracs <= self._filter_max_frac)
        idxs = np.where(keep)[0]

        rows: list[str] = []
        for idx in idxs:
            c = _scalar_to_qcolor(float(fracs[idx]), 255)
            vx, vy, vz = float(vecs[idx, 0]), float(vecs[idx, 1]), float(vecs[idx, 2])
            vn = max(1e-6, math.sqrt(vx * vx + vy * vy + vz * vz))
            rows.append(
                f"{pts[idx, 0]:.3f} {pts[idx, 1]:.3f} {pts[idx, 2]:.3f} "
                f"{vx / vn:.4f} {vy / vn:.4f} {vz / vn:.4f} "
                f"{c.red()} {c.green()} {c.blue()} {sc[idx]:.3f}\n"
            )

        for x, y, z, bx, by, bz, bmag in self._scan_cloud_pts:
            bn = max(1e-6, math.sqrt(bx * bx + by * by + bz * bz))
            rows.append(
                f"{x:.3f} {y:.3f} {z:.3f} {bx / bn:.4f} {by / bn:.4f} {bz / bn:.4f} "
                f"254 185 96 {bmag:.3f}\n"
            )

        with open(path, "w", encoding="utf-8") as fh:
            fh.write("ply\n")
            fh.write("format ascii 1.0\n")
            fh.write("comment Megnito Rev 2.0 3D Magnetic Field Point Cloud (mm / uT)\n")
            fh.write(f"element vertex {len(rows)}\n")
            fh.write("property float x\n")
            fh.write("property float y\n")
            fh.write("property float z\n")
            fh.write("property float nx\n")
            fh.write("property float ny\n")
            fh.write("property float nz\n")
            fh.write("property uchar red\n")
            fh.write("property uchar green\n")
            fh.write("property uchar blue\n")
            fh.write("property float b_ut\n")
            fh.write("end_header\n")
            fh.writelines(rows)

        norm_path = path.replace("\\", "/")
        self._cloud_notice = f"PLY saved ({len(rows)} pts): {os.path.basename(norm_path)}"
        self.telemetryChanged.emit()
        return norm_path

    @QtCore.Property(int, notify=telemetryChanged)
    def fluxLoopCount(self) -> int:
        return self._flux_loop_count

    @QtCore.Property(list, notify=telemetryChanged)
    def histBins(self) -> list[float]:
        return self._hist_bins

    @QtCore.Property(float, notify=telemetryChanged)
    def minUt(self) -> float:
        return self._min_ut

    @QtCore.Property(float, notify=telemetryChanged)
    def maxUt(self) -> float:
        return self._max_ut

    @QtCore.Property(float, notify=telemetryChanged)
    def measMinUt(self) -> float:
        return self._meas_min_ut

    @QtCore.Property(float, notify=telemetryChanged)
    def measMaxUt(self) -> float:
        return self._meas_max_ut

    @QtCore.Property(bool, notify=telemetryChanged)
    def fitValid(self) -> bool:
        return self._fit_valid

    @QtCore.Property(float, notify=telemetryChanged)
    def dipoleXMm(self) -> float:
        return self._dipole_x_mm

    @QtCore.Property(float, notify=telemetryChanged)
    def dipoleYMm(self) -> float:
        return self._dipole_y_mm

    @QtCore.Property(float, notify=telemetryChanged)
    def dipoleZMm(self) -> float:
        return self._dipole_z_mm

    @QtCore.Property(float, notify=telemetryChanged)
    def dipoleConfidence(self) -> float:
        return self._dipole_conf_pct

    @QtCore.Property(float, notify=telemetryChanged)
    def dipoleUncertaintyMm(self) -> float:
        return self._dipole_uncert_mm

    @QtCore.Property(float, notify=telemetryChanged)
    def dipoleR2(self) -> float:
        return self._dipole_r2

    @QtCore.Property(float, notify=telemetryChanged)
    def dipoleResidualUt(self) -> float:
        return self._dipole_residual_ut

    @QtCore.Property(float, notify=telemetryChanged)
    def dipoleMomentMam2(self) -> float:
        return self._dipole_moment_mam2

    @QtCore.Property(str, notify=telemetryChanged)
    def dipolePole(self) -> str:
        return self._dipole_pole

    # ------------------------------------------------------------------
    # Qt Scene & Refresh Lifecycle
    # ------------------------------------------------------------------
    def _mark_dirty(self) -> None:
        self._dirty = True
        self.update()

    def itemChange(self, change: QtQuick.QQuickItem.ItemChange, value) -> None:
        if change == QtQuick.QQuickItem.ItemChange.ItemVisibleHasChanged and value:
            self.refresh_data()
        super().itemChange(change, value)

    def geometryChange(self, newGeometry: QtCore.QRectF, oldGeometry: QtCore.QRectF) -> None:
        super().geometryChange(newGeometry, oldGeometry)
        self._mark_dirty()

    @QtCore.Slot()
    def refresh_data(self) -> None:
        if self._controller is None or not self.isVisible():
            return
        frame = self._controller.active_display_frame()
        if frame is None:
            return

        fit = estimate_3d_dipole_fit(frame.mag_xyz_ut, warm_start_mm=self._warm_dipole_pos, active_mask=frame.active_mask)
        if fit["fit_valid"]:
            self._warm_dipole_pos = fit["pos_mm"].copy()

        vol = evaluate_3d_field_volume(
            fit,
            frame.mag_xyz_ut,
            component_mode=self._component_mode,
            density_pct=self._quiver_density,
            cut_normal=(self._cut_nx, self._cut_ny, self._cut_nz),
            slice_thickness_mm=self._slice_thickness_mm,
            slice_enabled=self._show_slice_plane,
            active_mask=frame.active_mask,
        )
        if self._show_anomaly_only and fit["fit_valid"]:
            amb = fit["ambient_ut"]
            vecs_anom = vol["vectors_ut"] - amb[None, :]
            if self._component_mode == "z":
                sc_anom = vecs_anom[:, 2]
            elif self._component_mode == "xy":
                sc_anom = np.hypot(vecs_anom[:, 0], vecs_anom[:, 1])
            else:
                sc_anom = np.linalg.norm(vecs_anom, axis=1)
            vol["vectors_ut"] = vecs_anom
            vol["scalars_ut"] = sc_anom
            smin, smax = float(np.min(sc_anom)), float(np.max(sc_anom))
            if smax - smin < 1e-3:
                smax = smin + 1.0
            vol["min_ut"] = smin
            vol["max_ut"] = smax
            counts, _ = np.histogram(sc_anom, bins=16, range=(smin, smax))
            vol["hist_counts"] = [int(c) for c in counts]
            vol["measured_vec_ut"] = frame.mag_xyz_ut.astype(np.float64) - amb[None, :]

        # Build coarse 9x9 z=0 surface plane from active sensors for 3D PCB overlay
        if self._component_mode == "z":
            base_vals = vol["measured_vec_ut"][:, 2]
        elif self._component_mode == "xy":
            base_vals = np.hypot(vol["measured_vec_ut"][:, 0], vol["measured_vec_ut"][:, 1])
        else:
            base_vals = np.linalg.norm(vol["measured_vec_ut"], axis=1)
        surf, _ = interpolate_cross_heatmap(base_vals, upscale_factor=3, active_mask=frame.active_mask)
        vol["base_surface"] = surf

        cloud = generate_magnetic_point_cloud(
            fit,
            frame.mag_xyz_ut,
            component_mode=self._component_mode,
            density_pct=self._quiver_density,
            cut_normal=(self._cut_nx, self._cut_ny, self._cut_nz),
            slice_thickness_mm=self._slice_thickness_mm,
            slice_enabled=self._show_slice_plane,
            anomaly_only=self._show_anomaly_only,
            active_mask=frame.active_mask,
        )

        # Accumulate live scan trajectory cloud when recording scan
        if self._cloud_scan_active and fit["fit_valid"]:
            dp = fit["pos_mm"]
            b_peak = float(vol["meas_max_ut"])
            mv = fit["moment_scaled"]
            add_pt = True
            if self._scan_cloud_pts:
                lx, ly, lz = self._scan_cloud_pts[-1][:3]
                if ((dp[0] - lx) ** 2 + (dp[1] - ly) ** 2 + (dp[2] - lz) ** 2) < 0.64:
                    add_pt = False
            if add_pt:
                if len(self._scan_cloud_pts) >= 4096:
                    self._scan_cloud_pts.pop(0)
                self._scan_cloud_pts.append((
                    float(dp[0]), float(dp[1]), float(dp[2]),
                    float(mv[0]), float(mv[1]), float(mv[2]), b_peak,
                ))

        self._last_dipole = fit
        self._last_volume = vol
        self._last_point_cloud = cloud
        self._quiver_count = int(len(vol["points_mm"]))
        self._point_cloud_count = int(cloud["point_count"])
        raw_counts = cloud["hist_counts"] if self._show_iso_cloud else vol["hist_counts"]
        peak_c = max(1, max(raw_counts))
        self._hist_bins = [float(c) / float(peak_c) for c in raw_counts]

        self._min_ut = cloud["min_ut"] if self._show_iso_cloud else vol["min_ut"]
        self._max_ut = cloud["max_ut"] if self._show_iso_cloud else vol["max_ut"]
        self._meas_min_ut = vol["meas_min_ut"]
        self._meas_max_ut = vol["meas_max_ut"]

        self._fit_valid = fit["fit_valid"]
        self._dipole_x_mm = float(fit["pos_mm"][0])
        self._dipole_y_mm = float(fit["pos_mm"][1])
        self._dipole_z_mm = float(fit["pos_mm"][2])
        self._dipole_conf_pct = fit["confidence_pct"]
        self._dipole_uncert_mm = fit["uncertainty_mm"]
        self._dipole_r2 = fit["r2"]
        self._dipole_residual_ut = fit["residual_rms_ut"]
        self._dipole_moment_mam2 = fit["moment_mam2"]
        self._dipole_pole = fit["pole_label"]

        self.telemetryChanged.emit()
        self._mark_dirty()

    # ------------------------------------------------------------------
    # Mouse / Wheel Camera Interaction
    # ------------------------------------------------------------------
    def mousePressEvent(self, event: QtGui.QMouseEvent) -> None:
        self._drag_btn = event.button()
        self._drag_last_pos = event.position()
        event.accept()

    def mouseMoveEvent(self, event: QtGui.QMouseEvent) -> None:
        if self._drag_btn == QtCore.Qt.NoButton:
            return
        pos = event.position()
        dx = pos.x() - self._drag_last_pos.x()
        dy = pos.y() - self._drag_last_pos.y()
        self._drag_last_pos = pos

        shift_held = bool(event.modifiers() & QtCore.Qt.ShiftModifier)
        is_pan = (self._drag_btn == QtCore.Qt.RightButton) or (
            self._drag_btn == QtCore.Qt.LeftButton and (self._tool_mode == "pan" or shift_held)
        )
        is_zoom = self._drag_btn == QtCore.Qt.LeftButton and self._tool_mode == "zoom"

        if is_pan:
            self._pan_x_px += dx
            self._pan_y_px += dy
            self._active_preset = "custom"
            self.cameraChanged.emit()
            self._mark_dirty()
        elif is_zoom:
            self._distance_mm = max(55.0, min(320.0, self._distance_mm * (1.0 + dy * 0.008)))
            self.cameraChanged.emit()
            self._mark_dirty()
        elif self._drag_btn == QtCore.Qt.LeftButton:
            self._azimuth_deg = (self._azimuth_deg - dx * 0.45) % 360.0
            self._elevation_deg = max(-85.0, min(89.0, self._elevation_deg + dy * 0.45))
            self._active_preset = "custom"
            self.cameraChanged.emit()
            self._mark_dirty()
        event.accept()

    def mouseReleaseEvent(self, event: QtGui.QMouseEvent) -> None:
        self._drag_btn = QtCore.Qt.NoButton
        event.accept()

    def mouseDoubleClickEvent(self, event: QtGui.QMouseEvent) -> None:
        self.resetView()
        event.accept()

    def wheelEvent(self, event: QtGui.QWheelEvent) -> None:
        delta = event.angleDelta().y()
        if delta != 0:
            factor = 0.90 if delta > 0 else 1.11
            self._distance_mm = max(55.0, min(320.0, self._distance_mm * factor))
            self.cameraChanged.emit()
            self._mark_dirty()
        event.accept()

    # ------------------------------------------------------------------
    # 3D Projection Math
    # ------------------------------------------------------------------
    def _camera_basis(self) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
        """Return camera orthonormal (right, up, forward_into_screen) vectors in world mm."""
        az = math.radians(self._azimuth_deg)
        el = math.radians(self._elevation_deg)
        # Camera sits at distance along +dir from target (0, 0, 14)
        cam_dir = np.array(
            [math.cos(el) * math.cos(az), math.cos(el) * math.sin(az), math.sin(el)],
            dtype=np.float64,
        )
        world_up = np.array([0.0, 0.0, 1.0], dtype=np.float64)
        right = np.cross(world_up, cam_dir)
        rn = float(np.linalg.norm(right))
        if rn < 1e-6:
            right = np.array([math.sin(az), -math.cos(az), 0.0], dtype=np.float64)
        else:
            right /= rn
        up = np.cross(cam_dir, right)
        up /= max(1e-6, float(np.linalg.norm(up)))
        return right, up, cam_dir

    def _project_points(
        self, pts_mm: np.ndarray, width: float, height: float
    ) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
        """Project Nx3 world coordinates (mm) -> screen (sx, sy) px and depth cam_dist."""
        target = np.array([0.0, 0.0, 14.0], dtype=np.float64)
        right, up, cam_dir = self._camera_basis()

        rel = np.asarray(pts_mm, dtype=np.float64) - target[None, :]
        cx = rel @ right
        cy = rel @ up
        cz = rel @ cam_dir  # positive toward viewer

        # Offset right slightly so left floating Scalar Field card stays clear of array center
        cx_screen = width * 0.54 + self._pan_x_px
        cy_screen = height * 0.48 + self._pan_y_px

        min_dim = min(width, height)
        if self._projection_mode == "ortho":
            scale = (min_dim * 0.85) / max(45.0, self._distance_mm * 0.80)
            sx = cx_screen + cx * scale
            sy = cy_screen - cy * scale
            depth = self._distance_mm - cz
        else:
            focal = min_dim * 1.15
            depth = np.maximum(15.0, self._distance_mm - cz)
            sx = cx_screen + (cx / depth) * focal
            sy = cy_screen - (cy / depth) * focal
        return sx, sy, depth

    # ------------------------------------------------------------------
    # Paint Pipeline
    # ------------------------------------------------------------------
    def paint(self, painter: QtGui.QPainter) -> None:
        w = max(64, int(round(self.width())))
        h = max(64, int(round(self.height())))
        if self._dirty or self._cache_pixmap.size() != QtCore.QSize(w, h):
            t0 = time.perf_counter()
            pm = QtGui.QPixmap(w, h)
            pm.fill(QtGui.QColor("#07090d"))
            p = QtGui.QPainter(pm)
            p.setRenderHint(QtGui.QPainter.RenderHint.Antialiasing, True)
            self._render_scene(p, float(w), float(h))
            p.end()
            self._cache_pixmap = pm
            self._dirty = False
            dt_ms = (time.perf_counter() - t0) * 1000.0
            if abs(dt_ms - self._render_ms) > 0.25:
                self._render_ms = dt_ms
                self.telemetryChanged.emit()

        painter.drawPixmap(0, 0, self._cache_pixmap)

    def _render_scene(self, p: QtGui.QPainter, w: float, h: float) -> None:
        # Subtle radial background vignette
        grad = QtGui.QRadialGradient(w * 0.54, h * 0.48, max(w, h) * 0.55)
        grad.setColorAt(0.0, QtGui.QColor(18, 30, 48, 90))
        grad.setColorAt(0.65, QtGui.QColor(9, 13, 21, 35))
        grad.setColorAt(1.0, QtGui.QColor(7, 9, 13, 0))
        p.fillRect(QtCore.QRectF(0, 0, w, h), grad)

        self._draw_reference_grid_and_cage(p, w, h)

        vol = self._last_volume
        fit = self._last_dipole
        if vol is None or fit is None:
            return

        if self._show_base_heatmap and "base_surface" in vol:
            self._draw_base_heatmap_plane(p, w, h, vol["base_surface"], vol["min_ut"], vol["max_ut"])

        if self._show_slice_plane:
            self._draw_slice_plane(p, w, h, vol["cut_normal_unit"], vol["plane_origin_mm"])

        if self._show_flux_loops and fit["fit_valid"]:
            self._draw_dipole_flux_loops(p, w, h, fit)

        if self._show_iso_cloud and self._last_point_cloud is not None:
            self._draw_magnetic_point_cloud(p, w, h, self._last_point_cloud)

        if self._show_quivers:
            self._draw_model_quivers(p, w, h, vol)

        if self._scan_cloud_pts:
            self._draw_captured_scan_cloud(p, w, h)

        if self._show_sensors:
            self._draw_measured_sensors(p, w, h, vol["measured_pos_mm"], vol["measured_vec_ut"], vol.get("active_mask", 0x1F))

        if self._show_dipole and fit["fit_valid"]:
            self._draw_inferred_dipole(p, w, h, fit)

    def _draw_reference_grid_and_cage(self, p: QtGui.QPainter, w: float, h: float) -> None:
        # Floor grid on z = 0 (-45..+45 mm, step 15 mm)
        grid_coords = (-45.0, -30.0, -15.0, 0.0, 15.0, 30.0, 45.0)
        lines_world = []
        for g in grid_coords:
            lines_world.append(([-45.0, g, 0.0], [45.0, g, 0.0], g == 0.0))
            lines_world.append(([g, -45.0, 0.0], [g, 45.0, 0.0], g == 0.0))

        pts = np.array([a for a, _, _ in lines_world] + [b for _, b, _ in lines_world], dtype=np.float64)
        sx, sy, _ = self._project_points(pts, w, h)
        n = len(lines_world)
        for i, (_, _, is_axis) in enumerate(lines_world):
            pen = QtGui.QPen(QtGui.QColor(65, 82, 108, 125 if is_axis else 58), 1.1 if is_axis else 0.8)
            p.setPen(pen)
            p.drawLine(QtCore.QPointF(sx[i], sy[i]), QtCore.QPointF(sx[n + i], sy[n + i]))

        # Tick labels along bottom-front floor edge (+45, +15, -15, -45 mm)
        tick_pts = np.array([[47.0, -45.0, 0.0], [47.0, -15.0, 0.0], [47.0, 15.0, 0.0], [47.0, 45.0, 0.0]], dtype=np.float64)
        tsx, tsy, _ = self._project_points(tick_pts, w, h)
        p.setFont(QtGui.QFont("Consolas", 8))
        p.setPen(QtGui.QColor(139, 145, 155, 160))
        for (gx, gy), lbl in zip(zip(tsx, tsy), ("-45mm", "-15mm", "+15mm", "+45mm")):
            p.drawText(QtCore.QPointF(gx + 3, gy + 3), lbl)

        # 3D Volume wireframe cage corners (60x60x45 mm active FOV box)
        hx, hy, hz = 30.0, 30.0, 44.0
        cage_segs = (
            ([-hx, -hy, 0], [hx, -hy, 0]), ([hx, -hy, 0], [hx, hy, 0]),
            ([hx, hy, 0], [-hx, hy, 0]), ([-hx, hy, 0], [-hx, -hy, 0]),
            ([-hx, -hy, hz], [hx, -hy, hz]), ([hx, -hy, hz], [hx, hy, hz]),
            ([hx, hy, hz], [-hx, hy, hz]), ([-hx, hy, hz], [-hx, -hy, hz]),
            ([-hx, -hy, 0], [-hx, -hy, hz]), ([hx, -hy, 0], [hx, -hy, hz]),
            ([hx, hy, 0], [hx, hy, hz]), ([-hx, hy, 0], [-hx, hy, hz]),
        )
        cpts = np.array([a for a, _ in cage_segs] + [b for _, b in cage_segs], dtype=np.float64)
        csx, csy, _ = self._project_points(cpts, w, h)
        m = len(cage_segs)
        cage_pen = QtGui.QPen(QtGui.QColor(88, 148, 212, 85), 0.9, QtCore.Qt.PenStyle.DashLine)
        p.setPen(cage_pen)
        for i in range(m):
            p.drawLine(QtCore.QPointF(csx[i], csy[i]), QtCore.QPointF(csx[m + i], csy[m + i]))

        # PCB 40 mm cross traces linking S0..S4 on z=0
        arm = np.array([[-20.0, 0.0, 0.0], [20.0, 0.0, 0.0], [0.0, -20.0, 0.0], [0.0, 20.0, 0.0]], dtype=np.float64)
        asx, asy, _ = self._project_points(arm, w, h)
        p.setPen(QtGui.QPen(QtGui.QColor(158, 202, 255, 110), 1.4))
        p.drawLine(QtCore.QPointF(asx[0], asy[0]), QtCore.QPointF(asx[1], asy[1]))
        p.drawLine(QtCore.QPointF(asx[2], asy[2]), QtCore.QPointF(asx[3], asy[3]))

    def _draw_base_heatmap_plane(
        self, p: QtGui.QPainter, w: float, h: float, surface: np.ndarray, vmin: float, vmax: float
    ) -> None:
        nr, nc = surface.shape
        xs = np.linspace(-ARRAY_HALF_EXTENT_MM, ARRAY_HALF_EXTENT_MM, nc + 1)
        ys = np.linspace(ARRAY_HALF_EXTENT_MM, -ARRAY_HALF_EXTENT_MM, nr + 1)
        gx, gy = np.meshgrid(xs, ys, indexing="xy")
        corners = np.column_stack([gx.ravel(), gy.ravel(), np.zeros(gx.size, dtype=np.float64)])
        sx, sy, _ = self._project_points(corners, w, h)
        sx = sx.reshape(nr + 1, nc + 1)
        sy = sy.reshape(nr + 1, nc + 1)
        span = max(1e-3, vmax - vmin)
        p.setPen(QtCore.Qt.PenStyle.NoPen)
        inv_span = 15.0 / span
        for r in range(nr):
            for c in range(nc):
                b = min(15, max(0, int((float(surface[r, c]) - vmin) * inv_span + 0.5)))
                p.setBrush(_BRUSH_BASE[b])
                poly = QtGui.QPolygonF([
                    QtCore.QPointF(float(sx[r, c]), float(sy[r, c])),
                    QtCore.QPointF(float(sx[r, c + 1]), float(sy[r, c + 1])),
                    QtCore.QPointF(float(sx[r + 1, c + 1]), float(sy[r + 1, c + 1])),
                    QtCore.QPointF(float(sx[r + 1, c]), float(sy[r + 1, c])),
                ])
                p.drawPolygon(poly)

    def _draw_slice_plane(
        self, p: QtGui.QPainter, w: float, h: float, normal_unit: np.ndarray, origin_mm: np.ndarray
    ) -> None:
        # Build tangent basis u, v orthogonal to cut normal
        ref = np.array([0.0, 1.0, 0.0], dtype=np.float64)
        if abs(float(np.dot(ref, normal_unit))) > 0.9:
            ref = np.array([1.0, 0.0, 0.0], dtype=np.float64)
        u = np.cross(normal_unit, ref)
        u /= max(1e-6, float(np.linalg.norm(u)))
        v = np.cross(normal_unit, u)

        half = 36.0
        quad = np.array(
            [
                origin_mm - half * u - half * v,
                origin_mm + half * u - half * v,
                origin_mm + half * u + half * v,
                origin_mm - half * u + half * v,
            ],
            dtype=np.float64,
        )
        qx, qy, _ = self._project_points(quad, w, h)
        poly = QtGui.QPolygonF([QtCore.QPointF(qx[i], qy[i]) for i in range(4)])
        p.setBrush(QtGui.QColor(158, 202, 255, 18))
        p.setPen(QtGui.QPen(QtGui.QColor(158, 202, 255, 105), 1.0, QtCore.Qt.PenStyle.DashLine))
        p.drawPolygon(poly)

    def _draw_dipole_flux_loops(self, p: QtGui.QPainter, w: float, h: float, fit: dict) -> None:
        pos = fit["pos_mm"]
        m_vec = fit["moment_scaled"]
        m_norm = float(np.linalg.norm(m_vec))
        if m_norm < 1e-9:
            return
        m_hat = m_vec / m_norm

        ref = np.array([1.0, 0.0, 0.0], dtype=np.float64)
        if abs(float(np.dot(ref, m_hat))) > 0.9:
            ref = np.array([0.0, 1.0, 0.0], dtype=np.float64)
        e1 = np.cross(m_hat, ref)
        e1 /= max(1e-6, float(np.linalg.norm(e1)))
        e2 = np.cross(m_hat, e1)

        sin_t = _FLUX_SIN_T
        cos_t = _FLUX_COS_T

        loop_pen = QtGui.QPen(QtGui.QColor(125, 184, 245, 92), 1.05)
        p.setPen(loop_pen)
        p.setBrush(QtCore.Qt.BrushStyle.NoBrush)

        # 6 azimuthally distributed dipole field shells (r = R_eq * sin^2(theta))
        r_eq = 28.0
        self._flux_loop_count = 6
        for k in range(6):
            phi = (math.pi * 2.0 * k) / 6.0
            radial_dir = math.cos(phi) * e1 + math.sin(phi) * e2
            r_vals = r_eq * (sin_t ** 2)
            pts = (
                pos[None, :]
                + (r_vals * sin_t)[:, None] * radial_dir[None, :]
                + (r_vals * cos_t)[:, None] * m_hat[None, :]
            )
            sx, sy, _ = self._project_points(pts, w, h)
            path = QtGui.QPainterPath()
            path.moveTo(sx[0], sy[0])
            for idx in range(1, len(sx)):
                path.lineTo(sx[idx], sy[idx])
            p.drawPath(path)

    def _draw_magnetic_point_cloud(self, p: QtGui.QPainter, w: float, h: float, cloud: dict) -> None:
        pts = cloud["points_mm"]
        scalars = cloud["scalars_ut"]
        in_slice = cloud["in_slice"]

        s_min = cloud["min_ut"]
        span = max(1e-3, cloud["max_ut"] - s_min)
        fracs = np.clip((scalars - s_min) / span, 0.0, 1.0)
        keep = (fracs >= self._filter_min_frac) & (fracs <= self._filter_max_frac)
        if not np.any(keep):
            return

        pts_k = pts[keep]
        fracs_k = fracs[keep]
        in_k = in_slice[keep]

        sx, sy, _ = self._project_points(pts_k, w, h)
        buckets = np.clip((fracs_k * 15.0 + 0.5).astype(np.int32), 0, 15)

        pt_w_in = max(2.2, self._point_size_px * 2.15)
        pt_w_out = max(1.4, self._point_size_px * 1.25)
        pt_w_glow = pt_w_in * 1.9

        # Pass 1: Out-of-slice ambient context points (low opacity, batched C++ drawPoints)
        for b in range(_LUT_BUCKETS):
            sel = np.where((~in_k) & (buckets == b))[0]
            if len(sel) == 0:
                continue
            qpts = [QtCore.QPointF(float(sx[i]), float(sy[i])) for i in sel]
            pen = QtGui.QPen(_COLORS_OUT[b], pt_w_out, QtCore.Qt.PenStyle.SolidLine, QtCore.Qt.PenCapStyle.RoundCap)
            p.setPen(pen)
            p.drawPoints(QtGui.QPolygonF(qpts))

        # Pass 2: Soft halo around high-intensity magnetic core points inside slice
        for b in range(11, _LUT_BUCKETS):
            sel = np.where(in_k & (buckets == b))[0]
            if len(sel) == 0:
                continue
            qpts = [QtCore.QPointF(float(sx[i]), float(sy[i])) for i in sel]
            pen = QtGui.QPen(_COLORS_GLOW[b], pt_w_glow, QtCore.Qt.PenStyle.SolidLine, QtCore.Qt.PenCapStyle.RoundCap)
            p.setPen(pen)
            p.drawPoints(QtGui.QPolygonF(qpts))

        # Pass 3: Crisp saturated core points inside active slice
        for b in range(_LUT_BUCKETS):
            sel = np.where(in_k & (buckets == b))[0]
            if len(sel) == 0:
                continue
            qpts = [QtCore.QPointF(float(sx[i]), float(sy[i])) for i in sel]
            pen = QtGui.QPen(_COLORS_IN[b], pt_w_in, QtCore.Qt.PenStyle.SolidLine, QtCore.Qt.PenCapStyle.RoundCap)
            p.setPen(pen)
            p.drawPoints(QtGui.QPolygonF(qpts))

    def _draw_captured_scan_cloud(self, p: QtGui.QPainter, w: float, h: float) -> None:
        arr = np.array([pt[:3] for pt in self._scan_cloud_pts], dtype=np.float64)
        sx, sy, _ = self._project_points(arr, w, h)
        qpts = [QtCore.QPointF(float(sx[i]), float(sy[i])) for i in range(len(arr))]
        glow_pen = QtGui.QPen(QtGui.QColor(254, 185, 96, 85), max(4.0, self._point_size_px * 2.5), QtCore.Qt.PenStyle.SolidLine, QtCore.Qt.PenCapStyle.RoundCap)
        p.setPen(glow_pen)
        p.drawPoints(QtGui.QPolygonF(qpts))
        core_pen = QtGui.QPen(QtGui.QColor(255, 224, 150, 240), max(2.4, self._point_size_px * 1.4), QtCore.Qt.PenStyle.SolidLine, QtCore.Qt.PenCapStyle.RoundCap)
        p.setPen(core_pen)
        p.drawPoints(QtGui.QPolygonF(qpts))

    def _draw_model_quivers(self, p: QtGui.QPainter, w: float, h: float, vol: dict) -> None:
        pts = vol["points_mm"]
        vecs = vol["vectors_ut"]
        scalars = vol["scalars_ut"]
        in_slice = vol["in_slice"]

        s_min = vol["min_ut"]
        span = max(1e-3, vol["max_ut"] - s_min)
        fracs = np.clip((scalars - s_min) / span, 0.0, 1.0)

        v_norm = np.linalg.norm(vecs, axis=1, keepdims=True)
        v_max = max(45.0, float(np.percentile(v_norm, 95)))
        arrow_len_mm = 4.2 + 8.8 * np.clip(v_norm[:, 0] / v_max, 0.0, 1.35)
        tips = pts + (vecs / np.maximum(v_norm, 1e-6)) * arrow_len_mm[:, None]

        n_q = len(pts)
        all_sx, all_sy, all_d = self._project_points(np.vstack([pts, tips]), w, h)
        sx0, sy0, depth0 = all_sx[:n_q], all_sy[:n_q], all_d[:n_q]
        sx1, sy1 = all_sx[n_q:], all_sy[n_q:]

        # Depth-sort far-to-near for crisp 3D painter's order
        order = np.argsort(-depth0)
        f_lo = self._filter_min_frac
        f_hi = self._filter_max_frac
        tip_r = self._point_size_px * 0.72

        for idx in order:
            fr = float(fracs[idx])
            if fr < f_lo or fr > f_hi:
                continue
            inside = bool(in_slice[idx])
            b = min(15, max(0, int(fr * 15.0 + 0.5)))
            brush = _BRUSH_IN[b] if inside else _BRUSH_OUT[b]

            x0, y0 = float(sx0[idx]), float(sy0[idx])
            x1, y1 = float(sx1[idx]), float(sy1[idx])
            p.setPen(_PEN_IN[b] if inside else _PEN_OUT[b])
            p.drawLine(QtCore.QPointF(x0, y0), QtCore.QPointF(x1, y1))
            p.setPen(QtCore.Qt.PenStyle.NoPen)
            p.setBrush(brush)
            p.drawEllipse(QtCore.QPointF(x1, y1), tip_r, tip_r)

    def _draw_measured_sensors(
        self, p: QtGui.QPainter, w: float, h: float, meas_pos: np.ndarray, meas_vec: np.ndarray, active_mask: int = 0x1F
    ) -> None:
        m_norm = np.linalg.norm(meas_vec, axis=1)
        scale_mm = 11.5 / max(50.0, float(np.max(m_norm)))
        tips = meas_pos + meas_vec * scale_mm

        sx0, sy0, _ = self._project_points(meas_pos, w, h)
        sx1, sy1, _ = self._project_points(tips, w, h)

        names = ("S0", "S1", "S2", "S3", "S4")
        p.setFont(QtGui.QFont("Consolas", 8, QtGui.QFont.Weight.Bold))

        for i in range(5):
            x0, y0 = float(sx0[i]), float(sy0[i])
            x1, y1 = float(sx1[i]), float(sy1[i])
            is_active = bool(active_mask & (1 << i))

            if not is_active:
                p.setPen(QtGui.QPen(QtGui.QColor(255, 180, 171, 140), 1.2))
                p.setBrush(QtGui.QColor(65, 35, 40, 120))
                p.drawEllipse(QtCore.QPointF(x0, y0), 5.0, 5.0)
                p.setPen(QtGui.QColor("#FFB4AB"))
                p.drawText(QtCore.QPointF(x0 + 8.0, y0 + 4.0), f"{names[i]} [OFF]")
                continue

            # Solid bright steel-cyan arrow = Direct Hardware Measurement
            p.setPen(QtGui.QPen(QtGui.QColor("#9ECAFF"), 2.2))
            p.drawLine(QtCore.QPointF(x0, y0), QtCore.QPointF(x1, y1))

            # Halo + Measured Fiducial Core
            p.setPen(QtGui.QPen(QtGui.QColor(158, 202, 255, 190), 1.4))
            p.setBrush(QtGui.QColor(158, 202, 255, 55))
            p.drawEllipse(QtCore.QPointF(x0, y0), 6.5, 6.5)

            p.setPen(QtCore.Qt.PenStyle.NoPen)
            p.setBrush(QtGui.QColor("#FFFFFF" if i == 0 else "#9ECAFF"))
            p.drawEllipse(QtCore.QPointF(x0, y0), 3.4, 3.4)

            if i == 0:
                tag = "ΔB" if self._show_anomaly_only else "|B|"
                txt = f"  S0 Center [IC1]  {tag} = {m_norm[0]:.1f} µT"
                self._draw_callout_badge(p, x0 + 12.0, y0 - 24.0, txt, QtGui.QColor("#9ECAFF"), is_measured=True)
            else:
                p.setPen(QtGui.QColor("#C2C7D2"))
                p.drawText(QtCore.QPointF(x0 + 8.0, y0 + 4.0), f"{names[i]} {m_norm[i]:.1f}")

    def _draw_inferred_dipole(self, p: QtGui.QPainter, w: float, h: float, fit: dict) -> None:
        pos = fit["pos_mm"]
        pts = np.array([pos, [pos[0], pos[1], 0.0]], dtype=np.float64)
        sx, sy, _ = self._project_points(pts, w, h)
        dx, dy = float(sx[0]), float(sy[0])
        gx, gy = float(sx[1]), float(sy[1])

        # Vertical drop line down to PCB plane
        p.setPen(QtGui.QPen(QtGui.QColor(255, 180, 171, 130), 1.0, QtCore.Qt.PenStyle.DashLine))
        p.drawLine(QtCore.QPointF(dx, dy), QtCore.QPointF(gx, gy))

        # Concentric inferred dipole target reticle
        coral = QtGui.QColor("#FFB4AB")
        p.setPen(QtGui.QPen(coral, 1.5))
        p.setBrush(QtGui.QColor(255, 107, 107, 45))
        p.drawEllipse(QtCore.QPointF(dx, dy), 9.0, 9.0)
        p.drawLine(QtCore.QPointF(dx - 11.0, dy), QtCore.QPointF(dx + 11.0, dy))
        p.drawLine(QtCore.QPointF(dx, dy - 11.0), QtCore.QPointF(dx, dy + 11.0))

        p.setPen(QtCore.Qt.PenStyle.NoPen)
        p.setBrush(QtGui.QColor("#FF6B6B"))
        p.drawEllipse(QtCore.QPointF(dx, dy), 3.0, 3.0)

        lbl = f"  Inferred Dipole [{fit['pole_label']}]  |  {fit['moment_mam2']:.2f} mAm² (R²={fit['r2']:.3f})"
        self._draw_callout_badge(p, dx + 14.0, dy + 4.0, lbl, coral, is_measured=False)

    def _draw_callout_badge(
        self,
        p: QtGui.QPainter,
        x: float,
        y: float,
        text: str,
        accent: QtGui.QColor,
        is_measured: bool,
    ) -> None:
        font = QtGui.QFont("Consolas", 8, QtGui.QFont.Weight.DemiBold)
        p.setFont(font)
        fm = QtGui.QFontMetrics(font)
        bw = fm.horizontalAdvance(text) + 18.0
        bh = 22.0
        rect = QtCore.QRectF(x, y, bw, bh)

        p.setBrush(QtGui.QColor(16, 19, 25, 228))
        p.setPen(QtGui.QPen(QtGui.QColor(accent.red(), accent.green(), accent.blue(), 165), 1.0))
        p.drawRoundedRect(rect, 3.0, 3.0)

        # Status dot
        p.setPen(QtCore.Qt.PenStyle.NoPen)
        p.setBrush(accent)
        if is_measured:
            p.drawEllipse(QtCore.QPointF(x + 8.0, y + bh * 0.5), 3.0, 3.0)
        else:
            p.drawEllipse(QtCore.QPointF(x + 8.0, y + bh * 0.5), 3.5, 3.5)

        p.setPen(QtGui.QColor("#E2E8F0"))
        p.drawText(rect.adjusted(10, 0, -4, 0), QtCore.Qt.AlignmentFlag.AlignVCenter, text)
