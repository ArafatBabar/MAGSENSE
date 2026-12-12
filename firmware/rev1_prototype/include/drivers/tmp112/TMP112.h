#pragma once

#include <Arduino.h>
#include <Wire.h>
#include "drivers/tmp112/Registers.h"

namespace MagSense {

/**
 * @brief Simple driver for the TMP112 I2C temperature sensor.
 */
class TMP112 {
public:
    /**
     * @brief Construct the driver.
     * @param wire     The TwoWire instance to use (default: Wire).
     * @param address  The I2C address of the sensor (default: 0x48).
     */
    explicit TMP112(TwoWire& wire = Wire, uint8_t address = Tmp112::Reg::kDefaultI2cAddress);

    /**
     * @brief Initialize the sensor.
     * @return true if the sensor is found and successfully configured, false otherwise.
     */
    bool begin();

    /**
     * @brief Read the current temperature in degrees Celsius.
     * @param[out] tempC The read temperature.
     * @return true on successful read, false on I2C error.
     */
    bool readTemperatureC(float& tempC);

    /**
     * @brief Set the conversion rate (sampling frequency).
     * @param rateMask One of Reg::Config::kRate...
     * @return true on success, false on I2C error.
     */
    bool setConversionRate(uint8_t rateMask);

private:
    TwoWire& m_wire;
    uint8_t m_address;
    bool m_initialized;

    bool readRegister(uint8_t reg, uint16_t& value);
    bool writeRegister(uint8_t reg, uint16_t value);
};

} // namespace MagSense
