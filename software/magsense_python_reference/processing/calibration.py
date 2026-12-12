"""Calibration and baseline tare processing for the 5-sensor array."""

import numpy as np


class CalibrationProcessor:
    """
    Maintains per-sensor XYZ baseline offsets (zero-tare), uncertainty, and gain scales.

    Raw hardware readings remain accessible upstream; CalibrationProcessor produces
    corrected measurements strictly via `calibrated = (raw - offsets_ut) * gains`.
    """

    def __init__(self):
        self.offsets_ut = np.zeros((5, 3), dtype=np.float32)
        self.offset_std_ut = np.zeros((5, 3), dtype=np.float32)
        self.gains = np.ones((5, 3), dtype=np.float32)
        self.baseline_samples = 0
        self.is_zeroed = False

    def apply(self, raw_xyz_ut: np.ndarray) -> np.ndarray:
        """Return corrected magnetic field (5, 3) in uT."""
        return (raw_xyz_ut - self.offsets_ut) * self.gains

    def capture_zero(self, recent_frames_xyz: np.ndarray) -> np.ndarray:
        """Compute mean baseline and per-axis sample std over N recent frames [N, 5, 3]."""
        if recent_frames_xyz.ndim == 3 and recent_frames_xyz.shape[0] > 0:
            self.offsets_ut = np.mean(recent_frames_xyz, axis=0).astype(np.float32)
            self.baseline_samples = int(recent_frames_xyz.shape[0])
            if recent_frames_xyz.shape[0] > 1:
                self.offset_std_ut = np.std(recent_frames_xyz, axis=0, ddof=1).astype(np.float32)
            else:
                self.offset_std_ut.fill(0.0)
        elif recent_frames_xyz.shape == (5, 3):
            self.offsets_ut = recent_frames_xyz.astype(np.float32)
            self.offset_std_ut.fill(0.0)
            self.baseline_samples = 1
        self.is_zeroed = True
        return self.offsets_ut.copy()

    def clear_zero(self) -> None:
        self.offsets_ut.fill(0.0)
        self.offset_std_ut.fill(0.0)
        self.baseline_samples = 0
        self.is_zeroed = False

    def snapshot_dict(self) -> dict:
        """Return JSON-serializable snapshot of calibration parameters and uncertainty."""
        return {
            "is_zeroed": bool(self.is_zeroed),
            "baseline_samples": int(self.baseline_samples),
            "offsets_ut": [[round(float(v), 5) for v in row] for row in self.offsets_ut],
            "offset_std_ut": [[round(float(v), 5) for v in row] for row in self.offset_std_ut],
            "gains": [[round(float(v), 6) for v in row] for row in self.gains],
        }
