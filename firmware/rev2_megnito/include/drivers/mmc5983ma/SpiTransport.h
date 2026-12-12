/**
 * @file SpiTransport.h
 * @brief High-speed SPI transport layer for MMC5983MA on STM32G431 PCB.
 *
 * Uses true single-transaction multi-byte SPI burst reads (auto-increment)
 * at up to 10 MHz (default 5 MHz), yielding >50x higher throughput than Rev 1.0.
 *
 * @author MagSense Project
 * @license MIT
 */

#pragma once

#include <Arduino.h>
#include <SPI.h>
#include <stdint.h>
#include <stddef.h>

namespace MagSense {
namespace MMC5983MA {

enum class Result : uint8_t {
    Ok = 0,
    Timeout,
    InvalidDevice,
    SpiError,
    InvalidArgument,
    NotInitialized,
};

class SpiTransport {
public:
    /// MMC5983MA datasheet maximum SPI clock = 10 MHz.
    static constexpr uint32_t kMaxSpiFrequency = 10'000'000UL;
    static constexpr uint32_t kDefaultSpiFreq  = 5'000'000UL;

    explicit SpiTransport(uint32_t csPin,
                          SPIClass& spi = SPI,
                          uint32_t freqHz = kDefaultSpiFreq);

    SpiTransport(const SpiTransport&) = delete;
    SpiTransport& operator=(const SpiTransport&) = delete;

    void begin();

    Result readRegister(uint8_t reg, uint8_t& value) const;
    Result writeRegister(uint8_t reg, uint8_t value) const;

    /**
     * @brief Single-CS multi-byte auto-increment burst read.
     */
    Result burstRead(uint8_t startReg, uint8_t* buf, size_t len) const;

private:
    uint32_t  m_csPin;
    SPIClass& m_spi;
    uint32_t  m_freqHz;

    static constexpr uint8_t encodeAddress(uint8_t reg, bool read) {
        return static_cast<uint8_t>((reg & 0x3Fu) | (read ? 0x80u : 0x00u));
    }

    inline void assertCs() const { digitalWrite(m_csPin, LOW); }
    inline void deassertCs() const { digitalWrite(m_csPin, HIGH); }
};

} // namespace MMC5983MA
} // namespace MagSense
