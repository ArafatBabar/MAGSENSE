#pragma once

#include <Arduino.h>
#include "drivers/mmc5983ma/MMC5983MA.h"
#include "drivers/tmp112/TMP112.h"

namespace MagSense {
namespace Core {

/**
 * @brief Manages the FreeRTOS task responsible for polling sensors and streaming COBS-encoded USB data.
 */
class StreamingTask {
public:
    /**
     * @brief Initialize the streaming engine.
     * @param sensors Array of pointers to MMC5983MA sensors. Expected size is 5.
     * @param sensorOk Array of booleans indicating if a sensor initialized successfully. Expected size is 5.
     * @param tmp112  Pointer to the TMP112 sensor.
     * @param hz      The target streaming frequency (e.g. 100 for 100Hz).
     */
    static void begin(MMC5983MA::MMC5983MA* const* sensors, const bool* sensorOk, TMP112* tmp112, uint32_t hz = 100);

    /**
     * @brief Process commands and handle streaming loop (for non-RTOS platforms).
     *        Should be called continuously from the main loop().
     */
    static void update();

private:
    static MMC5983MA::MMC5983MA* const* s_sensors;
    static const bool* s_sensorOk;
    static TMP112* s_tmp112;
    static uint32_t s_intervalMs;
    static volatile bool s_streaming;

#if defined(ESP32)
    static TaskHandle_t s_taskHandle;
    static void taskLoop(void* pvParameters);
#else
    static uint32_t s_lastStreamTimeMs;
    static void processStreaming();
#endif

    static void streamDataPacket();
};

} // namespace Core
} // namespace MagSense
