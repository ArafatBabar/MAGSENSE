/**
 * @file StatusLed.h
 * @brief Non-blocking 3-LED diagnostic manager and STM32G431 TIM3+DMA WS2812B driver.
 *
 * Verified PCB Wiring (Megnito.kicad_sch / Megnito.kicad_pcb / Megnito Rev 2.0):
 *   - D1 (Power LED)  : +3.3V -> R14 (330R) -> D1 -> GND (always on, non-MCU)
 *   - D2 (Status LED1): PB3 (Pin 40, /LED1)    -> R15 (330R) -> D2 -> GND [Active-HIGH Push-Pull]
 *   - D3 (Status LED2): PB4 (Pin 41, /LED2)    -> R16 (330R) -> D3 -> GND [Active-HIGH Push-Pull]
 *   - D4 (WS2812B RGB): PB1 (Pin 17, /LED_SIG) -> R19 (470R) -> DIN (TIM3_CH4 AF2), VDD=5v
 *   - Note: PB0 (Pin 16) routes to TP9 only; PB2 (Pin 18) routes to I2C3 ALERT.
 *
 * State Priority Table (Highest -> Lowest):
 *   12. FATAL_ERROR         : 0 sensors online / init fault     | LED1 100ms flash | LED2 OFF          | D4 Red flash (125ms)
 *   11. COMMUNICATION_ERROR : USB TX/CDC link stall / error     | LED1 500ms beat  | LED2 dbl-flash    | D4 Red solid
 *   10. SENSOR_WARNING      : 1..4 sensors online / activeMask  | LED1 500ms beat  | LED2 activity     | D4 Amber warning
 *    9. DEGAUSS             : SET/RESET pulse active (+220ms)   | LED1 500ms beat  | LED2 hold off     | D4 White short pulse
 *    8. RECONNECTING        : USB lost after active session     | LED1 500ms beat  | LED2 4Hz blink    | D4 Amber pulsing
 *    7. PAUSED              : Host paused stream ('P')          | LED1 500ms beat  | LED2 100/1500ms   | D4 Blue steady
 *    6. STREAMING           : USB + 5/5 sensors + streaming     | LED1 500ms beat  | LED2 TX toggle    | D4 Green bright
 *    5. READY               : USB + 5/5 sensors, idle ready     | LED1 500ms beat  | LED2 Solid ON     | D4 Green dim
 *    4. SENSOR_CHECK        : Probing 5x MMC5983MA over SPI1    | LED1 100ms beat  | LED2 100ms beat   | D4 Cyan
 *    3. USB_CONNECTED       : USB DTR active before ready       | LED1 500ms beat  | LED2 Solid ON     | D4 Cyan
 *    2. READY_DISCONNECTED  : 5/5 sensors OK, no USB host       | LED1 500ms beat  | LED2 OFF          | D4 Amber dim
 *    1. INITIALIZING        : Configuring clocks/SPI/I2C/CAN    | LED1 Solid ON    | LED2 OFF          | D4 Blue
 *    0. BOOT                : Reset entry before init           | LED1 Solid ON    | LED2 OFF          | D4 Blue dim
 *
 * @author MagSense Project
 * @license MIT
 */

#pragma once

#include <stdint.h>

#if defined(ARDUINO)
#include <Arduino.h>
#endif

namespace MagSense {
namespace Drivers {

enum class LedState : uint8_t {
    Boot = 0,
    Initializing = 1,
    ReadyDisconnected = 2,
    UsbConnected = 3,
    SensorCheck = 4,
    Ready = 5,
    Streaming = 6,
    Paused = 7,
    Reconnecting = 8,
    Degauss = 9,
    SensorWarning = 10,
    CommunicationError = 11,
    FatalError = 12,
};

struct LedDiagnosticInputs {
    bool     bootComplete{false};
    bool     initializing{true};
    bool     sensorCheckActive{false};
    bool     sensorsChecked{false};
    uint8_t  sensorsOnline{0u};
    bool     runtimeSensorDegraded{false};
    bool     usbConnected{false};
    bool     usbEverConnected{false};
    bool     streaming{false};
    bool     pausedByHost{false};
    bool     commError{false};
    bool     fatalError{false};
    bool     degaussActive{false};
};

/// Abstract hardware sink allowing deterministic non-STM32 C++ unit testing.
class ILedHardwareSink {
public:
    virtual ~ILedHardwareSink() = default;
    virtual void writeLed1(bool on) = 0;
    virtual void writeLed2(bool on) = 0;
    virtual bool writeWs2812Rgb(uint8_t r, uint8_t g, uint8_t b) = 0;
    virtual bool isWs2812Busy() const = 0;
    virtual void pollWs2812() = 0;
};

/**
 * Central non-blocking LED status state machine.
 * Pure time-driven pattern generator + state priority arbitration with dirty-checked RGB output.
 */
class LedStatusManager {
public:
    explicit LedStatusManager(ILedHardwareSink& sink);

    void update(const LedDiagnosticInputs& inputs, uint32_t nowMs);
    void notifyStreamPacketEmitted(uint32_t nowMs);

    static LedState resolveState(const LedDiagnosticInputs& inputs);
    static const char* stateName(LedState s);

    LedState currentState() const { return m_state; }
    bool led1State() const { return m_led1; }
    bool led2State() const { return m_led2; }
    uint8_t lastR() const { return m_lastR; }
    uint8_t lastG() const { return m_lastG; }
    uint8_t lastB() const { return m_lastB; }

private:
    ILedHardwareSink& m_sink;
    LedState m_state{LedState::Boot};

    bool     m_led1{false};
    bool     m_led2{false};
    bool     m_led1Init{false};
    bool     m_led2Init{false};

    uint8_t  m_lastR{255u};
    uint8_t  m_lastG{255u};
    uint8_t  m_lastB{255u};
    bool     m_rgbInit{false};

    uint32_t m_lastPulseMs{0u};
    uint32_t m_lastActivityToggleMs{0u};
    bool     m_activityPhase{false};

    void setDiscreteOutputs(bool led1On, bool led2On);
    void submitRgbIfChanged(uint8_t r, uint8_t g, uint8_t b);
};

/**
 * STM32G431CB hardware LED backend implementing:
 *   - Active-HIGH push-pull GPIO on PB3 (D2) and PB4 (D3, overrides NJTRST pull-up)
 *   - Cycle-accurate DWT->CYCCNT GPIO BSRR WS2812B driver on PB1 (D4) and PB0 (TP)
 *     tuned to XL-2020RGBC-WS2812B (T0H=250ns, T1H=850ns, >=1.25us/bit, >=320us reset)
 */
class StatusLed : public ILedHardwareSink {
public:
    StatusLed(uint32_t led1Pin, uint32_t led2Pin, uint32_t ws2812Pin);

    void begin();
    LedStatusManager& manager() { return m_manager; }
    const LedStatusManager& manager() const { return m_manager; }
    bool wsPinReadbackOk() const { return m_pinReadbackOk; }

    void writeLed1(bool on) override;
    void writeLed2(bool on) override;
    bool writeWs2812Rgb(uint8_t r, uint8_t g, uint8_t b) override;
    bool isWs2812Busy() const override;
    void pollWs2812() override;

private:
    uint32_t m_led1Pin;
    uint32_t m_led2Pin;
    uint32_t m_wsPin;
    LedStatusManager m_manager;
    bool     m_hwReady{false};
    bool     m_pinReadbackOk{false};
    bool     m_hasCachedRgb{false};
    uint8_t  m_cachedR{0u};
    uint8_t  m_cachedG{0u};
    uint8_t  m_cachedB{0u};
    uint32_t m_lastRefreshMs{0u};

    bool initWsGpioDwt();
    bool transmitWs2812Frame(uint8_t r, uint8_t g, uint8_t b);
};

} // namespace Drivers
} // namespace MagSense
