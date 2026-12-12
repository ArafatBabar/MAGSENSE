"""Abstract sensor data source interface decoupling transport from acquisition."""

from PySide6.QtCore import QObject, Signal


class SensorDataSource(QObject):
    """Base interface for simulated, USB CDC, or file-replay sensor streams."""

    frame_ready = Signal(object)       # Emits MagFrame
    status_changed = Signal(bool, str) # (connected_or_running, status_label)
    error_occurred = Signal(str)

    def start_stream(self) -> None:
        raise NotImplementedError

    def stop_stream(self) -> None:
        raise NotImplementedError

    def set_sample_rate(self, hz: int) -> None:
        raise NotImplementedError

    def trigger_degauss(self) -> None:
        """Issue SET/RESET degauss pulse (or reset simulator anomaly transient)."""
        pass
