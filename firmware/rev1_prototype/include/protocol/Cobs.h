#pragma once

#include <stddef.h>
#include <stdint.h>

namespace MagSense {
namespace Protocol {
namespace Cobs {

/**
 * @brief Encode a byte buffer using Consistent Overhead Byte Stuffing (COBS).
 * 
 * COBS guarantees that the byte 0x00 will never appear in the output encoded buffer,
 * allowing 0x00 to be safely used as a reliable packet delimiter.
 * 
 * @param source       The input binary data to encode.
 * @param length       The number of bytes in the input data.
 * @param destination  The output buffer where encoded data will be written. Must be at least length + (length/254) + 1 bytes.
 * @return The size of the encoded data in bytes.
 */
size_t encode(const uint8_t* source, size_t length, uint8_t* destination);

} // namespace Cobs
} // namespace Protocol
} // namespace MagSense
