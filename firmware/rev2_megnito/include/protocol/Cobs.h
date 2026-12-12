/**
 * @file Cobs.h
 * @brief Consistent Overhead Byte Stuffing (COBS) encoder.
 *
 * @author MagSense Project
 * @license MIT
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

namespace MagSense {
namespace Protocol {
namespace Cobs {

size_t encode(const uint8_t* source, size_t length, uint8_t* destination);

} // namespace Cobs
} // namespace Protocol
} // namespace MagSense
