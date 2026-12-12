/**
 * @file test_led_manager.cpp
 * @brief Native host C++ unit tests for MagSense LedStatusManager (Stage A LED subsystem).
 */

#include <cassert>
#include <cstdio>
#include <vector>
#include "drivers/led/StatusLed.h"

using namespace MagSense::Drivers;

namespace {

struct RgbWrite {
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

class MockLedSink : public ILedHardwareSink {
public:
    bool led1{false};
    bool led2{false};
    int  led1Writes{0};
    int  led2Writes{0};
    int  rgbWrites{0};
    bool busy{false};
    std::vector<RgbWrite> history;

    void writeLed1(bool on) override {
        led1 = on;
        ++led1Writes;
    }

    void writeLed2(bool on) override {
        led2 = on;
        ++led2Writes;
    }

    bool writeWs2812Rgb(uint8_t r, uint8_t g, uint8_t b) override {
        if (busy) return false;
        ++rgbWrites;
        history.push_back({r, g, b});
        return true;
    }

    bool isWs2812Busy() const override { return busy; }
    void pollWs2812() override {}
};

LedDiagnosticInputs baseHealthyUsb(bool streaming = false) {
    LedDiagnosticInputs in{};
    in.bootComplete     = true;
    in.initializing     = false;
    in.sensorsChecked   = true;
    in.sensorsOnline    = 5u;
    in.usbConnected     = true;
    in.usbEverConnected = true;
    in.streaming        = streaming;
    return in;
}

void test_all_13_states_and_colors() {
    MockLedSink sink;
    LedStatusManager mgr(sink);

    // 1. Boot
    LedDiagnosticInputs in{};
    in.initializing = false;
    mgr.update(in, 0u);
    assert(mgr.currentState() == LedState::Boot);
    assert(mgr.lastB() > 0 && mgr.lastR() == 0 && mgr.lastG() == 0);

    // 2. Initializing
    in.initializing = true;
    mgr.update(in, 10u);
    assert(mgr.currentState() == LedState::Initializing);
    assert(mgr.led1State() == true && mgr.led2State() == false);

    // 3. UsbConnected (during init before sensor check finishes)
    in.usbConnected = true;
    mgr.update(in, 20u);
    assert(mgr.currentState() == LedState::UsbConnected);
    assert(mgr.led2State() == true);

    // 4. SensorCheck (without USB)
    in = LedDiagnosticInputs{};
    in.initializing = false;
    in.sensorCheckActive = true;
    mgr.update(in, 30u);
    assert(mgr.currentState() == LedState::SensorCheck);
    assert(mgr.lastG() > 0 && mgr.lastB() > 0 && mgr.lastR() == 0); // Cyan

    // 5. ReadyDisconnected (5/5 OK, no USB)
    in = LedDiagnosticInputs{};
    in.initializing = false;
    in.sensorsChecked = true;
    in.sensorsOnline = 5u;
    mgr.update(in, 100u);
    assert(mgr.currentState() == LedState::ReadyDisconnected);
    assert(mgr.lastR() > 0 && mgr.lastG() > 0 && mgr.lastB() == 0); // Amber
    assert(mgr.led2State() == false);

    // 6. Ready (5/5 OK, USB connected)
    in = baseHealthyUsb(false);
    mgr.update(in, 200u);
    assert(mgr.currentState() == LedState::Ready);
    assert(mgr.lastG() > mgr.lastR() && mgr.lastG() > mgr.lastB()); // Green
    assert(mgr.led2State() == true);

    // 7. Streaming
    in = baseHealthyUsb(true);
    mgr.update(in, 300u);
    assert(mgr.currentState() == LedState::Streaming);
    assert(mgr.lastG() >= 40u && mgr.lastR() == 0u);

    // 8. Paused (100 ms blip every 1500 ms on LED2, Blue on D4)
    in = baseHealthyUsb(false);
    in.pausedByHost = true;
    mgr.update(in, 1520u);
    assert(mgr.currentState() == LedState::Paused);
    assert(mgr.lastB() > mgr.lastR() && mgr.lastB() > mgr.lastG()); // Blue
    assert(mgr.led2State() == true);
    mgr.update(in, 1700u);
    assert(mgr.led2State() == false);

    // 9. Reconnecting (USB dropped after active session -> Amber pulsing + LED2 4 Hz)
    in = baseHealthyUsb(false);
    in.usbConnected = false;
    mgr.update(in, 2000u);
    assert(mgr.currentState() == LedState::Reconnecting);
    assert(mgr.lastR() > 0 && mgr.lastG() > 0 && mgr.lastB() == 0);
    assert(mgr.led2State() == true);  // 2000 % 250 = 0 < 125
    mgr.update(in, 2150u);
    assert(mgr.led2State() == false); // 2150 % 250 = 150 >= 125

    // 10. Degauss (White short pulse)
    in = baseHealthyUsb(true);
    in.degaussActive = true;
    mgr.update(in, 2500u);
    assert(mgr.currentState() == LedState::Degauss);
    assert(mgr.lastR() == mgr.lastG() && mgr.lastG() == mgr.lastB() && mgr.lastR() > 0);
    assert(mgr.led2State() == false);

    // 11. SensorWarning (degraded runtime mask or <5 sensors)
    in = baseHealthyUsb(true);
    in.sensorsOnline = 4u;
    mgr.update(in, 2600u);
    assert(mgr.currentState() == LedState::SensorWarning);
    assert(mgr.lastR() > mgr.lastG() && mgr.lastB() == 0u); // Amber warning

    // 12. CommunicationError (Red steady + double-flash burst on LED2)
    in = baseHealthyUsb(true);
    in.commError = true;
    mgr.update(in, 3020u);
    assert(mgr.currentState() == LedState::CommunicationError);
    assert(mgr.lastR() > 0u && mgr.lastG() == 0u && mgr.lastB() == 0u);
    assert(mgr.led2State() == true);  // 20 ms < 80 ms (pulse 1)
    mgr.update(in, 3100u);
    assert(mgr.led2State() == false); // 100 ms gap
    mgr.update(in, 3180u);
    assert(mgr.led2State() == true);  // 180 ms (pulse 2)
    mgr.update(in, 3500u);
    assert(mgr.led2State() == false); // off tail

    // 13. FatalError (0 sensors -> Red flash + LED1 rapid 200ms flash, LED2 OFF)
    in = baseHealthyUsb(true);
    in.sensorsOnline = 0u;
    in.fatalError = true;
    mgr.update(in, 4050u);
    assert(mgr.currentState() == LedState::FatalError);
    assert(mgr.led1State() == true && mgr.led2State() == false && mgr.lastR() > 0u);
    mgr.update(in, 4150u);
    assert(mgr.led1State() == false && mgr.led2State() == false && mgr.lastR() == 0u);
}

void test_strict_priority_hierarchy() {
    MockLedSink sink;
    LedStatusManager mgr(sink);

    // Simultaneous faults + degauss + streaming: FatalError must win
    LedDiagnosticInputs in = baseHealthyUsb(true);
    in.degaussActive = true;
    in.runtimeSensorDegraded = true;
    in.commError = true;
    in.fatalError = true;
    assert(LedStatusManager::resolveState(in) == LedState::FatalError);

    // Clear FatalError -> CommunicationError must win over SensorWarning & Degauss
    in.fatalError = false;
    assert(LedStatusManager::resolveState(in) == LedState::CommunicationError);

    // Clear CommunicationError -> SensorWarning must win over Degauss & Streaming
    in.commError = false;
    assert(LedStatusManager::resolveState(in) == LedState::SensorWarning);

    // Restore 5/5 -> Degauss must win over Reconnecting / Paused / Streaming
    in.runtimeSensorDegraded = false;
    in.usbConnected = false;
    assert(LedStatusManager::resolveState(in) == LedState::Degauss);

    // End Degauss while USB still disconnected -> Reconnecting
    in.degaussActive = false;
    assert(LedStatusManager::resolveState(in) == LedState::Reconnecting);

    // USB returns while paused -> Paused
    in.usbConnected = true;
    in.streaming = false;
    in.pausedByHost = true;
    assert(LedStatusManager::resolveState(in) == LedState::Paused);
    (void)mgr;
}

void test_no_redundant_ws2812_transmissions_and_stream_activity() {
    MockLedSink sink;
    LedStatusManager mgr(sink);
    LedDiagnosticInputs in = baseHealthyUsb(true);

    mgr.update(in, 100u);
    const int writesAfterFirst = sink.rgbWrites;
    assert(writesAfterFirst == 1);

    // Calling update 100 times in steady Streaming state must emit 0 additional WS2812B transfers
    for (uint32_t t = 105u; t <= 1000u; t += 10u) {
        mgr.notifyStreamPacketEmitted(t);
        mgr.update(in, t);
    }
    assert(sink.rgbWrites == 1);
    // While LED2 toggled cleanly at 50 ms throttle (~18 toggles in 900 ms)
    assert(sink.led2Writes >= 15);
}

void test_ws2812_busy_defers_cleanly() {
    MockLedSink sink;
    LedStatusManager mgr(sink);
    sink.busy = true;

    LedDiagnosticInputs in = baseHealthyUsb(false);
    mgr.update(in, 10u);
    assert(sink.rgbWrites == 0); // Must not block or transmit while DMA busy

    sink.busy = false;
    mgr.update(in, 20u);
    assert(sink.rgbWrites == 1); // Transmits cleanly once DMA clears
}

} // namespace

int main() {
    test_all_13_states_and_colors();
    test_strict_priority_hierarchy();
    test_no_redundant_ws2812_transmissions_and_stream_activity();
    test_ws2812_busy_defers_cleanly();
    std::printf("[PASS] All C++ firmware LedStatusManager unit tests passed.\n");
    return 0;
}
