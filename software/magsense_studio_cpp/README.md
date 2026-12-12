# MagSense Studio (Native C++20 / Qt 6 QML)

Modular native application scaffold created on branch `phase1-cpp-qt6`.

## Status
- Directory skeleton initialized alongside `firmware_v2/` and `magsense_app/`.
- Qt-dependent implementation is intentionally paused until the Qt 6 C++ SDK and a compatible MSVC toolchain (MSVC 2022 or matching Qt kit) are installed and verified.

## Module Layout
- `src/core/` — Pure C++20 data structures, lock-friendly ring buffer, `SensorPacketV2` / COBS / CRC-16, and Eigen-backed spatial field interpolation.
- `src/hal/` — `IDataSource` abstraction, deterministic 5-sensor `SimulationDataSource`, and future `UsbDataSource` (`Qt6::SerialPort` / Android USB).
- `src/app/` — Thread-decoupled acquisition controller and Qt ViewModels.
- `src/visualization/` — 2D magnetic camera and interactive 3D field renderers.
- `src/recording/` — Session recording interfaces (CSV / future HDF5).
- `qml/` — Responsive 5-tab bottom-navigation UI (Home, Camera, 3D View, Data, Settings).
- `tests/` — CTest unit & benchmark targets.
