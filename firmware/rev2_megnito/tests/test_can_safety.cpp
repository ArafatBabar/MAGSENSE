/**
 * @file test_can_safety.cpp
 * @brief Native host C++ unit tests for CAN motor-control validation & safety limits.
 */

#include <cassert>
#include <cstdio>
#include "drivers/can/CanMotorSafety.h"

using namespace MagSense::Drivers;

int main() {
    CanSafetyLimits limits{};
    limits.maxAbsVelocityCdegPerSec         = 3000;
    limits.protocolMaxVelocityCdegPerSec = 4000;
    limits.maxAbsTorqueMnm                  = 1500;
    limits.protocolMaxTorqueMnm             = 2500;
    limits.maxCurrentMa                     = 3000;
    limits.protocolMaxCurrentMa             = 5000;
    limits.maxStepDeltaPerUpdate            = 500;
    limits.watchdogTimeoutMs                = 500;

    CanMotorSafety safety(limits);
    uint8_t frame[8] = {};

    // 1. Reject wrong CAN ID / Extended ID / Remote frame / wrong DLC / bad magic / bad CRC
    CanMotorSafety::encodeCommandFrame(CanMotorCmdMode::Velocity, 1000, 1500, 1u, frame);
    assert(!safety.processIncomingFrame(0x302u, false, false, 8u, frame, 100u, false));
    assert(safety.state().lastRejectReason == CanRejectReason::InvalidIdOrType);

    assert(!safety.processIncomingFrame(0x301u, true, false, 8u, frame, 100u, false));
    assert(!safety.processIncomingFrame(0x301u, false, true, 8u, frame, 100u, false));
    assert(!safety.processIncomingFrame(0x301u, false, false, 7u, frame, 100u, false));
    assert(safety.state().lastRejectReason == CanRejectReason::InvalidDlc);

    uint8_t badMagic[8] = {};
    CanMotorSafety::encodeCommandFrame(CanMotorCmdMode::Velocity, 1000, 1500, 2u, badMagic);
    badMagic[0] = 0x00u;
    assert(!safety.processIncomingFrame(0x301u, false, false, 8u, badMagic, 100u, false));
    assert(safety.state().lastRejectReason == CanRejectReason::InvalidMagic);

    uint8_t badCrc[8] = {};
    CanMotorSafety::encodeCommandFrame(CanMotorCmdMode::Velocity, 1000, 1500, 3u, badCrc);
    badCrc[7] ^= 0xFFu;
    assert(!safety.processIncomingFrame(0x301u, false, false, 8u, badCrc, 100u, false));
    assert(safety.state().lastRejectReason == CanRejectReason::CrcMismatch);

    // 2. Reject unknown mode or wildly out-of-protocol values
    uint8_t badMode[8] = {CanMotorSafety::kFrameMagic, 9u, 0, 0, 0, 0, 4u, 0};
    badMode[7] = CanMotorSafety::computeCrc8(badMode, 7u);
    assert(!safety.processIncomingFrame(0x301u, false, false, 8u, badMode, 100u, false));
    assert(safety.state().lastRejectReason == CanRejectReason::UnknownMode);

    CanMotorSafety::encodeCommandFrame(CanMotorCmdMode::Velocity, 4500, 1500, 5u, frame);
    assert(!safety.processIncomingFrame(0x301u, false, false, 8u, frame, 100u, false));
    assert(safety.state().lastRejectReason == CanRejectReason::OutOfRange);

    CanMotorSafety::encodeCommandFrame(CanMotorCmdMode::Velocity, 1000, 6000, 6u, frame);
    assert(!safety.processIncomingFrame(0x301u, false, false, 8u, frame, 100u, false));
    assert(safety.state().lastRejectReason == CanRejectReason::OutOfRange);

    // 3. Valid command enforces slew-rate step limit and safe current/target clamps
    CanMotorSafety::encodeCommandFrame(CanMotorCmdMode::Velocity, 3500, 4200, 7u, frame);
    assert(safety.processIncomingFrame(0x301u, false, false, 8u, frame, 200u, false));
    assert(safety.state().activeMode == CanMotorCmdMode::Velocity);
    assert(safety.state().clampedTarget == 500); // Slewed from 0 -> 500
    assert(safety.state().clampedMaxCurrentMa == 3000u); // Clamped 4200 -> 3000 mA

    for (uint8_t s = 8u; s < 16u; ++s) {
        CanMotorSafety::encodeCommandFrame(CanMotorCmdMode::Velocity, 3500, 4200, s, frame);
        assert(safety.processIncomingFrame(0x301u, false, false, 8u, frame, 210u + s, false));
    }
    assert(safety.state().clampedTarget == 3000); // Clamped 3500 -> 3000 maxAbsVelocity

    // 4. Watchdog timeout transitions to safe Disable (0)
    safety.tickWatchdog(225u + 501u, false);
    assert(safety.state().watchdogTripped);
    assert(safety.state().activeMode == CanMotorCmdMode::Disable);
    assert(safety.state().clampedTarget == 0);
    assert(safety.state().clampedMaxCurrentMa == 0u);

    // 5. E-Stop blocks further motion commands until explicit Disable(0)
    CanMotorSafety::encodeCommandFrame(CanMotorCmdMode::EStop, 0, 0, 20u, frame);
    assert(safety.processIncomingFrame(0x301u, false, false, 8u, frame, 800u, false));
    assert(safety.state().eStopLatched);
    assert(safety.state().activeMode == CanMotorCmdMode::EStop);

    CanMotorSafety::encodeCommandFrame(CanMotorCmdMode::Torque, 400, 1000, 21u, frame);
    assert(!safety.processIncomingFrame(0x301u, false, false, 8u, frame, 810u, false));
    assert(safety.state().lastRejectReason == CanRejectReason::BlockedByEStop);

    CanMotorSafety::encodeCommandFrame(CanMotorCmdMode::Disable, 0, 0, 22u, frame);
    assert(safety.processIncomingFrame(0x301u, false, false, 8u, frame, 820u, false));
    assert(!safety.state().eStopLatched);

    std::printf("[PASS] CanMotorSafety tests passed (accepted=%u rejected=%u)\n",
                safety.state().acceptedPackets, safety.state().rejectedPackets);
    return 0;
}
