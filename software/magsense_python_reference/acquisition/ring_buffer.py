"""High-speed NumPy ring buffer for multi-channel real-time acquisition."""

import numpy as np


class MultiChannelRingBuffer:
    """Fixed-capacity, lock-friendly ring buffer for 5x3 magnetometer channels."""

    def __init__(self, capacity: int = 2000, num_sensors: int = 5):
        self.capacity = int(capacity)
        self.num_sensors = int(num_sensors)

        self._time_s = np.zeros(self.capacity, dtype=np.float64)
        self._mag = np.zeros((self.capacity, self.num_sensors, 3), dtype=np.float32)
        self._temp_c = np.zeros(self.capacity, dtype=np.float32)

        self._write_idx = 0
        self._count = 0

    def clear(self) -> None:
        self._write_idx = 0
        self._count = 0

    def append(self, timestamp_s: float, mag_xyz_ut: np.ndarray, temp_c: float) -> None:
        idx = self._write_idx
        self._time_s[idx] = timestamp_s
        self._mag[idx, :, :] = mag_xyz_ut
        self._temp_c[idx] = temp_c

        self._write_idx = (idx + 1) % self.capacity
        if self._count < self.capacity:
            self._count += 1

    @property
    def count(self) -> int:
        return self._count

    def get_chronological(self, max_samples: int | None = None):
        """Return (t_s, mag_xyz[N, 5, 3], temp_c[N]) in chronological order."""
        if self._count == 0:
            return (
                np.empty(0, dtype=np.float64),
                np.empty((0, self.num_sensors, 3), dtype=np.float32),
                np.empty(0, dtype=np.float32),
            )

        if self._count < self.capacity:
            t = self._time_s[: self._count]
            m = self._mag[: self._count]
            temp = self._temp_c[: self._count]
        else:
            p = self._write_idx
            t = np.concatenate((self._time_s[p:], self._time_s[:p]))
            m = np.concatenate((self._mag[p:], self._mag[:p]), axis=0)
            temp = np.concatenate((self._temp_c[p:], self._temp_c[:p]))

        if max_samples is not None and len(t) > max_samples:
            return t[-max_samples:], m[-max_samples:], temp[-max_samples:]
        return t, m, temp
