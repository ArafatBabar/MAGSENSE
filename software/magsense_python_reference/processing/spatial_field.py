"""2D spatial interpolation, probe readout, transect slicing & gradient estimation."""

import numpy as np
from scipy.ndimage import zoom

from acquisition.frame import SENSOR_NAMES, SENSOR_POSITIONS_MM

ARRAY_HALF_EXTENT_MM = 30.0  # [-30, +30] mm covers 40 mm cross with 10 mm outer margin


def interpolate_cross_heatmap(
    sensor_values: np.ndarray, upscale_factor: int = 24, active_mask: int = 0x1F
) -> tuple[np.ndarray, dict]:
    """
    Map 5 sensor scalar values [Center, Bottom, Top, Right, Left] onto a
    smooth bicubic-interpolated 2D spatial surface over [-30, +30] mm.

    When any sensor bit in `active_mask` is 0 (e.g. Bottom offline on 0x1D),
    that missing node is filled from active neighbors for surface continuity
    while min/max/peak/gradient stats use only active sensors.
    """
    vals = np.asarray(sensor_values, dtype=np.float32).copy()
    mask = int(active_mask) & 0x1F
    active = [bool(mask & (1 << i)) for i in range(5)]
    active_idxs = [i for i, ok in enumerate(active) if ok]
    if not active_idxs:
        active_idxs = [0]

    # Substitute offline perimeter sensors from Center / active mean so missing channels do not create 0.0 uT cliffs
    fallback_val = float(vals[0]) if active[0] else float(np.mean(vals[active_idxs]))
    for idx in range(5):
        if not active[idx]:
            vals[idx] = fallback_val

    grid = np.zeros((3, 3), dtype=np.float32)

    grid[0, 1] = vals[2]  # Top
    grid[2, 1] = vals[1]  # Bottom
    grid[1, 0] = vals[4]  # Left
    grid[1, 2] = vals[3]  # Right
    grid[1, 1] = vals[0]  # Center

    grid[0, 0] = 0.5 * (grid[0, 1] + grid[1, 0])
    grid[0, 2] = 0.5 * (grid[0, 1] + grid[1, 2])
    grid[2, 0] = 0.5 * (grid[2, 1] + grid[1, 0])
    grid[2, 2] = 0.5 * (grid[2, 1] + grid[1, 2])

    surface = zoom(grid, upscale_factor, order=3, grid_mode=True, mode="nearest").astype(np.float32)

    if active[3] and active[4]:
        grad_x_ut_mm = float((vals[3] - vals[4]) / 40.0)
    elif active[3] and active[0]:
        grad_x_ut_mm = float((vals[3] - vals[0]) / 20.0)
    elif active[0] and active[4]:
        grad_x_ut_mm = float((vals[0] - vals[4]) / 20.0)
    else:
        grad_x_ut_mm = 0.0

    if active[2] and active[1]:
        grad_y_ut_mm = float((vals[2] - vals[1]) / 40.0)
    elif active[2] and active[0]:
        grad_y_ut_mm = float((vals[2] - vals[0]) / 20.0)
    elif active[0] and active[1]:
        grad_y_ut_mm = float((vals[0] - vals[1]) / 20.0)
    else:
        grad_y_ut_mm = 0.0
    grad_mag = float(np.hypot(grad_x_ut_mm, grad_y_ut_mm))

    # Peak location in Cartesian coordinates (row 0 = +Y, col 0 = -X)
    n_rows, n_cols = surface.shape
    pk_r, pk_c = np.unravel_index(int(np.argmax(surface)), surface.shape)
    pk_x_mm = -ARRAY_HALF_EXTENT_MM + ((pk_c + 0.5) / n_cols) * (2.0 * ARRAY_HALF_EXTENT_MM)
    pk_y_mm = ARRAY_HALF_EXTENT_MM - ((pk_r + 0.5) / n_rows) * (2.0 * ARRAY_HALF_EXTENT_MM)

    active_vals = vals[active_idxs]
    peak_sensor_idx = int(active_idxs[int(np.argmax(active_vals))])
    stats = {
        "min": float(np.min(active_vals)),
        "max": float(np.max(active_vals)),
        "surface_min": float(np.min(surface)),
        "surface_max": float(np.max(surface)),
        "peak_sensor_idx": peak_sensor_idx,
        "peak_x_mm": float(pk_x_mm),
        "peak_y_mm": float(pk_y_mm),
        "grad_x_ut_mm": grad_x_ut_mm,
        "grad_y_ut_mm": grad_y_ut_mm,
        "grad_mag_ut_mm": grad_mag,
    }
    return surface, stats


def _mm_to_grid_rc(x_mm: float, y_mm: float, shape: tuple[int, int]) -> tuple[float, float]:
    n_rows, n_cols = shape
    x_clamped = float(np.clip(x_mm, -ARRAY_HALF_EXTENT_MM, ARRAY_HALF_EXTENT_MM))
    y_clamped = float(np.clip(y_mm, -ARRAY_HALF_EXTENT_MM, ARRAY_HALF_EXTENT_MM))
    col = ((x_clamped + ARRAY_HALF_EXTENT_MM) / (2.0 * ARRAY_HALF_EXTENT_MM)) * n_cols - 0.5
    row = ((ARRAY_HALF_EXTENT_MM - y_clamped) / (2.0 * ARRAY_HALF_EXTENT_MM)) * n_rows - 0.5
    return float(np.clip(row, 0.0, n_rows - 1.0)), float(np.clip(col, 0.0, n_cols - 1.0))


def _bilinear_sample(surface: np.ndarray, row: float, col: float) -> float:
    n_rows, n_cols = surface.shape
    r0 = int(np.floor(row))
    c0 = int(np.floor(col))
    r1 = min(r0 + 1, n_rows - 1)
    c1 = min(c0 + 1, n_cols - 1)
    dr = row - r0
    dc = col - c0
    v00 = float(surface[r0, c0])
    v01 = float(surface[r0, c1])
    v10 = float(surface[r1, c0])
    v11 = float(surface[r1, c1])
    return (
        v00 * (1.0 - dr) * (1.0 - dc)
        + v01 * (1.0 - dr) * dc
        + v10 * dr * (1.0 - dc)
        + v11 * dr * dc
    )


def sample_point_probe(surface: np.ndarray, x_mm: float, y_mm: float) -> dict:
    """Sample interpolated field value, local gradient |grad B|, and nearest sensor proximity."""
    row, col = _mm_to_grid_rc(x_mm, y_mm, surface.shape)
    val = _bilinear_sample(surface, row, col)

    # Central finite difference over +-1 mm for local gradient magnitude (uT/mm)
    h = 1.0
    vx_p = _bilinear_sample(surface, *_mm_to_grid_rc(x_mm + h, y_mm, surface.shape))
    vx_m = _bilinear_sample(surface, *_mm_to_grid_rc(x_mm - h, y_mm, surface.shape))
    vy_p = _bilinear_sample(surface, *_mm_to_grid_rc(x_mm, y_mm + h, surface.shape))
    vy_m = _bilinear_sample(surface, *_mm_to_grid_rc(x_mm, y_mm - h, surface.shape))
    grad_mag = float(np.hypot((vx_p - vx_m) / (2.0 * h), (vy_p - vy_m) / (2.0 * h)))

    xc = float(np.clip(x_mm, -ARRAY_HALF_EXTENT_MM, ARRAY_HALF_EXTENT_MM))
    yc = float(np.clip(y_mm, -ARRAY_HALF_EXTENT_MM, ARRAY_HALF_EXTENT_MM))
    dists = np.hypot(SENSOR_POSITIONS_MM[:, 0] - xc, SENSOR_POSITIONS_MM[:, 1] - yc)
    nearest_idx = int(np.argmin(dists))
    nearest_dist = float(dists[nearest_idx])
    is_direct_sensor = nearest_dist <= 2.5
    within_hull = (abs(xc) + abs(yc)) <= 20.0 + 1e-6

    if is_direct_sensor:
        provenance = "DIRECT"
        est_uncert_ut = 0.06
        conf_pct = 99.8
    elif within_hull:
        provenance = "INTERP_HULL"
        est_uncert_ut = float(min(35.0, 0.06 + 0.22 * grad_mag * nearest_dist))
        conf_pct = float(np.clip(97.0 - 1.35 * nearest_dist, 55.0, 97.0))
    else:
        provenance = "EXTRAPOLATED"
        hull_excess = (abs(xc) + abs(yc)) - 20.0
        est_uncert_ut = float(min(50.0, 0.12 + (0.42 * grad_mag + 0.08) * (nearest_dist + 0.5 * hull_excess)))
        conf_pct = float(np.clip(74.0 - 1.6 * nearest_dist - 0.9 * hull_excess, 15.0, 74.0))

    return {
        "x_mm": xc,
        "y_mm": yc,
        "value_ut": val,
        "grad_ut_mm": grad_mag,
        "is_direct_sensor": is_direct_sensor,
        "within_hull": within_hull,
        "provenance": provenance,
        "est_uncertainty_ut": est_uncert_ut,
        "confidence_pct": conf_pct,
        "nearest_sensor": SENSOR_NAMES[nearest_idx],
        "nearest_dist_mm": nearest_dist,
    }


def sample_transect_slice(
    surface: np.ndarray,
    ax_mm: float,
    ay_mm: float,
    bx_mm: float,
    by_mm: float,
    num_samples: int = 64,
) -> dict:
    """Sample a 1D cross-section profile along line segment A -> B."""
    xs = np.linspace(ax_mm, bx_mm, num_samples)
    ys = np.linspace(ay_mm, by_mm, num_samples)
    profile = [_bilinear_sample(surface, *_mm_to_grid_rc(float(x), float(y), surface.shape)) for x, y in zip(xs, ys)]
    arr = np.asarray(profile, dtype=np.float32)

    length_mm = float(np.hypot(bx_mm - ax_mm, by_mm - ay_mm))
    vmin = float(np.min(arr))
    vmax = float(np.max(arr))
    half_lvl = vmin + 0.5 * (vmax - vmin)
    above = arr >= half_lvl
    fwhm_mm = float(np.sum(above) / max(1, num_samples - 1) * length_mm)

    return {
        "values": [float(v) for v in arr],
        "length_mm": length_mm,
        "peak_ut": vmax,
        "min_ut": vmin,
        "fwhm_mm": fwhm_mm,
    }


_SENSOR_POS_3D_MM = np.column_stack(
    [SENSOR_POSITIONS_MM.astype(np.float64), np.zeros(len(SENSOR_POSITIONS_MM), dtype=np.float64)]
)
_EYE3 = np.eye(3, dtype=np.float64)
_I_AMB = np.tile(_EYE3, (5, 1))[None, :, :]  # (1, 15, 3)


def _varpro_eval_candidates(
    cands_mm: np.ndarray, b_flat: np.ndarray, sensor_pos_3d_mm: np.ndarray | None = None
) -> tuple[np.ndarray, np.ndarray]:
    """Batched Variable-Projection solve for dipole moment m + uniform ambient B_amb at K positions."""
    pos_3d = _SENSOR_POS_3D_MM if sensor_pos_3d_mm is None else sensor_pos_3d_mm
    n_s = len(pos_3d)
    k = len(cands_mm)
    r = pos_3d[None, :, :] - cands_mm[:, None, :]  # (K, S, 3)
    rn = np.linalg.norm(r, axis=2, keepdims=True)
    rhat = r / np.maximum(rn, 1.0)
    r3 = np.maximum(rn ** 3, 1.0)

    outer = rhat[:, :, :, None] * rhat[:, :, None, :]
    g5 = (3.0 * outer - _EYE3[None, None, :, :]) / r3[:, :, :, None]
    g_mat = g5.reshape(k, 3 * n_s, 3)
    i_amb = np.tile(_EYE3, (n_s, 1))[None, :, :] if n_s != 5 else _I_AMB
    a_mat = np.concatenate([g_mat, np.broadcast_to(i_amb, (k, 3 * n_s, 3))], axis=2)  # (K, 3S, 6)

    at = np.swapaxes(a_mat, 1, 2)
    ata = at @ a_mat
    # Tiny ridge preserves numerical stability near coplanar/far configurations
    ata[:, np.arange(6), np.arange(6)] += 1e-11
    atb = at @ b_flat[None, :, None]
    theta = np.linalg.solve(ata, atb)[..., 0]  # (K, 6): [mx, my, mz, ax, ay, az]
    pred = np.einsum("kij,kj->ki", a_mat, theta)
    sse = np.sum((pred - b_flat[None, :]) ** 2, axis=1)
    return sse, theta


def estimate_3d_dipole_fit(
    mag_xyz_ut: np.ndarray, warm_start_mm: np.ndarray | None = None, active_mask: int = 0x1F
) -> dict:
    """
    Model-based 3D single-dipole + uniform-ambient inversion from active coplanar
    (z=0) MMC5983MA vector measurements via batched Variable Projection.

    Returns explicit uncertainty and goodness-of-fit metadata so the UI always
    presents the 3D source and reconstructed volume as model-derived estimates.
    """
    meas = np.asarray(mag_xyz_ut, dtype=np.float64)
    if meas.shape != (5, 3):
        raise ValueError(f"Expected (5, 3) array, got {meas.shape}")

    mask = int(active_mask) & 0x1F
    active_idxs = [i for i in range(5) if (mask & (1 << i))]
    if len(active_idxs) < 3:
        return {
            "fit_valid": False,
            "is_model_estimate": True,
            "pos_mm": np.array([0.0, 0.0, 26.0], dtype=np.float64),
            "moment_scaled": np.zeros(3, dtype=np.float64),
            "moment_mam2": 0.0,
            "ambient_ut": np.mean(meas[active_idxs], axis=0) if active_idxs else np.zeros(3, dtype=np.float64),
            "pole_label": "<3 Sensors",
            "r2": 0.0,
            "residual_rms_ut": 0.0,
            "uncertainty_mm": 99.9,
            "confidence_pct": 0.0,
        }

    meas_act = meas[active_idxs]
    pos_act = _SENSOR_POS_3D_MM[active_idxs]
    b_flat = meas_act.reshape(3 * len(active_idxs))
    # Inter-sensor vector anomaly relative to active-sensor mean vector (uT)
    anom = meas_act - np.mean(meas_act, axis=0, keepdims=True)
    anom_span = float(np.max(np.linalg.norm(anom, axis=1)))
    sst = float(np.sum(anom ** 2))

    if anom_span < 3.0 or sst < 1e-6:
        return {
            "fit_valid": False,
            "is_model_estimate": True,
            "pos_mm": np.array([0.0, 0.0, 26.0], dtype=np.float64),
            "moment_scaled": np.zeros(3, dtype=np.float64),
            "moment_mam2": 0.0,
            "ambient_ut": np.mean(meas_act, axis=0),
            "pole_label": "No Anomaly",
            "r2": 0.0,
            "residual_rms_ut": 0.0,
            "uncertainty_mm": 99.9,
            "confidence_pct": 0.0,
        }

    # Coarse global 5x5x4 search only if no valid warm start; always verify coarse fallback if warm SSE is poor
    def _local_refine(start_xyz: np.ndarray, steps: tuple[float, ...]) -> tuple[np.ndarray, np.ndarray, float]:
        cur = np.asarray(start_xyz, dtype=np.float64).copy()
        cur_sse = float("inf")
        cur_th = np.zeros(6, dtype=np.float64)
        for step in steps:
            d = np.array([-step, 0.0, step], dtype=np.float64)
            ox, oy, oz = np.meshgrid(d, d, d, indexing="ij")
            cands = cur[None, :] + np.column_stack([ox.ravel(), oy.ravel(), oz.ravel()])
            cands[:, 0] = np.clip(cands[:, 0], -42.0, 42.0)
            cands[:, 1] = np.clip(cands[:, 1], -42.0, 42.0)
            cands[:, 2] = np.clip(cands[:, 2], 8.0, 62.0)
            errs, ths = _varpro_eval_candidates(cands, b_flat, pos_act)
            idx = int(np.argmin(errs))
            cur = cands[idx].copy()
            cur_th = ths[idx].copy()
            cur_sse = float(errs[idx])
        return cur, cur_th, cur_sse

    used_warm = False
    if warm_start_mm is not None and len(warm_start_mm) == 3:
        best_pos, best_th, best_sse = _local_refine(np.asarray(warm_start_mm, dtype=np.float64), (3.0, 1.2, 0.45))
        if 1.0 - (best_sse / max(sst, 1e-9)) > 0.90:
            used_warm = True

    if not used_warm:
        xs = np.linspace(-28.0, 28.0, 5)
        ys = np.linspace(-28.0, 28.0, 5)
        zs = np.linspace(14.0, 42.0, 4)
        gx, gy, gz = np.meshgrid(xs, ys, zs, indexing="ij")
        coarse = np.column_stack([gx.ravel(), gy.ravel(), gz.ravel()])
        errs, _ = _varpro_eval_candidates(coarse, b_flat, pos_act)
        start = coarse[int(np.argmin(errs))]
        best_pos, best_th, best_sse = _local_refine(start, (6.0, 2.5, 1.0, 0.4))

    r2 = float(np.clip(1.0 - (best_sse / max(sst, 1e-9)), 0.0, 1.0))
    rms_ut = float(np.sqrt(best_sse / float(3 * len(active_idxs))))
    moment_scaled = best_th[:3].copy()  # units: (mu_0/4pi * m) in uT * mm^3
    ambient_ut = best_th[3:6].copy()

    # Convert uT*mm^3 back to physical mA*m^2: (mu0/4pi)*m = 1e-7 * m[A*m^2] T*m^3 = 1e8 * m[A*m^2] uT*mm^3 -> 1e5 uT*mm^3 per mA*m^2
    # Also report readable proxy scaled to sensor rig so magnitude stays intuitive
    moment_norm = float(np.linalg.norm(moment_scaled))
    moment_mam2 = moment_norm / 1.0e5
    pole_label = "S-Pole" if moment_scaled[2] >= 0.0 else "N-Pole"

    snr_factor = min(1.0, anom_span / 15.0)
    conf_pct = float(np.clip(100.0 * (0.85 * r2 + 0.15 * snr_factor), 0.0, 99.9))
    uncertainty_mm = float(np.clip(0.18 + rms_ut * 0.25 + (1.0 - r2) * 18.0, 0.15, 25.0))

    return {
        "fit_valid": bool(r2 >= 0.60),
        "is_model_estimate": True,
        "pos_mm": best_pos,
        "moment_scaled": moment_scaled,
        "moment_mam2": float(moment_mam2),
        "ambient_ut": ambient_ut,
        "pole_label": pole_label,
        "r2": r2,
        "residual_rms_ut": rms_ut,
        "uncertainty_mm": uncertainty_mm,
        "confidence_pct": conf_pct,
    }


def evaluate_3d_field_volume(
    dipole_fit: dict,
    measured_mag_xyz_ut: np.ndarray,
    component_mode: str = "mag",
    density_pct: float = 70.0,
    cut_normal: tuple[float, float, float] = (0.71, 0.0, 0.71),
    slice_thickness_mm: float = 14.0,
    slice_enabled: bool = True,
    active_mask: int = 0x1F,
) -> dict:
    """
    Evaluate model-reconstructed 3D field vectors over [-42,+42] x [-42,+42] x [4,+44] mm
    along with cut-plane slicing mask and 16-bin scalar distribution histogram.
    Measured 5-sensor readings remain strictly separated from the model grid.
    """
    meas = np.asarray(measured_mag_xyz_ut, dtype=np.float64)
    # Map density 20..100% -> grid (4..8) x (4..8) x (3..5)
    t_dens = float(np.clip((density_pct - 20.0) / 80.0, 0.0, 1.0))
    n_xy = int(round(4 + 4 * t_dens))
    n_z = int(round(3 + 2 * t_dens))

    xs = np.linspace(-38.0, 38.0, n_xy)
    ys = np.linspace(-38.0, 38.0, n_xy)
    zs = np.linspace(5.0, 42.0, n_z)
    gx, gy, gz = np.meshgrid(xs, ys, zs, indexing="ij")
    pts = np.column_stack([gx.ravel(), gy.ravel(), gz.ravel()])  # (N, 3)

    d_pos = np.asarray(dipole_fit["pos_mm"], dtype=np.float64)
    m_vec = np.asarray(dipole_fit["moment_scaled"], dtype=np.float64)
    amb = np.asarray(dipole_fit["ambient_ut"], dtype=np.float64)

    r = pts - d_pos[None, :]
    rn = np.linalg.norm(r, axis=1, keepdims=True)
    # Clamp near-core singularity (>= 13.5 mm exterior shell) so 16-bin intensity histogram and vectors stay legible
    rn_safe = np.maximum(rn, 13.5)
    rhat = r / np.maximum(rn, 1e-6)
    m_dot_r = np.sum(rhat * m_vec[None, :], axis=1, keepdims=True)
    vecs = (3.0 * m_dot_r * rhat - m_vec[None, :]) / (rn_safe ** 3) + amb[None, :]

    if component_mode == "z":
        scalars = vecs[:, 2]
        meas_scalars = meas[:, 2]
    elif component_mode == "xy":
        scalars = np.hypot(vecs[:, 0], vecs[:, 1])
        meas_scalars = np.hypot(meas[:, 0], meas[:, 1])
    else:
        scalars = np.linalg.norm(vecs, axis=1)
        meas_scalars = np.linalg.norm(meas, axis=1)

    # Spatial cut plane centered at z = 20 mm (mid-volume)
    n_vec = np.array(cut_normal, dtype=np.float64)
    n_norm = float(np.linalg.norm(n_vec))
    if n_norm < 1e-6:
        n_vec = np.array([0.0, 0.0, 1.0], dtype=np.float64)
    else:
        n_vec = n_vec / n_norm

    plane_origin = np.array([0.0, 0.0, 20.0], dtype=np.float64)
    signed_dist = (pts - plane_origin[None, :]) @ n_vec
    if slice_enabled:
        in_slice = np.abs(signed_dist) <= (0.5 * max(1.5, float(slice_thickness_mm)))
    else:
        in_slice = np.ones(len(pts), dtype=bool)

    s_min = float(np.min(scalars))
    s_max = float(np.max(scalars))
    if s_max - s_min < 1e-3:
        s_max = s_min + 1.0
    counts, edges = np.histogram(scalars, bins=16, range=(s_min, s_max))

    mask = int(active_mask) & 0x1F
    active_idxs = [i for i in range(5) if (mask & (1 << i))] or [0]
    active_meas_scalars = meas_scalars[active_idxs]

    return {
        "points_mm": pts,
        "vectors_ut": vecs,
        "scalars_ut": scalars,
        "in_slice": in_slice,
        "cut_normal_unit": n_vec,
        "plane_origin_mm": plane_origin,
        "hist_counts": [int(c) for c in counts],
        "min_ut": s_min,
        "max_ut": s_max,
        "meas_min_ut": float(np.min(active_meas_scalars)),
        "meas_max_ut": float(np.max(active_meas_scalars)),
        "measured_pos_mm": _SENSOR_POS_3D_MM,
        "measured_vec_ut": meas,
        "active_mask": mask,
    }


def _build_r3_low_discrepancy(count: int = 4096) -> tuple[np.ndarray, np.ndarray]:
    """Precompute deterministic 3D R3 golden-ratio quasi-random samples and Fibonacci sphere dirs."""
    # Plastic constant phi_3 (root of x^3 = x + 1) -> maximal uniform 3D packing without grid moire
    phi3 = 1.2207440846057595
    idx = np.arange(1, count + 1, dtype=np.float64)
    u = np.column_stack([
        (0.5 + idx / phi3) % 1.0,
        (0.5 + idx / (phi3 * phi3)) % 1.0,
        (0.5 + idx / (phi3 ** 3)) % 1.0,
    ])
    # Deterministic spherical shell directions (radii skewed inward near source core)
    n_sh = 1536
    j = np.arange(n_sh, dtype=np.float64)
    golden_angle = np.pi * (3.0 - np.sqrt(5.0))
    cos_t = 1.0 - 2.0 * (j + 0.5) / n_sh
    sin_t = np.sqrt(np.maximum(0.0, 1.0 - cos_t * cos_t))
    ang = golden_angle * j
    dirs = np.column_stack([sin_t * np.cos(ang), sin_t * np.sin(ang), cos_t])
    return u, dirs


_R3_SAMPLES, _FIB_DIRS = _build_r3_low_discrepancy(4096)


def generate_magnetic_point_cloud(
    dipole_fit: dict,
    measured_mag_xyz_ut: np.ndarray,
    component_mode: str = "mag",
    density_pct: float = 70.0,
    cut_normal: tuple[float, float, float] = (0.71, 0.0, 0.71),
    slice_thickness_mm: float = 14.0,
    slice_enabled: bool = True,
    anomaly_only: bool = False,
    active_mask: int = 0x1F,
) -> dict:
    """
    Generate a dense deterministic 3D magnetic-field point cloud over [-40,+40]^2 x [1.5,+44] mm.

    - When a dipole fit is valid, evaluates the 3D dipole + ambient field model across both
      a volumetric R3 low-discrepancy cloud and focused radial shells around the inferred source.
    - When no discrete dipole dominates (weak/ambient regime), smoothly lifts active z=0 sensor
      vectors upward using 3D inverse-distance kernel decay toward the active mean ambient field.
    """
    meas = np.asarray(measured_mag_xyz_ut, dtype=np.float64)
    if meas.shape != (5, 3):
        raise ValueError(f"Expected (5, 3) array, got {meas.shape}")

    mask = int(active_mask) & 0x1F
    active_idxs = [i for i in range(5) if (mask & (1 << i))] or [0]
    meas_act = meas[active_idxs]
    pos_act = _SENSOR_POS_3D_MM[active_idxs]

    t_dens = float(np.clip((density_pct - 20.0) / 80.0, 0.0, 1.0))
    total_pts = int(round(700 + 2300 * t_dens))  # 700 .. 3000 3D points

    fit_valid = bool(dipole_fit.get("fit_valid", False))
    d_pos = np.asarray(dipole_fit.get("pos_mm", [0.0, 0.0, 26.0]), dtype=np.float64)
    m_vec = np.asarray(dipole_fit.get("moment_scaled", [0.0, 0.0, 0.0]), dtype=np.float64)
    amb = np.asarray(dipole_fit.get("ambient_ut", np.mean(meas_act, axis=0)), dtype=np.float64)

    if fit_valid:
        n_vol = int(round(total_pts * 0.62))
        n_shell = total_pts - n_vol
    else:
        n_vol = total_pts
        n_shell = 0

    u_vol = _R3_SAMPLES[:n_vol]
    pts_vol = np.column_stack([
        (u_vol[:, 0] - 0.5) * 80.0,
        (u_vol[:, 1] - 0.5) * 80.0,
        1.5 + u_vol[:, 2] * 42.5,
    ])

    if n_shell > 0:
        dirs = _FIB_DIRS[:n_shell]
        radii = 9.0 + 25.0 * (_R3_SAMPLES[:n_shell, 0] ** 0.72)
        pts_sh = d_pos[None, :] + dirs * radii[:, None]
        pts_sh[:, 0] = np.clip(pts_sh[:, 0], -40.0, 40.0)
        pts_sh[:, 1] = np.clip(pts_sh[:, 1], -40.0, 40.0)
        pts_sh[:, 2] = np.clip(pts_sh[:, 2], 1.5, 44.0)
        pts = np.vstack([pts_vol, pts_sh])
    else:
        pts = pts_vol

    if fit_valid:
        r = pts - d_pos[None, :]
        rn = np.linalg.norm(r, axis=1, keepdims=True)
        rn_safe = np.maximum(rn, 11.5)
        rhat = r / np.maximum(rn, 1e-6)
        m_dot_r = np.sum(rhat * m_vec[None, :], axis=1, keepdims=True)
        vecs_total = (3.0 * m_dot_r * rhat - m_vec[None, :]) / (rn_safe ** 3) + amb[None, :]
        vecs = (vecs_total - amb[None, :]) if anomaly_only else vecs_total
    else:
        # Smooth physics-respecting 3D IDW + height attenuation above active z=0 hardware sensors
        d2 = np.sum((pts[:, None, :] - pos_act[None, :, :]) ** 2, axis=2) + 120.0
        inv_w = 1.0 / (d2 ** 1.5)
        weights = inv_w / np.sum(inv_w, axis=1, keepdims=True)
        local_idw = weights @ meas_act
        fade = np.exp(-pts[:, 2] / 26.0)[:, None]
        vecs_total = amb[None, :] + fade * (local_idw - amb[None, :])
        vecs = (vecs_total - amb[None, :]) if anomaly_only else vecs_total

    if component_mode == "z":
        scalars = vecs[:, 2]
    elif component_mode == "xy":
        scalars = np.hypot(vecs[:, 0], vecs[:, 1])
    else:
        scalars = np.linalg.norm(vecs, axis=1)

    n_vec = np.array(cut_normal, dtype=np.float64)
    n_norm = float(np.linalg.norm(n_vec))
    n_vec = (n_vec / n_norm) if n_norm >= 1e-6 else np.array([0.0, 0.0, 1.0], dtype=np.float64)
    plane_origin = np.array([0.0, 0.0, 20.0], dtype=np.float64)
    signed_dist = (pts - plane_origin[None, :]) @ n_vec
    if slice_enabled:
        in_slice = np.abs(signed_dist) <= (0.5 * max(1.5, float(slice_thickness_mm)))
    else:
        in_slice = np.ones(len(pts), dtype=bool)

    s_min = float(np.min(scalars))
    s_max = float(np.max(scalars))
    if s_max - s_min < 1e-3:
        s_max = s_min + 1.0
    counts, _ = np.histogram(scalars, bins=16, range=(s_min, s_max))

    return {
        "points_mm": pts,
        "vectors_ut": vecs,
        "scalars_ut": scalars,
        "in_slice": in_slice,
        "hist_counts": [int(c) for c in counts],
        "min_ut": s_min,
        "max_ut": s_max,
        "point_count": int(len(pts)),
    }
