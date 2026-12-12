/**
 * @file StreamingEngine.h
 * @brief Deterministic acquisition scheduler, serial command processor, COBS packetizer & LED state feed.
 *
 * @author MagSense Project
 * @license MIT
 */

#pragma once

#include <Arduino.h>
#include <stdint.h>
#include "core/SensorArrayManager.h"
#include "drivers/led/StatusLed.h"
#include "drivers/can/FdcanBus.h"

namespace MagSense {
namespace Core {

class StreamingEngine {
public:
    StreamingEngine(SensorArrayManager& arrayMgr,
                    Drivers::StatusLed& leds,
                    Drivers::FdcanBus& canBus);

    void begin(uint16_t defaultRateHz = 100u);
    void update();

    bool     isStreaming() const { return m_streaming; }
    uint16_t sampleRateHz() const { return m_rateHz; }
    Drivers::LedState ledState() const { return m_leds.manager().currentState(); }

private:
    SensorArrayManager& m_arrayMgr;
    Drivers::StatusLed& m_leds;
    Drivers::FdcanBus&  m_canBus;

    bool     m_streaming{false};
    bool     m_pausedByHost{false};
    bool     m_usbConnected{false};
    bool     m_usbEverConnected{false};
    bool     m_commError{false};
    bool     m_runtimeSensorDegraded{false};
    bool     m_canBroadcast{false};

    uint16_t m_rateHz{100u};
    uint32_t m_intervalUs{10000u};
    uint32_t m_lastSampleUs{0u};
    uint32_t m_degaussUntilMs{0u};
    uint16_t m_seq{0u};
    uint8_t  m_ledDiagStep{0u};
    uint8_t  m_bootCmdIdx{0u};
    bool     m_btnPrevPressed{false};
    uint32_t m_btnPressStartMs{0u};
    bool     m_btnHandled{false};

    void handleSerialCommands();
    void handleUserButton(uint32_t nowMs);
    void requestBootloaderReboot();
    void setSampleRate(uint16_t hz);
    void emitPacket(const ArrayFrame& frame);
    void printLedDiagBanner() const;
    Drivers::LedDiagnosticInputs buildLedInputs(uint32_t nowMs) const;
};

} // namespace Core
} // namespace MagSense
