/**
 * @file Registers.h
 * @brief TMP112 I2C digital temperature sensor register map.
 *
 * @author MagSense Project
 * @license MIT
 */

#pragma once

#include <stdint.h>

namespace MagSense {
namespace Tmp112 {
namespace Reg {

inline constexpr uint8_t kDefaultI2cAddress = 0x48u;

inline constexpr uint8_t kTemperature = 0x00u;
inline constexpr uint8_t kConfig      = 0x01u;
inline constexpr uint8_t kTLow        = 0x02u;
inline constexpr uint8_t kTHigh       = 0x03u;

namespace Config {
    inline constexpr uint8_t kOsMask     = 0x80u;
    inline constexpr uint8_t kResMask    = 0x60u;
    inline constexpr uint8_t kFaultMask  = 0x18u;
    inline constexpr uint8_t kPolMask    = 0x04u;
    inline constexpr uint8_t kTmMask     = 0x02u;
    inline constexpr uint8_t kSdMask     = 0x01u;

    inline constexpr uint8_t kCrMask     = 0xC0u;
    inline constexpr uint8_t kAlMask     = 0x20u;
    inline constexpr uint8_t kEmMask     = 0x10u;

    inline constexpr uint8_t kRate0_25Hz = 0x00u;
    inline constexpr uint8_t kRate1Hz    = 0x40u;
    inline constexpr uint8_t kRate4Hz    = 0x80u;
    inline constexpr uint8_t kRate8Hz    = 0xC0u;
}

inline constexpr float kCelsiusPerLsb = 0.0625f;

} // namespace Reg
} // namespace Tmp112
} // namespace MagSense
