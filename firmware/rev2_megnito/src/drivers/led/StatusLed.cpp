/**
 * @file StatusLed.cpp
 * @brief Non-blocking 3-LED status manager and STM32G431 DWT WS2812B driver.
 *
 * @author MagSense Project
 * @license MIT
 */

#include "drivers/led/StatusLed.h"

#if defined(STM32G4xx)
#include "stm32g4xx_hal.h"
#endif

namespace MagSense {
namespace Drivers {

// ============================================================================
// LedStatusManager (Platform-Independent Priority & Pattern Engine)
// ============================================================================

LedStatusManager::LedStatusManager(ILedHardwareSink& sink)
    : m_sink(sink)
{}

LedState LedStatusManager::resolveState(const LedDiagnosticInputs& in) {
    // Strictly ordered highest-to-lowest priority so faults override normal states
    if (in.fatalError || (in.sensorsChecked && in.sensorsOnline == 0u)) {
        return LedState::FatalError;
    }
    if (in.commError) {
        return LedState::CommunicationError;
    }
    if (in.sensorsChecked && ((in.sensorsOnline > 0u && in.sensorsOnline < 5u) || in.runtimeSensorDegraded)) {
        return LedState::SensorWarning;
    }
    if (in.degaussActive) {
        return LedState::Degauss;
    }
    if (in.usbEverConnected && !in.usbConnected) {
        return LedState::Reconnecting;
    }
    if (in.pausedByHost && in.usbConnected && !in.streaming) {
        return LedState::Paused;
    }
    if (in.streaming && in.usbConnected) {
        return LedState::Streaming;
    }
    if (in.sensorsChecked && in.usbConnected) {
        return LedState::Ready;
    }
    if (in.sensorCheckActive) {
        return LedState::SensorCheck;
    }
    if (in.usbConnected) {
        return LedState::UsbConnected;
    }
    if (in.sensorsChecked && !in.usbConnected) {
        return LedState::ReadyDisconnected;
    }
    if (in.initializing) {
        return LedState::Initializing;
    }
    return LedState::Boot;
}

const char* LedStatusManager::stateName(LedState s) {
    switch (s) {
        case LedState::Boot:               return "BOOT";
        case LedState::Initializing:       return "INITIALIZING";
        case LedState::ReadyDisconnected:  return "READY_DISCONNECTED";
        case LedState::UsbConnected:       return "USB_CONNECTED";
        case LedState::SensorCheck:        return "SENSOR_CHECK";
        case LedState::Ready:              return "READY";
        case LedState::Streaming:          return "STREAMING";
        case LedState::Paused:             return "PAUSED";
        case LedState::Reconnecting:       return "RECONNECTING";
        case LedState::Degauss:            return "DEGAUSS";
        case LedState::SensorWarning:      return "SENSOR_WARNING";
        case LedState::CommunicationError: return "COMMUNICATION_ERROR";
        case LedState::FatalError:         return "FATAL_ERROR";
    }
    return "UNKNOWN";
}

void LedStatusManager::setDiscreteOutputs(bool led1On, bool led2On) {
    if (!m_led1Init || led1On != m_led1) {
        m_led1 = led1On;
        m_led1Init = true;
        m_sink.writeLed1(led1On);
    }
    if (!m_led2Init || led2On != m_led2) {
        m_led2 = led2On;
        m_led2Init = true;
        m_sink.writeLed2(led2On);
    }
}

void LedStatusManager::submitRgbIfChanged(uint8_t r, uint8_t g, uint8_t b) {
    if (m_rgbInit && r == m_lastR && g == m_lastG && b == m_lastB) {
        return;
    }
    if (m_sink.isWs2812Busy()) {
        return;
    }
    if (m_sink.writeWs2812Rgb(r, g, b)) {
        m_lastR = r;
        m_lastG = g;
        m_lastB = b;
        m_rgbInit = true;
    }
}

void LedStatusManager::notifyStreamPacketEmitted(uint32_t nowMs) {
    // Throttle LED2 activity toggle so even 500 Hz streaming stays visibly distinct (~10 Hz toggle max)
    if ((nowMs - m_lastActivityToggleMs) >= 50u) {
        m_lastActivityToggleMs = nowMs;
        m_activityPhase = !m_activityPhase;
    }
}

void LedStatusManager::update(const LedDiagnosticInputs& inputs, uint32_t nowMs) {
    m_sink.pollWs2812();
    m_state = resolveState(inputs);

    // LED1 (PB2): Boot/Init solid -> normal 1 Hz heartbeat -> FatalError rapid 5 Hz flash
    bool led1 = false;
    switch (m_state) {
        case LedState::Boot:
        case LedState::Initializing:
            led1 = true;
            break;
        case LedState::SensorCheck:
            led1 = ((nowMs % 200u) < 100u);
            break;
        case LedState::FatalError:
            led1 = ((nowMs % 200u) < 100u);
            break;
        default:
            led1 = ((nowMs % 1000u) < 500u);
            break;
    }

    // LED2 (PB3): USB link, acquisition activity, pause blip, reconnect blink, comm fault double-flash
    bool led2 = false;
    switch (m_state) {
        case LedState::Boot:
        case LedState::Initializing:
        case LedState::ReadyDisconnected:
        case LedState::FatalError:
            led2 = false;
            break;
        case LedState::SensorCheck:
            led2 = ((nowMs % 200u) >= 100u);
            break;
        case LedState::UsbConnected:
        case LedState::Ready:
            led2 = true;
            break;
        case LedState::Streaming:
        case LedState::SensorWarning:
            led2 = inputs.streaming ? m_activityPhase : ((nowMs % 1200u) < 150u);
            break;
        case LedState::Paused:
            led2 = ((nowMs % 1500u) < 100u);
            break;
        case LedState::Degauss:
            led2 = false;
            break;
        case LedState::Reconnecting:
            led2 = ((nowMs % 250u) < 125u);
            break;
        case LedState::CommunicationError: {
            const uint32_t ph = nowMs % 1000u;
            led2 = (ph < 80u) || (ph >= 160u && ph < 240u);
            break;
        }
    }

    setDiscreteOutputs(led1, led2);

    // WS2812B RGB output: strictly dirty-checked; animated patterns quantized to >=40ms steps
    // Scaled for 5 mA/ch XL-2020RGBC-WS2812B visibility while keeping power/thermal draw tiny
    switch (m_state) {
        case LedState::Boot:
            submitRgbIfChanged(0u, 0u, 64u);    // Pure Blue dim
            break;
        case LedState::Initializing:
            submitRgbIfChanged(0u, 0u, 96u);    // Pure Blue
            break;
        case LedState::ReadyDisconnected:
            submitRgbIfChanged(96u, 48u, 0u);   // Amber ready-disconnected
            break;
        case LedState::UsbConnected:
        case LedState::SensorCheck:
            submitRgbIfChanged(0u, 88u, 110u);  // Cyan
            break;
        case LedState::Ready:
            submitRgbIfChanged(0u, 80u, 16u);   // Green soft
            break;
        case LedState::Streaming:
            submitRgbIfChanged(0u, 128u, 24u);  // Green active
            break;
        case LedState::Paused:
            submitRgbIfChanged(0u, 0u, 120u);   // Pure Blue steady
            break;
        case LedState::Degauss:
            submitRgbIfChanged(100u, 100u, 100u); // White short pulse
            break;
        case LedState::Reconnecting: {
            if (!m_rgbInit || (nowMs - m_lastPulseMs) >= 40u) {
                m_lastPulseMs = nowMs;
                const uint32_t ph = nowMs % 1000u;
                const uint32_t tri = (ph < 500u) ? ph : (1000u - ph); // 0..500
                const uint8_t scale = static_cast<uint8_t>(18u + (tri * 96u) / 500u);
                submitRgbIfChanged(scale, static_cast<uint8_t>(scale / 2u), 0u); // Amber pulse
            }
            break;
        }
        case LedState::SensorWarning:
            submitRgbIfChanged(128u, 58u, 0u);  // Amber warning
            break;
        case LedState::CommunicationError:
            submitRgbIfChanged(128u, 0u, 0u);   // Red steady
            break;
        case LedState::FatalError: {
            if (!m_rgbInit || (nowMs - m_lastPulseMs) >= 40u) {
                m_lastPulseMs = nowMs;
                const bool on = ((nowMs % 250u) < 125u);
                submitRgbIfChanged(on ? 128u : 0u, 0u, 0u); // Red flashing
            }
            break;
        }
    }
}

// ============================================================================
// StatusLed (STM32G431CB Hardware Backend: PB3/PB4 + PB1/PB0 DWT BSRR)
// ============================================================================

StatusLed::StatusLed(uint32_t led1Pin, uint32_t led2Pin, uint32_t ws2812Pin)
    : m_led1Pin(led1Pin)
    , m_led2Pin(led2Pin)
    , m_wsPin(ws2812Pin)
    , m_manager(*this)
{}

void StatusLed::begin() {
#if defined(ARDUINO)
    pinMode(m_led1Pin, OUTPUT);
    pinMode(m_led2Pin, OUTPUT);
    digitalWrite(m_led1Pin, LOW);
    digitalWrite(m_led2Pin, LOW);
#endif
    m_hwReady = initWsGpioDwt();
    LedDiagnosticInputs bootInputs{};
    bootInputs.initializing = false;
    m_manager.update(bootInputs, 0u);
}

void StatusLed::writeLed1(bool on) {
#if defined(ARDUINO)
    digitalWrite(m_led1Pin, on ? HIGH : LOW);
#else
    (void)on;
#endif
}

void StatusLed::writeLed2(bool on) {
#if defined(ARDUINO)
    digitalWrite(m_led2Pin, on ? HIGH : LOW);
#else
    (void)on;
#endif
}

bool StatusLed::initWsGpioDwt() {
#if defined(STM32G4xx)
    __HAL_RCC_GPIOB_CLK_ENABLE();

    // Configure PB1 (/LED_SIG -> R19 470R -> D4 DIN) and PB0 (test pad) as Very-High-Speed
    // push-pull outputs. Idle state MUST be LOW for WS2812B reset latch.
    GPIO_InitTypeDef gpio{};
    gpio.Pin   = GPIO_PIN_0 | GPIO_PIN_1;
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    HAL_GPIO_Init(GPIOB, &gpio);

    // Enable Cortex-M4 DWT cycle counter (independent of Arduino DWT_DELAY_DISABLED)
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    // Electrical self-check: verify PB1 is neither shorted low nor held high
    GPIOB->BSRR = GPIO_PIN_1;
    __NOP(); __NOP(); __NOP(); __NOP();
    const bool highOk = ((GPIOB->IDR & GPIO_PIN_1) != 0u);
    GPIOB->BSRR = (GPIO_PIN_0 | GPIO_PIN_1) << 16u;
    __NOP(); __NOP(); __NOP(); __NOP();
    const bool lowOk  = ((GPIOB->IDR & GPIO_PIN_1) == 0u);
    m_pinReadbackOk   = (highOk && lowOk);

    // Hold bus LOW >= 320 us so XL-2020RGBC-WS2812B finishes POR/reset before first frame
    const uint32_t cyclesPerUs = SystemCoreClock / 1'000'000UL;
    const uint32_t t0 = DWT->CYCCNT;
    while ((DWT->CYCCNT - t0) < (cyclesPerUs * 320UL)) {}
    m_lastRefreshMs = millis();
    return true;
#else
    m_pinReadbackOk = true;
    return true;
#endif
}

bool StatusLed::isWs2812Busy() const {
    return false;
}

void StatusLed::pollWs2812() {
#if defined(STM32G4xx)
    // Periodically refresh cached solid RGB every 500 ms (30 us frame) so D4 self-recovers
    // if initial POR happened after first boot command or after an external transient.
    if (m_hwReady && m_hasCachedRgb) {
        const uint32_t nowMs = millis();
        if ((nowMs - m_lastRefreshMs) >= 500u) {
            m_lastRefreshMs = nowMs;
            (void)transmitWs2812Frame(m_cachedR, m_cachedG, m_cachedB);
        }
    }
#endif
}

bool StatusLed::transmitWs2812Frame(uint8_t r, uint8_t g, uint8_t b) {
#if defined(STM32G4xx)
    if (!m_hwReady) {
        return false;
    }
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    const uint32_t cyclesPerUs = SystemCoreClock / 1'000'000UL;
    // Matched to XINGLIGHT XL-2020RGBC-WS2812B datasheet (Page 8):
    //   Tin0h = 0.25 us typ (<0.47 us max), T0L = 1.00 us typ
    //   Tin1h = 0.85 us typ (0.58..1.00 us), T1L = 0.40 us typ
    //   Cycle = 1.25 us (800 kHz), Reset > 80 us (we hold >= 320 us LOW)
    const uint32_t t0h = (cyclesPerUs * 250UL) / 1000UL; // ~42 cycles = 247 ns @ 170 MHz
    const uint32_t t0l = (cyclesPerUs * 1000UL) / 1000UL; // 170 cycles = 1000 ns
    const uint32_t t1h = (cyclesPerUs * 850UL) / 1000UL; // ~144 cycles = 847 ns @ 170 MHz
    const uint32_t t1l = (cyclesPerUs * 400UL) / 1000UL; // ~68 cycles = 400 ns

    const uint32_t grb = (static_cast<uint32_t>(g) << 16u) |
                         (static_cast<uint32_t>(r) << 8u)  |
                         static_cast<uint32_t>(b);
    const uint32_t setMask = GPIO_PIN_0 | GPIO_PIN_1;
    const uint32_t clrMask = setMask << 16u;

    // Pre-frame reset guarantee (> 120 us LOW) with interrupts enabled
    GPIOB->BSRR = clrMask;
    const uint32_t rstPre = DWT->CYCCNT;
    while ((DWT->CYCCNT - rstPre) < (cyclesPerUs * 120UL)) {}

    // 24 bits * 1.25 us = ~30 us atomic burst (no TIM/DMA glitches, exact BSRR edges)
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    for (int i = 23; i >= 0; --i) {
        const bool isOne = ((grb & (1UL << i)) != 0u);
        const uint32_t hiCyc = isOne ? t1h : t0h;
        const uint32_t loCyc = isOne ? t1l : t0l;

        const uint32_t tEdge = DWT->CYCCNT;
        GPIOB->BSRR = setMask;
        while ((DWT->CYCCNT - tEdge) < hiCyc) {}

        const uint32_t tFall = DWT->CYCCNT;
        GPIOB->BSRR = clrMask;
        while ((DWT->CYCCNT - tFall) < loCyc) {}
    }
    if (primask == 0u) {
        __enable_irq();
    }

    // Post-frame reset latch (>= 120 us LOW; XL-2020RGBC-WS2812B requires >= 80 us)
    const uint32_t rstPost = DWT->CYCCNT;
    while ((DWT->CYCCNT - rstPost) < (cyclesPerUs * 120UL)) {}
    return true;
#else
    (void)r; (void)g; (void)b;
    return true;
#endif
}

bool StatusLed::writeWs2812Rgb(uint8_t r, uint8_t g, uint8_t b) {
    m_cachedR = r;
    m_cachedG = g;
    m_cachedB = b;
    m_hasCachedRgb = true;
#if defined(STM32G4xx)
    m_lastRefreshMs = millis();
#endif
    return transmitWs2812Frame(r, g, b);
}

} // namespace Drivers
} // namespace MagSense
