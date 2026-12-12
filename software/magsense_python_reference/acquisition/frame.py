"""Data frame definitions for the MagSense 5-sensor platform."""

from dataclasses import dataclass
import numpy as np


SENSOR_NAMES = ("Center", "Bottom", "Top", "Right", "Left")
SENSOR_POSITIONS_MM = np.array(
    [
        [0.0, 0.0],     # Center (IC1)
        [0.0, -20.0],   # Bottom (IC3)
        [0.0, 20.0],    # Top    (IC4)
        [20.0, 0.0],    # Right  (IC5)
        [-20.0, 0.0],   # Left   (IC6)
    ],
    dtype=np.float32,
)


@dataclass(slots=True)
class MagFrame:
    """Single synchronized measurement across all 5 MMC5983MA magnetometers."""

    timestamp_s: float
    seq: int
    mag_xyz_ut: np.ndarray  # shape (5, 3), units: microTesla (uT)
    board_temp_c: float
    mcu_temp_c: float
    active_mask: int = 0x1F
    sample_rate_hz: int = 100
    source_mode: str = "SIM"
    hw_flags: int = 0

    @property
    def magnitudes_ut(self) -> np.ndarray:
        """Return 3D vector magnitude |B| in uT for each of the 5 sensors."""
        return np.linalg.norm(self.mag_xyz_ut, axis=1)
