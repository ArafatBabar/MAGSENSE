#include "protocol/Cobs.h"

namespace MagSense {
namespace Protocol {
namespace Cobs {

size_t encode(const uint8_t* source, size_t length, uint8_t* destination) {
    size_t read_index = 0;
    size_t write_index = 1;
    size_t code_index = 0;
    uint8_t code = 1;

    while (read_index < length) {
        if (source[read_index] == 0) {
            destination[code_index] = code;
            code = 1;
            code_index = write_index++;
            read_index++;
        } else {
            destination[write_index++] = source[read_index++];
            code++;
            if (code == 0xFF) {
                destination[code_index] = code;
                code = 1;
                code_index = write_index++;
            }
        }
    }

    destination[code_index] = code;
    return write_index;
}

} // namespace Cobs
} // namespace Protocol
} // namespace MagSense
