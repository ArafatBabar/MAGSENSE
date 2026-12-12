# Megnito Rev 2.0 — Onboard LED & Button Hardware Reference

## 1. Verified Hardware Wiring (`BoardConfig.h` / `StatusLed.h`)

| RefDes | Type | MCU Pin | Polarity / Driver | Series R | Function |
|---|---|---|---|---|---|
| **D1** | 0402 LED | None (`+3.3V` rail) | Always ON | `R14` (330 Ω) | `+3.3V` regulated power indicator |
| **D2 (`LED1`)** | 0402 LED | **`PB3`** (Pin 40, `/LED1`) | **Active-HIGH** push-pull (`HIGH` = ON) | `R15` (330 Ω) | Boot, firmware heartbeat, fatal error flash |
| **D3 (`LED2`)** | 0402 LED | **`PB4`** (Pin 41, `/LED2`) | **Active-HIGH** push-pull (`HIGH` = ON) | `R16` (330 Ω) | USB CDC link, TX activity, pause/reconnect/fault patterns |
| **D4 (`XL-2020RGBC-WS2812B`)** | Addressable RGB | **`PB1`** (Pin 17, `/LED_SIG`) | **`DWT->CYCCNT` atomic bit-bang** @ `170 MHz` (`GRB`, `30 µs` burst, `≥ 320 µs` latch) | `R19` (470 Ω) | Rich operating-state & bootloader color indicator |
| **S1 (`PTS815`)** | Tactile Switch | **`PB10`** (Pin 22) | **Active-LOW** with `10 kΩ` pull-up (`LOW` = pressed) | Pull-up | Bootloader hold / DevMode toggle / app control |

### Pin Notes & Hardware Errata
- **Peripheral Isolation:** `PB1`, `PB3`, `PB4`, and `PB10` have zero conflict with `SPI1` (`PA5/PA6/PA7`), `MMC5983MA` CS lines (`PA0..PA4`), `USB FS` (`PA11/PA12`), `SWD` (`PA13/PA14`), `I2C1` (`PA15/PB7`), `I2C3` (`PA8/PB5`), `SPI2` (`PB11..PB15`), or `FDCAN1` (`PB6/PB8/PB9`). `PB0` (Pin 16) routes to test point `TP9`; `PB2` (Pin 18) routes to `I2C3_ALERT`.
- **D4 Logic-High Margin:** XINGLIGHT `XL-2020RGBC-WS2812B` specifies `VIH(min) = 0.7 × VDD` (~`3.5 V` on a `5 V` rail), while STM32G431 `PB1` outputs `3.3 V` push-pull directly through `R19` (`470 Ω`). On units populated with `5 V` LED rails without a level shifter, D4 color stability depends on board VDD margin; D2 (`PB3`) and D3 (`PB4`) are direct `3.3 V` indicators that always operate cleanly. Rev 2.1 hardware should include a `3.3 V -> 5 V` CMOS buffer (`SN74AHCT1G125`).
- **D4 Timing (`StatusLed.cpp`):** Matched to `XL-2020RGBC-WS2812B` timing at `170 MHz` (`Tin0h ≈ 247 ns`, `T0L ≈ 1000 ns`, `Tin1h ≈ 847 ns`, `T1L ≈ 400 ns`, `800 kHz` bit clock) with dirty-checked RGB updates and a `500 ms` self-refresh.

---

## 2. Firmware Diagnostic State Table (Highest → Lowest Priority)

| Priority | State | Trigger Condition | D2 (`LED1` / `PB3`) | D3 (`LED2` / `PB4`) | D4 (`WS2812B` / `PB1`) |
|---:|---|---|---|---|---|
| **12** | `FATAL_ERROR` | `sensorsOnline == 0` or init failure | Rapid flash (`100 ms` ON/OFF) | OFF | **Red flashing** (`125 ms`) |
| **11** | `COMMUNICATION_ERROR` | USB CDC short-write / link TX stall | `1 Hz` heartbeat (`500 ms`) | Double-flash burst | **Red solid** |
| **10** | `SENSOR_WARNING` | `1..4` sensors detected or `activeMask != 0x1F` | `1 Hz` heartbeat (`500 ms`) | Activity blink | **Amber solid** |
| **9** | `DEGAUSS` | Active SET/RESET pulse (`'Z'`) + `220 ms` hold | `1 Hz` heartbeat (`500 ms`) | Hold OFF | **White short pulse** |
| **8** | `RECONNECTING` | USB lost after active session | `1 Hz` heartbeat (`500 ms`) | Fast blink (`4 Hz`) | **Amber pulsing** |
| **7** | `PAUSED` | Host paused stream (`'P'`) | `1 Hz` heartbeat (`500 ms`) | `100 ms` blip / `1.5 s` | **Blue steady** |
| **6** | `STREAMING` | USB + `5/5` sensors + actively streaming | `1 Hz` heartbeat (`500 ms`) | TX activity toggle | **Green bright** |
| **5** | `READY` | USB connected + `5/5` sensors OK, idle | `1 Hz` heartbeat (`500 ms`) | Solid ON | **Green dim** |
| **4** | `SENSOR_CHECK` | Probing `S0..S4` product IDs (`0x30`) on `SPI1` | Alternating `100 ms` flash | Inverted `100 ms` flash | **Cyan** |
| **3** | `USB_CONNECTED` | USB CDC active before ready | `1 Hz` heartbeat (`500 ms`) | Solid ON | **Cyan** |
| **2** | `READY_DISCONNECTED` | `5/5` sensors OK, no USB host | `1 Hz` heartbeat (`500 ms`) | OFF | **Amber dim** |
| **1** | `INITIALIZING` | Configuring STM32 clocks, SPI, I2C, FDCAN1 | Solid ON | OFF | **Blue** |
| **0** | `BOOT` | Reset entry before peripherals ready | Solid ON | OFF | **Blue dim** |

See [BOOTLOADER_SECURITY.md](./BOOTLOADER_SECURITY.md) for bootloader `S1` (`PB10`) hold gestures and DFU/CDC flash LED cadence.
