# MagSense Studio (Qt Quick / QML + PyQtGraph) — Architecture & Design System

## 1. Visual Identity & Design System (`ui/theme/Theme.qml`)
- **Aesthetic:** Precision Magnetic Metrology Instrument (Dark Obsidian Navy + Luminous Cyan/Electric Blue).
- **Surface Hierarchy:**
  - Window Canvas: `#060B16`
  - Navigation Rail: `#081020`
  - Header Strip: `#0A1326`
  - Instrument Cards (`GlassCard`): `#0D182E` with `#1A2B4B` 1 px hairline border and top inner sheen `#223861`
  - Recessed Plot Wells: `#070E1C`
- **Accents & Semantic Coding:**
  - Primary Telemetry / Active Focus: `#22D3EE` (Cyan)
  - Control / Secondary Action: `#3B82F6` (Electric Blue)
  - Healthy / Locked / Streaming: `#10B981` (Teal)
  - Warning / Calibration / Peak: `#F59E0B` (Amber)
  - Recording / Fault: `#F43F5E` (Coral)
- **Channel Trace Colors:** `Bx = #38BDF8`, `By = #34D399`, `Bz = #A78BFA`, `|B| = #FBBF24`.
- **Typography:** `Segoe UI` for structural hierarchy paired with `Consolas` tabular numbers for jitter-free live readouts.

## 2. Modular Software Architecture
- **`comm/` (`base_source.py`, `simulated_source.py`, `usb_serial_source.py`):**
  - Clean `SensorDataSource` abstraction. Defaults to `SimulatedSensorSource` (3D magnetic dipole + Earth field + AC harmonic + MMC5983MA 0.4 mG noise) and switches cleanly to `UsbSerialSource` (COBS + CRC-16 Rev 2.0 / Rev 1.0) without touching UI or DSP code.
- **`acquisition/` (`frame.py`, `ring_buffer.py`, `acquisition_controller.py`):**
  - Pre-allocated NumPy circular buffers (`MultiChannelRingBuffer`), calibration hook, frame-rate metrology, and 30 Hz throttled UI tick (`ui_refresh_tick`).
- **`processing/` (`calibration.py`, `spectrum.py`, `spatial_field.py`):**
  - Pure NumPy/SciPy algorithms: zero-tare offset matrix, Hann-windowed `rfft` + SNR estimator, and 20 mm cross-array bicubic `scipy.ndimage.zoom` + gradient $\nabla|\mathbf{B}|$.
- **`visualization/` (`pyqtgraph_item.py`, `waveform_plot_item.py`, `heatmap_plot_item.py`, `spectrum_plot_item.py`):**
  - Custom `QQuickPaintedItem` bridge rendering offscreen `pg.PlotWidget` instances with full mouse pan, scroll zoom, double-click auto-range, and live hover crosshair telemetry inside QML cards.
- **`viewmodels/` (`dashboard_vm.py`, `navigation_vm.py`):**
  - Reactive Qt `Property` / `Slot` binding layer separating Python state from QML declaratives.
- **`storage/` (`session_recorder.py`):**
  - Asynchronous background thread logging all 15 magnetic channels, temperatures, and timestamps to CSV.
