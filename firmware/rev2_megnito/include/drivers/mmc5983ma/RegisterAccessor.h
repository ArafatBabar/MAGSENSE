/**
 * @file RegisterAccessor.h
 * @brief Shadow-register-safe accessor for MMC5983MA registers.
 *
 * @author MagSense Project
 * @license MIT
 */

#pragma once

#include "drivers/mmc5983ma/SpiTransport.h"
#include "drivers/mmc5983ma/Registers.h"

namespace MagSense {
namespace MMC5983MA {

class RegisterAccessor {
public:
    explicit RegisterAccessor(const SpiTransport& transport);

    RegisterAccessor(const RegisterAccessor&) = delete;
    RegisterAccessor& operator=(const RegisterAccessor&) = delete;

    Result readProductId(uint8_t& id) const;
    Result verifyProductId() const;
    Result readStatus(uint8_t& status) const;

    Result waitMagMeasDone(uint32_t timeoutMs = Reg::Timing::kMeasurementTimeoutMs) const;
    Result waitTempMeasDone(uint32_t timeoutMs = Reg::Timing::kMeasurementTimeoutMs) const;

    Result issueSET();
    Result issueRESET();
    Result setAutoSREnabled(bool enable);
    Result triggerMagMeasurement();
    Result triggerTempMeasurement();
    Result setBandwidth(uint8_t bwBits);
    Result enableContinuousMode(uint8_t freqBits);
    Result disableContinuousMode();
    Result softReset();

    Result readRawMagCounts(uint32_t& rawX, uint32_t& rawY, uint32_t& rawZ) const;
    Result readRawTemperature(uint8_t& rawTemp) const;

private:
    const SpiTransport& m_transport;

    uint8_t m_shadowCtrl0{0x00u};
    uint8_t m_shadowCtrl1{0x00u};
    uint8_t m_shadowCtrl2{0x00u};
    uint8_t m_shadowCtrl3{0x00u};
};

} // namespace MMC5983MA
} // namespace MagSense
