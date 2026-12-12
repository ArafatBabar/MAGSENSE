/**
 * @file CanMotorSafety.h
 * @brief CAN motor-control packet validator, CRC-8 check, and safety limiter.
 *
 * Pure platform-independent C++17 so all validation, clamping, slew-rate,
 * watchdog, and E-stop rules are unit-tested on the host and compiled directly
 * into the STM32G431 firmware.
 *
 * Wire protocol on CAN ID 0x301 (Standard ID, Classic Data Frame, DLC == 8):
 *   byte[0]: magic = 0x5A
 *   byte[1]: cmdMode (0=Disable/Coast, 1=Velocity [0.1 deg/s], 2=Torque [mNm], 3=EStop)
 *   byte[2..3]: int16_t target (little-endian)
 *   byte[4..5]: uint16_t maxCurrentMa (little-endian)
 *   byte[6]: seq (rolling sequence byte)
 *   byte[7]: crc8 (CRC-8/SMBUS poly 0x07 init 0x00 over bytes [0..6])
 *
 * @author MagSense Project
 * @license MIT
 */

#pragma once

#include <stdint.h>
#include <stddef.h>

namespace MagSense {
namespace Drivers {

enum class CanMotorCmdMode : uint8_t {
    Disable  = 0u,
    Velocity = 1u,
    Torque   = 2u,
    EStop    = 3u,
};

enum class CanRejectReason : uint8_t {
    None            = 0u,
    InvalidIdOrType = 1u,
    InvalidDlc      = 2u,
    InvalidMagic    = 3u,
    CrcMismatch     = 4u,
    UnknownMode     = 5u,
    OutOfRange      = 6u,
    BlockedByEStop  = 7u,
    WatchdogExpired = 8u,
};

struct CanSafetyLimits {
    int16_t  maxAbsVelocityCdegPerSec{3000}; ///< Safe limit: +/-300.0 deg/s
    int16_t  protocolMaxVelocityCdegPerSec{4000}; ///< Hard reject above +/-400.0 deg/s
    int16_t  maxAbsTorqueMnm{1500};          ///< Safe limit: +/-1500 mNm
    int16_t  protocolMaxTorqueMnm{2500};     ///< Hard reject above +/-2500 mNm
    uint16_t maxCurrentMa{3000u};            ///< Safe clamp: 3000 mA
    uint16_t protocolMaxCurrentMa{5000u};    ///< Hard reject above 5000 mA
    int16_t  maxStepDeltaPerUpdate{250};     ///< Slew-rate limit per command step
    uint32_t watchdogTimeoutMs{500u};        ///< Command timeout -> safe Disable
};

struct CanMotorCommandState {
    CanMotorCmdMode activeMode{CanMotorCmdMode::Disable};
    int16_t         clampedTarget{0};
    uint16_t        clampedMaxCurrentMa{0u};
    bool            eStopLatched{false};
    bool            watchdogTripped{false};
    uint8_t         lastSeq{0u};
    uint32_t        acceptedPackets{0u};
    uint32_t        rejectedPackets{0u};
    CanRejectReason lastRejectReason{CanRejectReason::None};
};

class CanMotorSafety {
public:
    explicit CanMotorSafety(const CanSafetyLimits& limits = CanSafetyLimits{});

    static uint8_t computeCrc8(const uint8_t* data, size_t len);
    static void encodeCommandFrame(CanMotorCmdMode mode,
                                   int16_t target,
                                   uint16_t maxCurrentMa,
                                   uint8_t seq,
                                   uint8_t outPayload[8]);

    bool processIncomingFrame(uint32_t stdId,
                              bool isExtendedId,
                              bool isRemoteFrame,
                              uint8_t dlc,
                              const uint8_t* data,
                              uint32_t nowMs,
                              bool hardwareFaultActive);

    void tickWatchdog(uint32_t nowMs, bool hardwareFaultActive);
    void forceEStop();

    const CanMotorCommandState& state() const { return m_state; }
    const CanSafetyLimits& limits() const { return m_limits; }

    static constexpr uint32_t kCommandCanId = 0x301u;
    static constexpr uint32_t kStatusCanId  = 0x202u;
    static constexpr uint8_t  kFrameMagic   = 0x5Au;

private:
    CanSafetyLimits      m_limits;
    CanMotorCommandState m_state{};
    uint32_t             m_lastValidRxMs{0u};
    bool                 m_hasValidRx{false};

    bool reject(CanRejectReason reason);
    static int16_t applySlewAndClamp(int16_t current, int16_t desired, int16_t maxAbs, int16_t maxStep);
};

} // namespace Drivers
} // namespace MagSense
