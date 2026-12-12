#include "core/ProtocolV2.hpp"

#include <cstring>

namespace magsense::protocol {

uint16_t crc16Ccitt(const uint8_t* data, std::size_t len) {
    uint16_t crc = 0xFFFFu;
    for (std::size_t i = 0; i < len; ++i) {
        crc ^= static_cast<uint16_t>(data[i]) << 8u;
        for (uint8_t bit = 0; bit < 8u; ++bit) {
            if ((crc & 0x8000u) != 0u) {
                crc = static_cast<uint16_t>((crc << 1u) ^ 0x1021u);
            } else {
                crc = static_cast<uint16_t>(crc << 1u);
            }
        }
    }
    return crc;
}

std::vector<uint8_t> cobsEncode(const uint8_t* data, std::size_t len) {
    std::vector<uint8_t> out;
    out.reserve(len + (len / 254) + 2);
    out.push_back(0u);
    std::size_t codeIdx = 0;
    uint8_t code = 1u;

    for (std::size_t i = 0; i < len; ++i) {
        if (data[i] == 0u) {
            out[codeIdx] = code;
            code = 1u;
            codeIdx = out.size();
            out.push_back(0u);
        } else {
            out.push_back(data[i]);
            ++code;
            if (code == 0xFFu) {
                out[codeIdx] = code;
                code = 1u;
                codeIdx = out.size();
                out.push_back(0u);
            }
        }
    }
    out[codeIdx] = code;
    return out;
}

bool cobsDecode(const uint8_t* data, std::size_t len, std::vector<uint8_t>& out) {
    out.clear();
    out.reserve(len);
    std::size_t idx = 0;
    while (idx < len) {
        const uint8_t code = data[idx++];
        if (code == 0u) {
            return false;
        }
        const std::size_t copyLen = static_cast<std::size_t>(code - 1u);
        if (idx + copyLen > len) {
            return false;
        }
        out.insert(out.end(), data + idx, data + idx + copyLen);
        idx += copyLen;
        if (code < 0xFFu && idx < len) {
            out.push_back(0u);
        }
    }
    return true;
}

DecodedHwFlags decodeHwFlags(uint8_t hwFlags) {
    DecodedHwFlags f;
    f.tmp112Present  = (hwFlags & (1u << 0u)) != 0u;
    f.buttonPressed  = (hwFlags & (1u << 1u)) != 0u;
    f.canActive      = (hwFlags & (1u << 2u)) != 0u;
    f.continuousMode = (hwFlags & (1u << 3u)) != 0u;
    f.autoSrEnabled  = (hwFlags & (1u << 4u)) != 0u;
    f.tempSourceCode = static_cast<uint8_t>((hwFlags >> 5u) & 0x07u);
    switch (f.tempSourceCode) {
        case 1u: f.tempSource = TempSource::Tmp112; break;
        case 2u: f.tempSource = TempSource::Mmc5983ma; break;
        case 3u: f.tempSource = TempSource::McuDie; break;
        default: f.tempSource = TempSource::None; break;
    }
    return f;
}

ParseError parsePacketV2(const uint8_t* payload,
                         std::size_t len,
                         magsense::core::MagFrame& outFrame,
                         TimestampUnwrapper* unwrapper) {
    if (len != sizeof(SensorPacketV2)) {
        return ParseError::BadLength;
    }

    SensorPacketV2 pkt{};
    std::memcpy(&pkt, payload, sizeof(SensorPacketV2));
    if (pkt.magic != kPacketMagic || pkt.version != kPacketVersion) {
        return ParseError::BadHeader;
    }

    const uint16_t expectedCrc = crc16Ccitt(payload, sizeof(SensorPacketV2) - sizeof(pkt.crc16));
    if (expectedCrc != pkt.crc16) {
        return ParseError::BadCrc;
    }

    const uint64_t tsUs = unwrapper ? unwrapper->unwrapUs(pkt.timestampUs)
                                    : static_cast<uint64_t>(pkt.timestampUs);
    outFrame.timestampS = static_cast<double>(tsUs) * 1.0e-6;
    outFrame.seq = pkt.seq;
    for (std::size_t i = 0; i < magsense::core::kSensorCount; ++i) {
        outFrame.magXyzUt[i][0] = pkt.magX[i];
        outFrame.magXyzUt[i][1] = pkt.magY[i];
        outFrame.magXyzUt[i][2] = pkt.magZ[i];
    }
    outFrame.boardTempC = pkt.temperatureC;
    outFrame.mcuTempC = pkt.mcuTempC;
    outFrame.activeMask = pkt.activeSensorsBitmask;
    outFrame.hwFlags = pkt.hwFlags;
    outFrame.sampleRateHz = pkt.sampleRateHz;
    outFrame.sourceMode = magsense::core::SourceMode::UsbHardware;
    outFrame.valid = (pkt.activeSensorsBitmask != 0u);
    return ParseError::Ok;
}

} // namespace magsense::protocol
