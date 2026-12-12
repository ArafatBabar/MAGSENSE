/**
 * @file RegisterAccessor.cpp
 * @brief MMC5983MA register accessor implementation.
 *
 * @author MagSense Project
 * @license MIT
 */

#include "drivers/mmc5983ma/RegisterAccessor.h"
#include <Arduino.h>

namespace MagSense {
namespace MMC5983MA {

RegisterAccessor::RegisterAccessor(const SpiTransport& transport)
    : m_transport(transport)
{}

Result RegisterAccessor::readProductId(uint8_t& id) const {
    return m_transport.readRegister(Reg::kProductId, id);
}

Result RegisterAccessor::verifyProductId() const {
    uint8_t id = 0u;
    const Result r = m_transport.readRegister(Reg::kProductId, id);
    if (r != Result::Ok) return r;
    return (id == Reg::kExpectedProductId) ? Result::Ok : Result::InvalidDevice;
}

Result RegisterAccessor::readStatus(uint8_t& status) const {
    return m_transport.readRegister(Reg::kStatus, status);
}

Result RegisterAccessor::waitMagMeasDone(uint32_t timeoutMs) const {
    const uint32_t start = millis();
    while ((millis() - start) < timeoutMs) {
        uint8_t status = 0u;
        const Result r = readStatus(status);
        if (r != Result::Ok) return r;
        if ((status & Reg::Status::kMeasMagDone) != 0u) return Result::Ok;
        delayMicroseconds(50u);
    }
    return Result::Timeout;
}

Result RegisterAccessor::waitTempMeasDone(uint32_t timeoutMs) const {
    const uint32_t start = millis();
    while ((millis() - start) < timeoutMs) {
        uint8_t status = 0u;
        const Result r = readStatus(status);
        if (r != Result::Ok) return r;
        if ((status & Reg::Status::kMeasTempDone) != 0u) return Result::Ok;
        delayMicroseconds(50u);
    }
    return Result::Timeout;
}

Result RegisterAccessor::issueSET() {
    const Result r = m_transport.writeRegister(Reg::kControl0, Reg::Ctrl0::kSet);
    if (r != Result::Ok) return r;
    delayMicroseconds(Reg::Timing::kSetResetUs);
    const Result r2 = m_transport.writeRegister(Reg::kControl0, m_shadowCtrl0);
    delay(Reg::Timing::kCapRechargeMs);
    return r2;
}

Result RegisterAccessor::issueRESET() {
    const Result r = m_transport.writeRegister(Reg::kControl0, Reg::Ctrl0::kReset);
    if (r != Result::Ok) return r;
    delayMicroseconds(Reg::Timing::kSetResetUs);
    const Result r2 = m_transport.writeRegister(Reg::kControl0, m_shadowCtrl0);
    delay(Reg::Timing::kCapRechargeMs);
    return r2;
}

Result RegisterAccessor::setAutoSREnabled(bool enable) {
    if (enable) {
        m_shadowCtrl0 |= Reg::Ctrl0::kAutoSrEn;
    } else {
        m_shadowCtrl0 &= static_cast<uint8_t>(~Reg::Ctrl0::kAutoSrEn);
    }
    return m_transport.writeRegister(Reg::kControl0, m_shadowCtrl0);
}

Result RegisterAccessor::triggerMagMeasurement() {
    const uint8_t val = static_cast<uint8_t>(m_shadowCtrl0 | Reg::Ctrl0::kTakeMeasM);
    return m_transport.writeRegister(Reg::kControl0, val);
}

Result RegisterAccessor::triggerTempMeasurement() {
    const uint8_t val = static_cast<uint8_t>(m_shadowCtrl0 | Reg::Ctrl0::kTakeMeasT);
    return m_transport.writeRegister(Reg::kControl0, val);
}

Result RegisterAccessor::setBandwidth(uint8_t bwBits) {
    if (bwBits > Reg::Ctrl1::kBwMask) return Result::InvalidArgument;
    m_shadowCtrl1 = static_cast<uint8_t>((m_shadowCtrl1 & ~Reg::Ctrl1::kBwMask) | bwBits);
    return m_transport.writeRegister(Reg::kControl1, m_shadowCtrl1);
}

Result RegisterAccessor::enableContinuousMode(uint8_t freqBits) {
    if (freqBits > Reg::Ctrl2::kCmFreqMask) return Result::InvalidArgument;
    m_shadowCtrl2 = static_cast<uint8_t>((m_shadowCtrl2 & ~Reg::Ctrl2::kCmFreqMask) | freqBits);
    m_shadowCtrl2 |= Reg::Ctrl2::kCmmEn;
    return m_transport.writeRegister(Reg::kControl2, m_shadowCtrl2);
}

Result RegisterAccessor::disableContinuousMode() {
    m_shadowCtrl2 &= static_cast<uint8_t>(~Reg::Ctrl2::kCmmEn);
    return m_transport.writeRegister(Reg::kControl2, m_shadowCtrl2);
}

Result RegisterAccessor::softReset() {
    const Result r = m_transport.writeRegister(Reg::kControl1, Reg::Ctrl1::kSwRst);
    if (r != Result::Ok) return r;
    m_shadowCtrl0 = 0x00u;
    m_shadowCtrl1 = 0x00u;
    m_shadowCtrl2 = 0x00u;
    m_shadowCtrl3 = 0x00u;
    return Result::Ok;
}

Result RegisterAccessor::readRawMagCounts(uint32_t& rawX,
                                           uint32_t& rawY,
                                           uint32_t& rawZ) const {
    uint8_t buf[7] = {};
    const Result r = m_transport.burstRead(Reg::kXout0, buf, sizeof(buf));
    if (r != Result::Ok) return r;

    rawX = (static_cast<uint32_t>(buf[0]) << 10u)
         | (static_cast<uint32_t>(buf[1]) <<  2u)
         | ((static_cast<uint32_t>(buf[6]) >> 6u) & 0x03u);

    rawY = (static_cast<uint32_t>(buf[2]) << 10u)
         | (static_cast<uint32_t>(buf[3]) <<  2u)
         | ((static_cast<uint32_t>(buf[6]) >> 4u) & 0x03u);

    rawZ = (static_cast<uint32_t>(buf[4]) << 10u)
         | (static_cast<uint32_t>(buf[5]) <<  2u)
         | ((static_cast<uint32_t>(buf[6]) >> 2u) & 0x03u);

    return Result::Ok;
}

Result RegisterAccessor::readRawTemperature(uint8_t& rawTemp) const {
    return m_transport.readRegister(Reg::kTout, rawTemp);
}

} // namespace MMC5983MA
} // namespace MagSense
