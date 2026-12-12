/**
 * @file StreamingEngine.cpp
 * @brief Acquisition scheduler, USB CDC COBS streaming & non-blocking LED diagnostics.
 *
 * @author MagSense Project
 * @license MIT
 */

#include "core/StreamingEngine.h"
#include "protocol/Packet.h"
#include "protocol/Cobs.h"
#include "protocol/Crc16.h"
#include "bsp/BoardConfig.h"
#include "boot/BootloaderShared.h"
#if defined(STM32G4xx)
#include "stm32g4xx_hal.h"
#endif

namespace MagSense {
namespace Core {

namespace {

/// Non-blocking host DTR check: STM32duino USBSerial::operator bool() blocks for 10 ms via delay(10).
bool isUsbHostConnected() {
#if defined(USBCON) && defined(USBD_USE_CDC)
    return Serial.dtr();
#else
    return static_cast<bool>(Serial);
#endif
}

} // namespace

StreamingEngine::StreamingEngine(SensorArrayManager& arrayMgr,
                                 Drivers::StatusLed& leds,
                                 Drivers::FdcanBus& canBus)
    : m_arrayMgr(arrayMgr)
    , m_leds(leds)
    , m_canBus(canBus)
{}

void StreamingEngine::begin(uint16_t defaultRateHz) {
    setSampleRate(defaultRateHz);
    m_lastSampleUs = micros();
    m_usbConnected = isUsbHostConnected();
    if (m_usbConnected) {
        m_usbEverConnected = true;
    }
    m_leds.manager().update(buildLedInputs(millis()), millis());
}

void StreamingEngine::setSampleRate(uint16_t hz) {
    if (hz == 0u) hz = 100u;
    m_rateHz     = hz;
    m_intervalUs = 1'000'000UL / hz;
    if (hz >= 400u) {
        m_arrayMgr.ensureBandwidthAtLeast(MMC5983MA::Bandwidth::Hz800);
    } else if (hz >= 200u) {
        m_arrayMgr.ensureBandwidthAtLeast(MMC5983MA::Bandwidth::Hz400);
    }
}

namespace {

Drivers::LedDiagnosticInputs makeDiagInputsForStep(uint8_t step) {
    Drivers::LedDiagnosticInputs in{};
    in.bootComplete = true;
    in.initializing = false;
    switch (step) {
        case 1u: // Boot
            in.bootComplete = false;
            return in;
        case 2u: // Initializing
            in.initializing = true;
            return in;
        case 3u: // ReadyDisconnected (USB disconnected, 5/5 OK)
            in.sensorsChecked = true;
            in.sensorsOnline  = 5u;
            return in;
        case 4u: // UsbConnected
            in.usbConnected = true;
            return in;
        case 5u: // SensorCheck
            in.sensorCheckActive = true;
            return in;
        case 6u: // Ready (5/5 OK, USB connected)
            in.sensorsChecked   = true;
            in.sensorsOnline    = 5u;
            in.usbConnected     = true;
            in.usbEverConnected = true;
            return in;
        case 7u: // Streaming (simulated activity)
            in.sensorsChecked   = true;
            in.sensorsOnline    = 5u;
            in.usbConnected     = true;
            in.usbEverConnected = true;
            in.streaming        = true;
            return in;
        case 8u: // Paused
            in.sensorsChecked   = true;
            in.sensorsOnline    = 5u;
            in.usbConnected     = true;
            in.usbEverConnected = true;
            in.pausedByHost     = true;
            return in;
        case 9u: // Degauss
            in.sensorsChecked   = true;
            in.sensorsOnline    = 5u;
            in.usbConnected     = true;
            in.usbEverConnected = true;
            in.degaussActive    = true;
            return in;
        case 10u: // SensorWarning (4/5 detected / 1 missing)
            in.sensorsChecked   = true;
            in.sensorsOnline    = 4u;
            in.usbConnected     = true;
            in.usbEverConnected = true;
            return in;
        case 11u: // Reconnecting (USB lost after active session)
            in.sensorsChecked   = true;
            in.sensorsOnline    = 5u;
            in.usbEverConnected = true;
            in.usbConnected     = false;
            return in;
        case 12u: // CommunicationError
            in.sensorsChecked   = true;
            in.sensorsOnline    = 5u;
            in.usbConnected     = true;
            in.usbEverConnected = true;
            in.commError        = true;
            return in;
        case 13u: // FatalError
            in.sensorsChecked = true;
            in.sensorsOnline  = 0u;
            in.fatalError     = true;
            return in;
        default:
            return in;
    }
}

} // namespace

Drivers::LedDiagnosticInputs StreamingEngine::buildLedInputs(uint32_t nowMs) const {
    if (m_ledDiagStep > 0u) {
        return makeDiagInputsForStep(m_ledDiagStep);
    }
    Drivers::LedDiagnosticInputs in{};
    in.bootComplete          = true;
    in.initializing          = false;
    in.sensorCheckActive     = false;
    in.sensorsChecked        = true;
    in.sensorsOnline         = static_cast<uint8_t>(m_arrayMgr.workingCount());
    in.runtimeSensorDegraded = m_runtimeSensorDegraded;
    in.usbConnected          = m_usbConnected;
    in.usbEverConnected      = m_usbEverConnected;
    in.streaming             = m_streaming;
    in.pausedByHost          = m_pausedByHost;
    in.commError             = m_commError;
    in.fatalError            = (m_arrayMgr.workingCount() == 0u);
    in.degaussActive         = (static_cast<int32_t>(m_degaussUntilMs - nowMs) > 0);
    return in;
}

void StreamingEngine::printLedDiagBanner() const {
    const auto& mgr = m_leds.manager();
    Serial.print("[LED-DIAG] Step ");
    Serial.print(m_ledDiagStep);
    Serial.print("/13 STATE=");
    Serial.print(Drivers::LedStatusManager::stateName(mgr.currentState()));
    Serial.print(" | D2(PB3)=");
    Serial.print(mgr.led1State() ? "ON" : "OFF");
    Serial.print(" D3(PB4)=");
    Serial.print(mgr.led2State() ? "ON" : "OFF");
    Serial.print(" D4(PB1)=(");
    Serial.print(mgr.lastR());
    Serial.print(',');
    Serial.print(mgr.lastG());
    Serial.print(',');
    Serial.print(mgr.lastB());
    Serial.println(')');
}

void StreamingEngine::requestBootloaderReboot() {
#if defined(STM32G4xx)
    Serial.println("\n[BOOT] Entering MagSense Secure USB Bootloader...");
    Serial.flush();
    delay(40);
    __HAL_RCC_PWR_CLK_ENABLE();
    PWR->CR1 |= PWR_CR1_DBP;
    __HAL_RCC_RTCAPB_CLK_ENABLE();
    TAMP->BKP0R = Boot::kBootRequestMagic;
    __DSB();
    // Drop USB D+ SE0 briefly so host re-enumerates cleanly into Bootloader CDC
    pinMode(Board::Comm::kUsbDpPin, OUTPUT);
    digitalWrite(Board::Comm::kUsbDpPin, LOW);
    delay(15);
    NVIC_SystemReset();
#endif
}

void StreamingEngine::handleUserButton(uint32_t nowMs) {
    const bool pressed = (digitalRead(Board::Ui::kButtonPin) == LOW);
    if (pressed && !m_btnPrevPressed) {
        m_btnPressStartMs = nowMs;
        m_btnHandled      = false;
    } else if (pressed && m_btnPrevPressed) {
        const uint32_t heldMs = nowMs - m_btnPressStartMs;
        if (!m_btnHandled && heldMs >= 3000u) {
            m_btnHandled = true;
            if (!m_streaming) {
                requestBootloaderReboot();
            }
        }
    } else if (!pressed && m_btnPrevPressed) {
        const uint32_t heldMs = nowMs - m_btnPressStartMs;
        if (!m_btnHandled && heldMs >= 50u && heldMs < 1500u) {
            // Short debounced click on S1 triggers sensor degauss + white LED pulse
            m_degaussUntilMs = nowMs + 220u;
            const bool ok = m_arrayMgr.degaussAll();
            if (!ok) {
                m_runtimeSensorDegraded = true;
            }
            if (!m_streaming) {
                Serial.println("[BTN S1] Degauss (SET) completed on all active sensors.");
            }
        }
    }
    m_btnPrevPressed = pressed;
}

void StreamingEngine::handleSerialCommands() {
    static constexpr const char kBootToken[] = "#BOOTLD";
    while (Serial.available() > 0) {
        const int c = Serial.read();
        if (!m_streaming) {
            if (m_bootCmdIdx == 7u) {
                if (c == '\r' || c == '\n') {
                    m_bootCmdIdx = 0u;
                    requestBootloaderReboot();
                    return;
                }
                m_bootCmdIdx = 0u;
            } else if (c == static_cast<int>(kBootToken[m_bootCmdIdx])) {
                ++m_bootCmdIdx;
                if (m_bootCmdIdx <= 7u) {
                    continue;
                }
            } else {
                m_bootCmdIdx = (c == '#') ? 1u : 0u;
                if (m_bootCmdIdx == 1u) {
                    continue;
                }
            }
        } else {
            m_bootCmdIdx = 0u;
        }

        switch (c) {
            case 'S':
            case 's':
                m_ledDiagStep  = 0u;
                m_streaming    = true;
                m_pausedByHost = false;
                m_commError    = false;
                m_lastSampleUs = micros();
                break;

            case 'P':
            case 'p':
                m_ledDiagStep  = 0u;
                m_streaming    = false;
                m_pausedByHost = true;
                Serial.println("\n[ACK] Streaming paused.");
                break;

            case 'L':
                if (!m_streaming) {
                    m_ledDiagStep = static_cast<uint8_t>((m_ledDiagStep + 1u) % 14u);
                    const uint32_t nowMs = millis();
                    if (m_ledDiagStep == 7u) {
                        m_leds.manager().notifyStreamPacketEmitted(nowMs);
                    }
                    m_leds.manager().update(buildLedInputs(nowMs), nowMs);
                    if (m_ledDiagStep == 0u) {
                        Serial.println("[ACK] LED diagnostic mode exited; live hardware state restored.");
                    } else {
                        printLedDiagBanner();
                    }
                }
                break;

            case 'l':
                if (!m_streaming && m_ledDiagStep != 0u) {
                    m_ledDiagStep = 0u;
                    const uint32_t nowMs = millis();
                    m_leds.manager().update(buildLedInputs(nowMs), nowMs);
                    Serial.println("[ACK] LED diagnostic mode exited; live hardware state restored.");
                }
                break;

            case 'I':
            case 'i':
                if (!m_streaming) {
                    m_arrayMgr.printDiagnostics(Serial);
                    Serial.print("LED Diagnostic State: ");
                    Serial.print(Drivers::LedStatusManager::stateName(m_leds.manager().currentState()));
                    Serial.print(" (PB1=");
                    Serial.print(m_leds.wsPinReadbackOk() ? "OK" : "FAIL");
                    Serial.println(")");
                    const auto& cs = m_canBus.motorSafety().state();
                    Serial.print("CAN Safety: mode=");
                    Serial.print(static_cast<unsigned>(cs.activeMode));
                    Serial.print(" target=");
                    Serial.print(cs.clampedTarget);
                    Serial.print(" estop=");
                    Serial.print(cs.eStopLatched ? "1" : "0");
                    Serial.print(" rx_ok=");
                    Serial.print(cs.acceptedPackets);
                    Serial.print(" rx_rej=");
                    Serial.println(cs.rejectedPackets);
                }
                break;

            case 'Z':
            case 'z': {
                m_degaussUntilMs = millis() + 220u;
                m_leds.manager().update(buildLedInputs(millis()), millis());
                const bool ok = m_arrayMgr.degaussAll();
                if (!ok) {
                    m_runtimeSensorDegraded = true;
                }
                if (!m_streaming) {
                    Serial.println("[ACK] Degauss (SET) completed on all active sensors.");
                }
                break;
            }

            case '1': setSampleRate(50u);  break;
            case '2': setSampleRate(100u); break;
            case '3': setSampleRate(200u); break;
            case '4': setSampleRate(400u); break;
            case '5': setSampleRate(500u); break;

            case 'B':
            case 'b': {
                const auto cur = m_arrayMgr.bandwidth();
                MMC5983MA::Bandwidth next = MMC5983MA::Bandwidth::Hz200;
                if (cur == MMC5983MA::Bandwidth::Hz100) next = MMC5983MA::Bandwidth::Hz200;
                else if (cur == MMC5983MA::Bandwidth::Hz200) next = MMC5983MA::Bandwidth::Hz400;
                else if (cur == MMC5983MA::Bandwidth::Hz400) next = MMC5983MA::Bandwidth::Hz800;
                else next = MMC5983MA::Bandwidth::Hz100;
                m_arrayMgr.setBandwidth(next);
                break;
            }

            case 'M':
            case 'm': {
                const bool nextCont = !m_arrayMgr.isContinuousMode();
                m_arrayMgr.setContinuousMode(nextCont, MMC5983MA::ContinuousRate::Hz200);
                break;
            }

            case 'C':
            case 'c':
                m_canBroadcast = !m_canBroadcast;
                m_canBus.setStandby(!m_canBroadcast);
                break;

            default:
                break;
        }
    }
}

void StreamingEngine::emitPacket(const ArrayFrame& frame) {
    Protocol::SensorPacketV2 pkt{};
    pkt.magic        = Protocol::kPacketMagic;
    pkt.version      = Protocol::kPacketVersion;
    pkt.seq          = m_seq++;
    pkt.timestampUs  = frame.timestampUs;
    pkt.temperatureC = frame.temperatureC;
    pkt.mcuTempC     = frame.mcuTempC;

    for (size_t i = 0u; i < Board::MagSpi::kSensorCount; ++i) {
        pkt.magX[i] = frame.magX[i];
        pkt.magY[i] = frame.magY[i];
        pkt.magZ[i] = frame.magZ[i];
    }

    pkt.activeSensorsBitmask = frame.activeMask;

    uint8_t flags = 0u;
    if (m_arrayMgr.isTmp112Present())              flags |= Protocol::HwFlag::kTmp112Present;
    if (digitalRead(Board::Ui::kButtonPin) == LOW) flags |= Protocol::HwFlag::kButtonPressed;
    if (m_canBroadcast && m_canBus.isReady())      flags |= Protocol::HwFlag::kCanActive;
    if (m_arrayMgr.isContinuousMode())             flags |= Protocol::HwFlag::kContinuousMode;
    if (m_arrayMgr.isAutoSrEnabled())              flags |= Protocol::HwFlag::kAutoSrEnabled;
    flags |= static_cast<uint8_t>((static_cast<uint8_t>(frame.tempSource) & 0x07u)
                                  << Protocol::HwFlag::kTempSourceShift);
    pkt.hwFlags      = flags;
    pkt.sampleRateHz = m_rateHz;
    pkt.crc16        = Protocol::crc16Ccitt(reinterpret_cast<const uint8_t*>(&pkt),
                                            sizeof(pkt) - sizeof(pkt.crc16));

    uint8_t encoded[Protocol::kMaxEncodedPacketSize + 1u];
    const size_t len = Protocol::Cobs::encode(
        reinterpret_cast<const uint8_t*>(&pkt), sizeof(pkt), encoded);
    encoded[len] = 0x00u;

    const size_t written = Serial.write(encoded, len + 1u);
    if (written != (len + 1u)) {
        m_commError = true;
    } else {
        m_commError = false;
        m_leds.manager().notifyStreamPacketEmitted(millis());
    }

    if (m_canBroadcast && (frame.activeMask & 0x01u)) {
        m_canBus.sendCenterMagFrame(frame.magX[0], frame.magY[0], frame.magZ[0],
                                    frame.activeMask);
        m_canBus.sendMotorSafetyStatusFrame();
    }
}

void StreamingEngine::update() {
    const uint32_t nowMs = millis();

    // Non-blocking DTR poll (zero delay) so 50..500 Hz scheduling is unimpeded
    const bool usbNow = isUsbHostConnected();
    if (usbNow) {
        m_usbConnected     = true;
        m_usbEverConnected = true;
    } else if (m_usbConnected) {
        m_usbConnected = false;
        m_streaming    = false;
        m_pausedByHost = false;
    }

    handleSerialCommands();
    handleUserButton(nowMs);

    const bool hwFault = (m_arrayMgr.workingCount() == 0u) || (digitalRead(Board::Ui::kButtonPin) == LOW);
    m_canBus.pollRxAndSafety(nowMs, hwFault);

    if (m_streaming && m_usbConnected) {
        const uint32_t nowUs = micros();
        if ((nowUs - m_lastSampleUs) >= m_intervalUs) {
            m_lastSampleUs += m_intervalUs;
            // Prevent catch-up burst if interval slipped by >2 periods
            if ((nowUs - m_lastSampleUs) > (2u * m_intervalUs)) {
                m_lastSampleUs = nowUs;
            }
            const ArrayFrame frame = m_arrayMgr.acquireFrame(m_rateHz <= 100u);
            m_runtimeSensorDegraded = (frame.activeMask != 0x1Fu);
            emitPacket(frame);
        }
    }

    // Service LED state & patterns strictly outside acquisition critical section
    if (m_ledDiagStep == 7u) {
        m_leds.manager().notifyStreamPacketEmitted(nowMs);
    }
    m_leds.manager().update(buildLedInputs(nowMs), nowMs);
}

} // namespace Core
} // namespace MagSense
