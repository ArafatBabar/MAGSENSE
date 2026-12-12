#pragma once

#include "core/MagFrame.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace magsense::protocol {

inline constexpr uint8_t kPacketMagic   = 0xA5u;
inline constexpr uint8_t kPacketVersion = 0x02u;

enum class TempSource : uint8_t {
    None      = 0u,
    Tmp112    = 1u,
    Mmc5983ma = 2u,
    McuDie    = 3u,
};

struct DecodedHwFlags {
    bool tmp112Present = false;
    bool buttonPressed = false;
    bool canActive = false;
    bool continuousMode = false;
    bool autoSrEnabled = false;
    uint8_t tempSourceCode = 0u;
    TempSource tempSource = TempSource::None;
};

#pragma pack(push, 1)
/// Exact binary layout matching firmware_v2/include/protocol/Packet.h (82 bytes, little-endian).
struct SensorPacketV2 {
    uint8_t  magic;
    uint8_t  version;
    uint16_t seq;
    uint32_t timestampUs;
    float    temperatureC;
    float    mcuTempC;
    float    magX[5];
    float    magY[5];
    float    magZ[5];
    uint8_t  activeSensorsBitmask;
    uint8_t  hwFlags;
    uint16_t sampleRateHz;
    uint16_t crc16;
};
#pragma pack(pop)

static_assert(sizeof(SensorPacketV2) == 82u, "SensorPacketV2 must match 82-byte firmware frame");

uint16_t crc16Ccitt(const uint8_t* data, std::size_t len);
std::vector<uint8_t> cobsEncode(const uint8_t* data, std::size_t len);
bool cobsDecode(const uint8_t* data, std::size_t len, std::vector<uint8_t>& out);
DecodedHwFlags decodeHwFlags(uint8_t hwFlags);

enum class ParseError {
    Ok = 0,
    BadCobs,
    BadLength,
    BadHeader,
    BadCrc
};

class TimestampUnwrapper {
public:
    void reset() {
        m_hasPrev = false;
        m_prevRawUs = 0u;
        m_accumUs = 0u;
    }

    uint64_t unwrapUs(uint32_t rawTsUs) {
        if (!m_hasPrev) {
            m_hasPrev = true;
            m_prevRawUs = rawTsUs;
            m_accumUs = 0u;
            return 0u;
        }
        const uint32_t delta = static_cast<uint32_t>(rawTsUs - m_prevRawUs);
        m_prevRawUs = rawTsUs;
        m_accumUs += static_cast<uint64_t>(delta);
        return m_accumUs;
    }

private:
    bool m_hasPrev = false;
    uint32_t m_prevRawUs = 0u;
    uint64_t m_accumUs = 0u;
};

/// Decode raw un-stuffed payload (82 bytes) into MagFrame using optional 32-bit wrap unwrapper.
ParseError parsePacketV2(const uint8_t* payload,
                         std::size_t len,
                         magsense::core::MagFrame& outFrame,
                         TimestampUnwrapper* unwrapper = nullptr);

} // namespace magsense::protocol
