"""Navigation ViewModel aligned with Stitch Precision Lab Instrumentation workspaces."""

from PySide6.QtCore import QObject, Property, Signal, Slot


class NavigationViewModel(QObject):
    """Controls active workspace index (2D Flux default landing page)."""

    page_changed = Signal()

    PAGES = [
        {"id": "magnetic-imaging", "short": "2D FLUX",  "title": "2D Magnetic Field Imaging", "subtitle": "Spatial Interpolation & Metrology", "icon": "▦"},
        {"id": "3d-visualization", "short": "3D VOL",   "title": "3D Spatial Field Inspection", "subtitle": "Volumetric Quivers & Dipole Inversion", "icon": "◈"},
        {"id": "live-graphs",      "short": "SCOPE",    "title": "High-Speed DAQ Oscilloscope", "subtitle": "Multi-Channel Waveform & Cursors", "icon": "∿"},
        {"id": "signal-analysis",  "short": "SPECTRAL", "title": "Spectral & FFT Analysis", "subtitle": "Hann-Windowed PSD & Harmonic SNR", "icon": "▤"},
        {"id": "calibration",      "short": "CALIB",    "title": "Calibration & Nulling", "subtitle": "Zero-Tare & SET/RESET Alignment", "icon": "⊕"},
        {"id": "recordings",       "short": "LOGS",     "title": "Session Logs & Hardware", "subtitle": "CSV Capture, Replay & USB Link", "icon": "◔"},
    ]

    def __init__(self, parent=None):
        super().__init__(parent)
        self._current_index = 0  # Default landing: 2D Magnetic Field Imaging

    @Property(int, notify=page_changed)
    def currentIndex(self) -> int:
        return self._current_index

    @Property(str, notify=page_changed)
    def currentTitle(self) -> str:
        return self.PAGES[self._current_index]["title"]

    @Property(str, notify=page_changed)
    def currentSubtitle(self) -> str:
        return self.PAGES[self._current_index]["subtitle"]

    @Property("QVariantList", constant=True)
    def pages(self):
        return self.PAGES

    @Slot(int)
    def setPage(self, index: int) -> None:
        if 0 <= index < len(self.PAGES) and index != self._current_index:
            self._current_index = index
            self.page_changed.emit()
