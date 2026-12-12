/**
 * @file CanMotorSafety.cpp
 * @brief CAN motor-control packet validation and safety limiter implementation.
 *
 * @author MagSense Project
 * @license MIT
 */

#include "drivers/can/CanMotorSafety.h"

namespace MagSense {
namespace Drivers {

CanMotorSafety::CanMotorSafety(const CanSafetyLimits& limits)
    : m_limits(limits)
{}

uint8_t CanMotorSafety::computeCrc8(const uint8_t* data, size_t len) {
    uint8_t crc = 0x00u;
    for (size_t i = 0u; i < len; ++i) {
        crc ^= data[i];
        for (uint8_t b = 0u; b < 8u; ++b) {
            if (crc & 0x80u) {
                crc = static_cast<uint8_t>((crc << 1u) ^ 0x07u);
            } else {
                crc = static_cast<uint8_t>(crc << 1u);
            }
        }
    }
    return crc;
}

void CanMotorSafety::encodeCommandFrame(CanMotorCmdMode mode,
                                        int16_t target,
                                        uint16_t maxCurrentMa,
                                        uint8_t seq,
                                        uint8_t outPayload[8]) {
    outPayload[0] = kFrameMagic;
    outPayload[1] = static_cast<uint8_t>(mode);
    outPayload[2] = static_cast<uint8_t>(static_cast<uint16_t>(target) & 0xFFu);
    outPayload[3] = static_cast<uint8_t>((static_cast<uint16_t>(target) >> 8u) & 0xFFu);
    outPayload[4] = static_cast<uint8_t>(maxCurrentMa & 0xFFu);
    outPayload[5] = static_cast<uint8_t>((maxCurrentMa >> 8u) & 0xFFu);
    outPayload[6] = seq;
    outPayload[7] = computeCrc8(outPayload, 7u);
}

bool CanMotorSafety::reject(CanRejectReason reason) {
    ++m_state.rejectedPackets;
    m_state.lastRejectReason = reason;
    return false;
}

int16_t CanMotorSafety::applySlewAndClamp(int16_t current,
                                            int16_t desired,
                                            int16_t maxAbs,
                                            int16_t maxStep) {
    if (desired > maxAbs) desired = maxAbs;
    if (desired < -maxAbs) desired = static_cast<int16_t>(-maxAbs);

    const int32_t diff = static_cast<int32_t>(desired) - static_cast<int32_t>(current);
    if (diff > maxStep) {
        return static_cast<int16_t>(current + maxStep);
    }
    if (diff < -maxStep) {
        return static_cast<int16_t>(current - maxStep);
    }
    return desired;
}

void CanMotorSafety::forceEStop() {
    m_state.activeMode          = CanMotorCmdMode::EStop;
    m_state.clampedTarget       = 0;
    m_state.clampedMaxCurrentMa = 0u;
    m_state.eStopLatched        = true;
}

bool CanMotorSafety::processIncomingFrame(uint32_t stdId,
                                          bool isExtendedId,
                                          bool isRemoteFrame,
                                          uint8_t dlc,
                                          const uint8_t* data,
                                          uint32_t nowMs,
                                          bool hardwareFaultActive) {
    if (isExtendedId || isRemoteFrame || stdId != kCommandCanId) {
        return reject(CanRejectReason::InvalidIdOrType);
    }
    if (dlc != 8u || data == nullptr) {
        return reject(CanRejectReason::InvalidDlc);
    }
    if (data[0] != kFrameMagic) {
        return reject(CanRejectReason::InvalidMagic);
    }
    if (computeCrc8(data, 7u) != data[7]) {
        return reject(CanRejectReason::CrcMismatch);
    }
    if (data[1] > static_cast<uint8_t>(CanMotorCmdMode::EStop)) {
        return reject(CanRejectReason::UnknownMode);
    }

    const auto mode = static_cast<CanMotorCmdMode>(data[1]);
    const int16_t rawTarget = static_cast<int16_t>(
        static_cast<uint16_t>(data[2]) | (static_cast<uint16_t>(data[3]) << 8u));
    const uint16_t rawCurrent = static_cast<uint16_t>(
        static_cast<uint16_t>(data[4]) | (static_cast<uint16_t>(data[5]) << 8u));
    const uint8_t seq = data[6];

    // Check plausibility bounds before accepting packet
    if (rawCurrent > m_limits.protocolMaxCurrentMa) {
        return reject(CanRejectReason::OutOfRange);
    }
    if (mode == CanMotorCmdMode::Velocity) {
        if (rawTarget > m_limits.protocolMaxVelocityCdegPerSec ||
            rawTarget < -m_limits.protocolMaxVelocityCdegPerSec) {
            return reject(CanRejectReason::OutOfRange);
        }
    } else if (mode == CanMotorCmdMode::Torque) {
        if (rawTarget > m_limits.protocolMaxTorqueMnm ||
            rawTarget < -m_limits.protocolMaxTorqueMnm) {
            return reject(CanRejectReason::OutOfRange);
        }
    }

    if (hardwareFaultActive || mode == CanMotorCmdMode::EStop) {
        forceEStop();
        m_state.lastSeq         = seq;
        m_state.watchdogTripped = false;
        ++m_state.acceptedPackets;
        m_lastValidRxMs = nowMs;
        m_hasValidRx    = true;
        return true;
    }

    if (m_state.eStopLatched) {
        if (mode == CanMotorCmdMode::Disable && rawTarget == 0) {
            // Explicit safe Disable clears E-stop latch
            m_state.eStopLatched        = false;
            m_state.activeMode          = CanMotorCmdMode::Disable;
            m_state.clampedTarget       = 0;
            m_state.clampedMaxCurrentMa = 0u;
            m_state.lastSeq             = seq;
            m_state.watchdogTripped     = false;
            ++m_state.acceptedPackets;
            m_lastValidRxMs = nowMs;
            m_hasValidRx    = true;
            return true;
        }
        return reject(CanRejectReason::BlockedByEStop);
    }

    m_state.lastSeq         = seq;
    m_state.watchdogTripped = false;
    m_lastValidRxMs         = nowMs;
    m_hasValidRx            = true;
    ++m_state.acceptedPackets;

    if (mode == CanMotorCmdMode::Disable) {
        m_state.activeMode          = CanMotorCmdMode::Disable;
        m_state.clampedTarget       = 0;
        m_state.clampedMaxCurrentMa = 0u;
        return true;
    }

    const uint16_t safeCurrent = (rawCurrent > m_limits.maxCurrentMa)
                                     ? m_limits.maxCurrentMa
                                     : rawCurrent;
    const int16_t maxAbs = (mode == CanMotorCmdMode::Velocity)
                               ? m_limits.maxAbsVelocityCdegPerSec
                               : m_limits.maxAbsTorqueMnm;
    const int16_t prevTarget = (m_state.activeMode == mode) ? m_state.clampedTarget : 0;

    m_state.activeMode          = mode;
    m_state.clampedTarget       = applySlewAndClamp(prevTarget, rawTarget, maxAbs, m_limits.maxStepDeltaPerUpdate);
    m_state.clampedMaxCurrentMa = safeCurrent;
    return true;
}

void CanMotorSafety::tickWatchdog(uint32_t nowMs, bool hardwareFaultActive) {
    if (hardwareFaultActive) {
        forceEStop();
        return;
    }
    if (m_hasValidRx &&
        (m_state.activeMode == CanMotorCmdMode::Velocity || m_state.activeMode == CanMotorCmdMode::Torque)) {
        if ((nowMs - m_lastValidRxMs) > m_limits.watchdogTimeoutMs) {
            m_state.activeMode          = CanMotorCmdMode::Disable;
            m_state.clampedTarget       = 0;
            m_state.clampedMaxCurrentMa = 0u;
            m_state.watchdogTripped     = true;
            m_state.lastRejectReason    = CanRejectReason::WatchdogExpired;
        }
    }
}

} // namespace Drivers
} // namespace MagSense
