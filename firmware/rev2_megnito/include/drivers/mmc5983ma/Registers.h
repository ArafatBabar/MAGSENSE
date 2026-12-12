/**
 * @file Registers.h
 * @brief MMC5983MA complete register map, bitmasks, scale factors, and timing constants.
 *
 * Verified against MEMSIC MMC5983MA Datasheet Rev A / Rev C.
 *
 * @author MagSense Project
 * @license MIT
 */

#pragma once

#include <stdint.h>

namespace MagSense {
namespace MMC5983MA {
namespace Reg {

// ---------------------------------------------------------------------------
// Register addresses (datasheet Table 7-1)
// ---------------------------------------------------------------------------
inline constexpr uint8_t kXout0     = 0x00u; ///< X[17:10]
inline constexpr uint8_t kXout1     = 0x01u; ///< X[9:2]
inline constexpr uint8_t kYout0     = 0x02u; ///< Y[17:10]
inline constexpr uint8_t kYout1     = 0x03u; ///< Y[9:2]
inline constexpr uint8_t kZout0     = 0x04u; ///< Z[17:10]
inline constexpr uint8_t kZout1     = 0x05u; ///< Z[9:2]
inline constexpr uint8_t kXYZout2   = 0x06u; ///< X[1:0] [7:6], Y[1:0] [5:4], Z[1:0] [3:2]
inline constexpr uint8_t kTout      = 0x07u; ///< Temperature output: T(C) = raw * 0.8 - 75
inline constexpr uint8_t kStatus    = 0x08u; ///< Status register
inline constexpr uint8_t kControl0  = 0x09u; ///< Internal Control 0 (write-only)
inline constexpr uint8_t kControl1  = 0x0Au; ///< Internal Control 1 (write-only)
inline constexpr uint8_t kControl2  = 0x0Bu; ///< Internal Control 2 (write-only)
inline constexpr uint8_t kControl3  = 0x0Cu; ///< Internal Control 3 (write-only)
inline constexpr uint8_t kProductId = 0x2Fu; ///< Product ID (always 0x30)

// ---------------------------------------------------------------------------
// STATUS register (0x08)
// ---------------------------------------------------------------------------
namespace Status {
    inline constexpr uint8_t kMeasMagDone  = (1u << 0u); ///< Cleared on reading Xout0
    inline constexpr uint8_t kMeasTempDone = (1u << 1u);
    inline constexpr uint8_t kOtpReadDone  = (1u << 4u);
}

// ---------------------------------------------------------------------------
// CONTROL_0 register (0x09)
// ---------------------------------------------------------------------------
namespace Ctrl0 {
    inline constexpr uint8_t kTakeMeasM = (1u << 0u); ///< One-shot mag (self-clearing)
    inline constexpr uint8_t kTakeMeasT = (1u << 1u); ///< One-shot temp (self-clearing)
    inline constexpr uint8_t kIntMeasEn = (1u << 2u); ///< Enable INT pin on meas done
    inline constexpr uint8_t kSet       = (1u << 3u); ///< SET pulse (do not combine with RESET)
    inline constexpr uint8_t kReset     = (1u << 4u); ///< RESET pulse (do not combine with SET)
    inline constexpr uint8_t kAutoSrEn  = (1u << 5u); ///< Automatic SET/RESET per measurement
    inline constexpr uint8_t kOtpRead   = (1u << 6u); ///< Reload OTP memory
}

// ---------------------------------------------------------------------------
// CONTROL_1 register (0x0A)
// ---------------------------------------------------------------------------
namespace Ctrl1 {
    inline constexpr uint8_t kBwMask  = 0x03u;
    inline constexpr uint8_t kBw100Hz = 0x00u; ///< 6.6-8.0 ms conversion, 0.4 mG RMS noise
    inline constexpr uint8_t kBw200Hz = 0x01u; ///< 3.5-4.0 ms conversion, 0.6 mG RMS noise
    inline constexpr uint8_t kBw400Hz = 0x02u; ///< 2.0 ms conversion,     0.8 mG RMS noise
    inline constexpr uint8_t kBw800Hz = 0x03u; ///< 0.5 ms conversion,     1.2 mG RMS noise
    inline constexpr uint8_t kSwRst   = (1u << 7u);
}

// ---------------------------------------------------------------------------
// CONTROL_2 register (0x0B)
// ---------------------------------------------------------------------------
namespace Ctrl2 {
    inline constexpr uint8_t kCmFreqMask = 0x07u;
    inline constexpr uint8_t kCmmOff     = 0x00u;
    inline constexpr uint8_t kCmm1Hz     = 0x01u;
    inline constexpr uint8_t kCmm10Hz    = 0x02u;
    inline constexpr uint8_t kCmm20Hz    = 0x03u;
    inline constexpr uint8_t kCmm50Hz    = 0x04u;
    inline constexpr uint8_t kCmm100Hz   = 0x05u;
    inline constexpr uint8_t kCmm200Hz   = 0x06u;
    inline constexpr uint8_t kCmm1000Hz  = 0x07u;
    inline constexpr uint8_t kCmmEn      = (1u << 3u);
    inline constexpr uint8_t kPrdSetMask = 0x70u;
    inline constexpr uint8_t kEnPrdSet   = (1u << 7u);
}

// ---------------------------------------------------------------------------
// CONTROL_3 register (0x0C)
// ---------------------------------------------------------------------------
namespace Ctrl3 {
    inline constexpr uint8_t kStEnP  = (1u << 1u);
    inline constexpr uint8_t kStEnM  = (1u << 2u);
    inline constexpr uint8_t kSpi3W  = (1u << 6u);
}

inline constexpr uint8_t kExpectedProductId = 0x30u;

// ---------------------------------------------------------------------------
// Timing constants (datasheet electrical & functional characteristics)
// ---------------------------------------------------------------------------
namespace Timing {
    inline constexpr uint32_t kSetResetUs           = 2u;   ///< 500 ns typ
    inline constexpr uint32_t kCapRechargeMs        = 50u;  ///< CAP pin (10 uF) recharge after SET/RESET
    inline constexpr uint32_t kPowerUpMs            = 20u;  ///< tPU max
    inline constexpr uint32_t kMeasurementTimeoutMs = 25u;
}

// ---------------------------------------------------------------------------
// Output scale constants
// ---------------------------------------------------------------------------
namespace Scale {
    inline constexpr float    kFullScaleGauss  = 8.0f;
    inline constexpr uint32_t kOutputBits      = 18u;
    inline constexpr uint32_t kOutputCounts    = (1UL << kOutputBits);   // 262144
    inline constexpr uint32_t kZeroFieldCounts = (kOutputCounts >> 1u); // 131072
    inline constexpr float    kGaussPerCount   = (2.0f * kFullScaleGauss) / static_cast<float>(kOutputCounts);
    inline constexpr float    kUTeslaPerCount  = kGaussPerCount * 100.0f;
}

// ---------------------------------------------------------------------------
// On-chip temperature sensor scale (datasheet §7.2: -75C..125C, 0.8 C/LSB)
// ---------------------------------------------------------------------------
namespace TempScale {
    inline constexpr float kCoefficient = 0.8f;
    inline constexpr float kOffset      = -75.0f;
}

} // namespace Reg
} // namespace MMC5983MA
} // namespace MagSense
