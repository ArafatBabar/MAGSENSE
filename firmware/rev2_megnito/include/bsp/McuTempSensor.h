/**
 * @file McuTempSensor.h
 * @brief STM32G431CB internal die temperature sensor reader (ADC1_IN16).
 *
 * Uses factory calibration constants TS_CAL1 (0x1FFF75A8, 30C @ 3.0V) and
 * TS_CAL2 (0x1FFF75CA, 110C @ 3.0V) from DS12589 Table 5, scaled to VDDA = 3.3V.
 *
 * @author MagSense Project
 * @license MIT
 */

#pragma once

#include <Arduino.h>
#include <stdint.h>

namespace MagSense {
namespace Bsp {

class McuTempSensor {
public:
    void  begin();
    float readCelsius();

private:
    bool m_initialized{false};
};

} // namespace Bsp
} // namespace MagSense
