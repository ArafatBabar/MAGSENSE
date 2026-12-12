# MagSense Studio — Architecture & `SensorPacketV2` Protocol Specification

## 1. End-to-End Pipeline

```text
STM32G431CB Bootloader (0x08000000..0x08007FFF, WRP-protected, RDP Level 0)
   └── Verifies Page 17 AppHeader (SHA-256 + optional Ed25519 signature) -> jumps to 0x08008A00

STM32G431CB Application Firmware (firmware/rev2_megnito)
   ├── SPI1 @ 5 MHz -> 5× MMC5983MA (S0..S4 cross array, 18-bit raw -> µT)
   ├── FDCAN1 (CAN motor safety bounds validation)
   ├── SensorPacketV2 (82 bytes, packed little-endian, CRC-16/CCITT-FALSE)
   └── COBS encoding + 0x00 delimiter over USB FS CDC

Host Transport Abstraction (magsense::hal::IDataSource)
   ├── UsbDataSource (Desktop): Qt6::SerialPort Virtual COM
   ├── UsbDataSource (Android): AndroidUsbHost JNI <-> MagSenseUsbBridge.java (UsbManager CDC-ACM)
   └── SimulationDataSource: Deterministic seeded 5-sensor physics + far-field dipole + background model

C++20 Processing Core (magsense::core, Eigen 3.4)
   ├── RingBuffer (lock-protected fixed-capacity frame history, zero unbounded growth)
   ├── Calibration (zero-bias tare, temporal oversampling 1x/4x/8x/16x, array gain equalization, 2D spin cal)
   ├── 2D Camera (Hybrid RBF + bivariate interpolation, dynamic 60..440 mm FOV zoom, asinh log contrast)
   └── 3D LiDAR (VarPro + Levenberg-Marquardt dipole solver + Kalman filter + 300×300×240 mm Biot-Savart cloud)

Qt 6 QML Terminal UI (5-Tab Desktop & Android Landscape/Portrait)
   └── [1] home | [2] cam2d | [3] lidar3d | [4] stream | [5] cfg
```

---

## 2. `SensorPacketV2` Binary Wire Format (82 Bytes)

Defined identically in [`firmware/rev2_megnito/include/protocol/Packet.h`](../firmware/rev2_megnito/include/protocol/Packet.h) and [`software/magsense_studio_cpp/src/core/ProtocolV2.hpp`](../software/magsense_studio_cpp/src/core/ProtocolV2.hpp):

| Byte Offset | Size | Field | Type | Description |
|---:|---:|---|---|---|
| `0` | 1 | `magic` | `uint8_t` | Fixed magic byte `0xA5` |
| `1` | 1 | `version` | `uint8_t` | Protocol version `0x02` |
| `2` | 2 | `seq` | `uint16_t` | Wrapping packet sequence counter |
| `4` | 4 | `timestampUs` | `uint32_t` | Microseconds since MCU boot (unwrapped to 64-bit on host) |
| `8` | 4 | `temperatureC` | `float` | Primary board/sensor temperature (°C) |
| `12` | 4 | `mcuTempC` | `float` | STM32G431 internal die temperature (°C) |
| `16` | 20 | `magX[5]` | `float[5]` | $B_x$ (µT) for `[S0 Center, S1 Bottom, S2 Top, S3 Right, S4 Left]` |
| `36` | 20 | `magY[5]` | `float[5]` | $B_y$ (µT) for `[S0..S4]` |
| `56` | 20 | `magZ[5]` | `float[5]` | $B_z$ (µT) for `[S0..S4]` |
| `76` | 1 | `activeSensorsBitmask` | `uint8_t` | Bits `0..4` indicate live online status of `S0..S4` (`0x1F` = all 5 online) |
| `77` | 1 | `hwFlags` | `uint8_t` | Bit0: TMP112, Bit1: Btn `PB10`, Bit2: CAN, Bit3: Continuous, Bit4: Auto-SR, Bits[7:5]: `TempSource` |
| `78` | 2 | `sampleRateHz` | `uint16_t` | Active MCU streaming rate (`Hz`) |
| `80` | 2 | `crc16` | `uint16_t` | CRC-16/CCITT-FALSE over bytes `[0..79]` |

- **Framing:** Consistent Overhead Byte Stuffing (**COBS**) + `0x00` packet delimiter (`<= 85` bytes on wire per frame).

### Host-to-Device Commands (`firmware/rev2_megnito`)

| Command | Action |
|---|---|
| `S` | Start continuous binary `SensorPacketV2` COBS streaming |
| `P` | Pause binary streaming |
| `1` .. `5` | Select sample rate presets (`50`, `100`, `200`, `500`, `1000` Hz) |
| `Z` | Trigger MMC5983MA on-chip SET/RESET **degauss pulse** across all online sensors |
| `I` | Request human-readable ASCII hardware diagnostics dump (`'P'` → `'I'`) |
| `#BOOTLD` | Hand off from application firmware over USB CDC into the Bootloader (`0x08000000`) |

*(See [`BOOTLOADER_SECURITY.md`](BOOTLOADER_SECURITY.md) for the USB CDC bootloader frame protocol and Flash layout.)*

---

## 3. Spatial Reconstruction & Far-Field Tracking

- **Sensor Coordinates (`40 × 40 mm` Cross Geometry):**
  - `S0 Center`: `(0, 0) mm`
  - `S1 Bottom`: `(0, -20) mm`
  - `S2 Top`: `(0, +20) mm`
  - `S3 Right`: `(+20, 0) mm`
  - `S4 Left`: `(-20, 0) mm`
- **2D Camera Provenance & Wide-FOV Optics (`[2] cam2d`):**
  - Clicking anywhere on the 2D canvas returns field magnitude, gradient ($|\nabla B|$ in µT/mm), and provenance: `DIRECT`, `INTERP_HULL` (inside the `20 mm` diamond hull), or `EXTRAPOLATED`.
  - Scroll/wheel or preset chips dynamically expand the 2D imaging span from `60 mm` (near-field inspection) out to `440 mm` (`±220 mm` far-field view), with an optional inverse-hyperbolic-sine (`asinh`) contrast curve so faint far-field anomalies remain clearly visible without clipping strong near-field poles.
- **3D Far-Field Dipole Tracker & Volumetric Cloud (`[3] lidar3d`):**
  - Combines a Variable-Projection + Levenberg-Marquardt 5-point magnetic dipole solver with a constant-velocity Kalman filter (`trackState`) and multi-sample temporal oversampling (`1x..16x`) + per-channel gain equalization (`eq_arr`), rendering `2,560` (`16×16×10`) to `4,800` (`20×20×12`) voxels across a `300 × 300 × 240 mm` workspace alongside a live tracked trajectory trail.
  - Five coplanar ($z = 0$) stationary sensors cannot physically tomography-scan an arbitrary 3D volume directly; `[3] lidar3d` explicitly surfaces solver $R^2$, residual (µT), and confidence as a **dipole model estimate**.

---

## 4. Desktop vs Android Feature Parity

| Capability | Windows Desktop (`magsense_studio.exe`) | Android (`org.magsense.studio`) | Notes |
|---|---|---|---|
| **Orientation** | Resizable Window / Fullscreen | Locked `sensorLandscape` | Ergonomic landscape console on phones |
| **USB Hardware Streaming** | `Qt6::SerialPort` (`COM*`) | Java `UsbManager` JNI CDC-ACM (`/dev/bus/usb/*`) | Full `SensorPacketV2` COBS + CRC-16, degauss `'Z'`, diag `'I'` |
| **Sampling & Refresh Control** | `50 / 100 / 200 / 400 / 500 / 1000 Hz`, `20..60 FPS` | `50 / 100 / 200 / 500 / 1000 Hz`, `20..60 FPS` | Live in `[5] cfg` |
| **2D Magnetic Camera** | Dual `|B|` + `Bz`, `60..440 mm` zoom FOV, `log` contrast, `osamp`, `eq_arr`, X-transect + trace | Dual `|B|` + `Bz`, vectors/iso/hull, tap probe | Compact mobile layout keeps dual maps maximized |
| **3D LiDAR Dipole Cloud** | `300×300×240 mm` cloud (`2,560`/`4,800` pts), VarPro+LM+Kalman trail, Z-decay curve | Single-finger orbit, **2-finger pinch zoom**, `|B|/Bx/By/Bz`, presets | Core solver runs identically via C++20 `magsense_core` |
| **Data Stream & CSV Logging** | Live 5-ch canvas oscilloscope + table + CSV export | Live 5-channel packet matrix + start/pause/stop/zero + CSV export | Shared `SessionRecorder` backend |
| **Config, Alignment & Cal** | Port/rate/UI FPS/3-way axis/mode/`spin_cal`/`eq_arr`/TTY console | Port/rate/UI FPS/3-way axis/mode/`spin_cal`/overlay TTY console + Sim | Identical HAL state machine |
