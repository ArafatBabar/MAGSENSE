/**
 * @file Registers.h
 * @brief MMC5983MA complete register map and timing constants.
 *
 * All values sourced directly from the MEMSIC MMC5983MA datasheet Rev C.
 * No magic numbers appear in any other file — all symbolic names live here.
 *
 * Register addresses: §7 (Register Description)
 * Timing constants:   §5 (Electrical Characteristics)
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

/// Xout0: X-axis magnetic field, bits [17:10]  (datasheet reg 0x00)
inline constexpr uint8_t kXout0        = 0x00u;
/// Xout1: X-axis magnetic field, bits [9:2]   (datasheet reg 0x01)
inline constexpr uint8_t kXout1        = 0x01u;
/// Yout0: Y-axis magnetic field, bits [17:10]  (datasheet reg 0x02)
inline constexpr uint8_t kYout0        = 0x02u;
/// Yout1: Y-axis magnetic field, bits [9:2]   (datasheet reg 0x03)
inline constexpr uint8_t kYout1        = 0x03u;
/// Zout0: Z-axis magnetic field, bits [17:10]  (datasheet reg 0x04)
inline constexpr uint8_t kZout0        = 0x04u;
/// Zout1: Z-axis magnetic field, bits [9:2]   (datasheet reg 0x05)
inline constexpr uint8_t kZout1        = 0x05u;
/// XYZout2: X[1:0] in bits [7:6], Y[1:0] in bits [5:4], Z[1:0] in bits [3:2]  (datasheet reg 0x06)
inline constexpr uint8_t kXYZout2      = 0x06u;
/// Temperature output (formula: T°C = (raw × 0.8) - 75)
inline constexpr uint8_t kTout         = 0x07u;
/// Status register
inline constexpr uint8_t kStatus       = 0x08u;
/// Internal control 0
inline constexpr uint8_t kControl0     = 0x09u;
/// Internal control 1
inline constexpr uint8_t kControl1     = 0x0Au;
/// Internal control 2
inline constexpr uint8_t kControl2     = 0x0Bu;
/// Internal control 3
inline constexpr uint8_t kControl3     = 0x0Cu;
/// Product ID — always reads 0x30
inline constexpr uint8_t kProductId    = 0x2Fu;

// ---------------------------------------------------------------------------
// STATUS register (0x08) bit masks
// ---------------------------------------------------------------------------
namespace Status {
    /// Measurement done flag for magnetic field (clears on reading XOUT MSB)
    inline constexpr uint8_t kMeasMagDone  = (1u << 0u);
    /// Measurement done flag for temperature
    inline constexpr uint8_t kMeasTempDone = (1u << 1u);
    /// OTP read done (set after power-up)
    inline constexpr uint8_t kOtpReadDone  = (1u << 4u);
}

// ---------------------------------------------------------------------------
// CONTROL_0 register (0x09) bit masks
// ---------------------------------------------------------------------------
namespace Ctrl0 {
    /// Take one magnetic measurement (self-clears)
    inline constexpr uint8_t kTakeMeasM    = (1u << 0u);
    /// Take one temperature measurement (self-clears)
    inline constexpr uint8_t kTakeMeasT    = (1u << 1u);
    /// Initiate SET operation (self-clears, do not combine with RESET)
    inline constexpr uint8_t kSet          = (1u << 3u);
    /// Initiate RESET operation (self-clears, do not combine with SET)
    inline constexpr uint8_t kReset        = (1u << 4u);
    /// Enable automatic SET/RESET before each measurement
    inline constexpr uint8_t kAutoSrEn     = (1u << 5u);
    /// Enable OTP reload (write 1, then self-clears)
    inline constexpr uint8_t kOtpRead      = (1u << 6u);
}

// ---------------------------------------------------------------------------
// CONTROL_1 register (0x0A) bit masks and field values
// ---------------------------------------------------------------------------
namespace Ctrl1 {
    /// Bandwidth selection bits [1:0]
    inline constexpr uint8_t kBwMask       = 0x03u;

    /// BW=00: 100 Hz measurement bandwidth (6.6 ms conversion time, datasheet Table 5-1)
    inline constexpr uint8_t kBw100Hz      = 0x00u;
    /// BW=01: 200 Hz measurement bandwidth (3.5 ms)
    inline constexpr uint8_t kBw200Hz      = 0x01u;
    /// BW=10: 400 Hz measurement bandwidth (2.0 ms)
    inline constexpr uint8_t kBw400Hz      = 0x02u;
    /// BW=11: 800 Hz measurement bandwidth (0.5 ms)
    inline constexpr uint8_t kBw800Hz      = 0x03u;

    /// Soft reset — resets all registers to default values (self-clears)
    inline constexpr uint8_t kSwRst        = (1u << 7u);
}

// ---------------------------------------------------------------------------
// CONTROL_2 register (0x0B) bit masks and field values
// ---------------------------------------------------------------------------
namespace Ctrl2 {
    /// Continuous mode measurement rate bits [2:0]
    inline constexpr uint8_t kCmFreqMask   = 0x07u;

    /// CMM_FREQ=000: off (continuous mode disabled)
    inline constexpr uint8_t kCmmOff       = 0x00u;
    /// CMM_FREQ=001: 1 Hz
    inline constexpr uint8_t kCmm1Hz       = 0x01u;
    /// CMM_FREQ=010: 10 Hz
    inline constexpr uint8_t kCmm10Hz      = 0x02u;
    /// CMM_FREQ=011: 20 Hz
    inline constexpr uint8_t kCmm20Hz      = 0x03u;
    /// CMM_FREQ=100: 50 Hz
    inline constexpr uint8_t kCmm50Hz      = 0x04u;
    /// CMM_FREQ=101: 100 Hz
    inline constexpr uint8_t kCmm100Hz     = 0x05u;
    /// CMM_FREQ=110: 200 Hz (requires BW ≥ 200 Hz, datasheet §7.4)
    inline constexpr uint8_t kCmm200Hz     = 0x06u;
    /// CMM_FREQ=111: 1000 Hz (requires BW = 800 Hz)
    inline constexpr uint8_t kCmm1000Hz    = 0x07u;

    /// Enable continuous measurement mode
    inline constexpr uint8_t kCmmEn        = (1u << 3u);
    /// Periodic SET — number of measurements between each auto-SET [6:4]
    inline constexpr uint8_t kEnPrdSet     = (1u << 7u);
}

// ---------------------------------------------------------------------------
// CONTROL_3 register (0x0C) bit masks
// ---------------------------------------------------------------------------
namespace Ctrl3 {
    /// Enable SPI 3-wire mode (default 0 = 4-wire)
    inline constexpr uint8_t kSpi3W        = (1u << 6u);
    /// Enable interrupt pin output for measurement done
    inline constexpr uint8_t kStEnXyz      = (1u << 1u);
}

// ---------------------------------------------------------------------------
// Known product ID (register 0x2F should always return this)
// ---------------------------------------------------------------------------
inline constexpr uint8_t kExpectedProductId = 0x30u;

// ---------------------------------------------------------------------------
// Timing constants (datasheet §5 Electrical Characteristics)
// ---------------------------------------------------------------------------
namespace Timing {
    /// Time (µs) to wait after issuing SET or RESET command (datasheet §5: 500 ns typ, use 1 µs)
    inline constexpr uint32_t kSetResetUs           = 1u;

    /// Power-up time before first command (ms) — datasheet §5: tPU = 20 ms max
    inline constexpr uint32_t kPowerUpMs            = 20u;

    /// Conversion time (ms) for BW=00 (100 Hz) — datasheet Rev A, Ctrl1 table: 8 ms
    inline constexpr uint32_t kConversionBw100Ms    = 8u;
    /// Conversion time (ms) for BW=01 (200 Hz) — 4 ms
    inline constexpr uint32_t kConversionBw200Ms    = 4u;
    /// Conversion time (ms) for BW=10 (400 Hz) — 2 ms, round up to 3 for safety
    inline constexpr uint32_t kConversionBw400Ms    = 3u;
    /// Conversion time (ms) for BW=11 (800 Hz) — 0.5 ms, poll at 1 ms
    inline constexpr uint32_t kConversionBw800Ms    = 1u;

    /// Poll timeout (ms): if MEAS_M_DONE is not set by this time, return Timeout
    inline constexpr uint32_t kMeasurementTimeoutMs = 50u;

    /// Temperature conversion time — datasheet: ~7 ms
    inline constexpr uint32_t kTempConversionMs     = 8u;
}

// ---------------------------------------------------------------------------
// Output scale constants (datasheet §5)
// ---------------------------------------------------------------------------
namespace Scale {
    /// Full-scale range: ±8 Gauss
    inline constexpr float kFullScaleGauss      = 8.0f;

    /// 18-bit output: 2^18 counts span 0..FSR*2 (zero-field = 2^17)
    inline constexpr uint32_t kOutputBits       = 18u;
    inline constexpr uint32_t kOutputCounts     = (1UL << kOutputBits);   // 262144
    inline constexpr uint32_t kZeroFieldCounts  = (kOutputCounts >> 1u); // 131072

    /// Gauss per count = (2 × FullScaleGauss) / OutputCounts
    inline constexpr float kGaussPerCount       = (2.0f * kFullScaleGauss) / static_cast<float>(kOutputCounts);

    /// MicroTesla per count (1 Gauss = 100 µT)
    inline constexpr float kUTeslaPerCount      = kGaussPerCount * 100.0f;
}

// ---------------------------------------------------------------------------
// Temperature conversion constants (datasheet §7.2)
// ---------------------------------------------------------------------------
namespace TempScale {
    /// T(°C) = raw × 0.8 − 75
    inline constexpr float kCoefficient = 0.8f;
    inline constexpr float kOffset      = -75.0f;
}

} // namespace Reg
} // namespace MMC5983MA
} // namespace MagSense
