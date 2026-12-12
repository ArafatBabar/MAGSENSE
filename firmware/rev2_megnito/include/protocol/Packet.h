/**
 * @file Packet.h
 * @brief Rev 2.0 binary telemetry frame layout for USB CDC COBS streaming.
 *
 * Total payload size = 82 bytes (little-endian, packed).
 * COBS-encoded frame + 0x00 delimiter = <= 85 bytes.
 *
 * @author MagSense Project
 * @license MIT
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

namespace MagSense {
namespace Protocol {

inline constexpr uint8_t kPacketMagic   = 0xA5u;
inline constexpr uint8_t kPacketVersion = 0x02u;

/// Temperature source identifiers encoded in hwFlags bits [7:5]
enum class TempSource : uint8_t {
    None       = 0u,
    Tmp112     = 1u,
    Mmc5983ma  = 2u,
    McuDie     = 3u,
};

namespace HwFlag {
    inline constexpr uint8_t kTmp112Present    = (1u << 0u);
    inline constexpr uint8_t kButtonPressed    = (1u << 1u);
    inline constexpr uint8_t kCanActive        = (1u << 2u);
    inline constexpr uint8_t kContinuousMode   = (1u << 3u);
    inline constexpr uint8_t kAutoSrEnabled    = (1u << 4u);
    inline constexpr uint8_t kTempSourceShift  = 5u;
}

#pragma pack(push, 1)
struct SensorPacketV2 {
    uint8_t  magic;                ///< Always 0xA5
    uint8_t  version;              ///< Always 0x02
    uint16_t seq;                  ///< Wrapping sequence counter
    uint32_t timestampUs;          ///< Microseconds since boot
    float    temperatureC;         ///< Primary board/ambient temperature (C)
    float    mcuTempC;             ///< STM32G431 internal die temperature (C)
    float    magX[5];              ///< X-axis uT: Center, Bottom, Top, Right, Left
    float    magY[5];              ///< Y-axis uT: Center, Bottom, Top, Right, Left
    float    magZ[5];              ///< Z-axis uT: Center, Bottom, Top, Right, Left
    uint8_t  activeSensorsBitmask; ///< Bits 0..4 = Center..Left valid
    uint8_t  hwFlags;              ///< Hardware/mode status flags + TempSource
    uint16_t sampleRateHz;         ///< Configured streaming rate in Hz
    uint16_t crc16;                ///< CRC-16/CCITT-FALSE over bytes [0..79]
};
#pragma pack(pop)

static_assert(sizeof(SensorPacketV2) == 82u, "SensorPacketV2 must be exactly 82 bytes");

inline constexpr size_t kMaxEncodedPacketSize = sizeof(SensorPacketV2) + 2u;

} // namespace Protocol
} // namespace MagSense
