/**
 * @file MMC5983MA.cpp
 * @brief MMC5983MA magnetometer driver implementation.
 *
 * @author MagSense Project
 * @license MIT
 */

#include "drivers/mmc5983ma/MMC5983MA.h"
#include <Arduino.h>

namespace MagSense {
namespace MMC5983MA {

MMC5983MA::MMC5983MA(uint8_t csPin, SPIClass& spi)
    : m_transport(csPin, spi)
    , m_accessor(m_transport)
    , m_csPin(csPin)
{}

// ---------------------------------------------------------------------------
// Initialisation
// ---------------------------------------------------------------------------

Result MMC5983MA::begin() {
    m_transport.begin();

    // Soft-reset to guarantee a clean register state regardless of prior runs
    Result r = m_accessor.softReset();
    if (r != Result::Ok) {
        m_lastResult = r;
        return r;
    }

    // Wait for power-up / reset completion (datasheet §5: tPU ≤ 20 ms)
    delay(Reg::Timing::kPowerUpMs);

    // Confirm we are talking to the right device
    r = m_accessor.verifyProductId();
    if (r != Result::Ok) {
        m_lastResult = r;
        return r;
    }

    // Perform an initial SET to align magnetic domains (prevents sensor saturation / 8 Gauss reading)
    r = m_accessor.issueSET();
    if (r != Result::Ok) {
        m_lastResult = r;
        return r;
    }

    m_initialized = true;
    m_lastResult  = Result::Ok;
    return Result::Ok;
}

Result MMC5983MA::setSRMode(SRMode mode) {
    if (!m_initialized) return Result::NotInitialized;
    const bool enable = (mode == SRMode::Auto);
    m_lastResult = m_accessor.setAutoSREnabled(enable);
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

// ---------------------------------------------------------------------------
// Measurement
// ---------------------------------------------------------------------------

Result MMC5983MA::update() {
    if (!m_initialized) return Result::NotInitialized;

    Result r = m_accessor.triggerMagMeasurement();
    if (r != Result::Ok) { m_lastResult = r; return r; }

    r = m_accessor.waitMagMeasDone();
    if (r != Result::Ok) { m_lastResult = r; return r; }

    r = m_accessor.readRawMagCounts(m_raw.x, m_raw.y, m_raw.z);
    if (r != Result::Ok) { m_lastResult = r; return r; }

    updateFieldCache();
    m_lastResult = Result::Ok;
    return Result::Ok;
}

bool MMC5983MA::dataReady() const {
    uint8_t status = 0u;
    m_accessor.readStatus(status);
    return (status & Reg::Status::kMeasMagDone) != 0u;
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

    uint8_t raw = 0u;
    r = m_accessor.readRawTemperature(raw);
    if (r != Result::Ok) { m_lastResult = r; return r; }

    // T(°C) = raw × 0.8 − 75  (datasheet §7.2)
    m_temperatureC = static_cast<float>(raw) * Reg::TempScale::kCoefficient
                   + Reg::TempScale::kOffset;

    m_lastResult = Result::Ok;
    return Result::Ok;
}

// ---------------------------------------------------------------------------
// Calibration helpers
// ---------------------------------------------------------------------------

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

// ---------------------------------------------------------------------------
// Data access
// ---------------------------------------------------------------------------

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

uint8_t MMC5983MA::csPin() const {
    return m_csPin;
}

// ---------------------------------------------------------------------------
// Private helpers
// ---------------------------------------------------------------------------

float MMC5983MA::countsToGauss(uint32_t rawCount) {
    // Zero-field = 2^17 = 131072 counts (datasheet §7.1)
    const int32_t signed_count =
        static_cast<int32_t>(rawCount) - static_cast<int32_t>(Reg::Scale::kZeroFieldCounts);
    return static_cast<float>(signed_count) * Reg::Scale::kGaussPerCount;
}

void MMC5983MA::updateFieldCache() {
    m_fieldGauss.x = countsToGauss(m_raw.x);
    m_fieldGauss.y = countsToGauss(m_raw.y);
    m_fieldGauss.z = countsToGauss(m_raw.z);
}

} // namespace MMC5983MA
} // namespace MagSense
