#pragma once

#include <stdint.h>

namespace MagSense {
namespace Protocol {

/**
 * @brief Represents the precise binary layout of a sensor data frame.
 * 
 * We use #pragma pack(push, 1) to ensure the compiler does not insert any
 * padding bytes between fields, allowing us to safely dump this directly
 * over USB and decode it effortlessly in Python using struct.unpack.
 */
#pragma pack(push, 1)
struct SensorPacket {
    /// Timestamp in microseconds since boot
    uint32_t timestampUs;

    /// Current temperature from TMP112 in Celsius
    float temperatureC;

    /// Magnetometer X-axis readings (Center, Bottom, Top, Right, Left)
    float magX[5];

    /// Magnetometer Y-axis readings (Center, Bottom, Top, Right, Left)
    float magY[5];

    /// Magnetometer Z-axis readings (Center, Bottom, Top, Right, Left)
    float magZ[5];

    /// Bitmask indicating which sensors actually successfully returned data for this frame.
    /// Bit 0: Center, Bit 1: Bottom, Bit 2: Top, Bit 3: Right, Bit 4: Left.
    uint8_t activeSensorsBitmask;
};
#pragma pack(pop)

/// Maximum theoretical COBS overhead is 1 byte per 254 bytes + 1 start byte.
/// Our packet is 69 bytes. So COBS encoded size is 71 bytes max (including delimiter).
inline constexpr size_t kMaxEncodedPacketSize = sizeof(SensorPacket) + 2;

} // namespace Protocol
} // namespace MagSense
