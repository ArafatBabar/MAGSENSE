/**
 * @file SensorArrayManager.cpp
 * @brief Synchronized 5-sensor acquisition manager implementation.
 *
 * @author MagSense Project
 * @license MIT
 */

#include "core/SensorArrayManager.h"
#include <Arduino.h>

namespace MagSense {
namespace Core {

SensorArrayManager::SensorArrayManager(MMC5983MA::MMC5983MA* const* sensors,
                                       TMP112* tmp112,
                                       Bsp::McuTempSensor* mcuTemp)
    : m_sensors(sensors)
    , m_tmp112(tmp112)
    , m_mcuTemp(mcuTemp)
{}

size_t SensorArrayManager::beginAll() {
    m_initMask     = 0u;
    m_workingCount = 0u;

    for (size_t i = 0u; i < Board::MagSpi::kSensorCount; ++i) {
        m_sensorOk[i] = false;
        if (!m_sensors[i]) continue;

        MMC5983MA::Result res = MMC5983MA::Result::SpiError;
        for (int retry = 0; retry < 3; ++retry) {
            res = m_sensors[i]->begin();
            if (res == MMC5983MA::Result::Ok) break;
            delay(25);
        }

        if (res == MMC5983MA::Result::Ok) {
            m_sensors[i]->setSRMode(m_autoSrEnabled
                                        ? MMC5983MA::SRMode::Auto
                                        : MMC5983MA::SRMode::None);
            m_sensors[i]->setBandwidth(m_bandwidth);
            m_sensorOk[i] = true;
            m_initMask   |= static_cast<uint8_t>(1u << i);
            ++m_workingCount;
        }
    }

    if (m_tmp112) {
        m_tmp112Present = m_tmp112->begin();
    } else {
        m_tmp112Present = false;
    }

    if (m_mcuTemp) {
        m_mcuTemp->begin();
        m_cachedMcuTempC = m_mcuTemp->readCelsius();
    }

    // Seed initial temperature
    updateTemperaturesIfDue(millis() + 1000u, true);
    return m_workingCount;
}

void SensorArrayManager::printDiagnostics(Stream& out) const {
    out.println("\n========== MEGNITO REV 2.0 HARDWARE DIAGNOSTICS ==========");
    out.print("Board: "); out.println(Board::kBoardName);
    out.print("MCU:   "); out.print(Board::kMcuName);
    out.print(" @ "); out.print(SystemCoreClock / 1000000UL); out.println(" MHz");
    out.print("SPI1 Clock: "); out.print(Board::MagSpi::kSpiClockHz / 1000000UL); out.println(" MHz");
    out.println("----------------------------------------------------------");

    for (size_t i = 0u; i < Board::MagSpi::kSensorCount; ++i) {
        uint8_t id = 0x00u;
        if (m_sensors[i]) {
            m_sensors[i]->readProductIdRaw(id);
        }
        out.print("  ["); out.print(i); out.print("] ");
        out.print(Board::kSensors[i].name);
        out.print(" (pos="); out.print(Board::kSensors[i].posXmm, 0);
        out.print(","); out.print(Board::kSensors[i].posYmm, 0);
        out.print("mm) ID=0x");
        if (id < 16u) out.print('0');
        out.print(id, HEX);
        out.println(m_sensorOk[i] ? " -> OK" : " -> NOT FOUND");
    }

    out.print("TMP112 (I2C3 @ 0x48): ");
    out.println(m_tmp112Present ? "DETECTED" : "NOT POPULATED (using fallback temp)");
    out.print("Button S1 (PB10):     ");
    if (digitalRead(Board::Ui::kButtonPin) == LOW) {
        out.println("PRESSED");
    } else {
        out.println(Board::kButtonExpectedOnPcb ? "RELEASED" : "RELEASED / UNPOPULATED");
    }
    out.print("MCU Die Temp:         ");
    out.print(m_cachedMcuTempC, 2); out.println(" C");
    out.println("==========================================================\n");
}

bool SensorArrayManager::setBandwidth(MMC5983MA::Bandwidth bw) {
    m_bandwidth = bw;
    bool allOk = true;
    for (size_t i = 0u; i < Board::MagSpi::kSensorCount; ++i) {
        if (m_sensorOk[i]) {
            allOk &= (m_sensors[i]->setBandwidth(bw) == MMC5983MA::Result::Ok);
        }
    }
    return allOk;
}

bool SensorArrayManager::ensureBandwidthAtLeast(MMC5983MA::Bandwidth minBw) {
    if (static_cast<uint8_t>(m_bandwidth) < static_cast<uint8_t>(minBw)) {
        return setBandwidth(minBw);
    }
    return true;
}

bool SensorArrayManager::setAutoSR(bool enable) {
    m_autoSrEnabled = enable;
    bool allOk = true;
    for (size_t i = 0u; i < Board::MagSpi::kSensorCount; ++i) {
        if (m_sensorOk[i]) {
            allOk &= (m_sensors[i]->setSRMode(enable ? MMC5983MA::SRMode::Auto
                                                     : MMC5983MA::SRMode::None)
                      == MMC5983MA::Result::Ok);
        }
    }
    return allOk;
}

bool SensorArrayManager::setContinuousMode(bool enable, MMC5983MA::ContinuousRate rate) {
    m_continuousMode = enable;
    if (enable) {
        if (rate == MMC5983MA::ContinuousRate::Hz1000) {
            ensureBandwidthAtLeast(MMC5983MA::Bandwidth::Hz800);
        } else if (rate == MMC5983MA::ContinuousRate::Hz200) {
            ensureBandwidthAtLeast(MMC5983MA::Bandwidth::Hz400);
        }
    }
    bool allOk = true;
    for (size_t i = 0u; i < Board::MagSpi::kSensorCount; ++i) {
        if (!m_sensorOk[i]) continue;
        const auto res = enable ? m_sensors[i]->enableContinuousMode(rate)
                                : m_sensors[i]->disableContinuousMode();
        allOk &= (res == MMC5983MA::Result::Ok);
    }
    return allOk;
}

bool SensorArrayManager::degaussAll() {
    bool allOk = true;
    for (size_t i = 0u; i < Board::MagSpi::kSensorCount; ++i) {
        if (m_sensorOk[i]) {
            allOk &= (m_sensors[i]->performSET() == MMC5983MA::Result::Ok);
        }
    }
    return allOk;
}

void SensorArrayManager::updateTemperaturesIfDue(uint32_t nowMs, bool allowBlocking) {
    if (!allowBlocking) {
        return;
    }
    if ((nowMs - m_lastTempReadMs) < 1000u && m_lastTempReadMs != 0u) {
        return;
    }
    const bool initialSeed = (m_lastTempReadMs == 0u);
    m_lastTempReadMs = nowMs;

    if (m_tmp112Present && m_tmp112) {
        float t = 0.0f;
        if (m_tmp112->readTemperatureC(t)) {
            m_cachedBoardTempC = t;
            m_tempSource       = Protocol::TempSource::Tmp112;
            if (initialSeed && m_mcuTemp) m_cachedMcuTempC = m_mcuTemp->readCelsius();
            return;
        }
    }

    // Fallback 1: MMC5983MA on-chip Tout (~1.15 ms) fits cleanly in 10 ms/20 ms frame windows after mag read
    if (!m_continuousMode) {
        for (size_t i = 0u; i < Board::MagSpi::kSensorCount; ++i) {
            if (m_sensorOk[i] && m_sensors[i]->updateTemperature() == MMC5983MA::Result::Ok) {
                m_cachedBoardTempC = m_sensors[i]->temperatureC();
                m_tempSource       = Protocol::TempSource::Mmc5983ma;
                if (initialSeed && m_mcuTemp) m_cachedMcuTempC = m_mcuTemp->readCelsius();
                return;
            }
        }
    }

    // Fallback 2: STM32G431 internal die temperature
    if (m_mcuTemp) {
        m_cachedMcuTempC = m_mcuTemp->readCelsius();
    }
    m_cachedBoardTempC = m_cachedMcuTempC;
    m_tempSource       = Protocol::TempSource::McuDie;
}

ArrayFrame SensorArrayManager::acquireFrame(bool allowTempPoll) {
    ArrayFrame frame{};
    const uint32_t nowMs = millis();

    if (!m_continuousMode) {
        // Simultaneous trigger across all active sensors (~15 us total on SPI1 @ 5 MHz)
        for (size_t i = 0u; i < Board::MagSpi::kSensorCount; ++i) {
            if (m_sensorOk[i]) {
                m_sensors[i]->triggerMeasurement();
            }
        }
        frame.timestampUs = micros();

        // Wait once in parallel for conversions to finish, then burst read all active sensors
        for (size_t i = 0u; i < Board::MagSpi::kSensorCount; ++i) {
            if (!m_sensorOk[i]) continue;
            if (m_sensors[i]->waitMeasurementDone() == MMC5983MA::Result::Ok &&
                m_sensors[i]->readFromSensor() == MMC5983MA::Result::Ok) {
                const auto f = m_sensors[i]->fieldUT();
                frame.magX[i] = f.x;
                frame.magY[i] = f.y;
                frame.magZ[i] = f.z;
                frame.activeMask |= static_cast<uint8_t>(1u << i);
            }
        }
    } else {
        frame.timestampUs = micros();
        for (size_t i = 0u; i < Board::MagSpi::kSensorCount; ++i) {
            if (!m_sensorOk[i]) continue;
            if (m_sensors[i]->dataReady() &&
                m_sensors[i]->readFromSensor() == MMC5983MA::Result::Ok) {
                const auto f = m_sensors[i]->fieldUT();
                frame.magX[i] = f.x;
                frame.magY[i] = f.y;
                frame.magZ[i] = f.z;
                frame.activeMask |= static_cast<uint8_t>(1u << i);
            }
        }
    }

    // Update cached temperature AFTER capturing frame.timestampUs and mag data
    updateTemperaturesIfDue(nowMs, allowTempPoll);
    frame.temperatureC = m_cachedBoardTempC;
    frame.mcuTempC     = m_cachedMcuTempC;
    frame.tempSource   = m_tempSource;

    return frame;
}

} // namespace Core
} // namespace MagSense
