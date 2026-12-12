/**
 * @file SpiTransport.cpp
 * @brief High-speed SPI transport layer implementation for MMC5983MA.
 *
 * @author MagSense Project
 * @license MIT
 */

#include "drivers/mmc5983ma/SpiTransport.h"

namespace MagSense {
namespace MMC5983MA {

SpiTransport::SpiTransport(uint32_t csPin, SPIClass& spi, uint32_t freqHz)
    : m_csPin(csPin)
    , m_spi(spi)
    , m_freqHz(freqHz < kMaxSpiFrequency ? freqHz : kMaxSpiFrequency)
{}

void SpiTransport::begin() {
    pinMode(m_csPin, OUTPUT);
    deassertCs();
}

Result SpiTransport::readRegister(uint8_t reg, uint8_t& value) const {
    const SPISettings settings(m_freqHz, MSBFIRST, SPI_MODE0);
    m_spi.beginTransaction(settings);
    assertCs();

    m_spi.transfer(encodeAddress(reg, true));
    value = m_spi.transfer(0x00u);

    deassertCs();
    m_spi.endTransaction();
    return Result::Ok;
}

Result SpiTransport::writeRegister(uint8_t reg, uint8_t value) const {
    const SPISettings settings(m_freqHz, MSBFIRST, SPI_MODE0);
    m_spi.beginTransaction(settings);
    assertCs();

    m_spi.transfer(encodeAddress(reg, false));
    m_spi.transfer(value);

    deassertCs();
    m_spi.endTransaction();
    return Result::Ok;
}

Result SpiTransport::burstRead(uint8_t startReg, uint8_t* buf, size_t len) const {
    if (!buf || len == 0u) {
        return Result::InvalidArgument;
    }

    const SPISettings settings(m_freqHz, MSBFIRST, SPI_MODE0);
    m_spi.beginTransaction(settings);
    assertCs();

    m_spi.transfer(encodeAddress(startReg, true));
    for (size_t i = 0u; i < len; ++i) {
        buf[i] = m_spi.transfer(0x00u);
    }

    deassertCs();
    m_spi.endTransaction();
    return Result::Ok;
}

} // namespace MMC5983MA
} // namespace MagSense
