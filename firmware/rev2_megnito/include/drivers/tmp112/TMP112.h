/**
 * @file TMP112.h
 * @brief Non-blocking, presence-aware I2C3 driver for TMP112xxDRL (U1).
 *
 * Because U1 and pull-ups R6/R7/R8 are unpopulated on the initial Megnito PCB,
 * begin() performs a quick bus probe and cleanly marks the sensor absent
 * without stalling or failing system startup.
 *
 * @author MagSense Project
 * @license MIT
 */

#pragma once

#include <Arduino.h>
#include <Wire.h>
#include "drivers/tmp112/Registers.h"

namespace MagSense {

class TMP112 {
public:
    explicit TMP112(TwoWire& wire, uint8_t address = Tmp112::Reg::kDefaultI2cAddress);

    bool begin();
    void setBusAvailable(bool available) { m_busAvailable = available; }
    bool isPresent() const { return m_initialized; }
    bool readTemperatureC(float& tempC);
    bool setConversionRate(uint8_t rateMask);

private:
    TwoWire& m_wire;
    uint8_t  m_address;
    bool     m_busAvailable{true};
    bool     m_initialized{false};

    bool readRegister(uint8_t reg, uint16_t& value);
    bool writeRegister(uint8_t reg, uint16_t value);
};

} // namespace MagSense
