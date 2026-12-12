#pragma once

#include <stdint.h>

namespace MagSense {
namespace Tmp112 {

/**
 * @brief I2C Register addresses and bitmasks for the TMP112 sensor.
 */
namespace Reg {

    /// Default I2C Address (ADD0 tied to GND)
    inline constexpr uint8_t kDefaultI2cAddress = 0x48u;

    /// Register Addresses (Pointer Register values)
    inline constexpr uint8_t kTemperature = 0x00u; ///< Read-only
    inline constexpr uint8_t kConfig      = 0x01u; ///< Read/Write
    inline constexpr uint8_t kTLow        = 0x02u; ///< Read/Write
    inline constexpr uint8_t kTHigh       = 0x03u; ///< Read/Write

    /**
     * @brief Constants and masks for the Configuration Register (0x01).
     * The config register is 16-bit. We typically write it as two bytes: MSB, LSB.
     */
    namespace Config {
        // MSB (Byte 1)
        inline constexpr uint8_t kOsMask     = 0x80u; ///< One-Shot / Conversion Ready
        inline constexpr uint8_t kResMask    = 0x60u; ///< Converter Resolution (read-only, always 0x60 = 12 bits)
        inline constexpr uint8_t kFaultMask  = 0x18u; ///< Fault Queue
        inline constexpr uint8_t kPolMask    = 0x04u; ///< ALERT Pin Polarity
        inline constexpr uint8_t kTmMask     = 0x02u; ///< Thermostat Mode
        inline constexpr uint8_t kSdMask     = 0x01u; ///< Shutdown Mode (1 = shutdown)

        // LSB (Byte 2)
        inline constexpr uint8_t kCrMask     = 0xC0u; ///< Conversion Rate
        inline constexpr uint8_t kAlMask     = 0x20u; ///< ALERT Bit
        inline constexpr uint8_t kEmMask     = 0x10u; ///< Extended Mode (1 = 13-bit, 0 = 12-bit)

        // Conversion Rates (CR1, CR0 in LSB)
        inline constexpr uint8_t kRate0_25Hz = 0x00u;
        inline constexpr uint8_t kRate1Hz    = 0x40u;
        inline constexpr uint8_t kRate4Hz    = 0x80u;
        inline constexpr uint8_t kRate8Hz    = 0xC0u;
    } // namespace Config

    /// Temperature conversion factor (Celsius per LSB)
    inline constexpr float kCelsiusPerLsb = 0.0625f;

} // namespace Reg

} // namespace Tmp112
} // namespace MagSense
