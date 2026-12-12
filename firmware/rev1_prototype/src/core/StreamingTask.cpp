#include "core/StreamingTask.h"
#include "protocol/Packet.h"
#include "protocol/Cobs.h"

namespace MagSense {
namespace Core {

MMC5983MA::MMC5983MA* const* StreamingTask::s_sensors = nullptr;
const bool* StreamingTask::s_sensorOk = nullptr;
TMP112* StreamingTask::s_tmp112 = nullptr;
uint32_t StreamingTask::s_intervalMs = 10; // 100Hz default
volatile bool StreamingTask::s_streaming = false;

#if defined(ESP32)
TaskHandle_t StreamingTask::s_taskHandle = nullptr;
#else
uint32_t StreamingTask::s_lastStreamTimeMs = 0;
#endif

void StreamingTask::begin(MMC5983MA::MMC5983MA* const* sensors, const bool* sensorOk, TMP112* tmp112, uint32_t hz) {
    s_sensors = sensors;
    s_sensorOk = sensorOk;
    s_tmp112 = tmp112;
    if (hz > 0) {
        s_intervalMs = 1000 / hz;
    }

#if defined(ESP32)
    // Pin to Core 1 (App Core) to avoid interfering with WiFi/BT if used later
    xTaskCreatePinnedToCore(
        taskLoop,
        "StreamTask",
        4096,           // Stack size
        nullptr,        // Parameters
        5,              // Priority (higher than loop)
        &s_taskHandle,
        1               // Core 1
    );
#endif
}

void StreamingTask::update() {
    while (Serial.available() > 0) {
        int c = Serial.read();
        if (c == 'S' || c == 's') {
            if (!s_streaming) {
                s_streaming = true;
                // Don't print text here if we are about to blast binary, 
                // but one initial ACK is usually okay if Python waits for it.
                // Serial.println("[ACK] Streaming started");
            }
        } else if (c == 'P' || c == 'p') {
            s_streaming = false;
            // Wait a tiny bit for the task to finish its current loop
            delay(10);
            Serial.println("\n[ACK] Streaming paused.");
        }
    }

#if !defined(ESP32)
    processStreaming();
#endif
}

// -----------------------------------------------------------------------------
// Common data gathering and streaming routine
// -----------------------------------------------------------------------------
void StreamingTask::streamDataPacket() {
    Protocol::SensorPacket packet;
    uint8_t encodeBuffer[Protocol::kMaxEncodedPacketSize + 1]; // +1 for delimiter

    // 1. Gather Data
    packet.timestampUs = micros();
    packet.activeSensorsBitmask = 0;
    
    // Read Temperature (slower I2C, but we do it anyway for now)
    if (s_tmp112) {
        s_tmp112->readTemperatureC(packet.temperatureC);
    } else {
        packet.temperatureC = 0.0f;
    }

    // Read Magnetometers
    for (uint8_t i = 0; i < 5; ++i) {
        if (s_sensors[i] && s_sensorOk && s_sensorOk[i]) {
            // Update fetches the latest data from the sensor over SPI
            if (s_sensors[i]->update() == MagSense::MMC5983MA::Result::Ok) {
                auto field = s_sensors[i]->fieldUT();
                packet.magX[i] = field.x;
                packet.magY[i] = field.y;
                packet.magZ[i] = field.z;
                packet.activeSensorsBitmask |= (1 << i);
            } else {
                // Update failed: 10 ms wait period for fault handling
                delay(10);

                packet.magX[i] = 0.0f;
                packet.magY[i] = 0.0f;
                packet.magZ[i] = 0.0f;
            }
        } else {
            // Not initialized
            packet.magX[i] = 0.0f;
            packet.magY[i] = 0.0f;
            packet.magZ[i] = 0.0f;
        }
    }

    // 2. COBS Encode
    size_t encodedLen = Protocol::Cobs::encode(
        reinterpret_cast<const uint8_t*>(&packet),
        sizeof(packet),
        encodeBuffer
    );

    // 3. Append Delimiter
    encodeBuffer[encodedLen] = 0x00;
    encodedLen++;

    // 4. Blast over USB
    // Serial.write is thread-safe on ESP32, but it blocks if TX FIFO is full.
    // At 100Hz * 71 bytes = ~7KB/s. 921600 baud = ~92KB/s. Plenty of headroom.
    Serial.write(encodeBuffer, encodedLen);
}

// -----------------------------------------------------------------------------
// Architecture-specific loops
// -----------------------------------------------------------------------------

#if defined(ESP32)
void StreamingTask::taskLoop(void* pvParameters) {
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xFrequency = pdMS_TO_TICKS(s_intervalMs);

    for (;;) {
        // Block precisely until the next interval
        vTaskDelayUntil(&xLastWakeTime, xFrequency);

        if (!s_streaming) {
            continue; // Wait for the next tick
        }

        streamDataPacket();
    }
}
#else
void StreamingTask::processStreaming() {
    if (!s_streaming) {
        return;
    }

    uint32_t now = millis();
    if (now - s_lastStreamTimeMs >= s_intervalMs) {
        s_lastStreamTimeMs = now;
        streamDataPacket();
    }
}
#endif

} // namespace Core
} // namespace MagSense
