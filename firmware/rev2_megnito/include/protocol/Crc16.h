/**
 * @file Crc16.h
 * @brief CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF) for binary packet integrity.
 *
 * @author MagSense Project
 * @license MIT
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

namespace MagSense {
namespace Protocol {

inline uint16_t crc16Ccitt(const uint8_t* data, size_t len) {
    uint16_t crc = 0xFFFFu;
    for (size_t i = 0u; i < len; ++i) {
        crc ^= static_cast<uint16_t>(data[i]) << 8u;
        for (uint8_t bit = 0u; bit < 8u; ++bit) {
            if ((crc & 0x8000u) != 0u) {
                crc = static_cast<uint16_t>((crc << 1u) ^ 0x1021u);
            } else {
                crc = static_cast<uint16_t>(crc << 1u);
            }
        }
    }
    return crc;
}

} // namespace Protocol
} // namespace MagSense
