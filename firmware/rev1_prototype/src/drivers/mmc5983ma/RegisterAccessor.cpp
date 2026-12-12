/**
 * @file RegisterAccessor.cpp
 * @brief MMC5983MA register accessor implementation.
 *
 * Control registers 0-3 are WRITE-ONLY (datasheet Rev A, pages 14-16).
 * Shadow copies track the current register state so that we can
 * modify individual fields without reading back undefined data.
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

// ---------------------------------------------------------------------------
// Identity & status
// ---------------------------------------------------------------------------

Result RegisterAccessor::verifyProductId() const {
    uint8_t id = 0u;
    const Result r = m_transport.readRegister(Reg::kProductId, id);
    if (r != Result::Ok) return r;
    if (id != Reg::kExpectedProductId) {
        Serial.print("[DEBUG] Read Product ID 0x");
        Serial.print(id, HEX);
        Serial.print(" (Expected 0x");
        Serial.print(Reg::kExpectedProductId, HEX);
        Serial.println(")");
        return Result::InvalidDevice;
    }
    return Result::Ok;
}

Result RegisterAccessor::readStatus(uint8_t& status) const {
    return m_transport.readRegister(Reg::kStatus, status);
}

Result RegisterAccessor::waitMagMeasDone(uint32_t timeoutMs) const {
    const uint32_t deadline = millis() + timeoutMs;
    while (millis() < deadline) {
        uint8_t status = 0u;
        const Result r = readStatus(status);
        if (r != Result::Ok) return r;
        if (status & Reg::Status::kMeasMagDone) return Result::Ok;
        delayMicroseconds(100u); // yield briefly without blocking RTOS
    }
    return Result::Timeout;
}

Result RegisterAccessor::waitTempMeasDone(uint32_t timeoutMs) const {
    const uint32_t deadline = millis() + timeoutMs;
    while (millis() < deadline) {
        uint8_t status = 0u;
        const Result r = readStatus(status);
        if (r != Result::Ok) return r;
        if (status & Reg::Status::kMeasTempDone) return Result::Ok;
        delayMicroseconds(100u);
    }
    return Result::Timeout;
}

// ---------------------------------------------------------------------------
// Control operations (shadow-register based — no read-modify-write)
// ---------------------------------------------------------------------------

Result RegisterAccessor::issueSET() {
    // SET is a self-clearing bit in Control 0.
    // Per datasheet: SET and RESET must not be combined with other bits in
    // the same write — write the SET bit alone.
    const Result r = m_transport.writeRegister(Reg::kControl0, Reg::Ctrl0::kSet);
    if (r != Result::Ok) return r;
    delayMicroseconds(Reg::Timing::kSetResetUs);
    // SET self-clears, so shadow doesn't retain it. But we must preserve
    // persistent bits like Auto_SR_en. Write them back.
    const Result r2 = m_transport.writeRegister(Reg::kControl0, m_shadowCtrl0);
    
    // CRITICAL: The CAP pin capacitor needs time to fully recharge (up to 50ms)
    // after a SET/RESET pulse. If we start a measurement with Auto_SR too quickly,
    // the sensor will lock up and return 0xFF data forever.
    delay(50);
    
    return r2;
}

Result RegisterAccessor::issueRESET() {
    const Result r = m_transport.writeRegister(Reg::kControl0, Reg::Ctrl0::kReset);
    if (r != Result::Ok) return r;
    delayMicroseconds(Reg::Timing::kSetResetUs);
    // RESET self-clears. Restore persistent shadow state.
    return m_transport.writeRegister(Reg::kControl0, m_shadowCtrl0);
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
    // TM_M is self-clearing — set it in the write but don't persist in shadow.
    const uint8_t val = static_cast<uint8_t>(m_shadowCtrl0 | Reg::Ctrl0::kTakeMeasM);
    return m_transport.writeRegister(Reg::kControl0, val);
}

Result RegisterAccessor::triggerTempMeasurement() {
    // TM_T is self-clearing — set it in the write but don't persist in shadow.
    const uint8_t val = static_cast<uint8_t>(m_shadowCtrl0 | Reg::Ctrl0::kTakeMeasT);
    return m_transport.writeRegister(Reg::kControl0, val);
}

Result RegisterAccessor::setBandwidth(uint8_t bwBits) {
    if (bwBits > Reg::Ctrl1::kBwMask) return Result::InvalidArgument;
    // Modify only BW bits in shadow, preserve others (X/YZ inhibit, etc.)
    m_shadowCtrl1 = static_cast<uint8_t>((m_shadowCtrl1 & ~Reg::Ctrl1::kBwMask) | bwBits);
    return m_transport.writeRegister(Reg::kControl1, m_shadowCtrl1);
}

Result RegisterAccessor::enableContinuousMode(uint8_t freqBits) {
    if (freqBits > Reg::Ctrl2::kCmFreqMask) return Result::InvalidArgument;

    // Set frequency field and enable CMM in shadow
    m_shadowCtrl2 = static_cast<uint8_t>(
        (m_shadowCtrl2 & ~Reg::Ctrl2::kCmFreqMask) | freqBits);
    m_shadowCtrl2 |= Reg::Ctrl2::kCmmEn;

    return m_transport.writeRegister(Reg::kControl2, m_shadowCtrl2);
}

Result RegisterAccessor::disableContinuousMode() {
    m_shadowCtrl2 &= static_cast<uint8_t>(~Reg::Ctrl2::kCmmEn);
    return m_transport.writeRegister(Reg::kControl2, m_shadowCtrl2);
}

Result RegisterAccessor::softReset() {
    // SW_RST self-clears; write it directly (don't contaminate shadow).
    const Result r = m_transport.writeRegister(Reg::kControl1, Reg::Ctrl1::kSwRst);
    if (r != Result::Ok) return r;

    // Reset all shadows to power-up defaults (0x00)
    m_shadowCtrl0 = 0x00u;
    m_shadowCtrl1 = 0x00u;
    m_shadowCtrl2 = 0x00u;
    m_shadowCtrl3 = 0x00u;

    return Result::Ok;
}

// ---------------------------------------------------------------------------
// Data readout
// ---------------------------------------------------------------------------

Result RegisterAccessor::readRawMagCounts(uint32_t& rawX,
                                           uint32_t& rawY,
                                           uint32_t& rawZ) const {
    // Burst-read 7 bytes: Xout0(0x00) through XYZout2(0x06)
    uint8_t buf[7] = {};
    const Result r = m_transport.burstRead(Reg::kXout0, buf, sizeof(buf));
    if (r != Result::Ok) return r;

    // Datasheet Rev A register map (pages 13-14):
    // buf[0] = reg 0x00 = Xout0   = X[17:10]
    // buf[1] = reg 0x01 = Xout1   = X[9:2]
    // buf[2] = reg 0x02 = Yout0   = Y[17:10]
    // buf[3] = reg 0x03 = Yout1   = Y[9:2]
    // buf[4] = reg 0x04 = Zout0   = Z[17:10]
    // buf[5] = reg 0x05 = Zout1   = Z[9:2]
    // buf[6] = reg 0x06 = XYZout2 = X[1:0] in [7:6], Y[1:0] in [5:4], Z[1:0] in [3:2]
    //
    // Assemble 18-bit value:
    //   raw = (MSB_reg << 10) | (LSB_reg << 2) | (lower_2_bits)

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
