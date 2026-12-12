/**
 * @file MMC5983MA.cpp
 * @brief MMC5983MA magnetometer driver implementation (Rev 2.0).
 *
 * @author MagSense Project
 * @license MIT
 */

#include "drivers/mmc5983ma/MMC5983MA.h"
#include <Arduino.h>

namespace MagSense {
namespace MMC5983MA {

MMC5983MA::MMC5983MA(uint32_t csPin, SPIClass& spi, uint32_t freqHz)
    : m_transport(csPin, spi, freqHz)
    , m_accessor(m_transport)
    , m_csPin(csPin)
{}

Result MMC5983MA::begin() {
    m_transport.begin();

    Result r = m_accessor.softReset();
    if (r != Result::Ok) {
        m_lastResult = r;
        return r;
    }

    delay(Reg::Timing::kPowerUpMs);

    r = m_accessor.verifyProductId();
    if (r != Result::Ok) {
        m_lastResult = r;
        return r;
    }

    r = m_accessor.issueSET();
    if (r != Result::Ok) {
        m_lastResult = r;
        return r;
    }

    m_initialized = true;
    m_lastResult  = Result::Ok;
    return Result::Ok;
}

Result MMC5983MA::readProductIdRaw(uint8_t& id) const {
    return m_accessor.readProductId(id);
}

Result MMC5983MA::setSRMode(SRMode mode) {
    if (!m_initialized) return Result::NotInitialized;
    m_lastResult = m_accessor.setAutoSREnabled(mode == SRMode::Auto);
    return m_lastResult;
}

Result MMC5983MA::setBandwidth(Bandwidth bw) {
    if (!m_initialized) return Result::NotInitialized;
    m_lastResult = m_accessor.setBandwidth(static_cast<uint8_t>(bw));
    return m_lastResult;
}

Result MMC5983MA::enableContinuousMode(ContinuousRate rate) {
    if (!m_initialized) return Result::NotInitialized;
    m_lastResult = m_accessor.enableContinuousMode(static_cast<uint8_t>(rate));
    return m_lastResult;
}

Result MMC5983MA::disableContinuousMode() {
    if (!m_initialized) return Result::NotInitialized;
    m_lastResult = m_accessor.disableContinuousMode();
    return m_lastResult;
}

Result MMC5983MA::update() {
    if (!m_initialized) return Result::NotInitialized;

    Result r = m_accessor.triggerMagMeasurement();
    if (r != Result::Ok) { m_lastResult = r; return r; }

    r = m_accessor.waitMagMeasDone();
    if (r != Result::Ok) { m_lastResult = r; return r; }

    return readFromSensor();
}

Result MMC5983MA::triggerMeasurement() {
    if (!m_initialized) return Result::NotInitialized;
    m_lastResult = m_accessor.triggerMagMeasurement();
    return m_lastResult;
}

bool MMC5983MA::dataReady() const {
    if (!m_initialized) return false;
    uint8_t status = 0u;
    if (m_accessor.readStatus(status) != Result::Ok) return false;
    return (status & Reg::Status::kMeasMagDone) != 0u;
}

Result MMC5983MA::waitMeasurementDone(uint32_t timeoutMs) const {
    if (!m_initialized) return Result::NotInitialized;
    return m_accessor.waitMagMeasDone(timeoutMs);
}

Result MMC5983MA::readFromSensor() {
    if (!m_initialized) return Result::NotInitialized;

    const Result r = m_accessor.readRawMagCounts(m_raw.x, m_raw.y, m_raw.z);
    if (r != Result::Ok) { m_lastResult = r; return r; }

    updateFieldCache();
    m_lastResult = Result::Ok;
    return Result::Ok;
}

Result MMC5983MA::updateTemperature() {
    if (!m_initialized) return Result::NotInitialized;

    Result r = m_accessor.triggerTempMeasurement();
    if (r != Result::Ok) { m_lastResult = r; return r; }

    r = m_accessor.waitTempMeasDone(Reg::Timing::kMeasurementTimeoutMs);
    if (r != Result::Ok) { m_lastResult = r; return r; }

    return readTemperatureFromSensor();
}

Result MMC5983MA::triggerTemperature() {
    if (!m_initialized) return Result::NotInitialized;
    m_lastResult = m_accessor.triggerTempMeasurement();
    return m_lastResult;
}

bool MMC5983MA::tempReady() const {
    if (!m_initialized) return false;
    uint8_t status = 0u;
    if (m_accessor.readStatus(status) != Result::Ok) return false;
    return (status & Reg::Status::kMeasTempDone) != 0u;
}

Result MMC5983MA::readTemperatureFromSensor() {
    if (!m_initialized) return Result::NotInitialized;

    uint8_t raw = 0u;
    const Result r = m_accessor.readRawTemperature(raw);
    if (r != Result::Ok) { m_lastResult = r; return r; }

    m_temperatureC = static_cast<float>(raw) * Reg::TempScale::kCoefficient
                   + Reg::TempScale::kOffset;
    m_lastResult = Result::Ok;
    return Result::Ok;
}

Result MMC5983MA::performSET() {
    if (!m_initialized) return Result::NotInitialized;
    m_lastResult = m_accessor.issueSET();
    return m_lastResult;
}

Result MMC5983MA::performRESET() {
    if (!m_initialized) return Result::NotInitialized;
    m_lastResult = m_accessor.issueRESET();
    return m_lastResult;
}

MagneticField MMC5983MA::fieldUT() const {
    return MagneticField{
        m_fieldGauss.x * 100.0f,
        m_fieldGauss.y * 100.0f,
        m_fieldGauss.z * 100.0f
    };
}

MagneticField MMC5983MA::fieldGauss() const {
    return m_fieldGauss;
}

RawCounts MMC5983MA::rawCounts() const {
    return m_raw;
}

float MMC5983MA::temperatureC() const {
    return m_temperatureC;
}

Result MMC5983MA::lastResult() const {
    return m_lastResult;
}

uint32_t MMC5983MA::csPin() const {
    return m_csPin;
}

bool MMC5983MA::isInitialized() const {
    return m_initialized;
}

float MMC5983MA::countsToGauss(uint32_t rawCount) {
    const int32_t signedCount =
        static_cast<int32_t>(rawCount) - static_cast<int32_t>(Reg::Scale::kZeroFieldCounts);
    return static_cast<float>(signedCount) * Reg::Scale::kGaussPerCount;
}

void MMC5983MA::updateFieldCache() {
    m_fieldGauss.x = countsToGauss(m_raw.x);
    m_fieldGauss.y = countsToGauss(m_raw.y);
    m_fieldGauss.z = countsToGauss(m_raw.z);
}

} // namespace MMC5983MA
} // namespace MagSense
