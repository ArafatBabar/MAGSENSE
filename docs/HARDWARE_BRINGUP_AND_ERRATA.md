# MagSense Rev 1 -> Rev 2.0 Hardware Evolution, Pinout & Bring-Up Notes

## 1. Revision Comparison

| Feature | Rev 1.0 Prototype (`firmware/rev1_prototype`) | Rev 2.0 (`REV 1.2` Production PCB) |
|---|---|---|
| **MCU** | External host / jumper breakout | Onboard **STM32G431CBT6** (LQFP-48, 170 MHz Cortex-M4F, 128 KB Flash, 32 KB SRAM) |
| **Sensors** | 5× MMC5983MA on SPI + breakout jumper leads | Integrated 5× MMC5983MA cross array (`20 mm` arm pitch, bottom side) |
| **SPI Speed** | `~100 kHz` (long flying leads) | **`5.0 MHz`** (short PCB traces, 50× faster) |
| **Host Link** | Separate UART/jumper harnesses | **USB-C Full Speed CDC** + **FDCAN1** (`TLT9251VLE`, 120 Ω selectable termination) + **Qwiic I2C1** + **SPI2 expansion** + **SWD debug** |
| **Indicators & UI** | Basic host logs | **D1 (+3.3V)**, **D2 (`PB3`)**, **D3 (`PB4`)**, **D4 `XL-2020RGBC-WS2812B` (`PB1`, `DWT->CYCCNT` @ 170 MHz)**, and **S1 button (`PB10`, active-LOW)** |

---

## 2. STM32G431CB Pin Map (`firmware/rev2_megnito/include/bsp/BoardConfig.h`)

| Subsystem | Function | STM32G431 Pin(s) | Notes |
|---|---|---|---|
| **Sensor Array** | `SPI1` (`SCK / MISO / MOSI`) | `PA5 / PA6 / PA7` | 5 MHz, Mode 0, external 10 kΩ pull-ups on CS |
| **Chip Selects** | `CS1 (S0 Center)` .. `CS5 (S4 Left)` | `PA0, PA1, PA2, PA3, PA4` | `activeSensorsBitmask` Bits `0..4` (`0x1F` = all 5 online) |
| **USB 2.0 FS** | `USB_DM / USB_DP` | `PA11 / PA12` | Native USB CDC Virtual COM Port (`VID 0x0483 / PID 0x5740`) |
| **CAN FD Bus** | `FDCAN1_RX / TX / STB` | `PB8 / PB9 / PB6` | `TLT9251VLEXUMA1` transceiver (`500 kbps` nominal) + `JP1` 120 Ω resistor |
| **Temperature** | `I2C3_SCL / SDA / ALERT` | `PA8 / PB5 / PB2` | `TMP112` @ `0x48` (unpopulated on initial PCB; falls back to MMC5983MA / MCU die temp) |
| **Qwiic Expansion** | `I2C1_SCL / SDA` | `PA15 / PB7` | `400 kHz` expansion header |
| **Expansion SPI** | `SPI2` (`CS1 / CS0 / SCK / MISO / MOSI`) | `PB11..PB15` | General expansion header (`J2`) |
| **Status LEDs** | `D2 (LED1) / D3 (LED2) / D4 RGB` | `PB3 / PB4 / PB1` | `PB3/PB4` push-pull `3.3 V`; `PB1` drives `XL-2020RGBC-WS2812B` (`TP9` routes to `PB0`) |
| **User Button** | `S1` Tactile Switch | `PB10` | External `10 kΩ` pull-up, pressed pulls `LOW` (`DevMode` hold at boot / app control) |
| **Debug** | `SWDIO / SWCLK / NRST` | `PA13 / PA14 / NRST` | 5-pin SWD edge pad (`ST-LINK / J-Link`), `RDP Level 0` |

---

## 3. Verified Hardware Bring-Up Errata & Mitigations (Rev 2.0)

1. **Standalone Flash Boot (`PB8 / BOOT0` vs CAN Transceiver `IC8`):**
   - On Rev 2.0, `PB8` (`BOOT0`) shares a net with `IC8` (`TLT9251VLE` `RXD`) while pull-down `R18` is DNP. At power-up, the CAN transceiver drives `RXD` HIGH (`+3.3 V`), which with factory `nSWBOOT0 = 1` causes STM32G431 to boot into System Memory instead of User Flash on standalone USB power.
   - **Firmware & Bootloader Mitigation:** Both bootloader (`firmware/rev2_bootloader`) and main firmware clear `nSWBOOT0` (`OB_BOOT0_FROM_OB`) once so standalone USB-C power-ons always execute User Flash (`0x08000000`) immediately.
2. **D4 (`XL-2020RGBC-WS2812B` on `PB1`) Logic Level Margin:**
   - Firmware drives `PB1` with exact cycle-counted `DWT->CYCCNT` waveforms matched to the `XL-2020RGBC-WS2812B` datasheet (`Tin0h ≈ 247 ns`, `Tin1h ≈ 847 ns`, `800 kHz`, `≥ 320 µs` reset latch). However, `PB1` outputs `3.3 V` push-pull directly through `R19` (`470 Ω`) while the LED `VDD` sits on the `~5 V` USB rail (`VIH(min) = 0.7 × VDD ≈ 3.5 V`). Future hardware revisions should add a `3.3 V -> 5 V` CMOS buffer (`SN74AHCT1G125`).
3. **Sensor Population & Axis Convention:**
   - All five `MMC5983MA` dies on the bottom cross are oriented identically so aligned $(B_x, B_y, B_z)$ vectors match Earth compass heading and North/South polarity directly (`USB-C Left` default preset, configurable in `[5] cfg`).
