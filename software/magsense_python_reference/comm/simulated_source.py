"""Physics-based 5-sensor MMC5983MA magnetic dipole & ambient field simulator."""

import math
import time
import numpy as np
from PySide6.QtCore import QTimer

from acquisition.frame import MagFrame, SENSOR_POSITIONS_MM
from comm.base_source import SensorDataSource


class SimulatedSensorSource(SensorDataSource):
    """
    Simulates 5 MMC5983MA magnetometers arranged in a 20 mm cross array:
      - Realistic Earth geomagnetic background (~48.5 uT, inclination ~55 deg)
      - Interactive 3D magnetic dipole anomaly moving/oscillating above the array
      - Optional AC harmonic signature (for FFT spectrum demonstration)
      - Realistic MMC5983MA RMS noise (~0.04 uT = 0.4 mG @ 100 Hz BW)
    """

    def __init__(self, sample_rate_hz: int = 100, parent=None):
        super().__init__(parent)
        self._sample_rate_hz = int(sample_rate_hz)
        self._running = False
        self._seq = 0
        self._t0 = time.perf_counter()
        self._rng = np.random.default_rng(42)

        # Interactive simulation controls
        self._dipole_enabled = True
        self._dipole_orbit = True
        self._dipole_x_mm = 6.0
        self._dipole_y_mm = 4.0
        self._dipole_z_mm = 26.0
        self._dipole_strength = 1.0  # Multiplier (1.0 ~= moderate neodymium magnet at ~26mm)
        self._ac_freq_hz = 12.0
        self._ac_amp_ut = 8.5
        self._noise_ut = 0.06
        self._transient_offset_ut = np.zeros((5, 3), dtype=np.float32)

        self._timer = QTimer(self)
        self._timer.setTimerType(self._timer.timerType().PreciseTimer)
        self._timer.timeout.connect(self._emit_tick)

    def start_stream(self) -> None:
        if self._running:
            return
        self._running = True
        self._t0 = time.perf_counter()
        self._seq = 0
        interval_ms = max(5, int(round(1000.0 / max(1, self._sample_rate_hz))))
        self._timer.start(interval_ms)
        self.status_changed.emit(True, f"SIMULATOR ACTIVE ({self._sample_rate_hz} Hz)")

    def stop_stream(self) -> None:
        if not self._running:
            return
        self._running = False
        self._timer.stop()
        self.status_changed.emit(False, "SIMULATOR PAUSED")

    def set_sample_rate(self, hz: int) -> None:
        self._sample_rate_hz = max(10, min(250, int(hz)))
        if self._running:
            interval_ms = max(4, int(round(1000.0 / self._sample_rate_hz)))
            self._timer.setInterval(interval_ms)
            self.status_changed.emit(True, f"SIMULATOR ACTIVE ({self._sample_rate_hz} Hz)")

    def set_dipole_params(
        self,
        enabled: bool | None = None,
        orbit: bool | None = None,
        x_mm: float | None = None,
        y_mm: float | None = None,
        z_mm: float | None = None,
        strength: float | None = None,
        ac_amp_ut: float | None = None,
        ac_freq_hz: float | None = None,
    ) -> None:
        if enabled is not None:
            self._dipole_enabled = bool(enabled)
        if orbit is not None:
            self._dipole_orbit = bool(orbit)
        if x_mm is not None:
            self._dipole_x_mm = float(x_mm)
        if y_mm is not None:
            self._dipole_y_mm = float(y_mm)
        if z_mm is not None:
            self._dipole_z_mm = max(10.0, float(z_mm))
        if strength is not None:
            self._dipole_strength = float(strength)
        if ac_amp_ut is not None:
            self._ac_amp_ut = float(ac_amp_ut)
        if ac_freq_hz is not None:
            self._ac_freq_hz = float(ac_freq_hz)

    def inject_residual_offset(self) -> None:
        """Simulate residual hard-iron magnetization to demonstrate Degauss/Zero."""
        self._transient_offset_ut = self._rng.uniform(-18.0, 18.0, size=(5, 3)).astype(np.float32)

    def trigger_degauss(self) -> None:
        """Clear residual magnetization just like MMC5983MA SET/RESET."""
        self._transient_offset_ut.fill(0.0)

    def _compute_dipole_field_ut(self, t: float) -> np.ndarray:
        if not self._dipole_enabled:
            return np.zeros((5, 3), dtype=np.float32)

        if self._dipole_orbit:
            dx = 16.0 * math.cos(0.75 * t)
            dy = 16.0 * math.sin(0.55 * t)
            dz = self._dipole_z_mm + 4.0 * math.sin(0.35 * t)
        else:
            dx = self._dipole_x_mm
            dy = self._dipole_y_mm
            dz = self._dipole_z_mm

        # Sensor coordinates in mm (z=0 plane) -> displacement vector from dipole
        r_vec = np.column_stack(
            [
                SENSOR_POSITIONS_MM[:, 0] - dx,
                SENSOR_POSITIONS_MM[:, 1] - dy,
                np.full(5, -dz, dtype=np.float32),
            ]
        )
        r_norm = np.linalg.norm(r_vec, axis=1, keepdims=True)
        r_hat = r_vec / np.maximum(r_norm, 1e-3)

        # Dipole moment vector tilted smoothly (mostly Z with slight XY precession)
        m_vec = np.array([0.25 * math.cos(0.4 * t), 0.25 * math.sin(0.4 * t), 1.0], dtype=np.float32)
        m_dot_r = np.sum(r_hat * m_vec[None, :], axis=1, keepdims=True)

        # Scale so at 25 mm directly below, Bz ~ 120 uT * strength
        k_scale = 1.9e6 * self._dipole_strength
        b_dipole = k_scale * (3.0 * m_dot_r * r_hat - m_vec[None, :]) / (r_norm ** 3)
        return b_dipole.astype(np.float32)

    def _emit_tick(self) -> None:
        t = time.perf_counter() - self._t0

        # Base Earth geomagnetic field (~48.5 uT, heading ~32 deg, dip ~56 deg)
        earth = np.array([22.8, 14.3, 40.4], dtype=np.float32)[None, :]
        earth_5 = np.repeat(earth, 5, axis=0)

        # Subtle AC electromagnetic interference / target excitation
        ac_mod = (
            self._ac_amp_ut * math.sin(2.0 * math.pi * self._ac_freq_hz * t)
            + 0.35 * self._ac_amp_ut * math.sin(2.0 * math.pi * (2.5 * self._ac_freq_hz) * t)
        )
        ac_field = np.zeros((5, 3), dtype=np.float32)
        ac_field[:, 2] = ac_mod
        ac_field[:, 0] = 0.28 * ac_mod

        dipole = self._compute_dipole_field_ut(t)
        noise = self._rng.normal(0.0, self._noise_ut, size=(5, 3)).astype(np.float32)

        mag_xyz = earth_5 + dipole + ac_field + self._transient_offset_ut + noise
        board_temp = 26.4 + 0.35 * math.sin(0.08 * t)
        mcu_temp = 33.8 + 0.45 * math.sin(0.05 * t)

        frame = MagFrame(
            timestamp_s=t,
            seq=self._seq,
            mag_xyz_ut=mag_xyz,
            board_temp_c=float(board_temp),
            mcu_temp_c=float(mcu_temp),
            active_mask=0x1F,
            sample_rate_hz=self._sample_rate_hz,
            source_mode="SIM",
        )
        self._seq += 1
        self.frame_ready.emit(frame)
