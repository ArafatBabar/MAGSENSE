/**
 * @file FdcanBus.h
 * @brief FDCAN1 driver wrapper for IC8 (TLT9251VLEXUMA1) on Megnito Rev 2.0.
 *
 * Pin mapping:
 *   PB8 = FDCAN1_RX (AF9)
 *   PB9 = FDCAN1_TX (AF9)
 *   PB6 = CAN_STB   (HIGH = Standby, LOW = Normal)
 *
 * Hardware errata note (from TLT9251VLE datasheet Table 3):
 *   VCC (pin 3) requires 4.5-5.5 V for transmitter Normal-operating mode.
 *   On Megnito schematic Rev 2.0, VCC is tied to +3.3V, which triggers
 *   VCC undervoltage Forced-Receive-Only mode inside TLT9251VLE until
 *   reworked to +5V. Firmware keeps transceiver in Standby by default unless
 *   explicitly enabled, and safely isolates CAN faults from USB streaming.
 *
 * @author MagSense Project
 * @license MIT
 */

#pragma once

#include <Arduino.h>
#include <stdint.h>
#include "drivers/can/CanMotorSafety.h"

namespace MagSense {
namespace Drivers {

class FdcanBus {
public:
    FdcanBus(uint32_t rxPin, uint32_t txPin, uint32_t stbPin);

    bool begin(bool normalMode = false);
    void setStandby(bool standby);
    bool isStandby() const { return m_standby; }
    bool isReady() const { return m_ready; }

    /// Broadcast center sensor magnetic field (X, Y, Z in 0.1 uT units) on CAN ID 0x201
    bool sendCenterMagFrame(float xUt, float yUt, float zUt, uint8_t activeMask);

    /// Drain incoming CAN RX FIFO0 packets, validate & clamp motor commands, and tick safety watchdog
    void pollRxAndSafety(uint32_t nowMs, bool hardwareFaultActive);

    /// Transmit validated safety-gatekeeper status / clamped command on CAN ID 0x202
    bool sendMotorSafetyStatusFrame();

    const CanMotorSafety& motorSafety() const { return m_motorSafety; }
    CanMotorSafety& motorSafety() { return m_motorSafety; }

private:
    uint32_t       m_rxPin;
    uint32_t       m_txPin;
    uint32_t       m_stbPin;
    bool           m_standby{true};
    bool           m_ready{false};
    CanMotorSafety m_motorSafety{};

#if defined(STM32G4xx) && defined(HAL_FDCAN_MODULE_ENABLED)
    FDCAN_HandleTypeDef m_hfdcan{};
#endif
};

} // namespace Drivers
} // namespace MagSense
