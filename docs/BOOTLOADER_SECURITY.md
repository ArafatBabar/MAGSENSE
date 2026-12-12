# MagSense / Megnito Rev 2.0 — Open-Source Bootloader & Security Architecture

This document defines the firmware security, flash partitioning, USB CDC update protocol, CAN motor-control safety gatekeeper, and open-source recovery procedures for **MagSense (`STM32G431CBT6`)**.

---

## 1. Design Principles (Open-Source First)

1. **Readout Protection `RDP Level 0` by Default (`0xAA`)**
   - Flash readout and SWD debugging (`ST-LINK` / `J-Link`) remain open so users and contributors can inspect, dump, debug, and modify firmware freely.
   - Neither the bootloader nor the application ever raises RDP above Level 0.

2. **Hardware Write-Protected Bootloader (`WRP1AR`) + Open Recovery**
   - The bootloader (`firmware_v2_bootloader/`) resides in **Pages 0–15 (`0x08000000–0x08007FFF`, 32 KB)** and is isolated from the main application.
   - Write Protection (`WRP1AR`, start page `0`, end page `15`) prevents accidental overwrites of the bootloader by application bugs or corrupted updates.
   - Because `RDP = Level 0`, clearing WRP over SWD **never triggers a mass erase** and can be undone cleanly at any time (see Section 5).

3. **SHA-256 Integrity Verification**
   - `AppHeaderV1` stores the **SHA-256** digest of the raw application image.
   - The bootloader re-hashes the actual written Flash bytes (`0x08008A00..0x08008A00 + imageSize`) after flashing AND at every cold boot.
   - Note: SHA-256 verifies **data integrity** (detecting corrupted uploads or Flash bit-rot), not signer authenticity.

4. **Optional Ed25519 Signatures & Explicit Development Mode**
   - Official MagSense releases are signed using **RFC 8032 Ed25519** over the metadata + SHA-256 digest (`AppHeaderV1[0..63]`).
   - By default (`DEVMODE = 0`), the bootloader rejects unsigned or third-party signed uploads **before erasing the currently installed working firmware**.
   - Developers wishing to run custom/self-compiled firmware can either:
     - **Option A (Hardware-Confirmed DevMode):** Hold tactile button **`S1 (PB10)`** LOW for **5 seconds** while in Bootloader mode (or hold `S1` while running `python tools/magsense_fw_tool.py devmode --enable 1`). Unsigned builds still undergo target-ID, bounds, vector-table, and full SHA-256 verification.
     - **Option B (Custom Signing Key):** Replace `firmware_v2_bootloader/include/boot_pubkey.h` with your own Ed25519 public key and reflash the bootloader over SWD.

5. **Non-Bricking Atomic Updates & Boundary Validation**
   - Before erasing Flash, the bootloader verifies target MCU (`DBGMCU_IDCODE == 0x0468`), board ID (`0x0200`), load address (`0x08008A00`), size bounds (`256 .. 93,696 B`), and header CRC-32.
   - **Commit ordering:** The commit trailer on **Page 63 (`0x0801F800`)** is erased **before** the application slot is modified, and written **last** only after vector-table checks, full Flash SHA-256 verification, and signature/DevMode policy pass.
   - Power loss or USB disconnect at any point leaves the bootloader intact (`WRP1AR`) and boots cleanly into USB CDC recovery mode.

6. **USB CDC Isolation (No Passwords on Sensor Streaming)**
   - Normal magnetometer telemetry (`SensorPacketV2` over USB CDC) requires **zero passwords or authentication** and never touches Flash.
   - Firmware updates are accepted **only inside the separate Bootloader**, entered by:
     - Holding tactile button **`S1 (PB10)`** at reset, OR
     - Sending `"#BOOTLD\n"` when sensor streaming is paused, OR
     - Holding button `S1` for **3 seconds** while paused, OR
     - Falling back automatically when no valid committed app exists.

7. **CAN Communication Validation & Motor-Control Safety (`FdcanBus` + `CanMotorSafety`)**
   - Incoming FDCAN1 frames (`500 kbps`) pass hardware Standard ID filtering (`0x301` only, Classic Data Frame, `DLC == 8`), header magic (`0x5A`), CRC-8/SMBUS polynomial `0x07`, plausibility bounds, safe clamping (`±300.0 deg/s`, `±1500 mNm`, `3000 mA`), slew-rate step limiting, **500 ms watchdog auto-disable**, and latched **`EStop`** (cleared only by explicit `Disable(0)`).

---

## 2. STM32G431CB Flash Partition Map (128 KB, 64 × 2 KB Pages)

| Region | Flash Address | Pages | Size | Protection |
|---|---|---|---|---|
| **Bootloader** | `0x08000000 – 0x08007FFF` | `0 – 15` | `32 KB` | Hardware `WRP1AR` (`0..15`) |
| **BootConfigV1** | `0x08008000 – 0x080087FF` | `16` | `2 KB` | CRC-32 protected (`DEVMODE`) |
| **AppHeaderV1** | `0x08008800 – 0x080089FF` | `17` (head) | `512 B` | CRC-32 + SHA-256 + Ed25519 |
| **Application Slot** | `0x08008A00 – 0x0801F7FF` | `17 – 62` | `91.5 KB` | `VTOR = 0x08008A00` (`512B` aligned) |
| **AppCommitTrailerV1** | `0x0801F800 – 0x0801FFFF` | `63` | `2 KB` | Erased first, written LAST |

---

## 3. Building & Flashing

### Build Bootloader + Application
```powershell
# 1. Build Bootloader (ST-LINK or J-Link)
pio run -d firmware_v2_bootloader -e megnito_boot_jlink

# 2. Build Application (linked for bootloader slot @ 0x08008A00)
pio run -d firmware_v2 -e megnito_rev2_app
```

### Package & Flash Over USB CDC
```powershell
# Signed package (official/maintainer key)
python tools/magsense_fw_tool.py pack firmware_v2\.pio\build\megnito_rev2_app\firmware.bin --key tools/keys/magsense_release_dev_key.pem --out release.msfw

# Or unsigned custom developer package (requires DEVMODE=1 on board)
python tools/magsense_fw_tool.py pack firmware_v2\.pio\build\megnito_rev2_app\firmware.bin --out dev_custom.msfw

# Upload safely over USB CDC
python tools/magsense_fw_tool.py flash release.msfw
```

---

## 4. Enabling Developer Mode (Unsigned Custom Builds)

1. Enter bootloader mode (hold **`S1 / PB10`** during reset, OR run `python tools/magsense_fw_tool.py info` which hands off automatically from app).
2. Hold **`S1 / PB10`** for **5 seconds** (LED flashes Amber) **or** hold `S1` while running:
   ```powershell
   python tools/magsense_fw_tool.py devmode --enable 1
   ```
3. To re-enable strict signature enforcement:
   ```powershell
   python tools/magsense_fw_tool.py devmode --enable 0
   ```

---

## 5. Bootloader WRP Recovery Procedure (SWD)

If you need to update or replace the bootloader itself over **ST-LINK** or **J-Link**:

1. **Ensure `RDP = Level 0` (`0xAA`)** (default — never touch RDP).
2. **Clear `WRP1AR`** via SWD (sets start page > end page so Area A write-protection turns OFF without erasing Flash):
   - **Using STM32CubeProgrammer CLI:**
     ```powershell
     STM32_Programmer_CLI -c port=SWD -ob WRP1A_STRT=0x7F WRP1A_END=0x0
     ```
   - **Using OpenOCD + ST-LINK:**
     ```powershell
     openocd -f interface/stlink.cfg -f target/stm32g4x.cfg -c "init; reset halt; stm32l4x wrp_write 0 0x7f 0; shutdown"
     ```
   - **Using Segger J-Link Recovery Script:**
     Use `tools/swd_wrp_tool.py --unlock` (writes `FLASH->KEYR`, `FLASH->OPTKEYR`, clears `WRP1AR`, sets `OPTSTRT` + `OBL_LAUNCH`).
3. **Reflash Bootloader:**
   ```powershell
   pio run -d firmware_v2_bootloader -e megnito_boot_stlink -t upload   # or megnito_boot_jlink
   ```
4. **Re-enable Bootloader WRP (`Pages 0–15`):**
   ```powershell
   python tools/magsense_fw_tool.py lock-wrp
   ```
