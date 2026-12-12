"""Cross-validate C++20 core algorithms against the original Python magsense_app implementations."""

import math
import os
import subprocess
import sys
import numpy as np

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(REPO_ROOT, "magsense_app"))

from processing.calibration import CalibrationProcessor
from processing.spatial_field import (
    estimate_3d_dipole_fit,
    evaluate_3d_field_volume,
    interpolate_cross_heatmap,
    sample_point_probe,
    sample_transect_slice,
)

CLI_EXE = os.path.join(REPO_ROOT, "studio_native", "build-msvc2022", "magsense_cross_check.exe")


def run_cpp(stdin_text: str) -> dict[str, list[str]]:
    res = subprocess.run([CLI_EXE], input=stdin_text, text=True, capture_output=True, check=True)
    out = {}
    for line in res.stdout.strip().splitlines():
        parts = line.split()
        out[parts[0]] = parts[1:]
    return out


def verify_calibration() -> None:
    rng = np.random.default_rng(123)
    frames = rng.normal(loc=40.0, scale=2.5, size=(12, 5, 3)).astype(np.float32)
    query = rng.normal(loc=55.0, scale=8.0, size=(5, 3)).astype(np.float32)

    py_cal = CalibrationProcessor()
    py_cal.capture_zero(frames)
    py_applied = py_cal.apply(query)

    tokens = ["cal", str(len(frames))]
    tokens.extend(f"{float(v):.8g}" for v in frames.ravel())
    tokens.extend(f"{float(v):.8g}" for v in query.ravel())
    cpp_out = run_cpp(" ".join(tokens) + "\n")["CAL"]
    cpp_vals = np.array([float(x) for x in cpp_out], dtype=np.float64).reshape(5, 3, 3)

    off_diff = float(np.max(np.abs(cpp_vals[:, :, 0] - py_cal.offsets_ut)))
    std_diff = float(np.max(np.abs(cpp_vals[:, :, 1] - py_cal.offset_std_ut)))
    app_diff = float(np.max(np.abs(cpp_vals[:, :, 2] - py_applied)))
    print(f"[CALIBRATION] max |offset_diff|={off_diff:.3e}, |std_diff|={std_diff:.3e}, |apply_diff|={app_diff:.3e}")
    assert off_diff < 1e-4 and std_diff < 1e-4 and app_diff < 1e-4


def verify_field_case(name: str, xyz: np.ndarray, mask: int, upscale: int, probe_xy, transect_ab) -> None:
    mags = np.linalg.norm(xyz, axis=1).astype(np.float32)
    py_surf, py_stats = interpolate_cross_heatmap(mags, upscale_factor=upscale, active_mask=mask)
    py_probe = sample_point_probe(py_surf, *probe_xy)
    py_tr = sample_transect_slice(py_surf, *transect_ab, num_samples=64)
    py_fit = estimate_3d_dipole_fit(xyz, active_mask=mask)
    py_vol = evaluate_3d_field_volume(py_fit, xyz, active_mask=mask)

    tokens = ["field", str(upscale), str(mask)]
    tokens.extend(f"{float(v):.8g}" for v in xyz.ravel())
    tokens.extend(f"{float(v):.8g}" for v in [*probe_xy, *transect_ab])
    cpp = run_cpp(" ".join(tokens) + "\n")

    st = [float(x) for x in cpp["STATS"]]
    cpp_surf = np.array([float(x) for x in cpp["SURFACE"][2:]], dtype=np.float32).reshape(
        int(cpp["SURFACE"][0]), int(cpp["SURFACE"][1])
    )
    surf_diff = float(np.max(np.abs(cpp_surf - py_surf)))
    grad_diff = max(
        abs(st[7] - py_stats["grad_x_ut_mm"]),
        abs(st[8] - py_stats["grad_y_ut_mm"]),
        abs(st[9] - py_stats["grad_mag_ut_mm"]),
    )
    pr = cpp["PROBE"]
    assert pr[2] == py_probe["provenance"], f"{name} provenance {pr[2]} != {py_probe['provenance']}"
    assert pr[5] == py_probe["nearest_sensor"]
    probe_diff = abs(float(pr[0]) - py_probe["value_ut"])
    probe_grad_diff = abs(float(pr[1]) - py_probe["grad_ut_mm"])

    tr_vals = np.array([float(x) for x in cpp["TRANSECT"][4:]], dtype=np.float32)
    tr_diff = float(np.max(np.abs(tr_vals - np.asarray(py_tr["values"], dtype=np.float32))))

    dp = cpp["DIPOLE"]
    cpp_valid = bool(int(dp[0]))
    assert cpp_valid == py_fit["fit_valid"], f"{name} fit_valid {cpp_valid} != {py_fit['fit_valid']}"
    if cpp_valid:
        pos_diff = float(np.linalg.norm(np.array([float(dp[1]), float(dp[2]), float(dp[3])]) - py_fit["pos_mm"]))
        r2_diff = abs(float(dp[5]) - py_fit["r2"])
    else:
        pos_diff, r2_diff = 0.0, 0.0

    vl = cpp["VOLUME"]
    vol_diff = max(abs(float(vl[1]) - py_vol["min_ut"]), abs(float(vl[2]) - py_vol["max_ut"]))

    print(
        f"[{name}] surf_max_diff={surf_diff:.3e} | grad_diff={grad_diff:.3e} | "
        f"probe_diff={probe_diff:.3e} (g={probe_grad_diff:.3e}) | transect_diff={tr_diff:.3e} | "
        f"dipole_pos_diff={pos_diff:.3e} mm (R2_diff={r2_diff:.3e}) | vol_diff={vol_diff:.3e}"
    )
    assert surf_diff < 1e-3
    assert grad_diff < 1e-4
    assert probe_diff < 1e-3 and probe_grad_diff < 1e-4
    assert tr_diff < 1e-3
    assert pos_diff < 1e-3 and r2_diff < 1e-5
    assert vol_diff < 1e-3


def main() -> int:
    assert os.path.exists(CLI_EXE), f"Missing {CLI_EXE}; build studio_native first."
    verify_calibration()

    # Case 1: Strong dipole anomaly, all 5 sensors active (0x1F), probe inside hull
    pos = np.array([6.0, 4.0, 24.0])
    mom = np.array([0.4e6, -0.2e6, 1.9e6])
    amb = np.array([22.8, 14.3, 40.4])
    spos = np.array([[0, 0, 0], [0, -20, 0], [0, 20, 0], [20, 0, 0], [-20, 0, 0]], dtype=np.float64)
    xyz1 = np.zeros((5, 3), dtype=np.float32)
    for i in range(5):
        r = spos[i] - pos
        rn = np.linalg.norm(r)
        rh = r / rn
        xyz1[i] = (3.0 * np.dot(rh, mom) * rh - mom) / (rn ** 3) + amb
    verify_field_case("DIPOLE_5CH_0x1F", xyz1, 0x1F, 8, (8.0, 5.0), (-16.0, -10.0, 18.0, 12.0))

    # Case 2: 4-sensor degraded mask 0x1D (Bottom offline = 0.0), probe extrapolated outside hull
    xyz2 = xyz1.copy()
    xyz2[1] = 0.0
    verify_field_case("DIPOLE_4CH_0x1D", xyz2, 0x1D, 24, (24.0, 18.0), (-20.0, 0.0, 20.0, 20.0))

    # Case 3: Weak / uniform background (no valid dipole), probe direct on Center sensor
    xyz3 = np.tile(np.array([22.5, 14.0, 40.2], dtype=np.float32), (5, 1))
    verify_field_case("UNIFORM_NO_ANOMALY", xyz3, 0x1F, 8, (0.5, -0.5), (-10.0, -10.0, 10.0, 10.0))

    print("CROSS_VALIDATION_PASSED_ALL_CASES")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
