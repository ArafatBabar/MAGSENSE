# Changelog

## Rev 2.0 Software, Firmware & KiCad Release (2026-12)

### Added

- **MagSense Studio (`software/magsense_studio_cpp`):** Native C++20 / Qt 6 QML instrument UI for Windows Desktop and Android USB-OTG (`50..1000 Hz`, simulation mode, CSV recording)
- **2D Wide-FOV Magnetic Camera (`[2] cam2d`):** Dual `|B|` (`Inferno`) & signed `Bz` (`CoolWarm`) maps with `60..440 mm` wheel zoom, `asinh` contrast, `1x..16x` oversampling, gain equalization, and provenance tracking
- **3D Far-Field Dipole Tracker (`[3] lidar3d`):** VarPro + Levenberg-Marquardt solver coupled with Kalman tracking across a `300 × 300 × 240 mm` Biot-Savart cloud
- **STM32G431 Firmware (`firmware/rev2_megnito`):** 5 MHz `SPI1`, `SensorPacketV2` COBS + CRC-16 over USB CDC, `nSWBOOT0` flash-boot mitigation, `DWT->CYCCNT` `XL-2020RGBC-WS2812B` driver, and `CanMotorSafety` FDCAN validation
- **Open Secure Bootloader (`firmware/rev2_bootloader` & `tools/`):** `RDP Level 0`, `WRP1AR`-protected 32 KB bootloader, SHA-256 + Ed25519 verification, `S1/PB10` DevMode, `#BOOTLD` CDC flashing, and SWD tooling
- **Portable KiCad 9 Layout (`hardware/rev2_megnito_kicad/`):** Updated 6-layer `50.05 × 50.05 mm` PCB with `${KIPRJMOD}` symbol/footprint tables, 3D STEP models, fabrication Gerbers, and datasheets

---

## Rev.2

### Added

- STM32G431 microcontroller
- Five-sensor MMC5983MA array
- Native USB-C interface
- CAN interface
- Qwiic connector
- WS2812 RGB status LED
- Automatic power-path management

### Improved

- Complete PCB redesign
- 4-layer stack-up
- Power integrity
- Signal integrity
- Manufacturability
