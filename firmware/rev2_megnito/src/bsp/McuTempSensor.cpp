/**
 * @file McuTempSensor.cpp
 * @brief STM32G431CB internal temperature sensor implementation.
 *
 * @author MagSense Project
 * @license MIT
 */

#include "bsp/McuTempSensor.h"

namespace MagSense {
namespace Bsp {

void McuTempSensor::begin() {
#if defined(STM32G4xx) && defined(ATEMP)
    analogReadResolution(12);
    m_initialized = true;
#else
    m_initialized = false;
#endif
}

float McuTempSensor::readCelsius() {
#if defined(STM32G4xx) && defined(ATEMP)
    if (!m_initialized) {
        return 0.0f;
    }

    // DS12589 Table 5: Calibration acquired at VDDA = VREF+ = 3.0 V
    const uint16_t tsCal1 = *reinterpret_cast<const volatile uint16_t*>(0x1FFF75A8UL);
    const uint16_t tsCal2 = *reinterpret_cast<const volatile uint16_t*>(0x1FFF75CAUL);

    const uint32_t rawAdc = analogRead(ATEMP);
    // Scale raw 12-bit reading from VDDA = 3.3 V to 3.0 V reference basis
    const float scaledAdc = static_cast<float>(rawAdc) * (3.3f / 3.0f);

    if (tsCal2 > tsCal1) {
        return ((110.0f - 30.0f) / static_cast<float>(tsCal2 - tsCal1))
             * (scaledAdc - static_cast<float>(tsCal1)) + 30.0f;
    }
    return 0.0f;
#else
    return 25.0f;
#endif
}

} // namespace Bsp
} // namespace MagSense
