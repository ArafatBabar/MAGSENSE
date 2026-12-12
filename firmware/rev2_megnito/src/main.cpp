/**
 * @file main.cpp
 * @brief MagSense Rev 2.0 (Megnito PCB) firmware entry point.
 *
 * Target MCU: STM32G431CBT6 (LQFP-48 @ 170 MHz)
 * Hardware:
 *   - 5x MMC5983MA magnetometers on SPI1 (PA5/PA6/PA7, CS = PA0..PA4)
 *   - Native USB 2.0 FS CDC Virtual COM Port on PA11/PA12
 *   - WS2812B RGB LED on PB1 (TIM3_CH4), discrete status LED1/LED2 on PB3/PB4
 *   - FDCAN1 transceiver (TLT9251VLE) on PB8/PA15/PB9, CAN_STB on PB6
 *   - Qwiic I2C1 expansion on PA15 (SCL) / PB7 (SDA)
 *   - SPI2 expansion header on PB11..PB15
 *   - Optional/unpopulated TMP112 on I2C3 (PA8/PB5, ALERT=PB2)
 *   - Tactile button S1 on PB10 (external 10k pull-up, active-LOW)
 *
 * @author MagSense Project
 * @license MIT
 */

#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>

#include "bsp/BoardConfig.h"
#include "bsp/McuTempSensor.h"
#include "drivers/mmc5983ma/MMC5983MA.h"
#include "drivers/tmp112/TMP112.h"
#include "drivers/led/StatusLed.h"
#include "drivers/can/FdcanBus.h"
#include "core/SensorArrayManager.h"
#include "core/StreamingEngine.h"
#include "boot/BootloaderShared.h"

namespace {

using namespace MagSense;

// Explicit STM32 peripheral instances matching Megnito.kicad_sch
TwoWire gTempI2c(Board::TempI2c::kSdaPin, Board::TempI2c::kSclPin);   // I2C3 (PB5, PA8)
TwoWire gQwiicI2c(Board::QwiicI2c::kSdaPin, Board::QwiicI2c::kSclPin); // I2C1 (PB7, PA15)

Drivers::StatusLed gLeds(Board::Ui::kLed1Pin, Board::Ui::kLed2Pin, Board::Ui::kLedRgbPin);
Drivers::FdcanBus  gCanBus(Board::CanBus::kRxPin, Board::CanBus::kTxPin, Board::CanBus::kStbPin);
Bsp::McuTempSensor gMcuTemp;
TMP112             gTmp112(gTempI2c, Board::TempI2c::kAddress);

MMC5983MA::MMC5983MA gSensorCenter(Board::MagSpi::kCsCenter, SPI, Board::MagSpi::kSpiClockHz);
MMC5983MA::MMC5983MA gSensorBottom(Board::MagSpi::kCsBottom, SPI, Board::MagSpi::kSpiClockHz);
MMC5983MA::MMC5983MA gSensorTop   (Board::MagSpi::kCsTop,    SPI, Board::MagSpi::kSpiClockHz);
MMC5983MA::MMC5983MA gSensorRight (Board::MagSpi::kCsRight,  SPI, Board::MagSpi::kSpiClockHz);
MMC5983MA::MMC5983MA gSensorLeft  (Board::MagSpi::kCsLeft,   SPI, Board::MagSpi::kSpiClockHz);

MMC5983MA::MMC5983MA* const kSensorPtrs[Board::MagSpi::kSensorCount] = {
    &gSensorCenter,
    &gSensorBottom,
    &gSensorTop,
    &gSensorRight,
    &gSensorLeft,
};

Core::SensorArrayManager gArrayMgr(kSensorPtrs, &gTmp112, &gMcuTemp);
Core::StreamingEngine    gStreamer(gArrayMgr, gLeds, gCanBus);

bool isUsbDtrActive() {
#if defined(USBCON) && defined(USBD_USE_CDC)
    return Serial.dtr();
#else
    return static_cast<bool>(Serial);
#endif
}

void ensureBootFromFlashOptionBytes() {
#if defined(STM32G4xx)
    // Megnito Rev 2.0 ties PB8 (BOOT0) to IC8 (TLT9251VLE RXD), while pull-down R18 is DNP.
    // TLT9251VLE drives RXD HIGH (+3.3 V) at power-up, so with factory nSWBOOT0=1 the MCU
    // latches BOOT0=1 on standalone POR and enters System Memory instead of User Flash.
    // Clear nSWBOOT0 once (OB_BOOT0_FROM_OB | OB_nBOOT0_SET | OB_BOOT1_SYSTEM) so every
    // power-up boots User Flash (0x08000000) immediately without needing ST-LINK attached.
    const uint32_t optr = FLASH->OPTR;
    const bool swBoot0PinMode = (optr & FLASH_OPTR_nSWBOOT0) != 0U;
    const bool boot0Cleared   = (optr & FLASH_OPTR_nBOOT0) == 0U;
    const bool boot1Cleared   = (optr & FLASH_OPTR_nBOOT1) == 0U;
    if (!swBoot0PinMode && !boot0Cleared && !boot1Cleared) {
        return;
    }

    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);
    if (HAL_FLASH_Unlock() == HAL_OK) {
        if (HAL_FLASH_OB_Unlock() == HAL_OK) {
            FLASH_OBProgramInitTypeDef ob = {};
            ob.OptionType = OPTIONBYTE_USER;
            ob.USERType   = OB_USER_nSWBOOT0 | OB_USER_nBOOT0 | OB_USER_nBOOT1;
            ob.USERConfig = OB_BOOT0_FROM_OB | OB_nBOOT0_SET | OB_BOOT1_SYSTEM;
            if (HAL_FLASHEx_OBProgram(&ob) == HAL_OK) {
                HAL_FLASH_OB_Launch(); // Option byte reload reset (runs once)
            }
            HAL_FLASH_OB_Lock();
        }
        HAL_FLASH_Lock();
    }
#endif
}

bool hasExternalI2cPullups(uint32_t sdaPin, uint32_t sclPin) {
    pinMode(sdaPin, INPUT_PULLDOWN);
    pinMode(sclPin, INPUT_PULLDOWN);
    delayMicroseconds(25u);
    const bool pulledUp = (digitalRead(sdaPin) == HIGH) && (digitalRead(sclPin) == HIGH);
    pinMode(sdaPin, INPUT);
    pinMode(sclPin, INPUT);
    return pulledUp;
}

void scanQwiicBus(Stream& out) {
    if (!hasExternalI2cPullups(Board::QwiicI2c::kSdaPin, Board::QwiicI2c::kSclPin)) {
        out.println("[QWIIC I2C1] Unpopulated / no pull-ups on PA15/PB7; skipping scan.");
        return;
    }
    gQwiicI2c.begin();
    gQwiicI2c.setClock(Board::QwiicI2c::kClockHz);
    out.println("[QWIIC I2C1] Scanning PA15(SCL)/PB7(SDA)...");
    uint8_t found = 0u;
    for (uint8_t addr = 0x08u; addr < 0x78u; ++addr) {
        gQwiicI2c.beginTransmission(addr);
        if (gQwiicI2c.endTransmission() == 0) {
            out.print("  Found Qwiic device at 0x");
            if (addr < 16u) out.print('0');
            out.println(addr, HEX);
            ++found;
        }
    }
    if (found == 0u) {
        out.println("  No Qwiic devices attached.");
    }
}

} // namespace

void setup() {
#if defined(STM32G4xx) && defined(MAGSENSE_BOOTLOADER_APP)
    SCB->VTOR = Boot::kAppVectorAddr;
    __DSB();
    __ISB();
#endif
    ensureBootFromFlashOptionBytes();

    gLeds.begin();

    Drivers::LedDiagnosticInputs initIn{};
    initIn.initializing = true;
    gLeds.manager().update(initIn, millis());

    // PB10 S1 tactile switch has external 10k pull-up (active-LOW); keep input without fighting pull-up
    pinMode(Board::Ui::kButtonPin, Board::kButtonExpectedOnPcb ? INPUT : INPUT_PULLUP);
    pinMode(Board::TempI2c::kAlertPin, INPUT_PULLUP);

    // Emit a clean USB SE0 pulse on DP (PA12) before starting USB FS CDC so the host
    // always enumerates immediately on cold power-up without ST-LINK or DTR blocking.
    pinMode(Board::Comm::kUsbDpPin, OUTPUT);
    digitalWrite(Board::Comm::kUsbDpPin, LOW);
    delay(8);
    pinMode(Board::Comm::kUsbDpPin, INPUT);

    // Initialize native USB CDC Virtual COM Port immediately (stays enumerated whenever powered)
    Serial.begin(115200);
    delay(50);

    initIn.usbConnected     = isUsbDtrActive();
    initIn.usbEverConnected = initIn.usbConnected;
    gLeds.manager().update(initIn, millis());

    Serial.println("\n=== MagSense Rev 2.0 (Megnito STM32G431CB) ===");

    // Initialize SPI1 on PA5 (SCK), PA6 (MISO), PA7 (MOSI)
    SPI.setMOSI(Board::MagSpi::kMosiPin);
    SPI.setMISO(Board::MagSpi::kMisoPin);
    SPI.setSCLK(Board::MagSpi::kSckPin);
    SPI.begin();

    // Initialize I2C3 (TMP112) only when external pull-ups are fitted to avoid 100 ms floating bus stall
    const bool tempBusReady = hasExternalI2cPullups(Board::TempI2c::kSdaPin, Board::TempI2c::kSclPin);
    gTmp112.setBusAvailable(tempBusReady);
    if (tempBusReady) {
        gTempI2c.begin();
        gTempI2c.setClock(Board::TempI2c::kClockHz);
    }

    // Initialize FDCAN1 in Standby mode (set 'C' command to activate TX)
    gCanBus.begin(false);

    // Probe 5x MMC5983MA + temperature fallback hierarchy
    initIn.initializing      = false;
    initIn.sensorCheckActive = true;
    gLeds.manager().update(initIn, millis());

    const size_t okCount = gArrayMgr.beginAll();
    gArrayMgr.printDiagnostics(Serial);
    scanQwiicBus(Serial);

    Serial.print("Sensors online: ");
    Serial.print(okCount);
    Serial.println(" / 5");
    Serial.println("Commands: [S]tart [P]ause [I]nfo [Z]Degauss [1-5]Rate(50..500Hz) [B]w [M]ode [C]AN [#BOOTLD]Bootloader");

    gStreamer.begin(100u);
}

void loop() {
    gStreamer.update();
}
