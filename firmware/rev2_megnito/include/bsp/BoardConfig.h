/**
 * @file BoardConfig.h
 * @brief Hardware pinout, bus assignments, and capability flags for Megnito Rev 2.0.
 *
 * Derived directly from schematic Megnito.kicad_sch (MagSense / KiCad 9.0.0)
 * and verified against STMicroelectronics STM32G431CB Datasheet DS12589.
 *
 * @author MagSense Project
 * @license MIT
 */

#pragma once

#include <Arduino.h>
#include <stdint.h>
#include <stddef.h>

namespace MagSense {
namespace Board {

// ---------------------------------------------------------------------------
// Hardware revision metadata
// ---------------------------------------------------------------------------
inline constexpr const char* kBoardName      = "Megnito Rev 2.0 (MagSense)";
inline constexpr const char* kMcuName        = "STM32G431CBTx";
inline constexpr uint16_t    kFwVersionMajor = 2u;
inline constexpr uint16_t    kFwVersionMinor = 0u;

// ---------------------------------------------------------------------------
// PCB population status (per hardware bring-up notes)
// ---------------------------------------------------------------------------
/// TMP112xxDRL (U1) and pull-ups R6/R7/R8 are unpopulated on initial PCB.
/// Firmware still probes I2C3 at startup and enables TMP112 automatically if fitted.
inline constexpr bool kTmp112ExpectedOnPcb = false;

/// Tactile button PTS815SJG250SMTRLFS (S1) is populated on PB10 with external 10k pull-up.
/// Pressed state pulls PB10 LOW (active-LOW).
inline constexpr bool kButtonExpectedOnPcb = true;

// ---------------------------------------------------------------------------
// Primary Sensor Bus: SPI1 -> 5x MMC5983MA Magnetometers
// ---------------------------------------------------------------------------
namespace MagSpi {
    inline constexpr uint32_t kSckPin  = PA5;  ///< Pin 13: SPI1_SCK  (AF5)
    inline constexpr uint32_t kMisoPin = PA6;  ///< Pin 14: SPI1_MISO (AF5)
    inline constexpr uint32_t kMosiPin = PA7;  ///< Pin 15: SPI1_MOSI (AF5)

    // Chip-select lines (each has external 10k pull-up R2..R5, R9 to +3.3V)
    inline constexpr uint32_t kCsCenter = PA0; ///< Pin 8:  IC1 (CS1)
    inline constexpr uint32_t kCsBottom = PA1; ///< Pin 9:  IC3 (CS2)
    inline constexpr uint32_t kCsTop    = PA2; ///< Pin 10: IC4 (CS3)
    inline constexpr uint32_t kCsRight  = PA3; ///< Pin 11: IC5 (CS4)
    inline constexpr uint32_t kCsLeft   = PA4; ///< Pin 12: IC6 (CS5)

    inline constexpr size_t   kSensorCount = 5u;

    /// On dedicated PCB with short traces, 5.3125 MHz (170MHz/32) or 8 MHz is well within
    /// MMC5983MA's 10 MHz maximum SPI clock (50x faster than Rev 1.0 jumper-wire 100 kHz).
    inline constexpr uint32_t kSpiClockHz = 5'000'000UL;
} // namespace MagSpi

// ---------------------------------------------------------------------------
// Secondary Expansion Bus: SPI2 -> J2 (Conn_01x05)
// ---------------------------------------------------------------------------
namespace ExpSpi {
    inline constexpr uint32_t kCs1Pin  = PB11; ///< Pin 25: J2.1 (SPI2_CS1)
    inline constexpr uint32_t kCs0Pin  = PB12; ///< Pin 26: J2.2 (SPI2_CS / NSS)
    inline constexpr uint32_t kSckPin  = PB13; ///< Pin 27: J2.3 (SPI2_SCK)
    inline constexpr uint32_t kMisoPin = PB14; ///< Pin 28: J2.4 (SPI2_MISO)
    inline constexpr uint32_t kMosiPin = PB15; ///< Pin 29: J2.5 (SPI2_MOSI)
} // namespace ExpSpi

// ---------------------------------------------------------------------------
// I2C3: Temperature Sensor U1 (TMP112xxDRL, unpopulated on initial PCB)
// ---------------------------------------------------------------------------
namespace TempI2c {
    inline constexpr uint32_t kSclPin   = PA8; ///< Pin 30: I2C3_SCL (AF2)
    inline constexpr uint32_t kSdaPin   = PB5; ///< Pin 42: I2C3_SDA (AF8)
    inline constexpr uint32_t kAlertPin = PB2; ///< Pin 18: I2C3_ALERT (EXTI, per Megnito.kicad_pcb)
    inline constexpr uint8_t  kAddress  = 0x48u; ///< ADD0 tied to GND
    inline constexpr uint32_t kClockHz  = 400'000UL;
} // namespace TempI2c

// ---------------------------------------------------------------------------
// I2C1: Qwiic Expansion Connector J1 (Qwiic_RA)
// ---------------------------------------------------------------------------
namespace QwiicI2c {
    inline constexpr uint32_t kSclPin  = PA15; ///< Pin 39: I2C1_SCL (AF4)
    inline constexpr uint32_t kSdaPin  = PB7;  ///< Pin 44: I2C1_SDA (AF4)
    inline constexpr uint32_t kClockHz = 400'000UL;
} // namespace QwiicI2c

// ---------------------------------------------------------------------------
// FDCAN1: CAN FD Transceiver IC8 (TLT9251VLEXUMA1) + J3 + JP1 (120 Ohm)
// ---------------------------------------------------------------------------
// Hardware note: PB8 is shared with BOOT0; ensure option byte nSWBOOT0=0.
// Also note: TLT9251VLE requires VCC = 4.5-5.5V for Normal TX mode.
namespace CanBus {
    inline constexpr uint32_t kRxPin  = PB8; ///< Pin 45: FDCAN1_RX (AF9)
    inline constexpr uint32_t kTxPin  = PB9; ///< Pin 46: FDCAN1_TX (AF9)
    inline constexpr uint32_t kStbPin = PB6; ///< Pin 43: Standby (HIGH=Standby, LOW=Normal)
    inline constexpr uint32_t kNominalBitrate = 500'000UL;
} // namespace CanBus

// ---------------------------------------------------------------------------
// Spare UART1 (PA9/PA10) & USB FS CDC (PA11/PA12)
// ---------------------------------------------------------------------------
namespace Comm {
    inline constexpr uint32_t kUartTxPin = PA9;  ///< Pin 31: USART1_TX
    inline constexpr uint32_t kUartRxPin = PA10; ///< Pin 32: USART1_RX
    inline constexpr uint32_t kUsbDmPin  = PA11; ///< Pin 33: USB_DM
    inline constexpr uint32_t kUsbDpPin  = PA12; ///< Pin 34: USB_DP
} // namespace Comm

// ---------------------------------------------------------------------------
// Status LEDs, WS2812B RGB LED, User Button, Clock
// ---------------------------------------------------------------------------
namespace Ui {
    inline constexpr uint32_t kLedRgbPin = PB1;  ///< Pin 17: /LED_SIG -> R19 (470R) -> D4 WS2812B-2020 DIN (TIM3_CH4 AF2)
    inline constexpr uint32_t kLed1Pin   = PB3;  ///< Pin 40: /LED1 -> R15 (330R) -> D2 Status LED1 [Active-HIGH]
    inline constexpr uint32_t kLed2Pin   = PB4;  ///< Pin 41: /LED2 -> R16 (330R) -> D3 Status LED2 [Active-HIGH]
    inline constexpr uint32_t kButtonPin = PB10; ///< Pin 22: S1 Tactile switch (10k ext pull-up, active-LOW)
    inline constexpr uint32_t kOscInPin  = PF0;  ///< Pin 5:  Y1 ASV-xxxMHz CMOS osc input
} // namespace Ui

// ---------------------------------------------------------------------------
// Sensor spatial geometry (cross layout, 20 mm spacing from Center)
// ---------------------------------------------------------------------------
struct SensorDescriptor {
    uint8_t     index;
    const char* name;
    uint32_t    csPin;
    float       posXmm;
    float       posYmm;
};

inline constexpr SensorDescriptor kSensors[MagSpi::kSensorCount] = {
    {0u, "Center", MagSpi::kCsCenter,   0.0f,   0.0f},
    {1u, "Bottom", MagSpi::kCsBottom,   0.0f, -20.0f},
    {2u, "Top",    MagSpi::kCsTop,      0.0f, +20.0f},
    {3u, "Right",  MagSpi::kCsRight,  +20.0f,   0.0f},
    {4u, "Left",   MagSpi::kCsLeft,   -20.0f,   0.0f},
};

} // namespace Board
} // namespace MagSense
