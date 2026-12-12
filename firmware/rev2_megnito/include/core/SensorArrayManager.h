/**
 * @file SensorArrayManager.h
 * @brief Synchronized 5-sensor magnetometer & temperature acquisition manager.
 *
 * Implements simultaneous multi-sensor trigger + parallel conversion wait +
 * high-speed burst readout over SPI1, plus automatic temperature fallback:
 *   1. TMP112 (I2C3) if populated on PCB
 *   2. MMC5983MA internal Tout sensor (from first active magnetometer)
 *   3. STM32G431 internal die temperature (ADC1_IN16)
 *
 * @author MagSense Project
 * @license MIT
 */

#pragma once

#include <stdint.h>
#include <stddef.h>
#include "bsp/BoardConfig.h"
#include "bsp/McuTempSensor.h"
#include "drivers/mmc5983ma/MMC5983MA.h"
#include "drivers/tmp112/TMP112.h"
#include "protocol/Packet.h"

namespace MagSense {
namespace Core {

struct ArrayFrame {
    uint32_t timestampUs{0u};
    float    temperatureC{0.0f};
    float    mcuTempC{0.0f};
    float    magX[Board::MagSpi::kSensorCount]{};
    float    magY[Board::MagSpi::kSensorCount]{};
    float    magZ[Board::MagSpi::kSensorCount]{};
    uint8_t  activeMask{0u};
    Protocol::TempSource tempSource{Protocol::TempSource::None};
};

class SensorArrayManager {
public:
    SensorArrayManager(MMC5983MA::MMC5983MA* const* sensors,
                       TMP112* tmp112,
                       Bsp::McuTempSensor* mcuTemp);

    size_t beginAll();
    void   printDiagnostics(Stream& out) const;

    bool   setBandwidth(MMC5983MA::Bandwidth bw);
    bool   ensureBandwidthAtLeast(MMC5983MA::Bandwidth minBw);
    bool   setAutoSR(bool enable);
    bool   setContinuousMode(bool enable, MMC5983MA::ContinuousRate rate);
    bool   degaussAll();

    /// Acquire one synchronized 5-sensor frame (allowTempPoll=false at >=200 Hz keeps tight jitter)
    ArrayFrame acquireFrame(bool allowTempPoll = true);

    uint8_t activeInitMask() const { return m_initMask; }
    size_t  workingCount() const { return m_workingCount; }
    bool    isTmp112Present() const { return m_tmp112Present; }
    bool    isContinuousMode() const { return m_continuousMode; }
    bool    isAutoSrEnabled() const { return m_autoSrEnabled; }
    MMC5983MA::Bandwidth bandwidth() const { return m_bandwidth; }

private:
    MMC5983MA::MMC5983MA* const* m_sensors;
    TMP112*                      m_tmp112;
    Bsp::McuTempSensor*          m_mcuTemp;

    bool    m_sensorOk[Board::MagSpi::kSensorCount]{};
    uint8_t m_initMask{0u};
    size_t  m_workingCount{0u};
    bool    m_tmp112Present{false};
    bool    m_continuousMode{false};
    bool    m_autoSrEnabled{true};
    MMC5983MA::Bandwidth m_bandwidth{MMC5983MA::Bandwidth::Hz200};

    uint32_t m_lastTempReadMs{0u};
    float    m_cachedBoardTempC{25.0f};
    float    m_cachedMcuTempC{25.0f};
    Protocol::TempSource m_tempSource{Protocol::TempSource::McuDie};

    void updateTemperaturesIfDue(uint32_t nowMs, bool allowBlocking);
};

} // namespace Core
} // namespace MagSense
