/**
 * @file Cobs.cpp
 * @brief Consistent Overhead Byte Stuffing (COBS) encoder implementation.
 *
 * @author MagSense Project
 * @license MIT
 */

#include "protocol/Cobs.h"

namespace MagSense {
namespace Protocol {
namespace Cobs {

size_t encode(const uint8_t* source, size_t length, uint8_t* destination) {
    size_t readIndex  = 0u;
    size_t writeIndex = 1u;
    size_t codeIndex  = 0u;
    uint8_t code      = 1u;

    while (readIndex < length) {
        if (source[readIndex] == 0u) {
            destination[codeIndex] = code;
            code       = 1u;
            codeIndex  = writeIndex++;
            readIndex++;
        } else {
            destination[writeIndex++] = source[readIndex++];
            code++;
            if (code == 0xFFu) {
                destination[codeIndex] = code;
                code      = 1u;
                codeIndex = writeIndex++;
            }
        }
    }

    destination[codeIndex] = code;
    return writeIndex;
}

} // namespace Cobs
} // namespace Protocol
} // namespace MagSense
