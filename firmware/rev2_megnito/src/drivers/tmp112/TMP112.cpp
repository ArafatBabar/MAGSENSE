/**
 * @file TMP112.cpp
 * @brief TMP112 temperature sensor driver implementation.
 *
 * @author MagSense Project
 * @license MIT
 */

#include "drivers/tmp112/TMP112.h"

namespace MagSense {

TMP112::TMP112(TwoWire& wire, uint8_t address)
    : m_wire(wire)
    , m_address(address)
{}

bool TMP112::begin() {
    m_initialized = false;
    if (!m_busAvailable) {
        return false;
    }

    // Quick ACK probe first — safe when pull-ups R6/R7 are unpopulated
    m_wire.beginTransmission(m_address);
    if (m_wire.endTransmission() != 0) {
        return false;
    }

    uint16_t config = 0u;
    if (!readRegister(Tmp112::Reg::kConfig, config)) {
        return false;
    }

    m_initialized = true;
    return true;
}

bool TMP112::readTemperatureC(float& tempC) {
    if (!m_initialized) {
        return false;
    }

    uint16_t rawData = 0u;
    if (!readRegister(Tmp112::Reg::kTemperature, rawData)) {
        return false;
    }

    const int16_t signedTemp = static_cast<int16_t>(rawData) >> 4;
    tempC = static_cast<float>(signedTemp) * Tmp112::Reg::kCelsiusPerLsb;
    return true;
}

bool TMP112::setConversionRate(uint8_t rateMask) {
    if (!m_initialized) {
        return false;
    }

    uint16_t config = 0u;
    if (!readRegister(Tmp112::Reg::kConfig, config)) {
        return false;
    }

    config &= static_cast<uint16_t>(~Tmp112::Reg::Config::kCrMask);
    config |= rateMask;
    return writeRegister(Tmp112::Reg::kConfig, config);
}

bool TMP112::readRegister(uint8_t reg, uint16_t& value) {
    m_wire.beginTransmission(m_address);
    m_wire.write(reg);
    if (m_wire.endTransmission(false) != 0) {
        return false;
    }

    if (m_wire.requestFrom(m_address, static_cast<uint8_t>(2u)) != 2u) {
        return false;
    }

    const uint8_t msb = m_wire.read();
    const uint8_t lsb = m_wire.read();
    value = (static_cast<uint16_t>(msb) << 8u) | lsb;
    return true;
}

bool TMP112::writeRegister(uint8_t reg, uint16_t value) {
    m_wire.beginTransmission(m_address);
    m_wire.write(reg);
    m_wire.write(static_cast<uint8_t>(value >> 8u));
    m_wire.write(static_cast<uint8_t>(value & 0xFFu));
    return (m_wire.endTransmission() == 0);
}

} // namespace MagSense
