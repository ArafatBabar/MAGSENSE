<div align="center">

<img src="software/magsense_studio_cpp/qml/assets/magsense_logo.png" alt="MagSense Logo" width="76" />

# MagSense

**5-Sensor Magnetic Field Imaging Platform & Cross-Platform Studio**

An open-hardware **STM32G431CB + 5× MMC5983MA** cross-array magnetometer system paired with **MagSense Studio**, a native **C++20 / Qt 6 QML** instrument suite for **Windows Desktop** and **Android USB-OTG**, an open **USB CDC Bootloader**, and **FDCAN** motor safety firmware.

<br/>

![MCU](https://img.shields.io/badge/MCU-STM32G431CBT6%20170MHz-1f242c?style=flat-square&logo=stmicroelectronics&logoColor=white)
![Sensors](https://img.shields.io/badge/Sensors-5%C3%97%20MMC5983MA%20(15--Axis)-262d38?style=flat-square)
![Software](https://img.shields.io/badge/Studio-C%2B%2B20%20%2F%20Qt%206%20QML-2d4a63?style=flat-square&logo=qt&logoColor=white)
![Targets](https://img.shields.io/badge/Targets-Windows%20%7C%20Android%20OTG-1f242c?style=flat-square)
![Bootloader](https://img.shields.io/badge/Bootloader-RDP0%20Open%20%2B%20Ed25519-262d38?style=flat-square)
![License](https://img.shields.io/badge/License-MIT-3b5978?style=flat-square)

<br/>

[Features](#features) &nbsp;·&nbsp; [Architecture](#architecture) &nbsp;·&nbsp; [Hardware](#hardware) &nbsp;·&nbsp; [Studio UI](#magsense-studio-ui) &nbsp;·&nbsp; [Security & CAN](#open-bootloader--can-safety) &nbsp;·&nbsp; [Quick Start](#quick-start) &nbsp;·&nbsp; [Docs](#documentation)

</div>

<br/>

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="docs/media/hardware/05_hw_rev2_pcb_top_full.jpg" alt="MagSense Rev 2.0 Top MCU Side" width="100%" /><br/>
      <sub><b>Rev 2.0 Top</b> — STM32G431CB, USB-C FS, TLT9251VLE CAN FD, Qwiic & SWD</sub>
    </td>
    <td align="center" width="50%">
      <img src="docs/media/hardware/10_hw_rev2_pcb_bottom_5sensor_array.jpg" alt="MagSense Rev 2.0 Bottom 5-Sensor Cross Array" width="100%" /><br/>
      <sub><b>Rev 2.0 Bottom</b> — 5× MMC5983MA 40 × 40 mm symmetrical cross array (20 mm pitch)</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <img src="docs/media/screenshots/12_app_magnetic_camera_2d_1080p.png" alt="MagSense Studio 2D Magnetic Camera" width="100%" /><br/>
      <sub><b>[2] cam2d</b> — Dual Inferno |B| & CoolWarm signed Bz polarity maps (60..440 mm FOV)</sub>
    </td>
    <td align="center" width="50%">
      <img src="docs/media/screenshots/13_app_volumetric_lidar_3d_1080p.png" alt="MagSense Studio 3D Volumetric Dipole & Tracker" width="100%" /><br/>
      <sub><b>[3] lidar3d</b> — 300 × 300 × 240 mm Biot-Savart voxel cloud & Kalman dipole tracker</sub>
    </td>
  </tr>
</table>
</div>

---

## Features

MagSense turns a compact 5-node magnetometer PCB into a spatial magnetic field camera — showing polarity, gradients, and 3D source trajectories in real time without a benchtop scanning stage.

| Subsystem | Capabilities |
|---|---|
| **15-Axis Synchronized Array** | 5× `MMC5983MA` 18-bit AMR sensors (`±800 µT`) in a `40 × 40 mm` cross (`20 mm` arm spacing) sampled over **5 MHz SPI1** with on-chip SET/RESET degauss (`'Z'`). |
| **Deterministic Wire Protocol** | Packed 82-byte `SensorPacketV2` frames protected by **COBS** (`0x00` delimiter) and **CRC-16/CCITT-FALSE** over USB 2.0 FS CDC (`50..1000 Hz`, live rate, drop count & mask `0x00..0x1F`). |
| **2D Magnetic Camera** | Side-by-side `|B|` magnitude (`Inferno`) and signed `Bz` N/S polarity (`CoolWarm`), `60..440 mm` dynamic zoom FOV, `asinh` log contrast, `1x..16x` oversampling, `eq_arr` gain equalization, and cursor provenance (`DIRECT` / `INTERP_HULL` / `EXTRAPOLATED`). |
| **3D Far-Field Dipole Tracker** | Variable-Projection + Levenberg-Marquardt 5-point dipole solver coupled with a constant-velocity **Kalman filter** and `2,560..4,800` Biot-Savart voxels across `300 × 300 × 240 mm`, surfacing live trajectory trail, `R²`, residual, and Z-axis decay profile. |
| **Earth Pole Compass & Cal** | Real-time horizontal Earth magnetic field $B_h$, inclination dip, and azimuth heading, plus `360°` hard-iron `spin_cal` and stationary zero-tare. |
| **Hardware-Free Simulation** | Identical `IDataSource` abstraction lets you run, record, and test every screen without hardware via a deterministic seeded physics engine (`uniform_field`, `localized_src`, `moving_src`, `dipole_field`, `bg_noise`). |
| **Open Secure Bootloader** | Dual-partition Flash (`RDP Level 0` open debugging by default), `WRP1AR`-locked 32 KB USB CDC bootloader, mandatory **SHA-256** integrity + optional **Ed25519** release signatures, and `S1` (`PB10`) hardware DevMode toggle. |
| **Cross-Platform UI** | Single C++20 + Eigen 3.4 + Qt 6 QML codebase compiles for **Windows Desktop** (`Qt6::SerialPort`) and **Android USB-OTG** (`org.magsense.studio.MagSenseUsbBridge` JNI `UsbManager`). |

---

## Architecture

```text
  STM32G431CB Bootloader (0x08000000..0x08007FFF · WRP1AR Protected · RDP Level 0)
     └── Verifies Page 17 AppHeader (SHA-256 + Ed25519 / DevMode) ──▶ Jumps to 0x08008A00
                                                                              │
  STM32G431CB Application (firmware/rev2_megnito) ◀───────────────────────────┘
     ├── SPI1 @ 5 MHz ──▶ 5× MMC5983MA (S0..S4 cross, 18-bit raw -> uT)
     ├── FDCAN1       ──▶ Bounded CAN motor safety parser (CanMotorSafety)
     └── USB FS CDC   ──▶ 82B SensorPacketV2 + CRC-16 + COBS framing
                              │
  Host Abstraction (IDataSource)
     ├── UsbDataSource (Desktop Qt6::SerialPort / Android UsbManager JNI)
     └── SimulationDataSource (Deterministic 5-sensor dipole & ambient model)
                              │
  C++20 Core (magsense_core · Eigen 3.4)
     ├── Lock-protected RingBuffer + SessionRecorder (CSV export)
     ├── Calibration (tare, spin_cal, 1x..16x oversampling, array equalization)
     ├── SpatialField2D (Hybrid RBF + convex hull + 60..440 mm FOV + asinh log)
     └── SpatialField3D (VarPro + LM dipole fit + Kalman tracker + voxel grid)
                              │
  Qt 6 QML Terminal Suite ([1] home · [2] cam2d · [3] lidar3d · [4] stream · [5] cfg)
```

---

## Hardware

<div align="center">
<table>
  <tr>
    <td align="center" width="25%">
      <img src="docs/media/hardware/03_hw_rev1_green_prototype_wired.jpg" alt="Rev 1 Prototype" width="100%" /><br/>
      <sub>Rev 1.0 Breakout</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/media/hardware/01_cad_rev2_top_mcu_side.png" alt="Rev 2 CAD Top" width="100%" /><br/>
      <sub>Rev 2.0 CAD Top</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/media/hardware/02_cad_rev2_bottom_5sensor_cross_array.png" alt="Rev 2 CAD Bottom" width="100%" /><br/>
      <sub>Rev 2.0 CAD Array</sub>
    </td>
    <td align="center" width="25%">
      <img src="docs/media/hardware/08_hw_rev2_pcb_macro_stm32g4_led.jpg" alt="Rev 2 Macro" width="100%" /><br/>
      <sub>STM32G431 & LEDs</sub>
    </td>
  </tr>
</table>
</div>

| Component / Bus | Specification & MCU Assignment |
|---|---|
| **MCU** | STMicroelectronics `STM32G431CBT6` (ARM Cortex-M4F @ `170 MHz`, `128 KB` Flash, `32 KB` SRAM) |
| **Magnetometers** | 5× `MMC5983MA` on `SPI1` (`PA5/PA6/PA7` @ `5 MHz`), chip selects `PA0..PA4` (`S0 Center` .. `S4 Left`) |
| **Geometry** | `S0=(0,0)`, `S1=(0,-20)`, `S2=(0,+20)`, `S3=(+20,0)`, `S4=(-20,0)` mm; identical die orientation across array |
| **Host Interface** | USB 2.0 FS CDC (`PA11/PA12`, `VID 0x0483 / PID 0x5740`) for Windows & Android USB-OTG |
| **Expansion Buses** | `FDCAN1` (`TLT9251VLE`, `PB8/PB9/PB6` + `120 Ω` jumper), `I2C1 Qwiic` (`PA15/PB7`), `SPI2` (`PB11..PB15`), `SWD` (`PA13/PA14/NRST`) |
| **Indicators & Input** | `D1` `3.3 V` power, `D2/D3` (`PB3/PB4`) status LEDs, `D4` `XL-2020RGBC-WS2812B` (`PB1`, DWT `800 kHz`), `S1` tactile switch (`PB10`, active-LOW) |

> **Open KiCad Hardware:** Full **KiCad 9** schematic, 6-layer `50.05 × 50.05 mm` PCB layout, portable custom libraries/3D STEP models, and ready-to-order Gerbers live in [`hardware/rev2_megnito_kicad/`](hardware/rev2_megnito_kicad/kicad_project/Megnito.kicad_pro). See [`hardware/README.md`](hardware/README.md), [`docs/HARDWARE_BRINGUP_AND_ERRATA.md`](docs/HARDWARE_BRINGUP_AND_ERRATA.md), and [`docs/ONBOARD_LED_REFERENCE.md`](docs/ONBOARD_LED_REFERENCE.md).

---

## MagSense Studio UI

The interface adapts from `1920×1080` desktop workstations down to `880×400` Android phones in locked `sensorLandscape` over USB-OTG using a unified bottom navigation rail.

<details open>
<summary><b>Desktop Console Views — Home, Stream & Config (1920×1080)</b></summary>
<br/>
<table>
  <tr>
    <td align="center" width="33%">
      <img src="docs/media/screenshots/11_app_home_topology_1080p.png" alt="Home View" width="100%" /><br/>
      <sub><b>[1] home</b> — Cross topology, 5-node readout, peak stats, bus diagnostics & TTY console</sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/media/screenshots/14_app_oscilloscope_stream_1080p.png" alt="Stream View" width="100%" /><br/>
      <sub><b>[4] stream</b> — Multi-channel oscilloscope trace, ring buffer table & CSV recording</sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/media/screenshots/15_app_hardware_config_1080p.png" alt="Config View" width="100%" /><br/>
      <sub><b>[5] cfg</b> — Rate (<code>50..1000 Hz</code>), UI FPS, USB diagnostics <code>'I'</code>, degauss <code>'Z'</code> & calibration</sub>
    </td>
  </tr>
</table>
</details>

<details open>
<summary><b>Android USB-OTG Landscape Views (880×400 Profile)</b></summary>
<br/>
<table>
  <tr>
    <td align="center" width="50%">
      <img src="docs/media/screenshots/16_app_mobile_android_landscape_cam2d.png" alt="Android Landscape 2D Camera" width="100%" /><br/>
      <sub><b>Android [2] cam2d</b> — Direct <code>UsbManager</code> bulk CDC streaming with dual heatmaps</sub>
    </td>
    <td align="center" width="50%">
      <img src="docs/media/screenshots/17_app_mobile_android_landscape_lidar3d.png" alt="Android Landscape 3D LiDAR" width="100%" /><br/>
      <sub><b>Android [3] lidar3d</b> — Single-finger orbit & 2-finger pinch zoom over USB-OTG</sub>
    </td>
  </tr>
</table>
</details>

---

## Open Bootloader & CAN Safety

MagSense keeps hardware inspection and community hacking open while protecting against corrupt uploads and unsafe bus commands:

- **Open Debugging (`RDP Level 0`):** SWD (`SWDIO/SWCLK/NRST`) stays permanently unlocked so contributors can inspect, attach debuggers, and flash via `ST-LINK` or `J-Link`.
- **Protected Bootloader (`WRP1AR`):** A 32 KB USB CDC bootloader occupies `0x08000000..0x08007FFF` and is write-protected against accidental overwrites, with documented SWD unlock/recovery in [`tools/swd_wrp_tool.py`](tools/swd_wrp_tool.py).
- **Mandatory Integrity + Optional Signatures:** Every OTA upload checks bounds, target chip (`STM32G431CB`), size, readback **SHA-256**, and **Ed25519** signatures (official public key at [`tools/keys/magsense_official_pub.pem`](tools/keys/magsense_official_pub.pem)). Holding `S1` (`PB10`) at reset toggles **DevMode** so users can flash unsigned/custom builds freely without restriction.
- **CDC & CAN Isolation:** Bootloader DFU mode (`#BOOTLD`) stays isolated from live `SensorPacketV2` telemetry, and `CanMotorSafety` enforces bounded position, velocity, current, DLC, and CRC-8 watchdog limits on incoming `FDCAN1` frames.

> Full specification and SWD recovery guide: [`docs/BOOTLOADER_SECURITY.md`](docs/BOOTLOADER_SECURITY.md)

---

## Applications

- **BLDC / PMSM Rotor Diagnostics:** Map alternating North/South pole balance (`CoolWarm Bz`), air-gap irregularities, and winding flux non-invasively.
- **PCB Rail & Current Tracing:** Localize high-current copper traces, inductors, and shorted power rails above live hardware.
- **Non-Destructive Testing (NDT):** Detect subsurface ferromagnetic fasteners, weld seams, and enclosure-hidden parts.
- **Solenoid, Actuator & Magnet Characterization:** Measure dipole moment, Z-axis inverse-cube decay curves, and pull envelopes.
- **Robotics & Contactless 3D Tracking:** Real-time far-field 3D magnet pose tracking smoothed by the Kalman dipole pipeline.

---

## Quick Start

> **No hardware required to explore:** Build MagSense Studio and click `[sim]` on the top bar or Home screen to test all scenarios (`uniform_field`, `localized_src`, `moving_src`, `dipole_field`, `bg_noise`) immediately.

### 1. Build & Test Native Studio (`Windows Desktop` — C++20 & Qt 6.5+)

Prerequisites: `CMake >= 3.24`, **MSVC 2022** (or GCC/Clang), **Qt 6** (`Core`, `Gui`, `Qml`, `Quick`, `QuickControls2`, `SerialPort`, `Test`). Eigen `3.4.0` is fetched automatically via CMake `FetchContent`.

```powershell
cd software/magsense_studio_cpp
cmake -S . -B build -DCMAKE_PREFIX_PATH="C:/Qt/6.x.x/msvc2022_64" -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
.\build\magsense_studio.exe
```

<details>
<summary><b>2. Build & Flash Bootloader + Application Firmware (STM32G431CBT6)</b></summary>

Prerequisites: [PlatformIO CLI](https://platformio.org/), Python `3.10+` (`cryptography`, `intelhex`, `pyserial`), and an `ST-LINK` / `J-Link` probe wired to `SWDIO/SWCLK/NRST/GND/3V3` for initial bootloader programming.

```bash
# Build 32 KB Bootloader (0x08000000) and Offset Application (0x08008A00)
cd firmware/rev2_bootloader && pio run -e megnito_boot_jlink
cd ../rev2_megnito && pio run -e megnito_rev2_app

# Pack an unsigned development image (enable DevMode by holding S1/PB10 during reset)
python tools/magsense_fw_tool.py pack \
  --bin firmware/rev2_megnito/.pio/build/megnito_rev2_app/firmware.bin \
  --out firmware_dev.msfw --version 2.0.0 --dev-unsigned

# Flash over USB CDC (#BOOTLD automatic handoff into bootloader)
python tools/magsense_fw_tool.py flash-usb --msfw firmware_dev.msfw
```

To create a merged factory `.hex` or manage bootloader `WRP1AR` write protection over SWD, see [`tools/magsense_fw_tool.py`](tools/magsense_fw_tool.py), [`tools/swd_wrp_tool.py`](tools/swd_wrp_tool.py), and [`docs/BOOTLOADER_SECURITY.md`](docs/BOOTLOADER_SECURITY.md).

</details>

<details>
<summary><b>3. Build Android APK (arm64-v8a USB-OTG)</b></summary>

Prerequisites: Qt 6 Android `android_arm64_v8a` kit + matching host Qt installation, Android SDK, NDK, JDK 21, and Ninja.

```powershell
cd software/magsense_studio_cpp
C:\Qt\6.x.x\android_arm64_v8a\bin\qt-cmake.bat -G Ninja -S . -B build-android-arm64 -DCMAKE_BUILD_TYPE=Release
cmake --build build-android-arm64 --target apk
```

</details>

<details>
<summary><b>4. Cross-Validate C++ Core Algorithms vs Python Reference</b></summary>

```bash
python software/magsense_studio_cpp/tests/cross_validate_py_cpp.py
```

</details>

---

<details>
<summary><b>Repository Structure (Click to expand)</b></summary>

```text
MagSense/
├── README.md
├── LICENSE
├── .gitignore
├── docs/
│   ├── ARCHITECTURE_AND_PROTOCOL.md     # 82B SensorPacketV2, COBS/CRC-16, 2D FOV & 3D Kalman pipeline
│   ├── BOOTLOADER_SECURITY.md           # RDP0, WRP1AR lock, SHA-256 + Ed25519, CAN motor safety
│   ├── HARDWARE_BRINGUP_AND_ERRATA.md   # STM32G431 pinout, nSWBOOT0/PB8 fix & WS2812B level margin
│   ├── ONBOARD_LED_REFERENCE.md         # PB3/PB4/PB1 LED priority states, S1/PB10 & DWT 800 kHz timing
│   └── media/
│       ├── hardware/                    # Rev 1 & Rev 2 CAD renders + PCB macro photos
│       └── screenshots/                 # Desktop 1080p + Android 880x400 screenshots
├── hardware/
│   ├── README.md                      # KiCad 9 tinker guide, 6-layer stackup & fab notes
│   ├── datasheets/                    # 10 component datasheets (STM32G431, MMC5983MA, XL-2020RGBC, etc.)
│   └── rev2_megnito_kicad/
│       ├── kicad_project/             # Open Megnito.kicad_pro in KiCad 9 (portable lib tables)
│       ├── libraries/                 # Custom symbols, footprints & 3D STEP models
│       └── manufacturing/             # 6-layer Gerbers, drills & MagSense_Rev2_Gerbers.zip
├── firmware/
│   ├── rev1_prototype/                  # Original Rev 1 prototype PlatformIO firmware
│   ├── rev2_bootloader/                 # Open-source 32 KB STM32G431 USB CDC secure bootloader
│   └── rev2_megnito/                    # Rev 2.0 app firmware (SPI1 + USB CDC + FDCAN1 + DWT RGB)
├── tools/
│   ├── magsense_fw_tool.py              # Pack, sign, merge factory HEX & USB CDC flash (.msfw)
│   ├── swd_wrp_tool.py                  # OpenOCD RDP0/WRP1AR check, lock & recovery tool
│   └── keys/magsense_official_pub.pem   # Official release verification public key
└── software/
    ├── magsense_studio_cpp/             # Native C++20 / Qt 6 QML Studio (Desktop + Android APK)
    │   ├── CMakeLists.txt
    │   ├── CMakePresets.json
    │   ├── qml/                         # Responsive terminal QML UI, theme, components & assets
    │   ├── src/
    │   │   ├── core/                    # ProtocolV2, Calibration, SpatialField, RingBuffer (Eigen 3.4)
    │   │   ├── hal/                     # IDataSource, UsbDataSource, AndroidUsbHost, SimulationDataSource
    │   │   ├── app/                     # StudioController (decoupled acquisition & 20..60 FPS render)
    │   │   ├── recording/               # CSV session logger
    │   │   └── visualization/           # QQuickPaintedItem renderers (2D Camera, 3D Field, Compass)
    │   ├── android/                     # Manifest, Gradle, USB filter & org.magsense.studio bridge
    │   └── tests/                       # CTest algorithm/pipeline suites & Python cross-check validator
    └── magsense_python_reference/       # Original Python reference prototype & test fixtures
```

</details>

---

## Documentation

| Document | Scope |
|---|---|
| [`docs/ARCHITECTURE_AND_PROTOCOL.md`](docs/ARCHITECTURE_AND_PROTOCOL.md) | 82-byte `SensorPacketV2` layout, COBS + CRC-16, ASCII commands, 2D FOV optics & 3D VarPro+LM+Kalman tracker |
| [`docs/BOOTLOADER_SECURITY.md`](docs/BOOTLOADER_SECURITY.md) | Flash memory map (`0x08000000`), `RDP Level 0`, `WRP1AR`, SHA-256 + Ed25519 verification, `S1/PB10` DevMode & CAN safety |
| [`docs/HARDWARE_BRINGUP_AND_ERRATA.md`](docs/HARDWARE_BRINGUP_AND_ERRATA.md) | Rev 1 → Rev 2.0 comparison, STM32G431 pin map, `nSWBOOT0`/`PB8` mitigation & `XL-2020RGBC-WS2812B` notes |
| [`docs/ONBOARD_LED_REFERENCE.md`](docs/ONBOARD_LED_REFERENCE.md) | 13-state `D2/D3/D4` diagnostic table, `PB1` `DWT->CYCCNT` waveform timing & `S1/PB10` wiring |
| [`hardware/README.md`](hardware/README.md) | KiCad 9 hardware guide — opening [`Megnito.kicad_pro`](hardware/rev2_megnito_kicad/kicad_project/Megnito.kicad_pro), bundled libraries & fab Gerbers |
| [`hardware/datasheets/`](hardware/datasheets/) | Complete component PDF reference library (`STM32G431`, `MMC5983MA`, `TLT9251VLE`, `XL-2020RGBC-WS2812B`, etc.) |

---

## License

Released under the [MIT License](LICENSE).
