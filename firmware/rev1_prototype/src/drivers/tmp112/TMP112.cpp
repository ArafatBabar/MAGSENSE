#include "drivers/tmp112/TMP112.h"

namespace MagSense {

TMP112::TMP112(TwoWire& wire, uint8_t address)
    : m_wire(wire), m_address(address), m_initialized(false)
{
}

bool TMP112::begin() {
    m_wire.begin(); // Ensure Wire is started
    
    // Quick probe: try to read the config register to see if sensor is alive
    uint16_t config = 0;
    if (!readRegister(Tmp112::Reg::kConfig, config)) {
        return false;
    }

    // Default configuration (12-bit, continuous conversion)
    m_initialized = true;
    return true;
}

bool TMP112::readTemperatureC(float& tempC) {
    if (!m_initialized) {
        return false;
    }

    uint16_t rawData = 0;
    if (!readRegister(Tmp112::Reg::kTemperature, rawData)) {
        return false;
    }

    // TMP112 returns 12-bit two's complement, left-justified in 16 bits.
    // MSB is rawData >> 8, LSB is rawData & 0xFF.
    // We can cast the 16-bit to int16_t, then shift right by 4 to get the signed 12-bit integer.
    int16_t signedTemp = static_cast<int16_t>(rawData) >> 4;
    
    tempC = static_cast<float>(signedTemp) * Tmp112::Reg::kCelsiusPerLsb;
    return true;
}

bool TMP112::setConversionRate(uint8_t rateMask) {
    uint16_t config = 0;
    if (!readRegister(Tmp112::Reg::kConfig, config)) {
        return false;
    }

    // Mask out the old CR bits (bits 7 and 6 of LSB, which is byte 2)
    // Remember config is (MSB << 8) | LSB
    config &= ~(Tmp112::Reg::Config::kCrMask); 
    
    // Insert new rate mask into LSB
    config |= rateMask;

    return writeRegister(Tmp112::Reg::kConfig, config);
}

bool TMP112::readRegister(uint8_t reg, uint16_t& value) {
    m_wire.beginTransmission(m_address);
    m_wire.write(reg);
    if (m_wire.endTransmission(false) != 0) { // restart for read
        return false;
    }

    if (m_wire.requestFrom(m_address, static_cast<uint8_t>(2)) != 2) {
        return false;
    }

    uint8_t msb = m_wire.read();
    uint8_t lsb = m_wire.read();
    value = (static_cast<uint16_t>(msb) << 8) | lsb;
    
    return true;
}

bool TMP112::writeRegister(uint8_t reg, uint16_t value) {
    m_wire.beginTransmission(m_address);
    m_wire.write(reg);
    m_wire.write(static_cast<uint8_t>(value >> 8));   // MSB
    m_wire.write(static_cast<uint8_t>(value & 0xFF)); // LSB
    return (m_wire.endTransmission() == 0);
}

} // namespace MagSense
