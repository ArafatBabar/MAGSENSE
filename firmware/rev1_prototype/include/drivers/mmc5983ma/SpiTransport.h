/**
 * @file SpiTransport.h
 * @brief Low-level SPI transport layer for MMC5983MA.
 *
 * Handles all raw byte-level communication with the SPI bus.
 * No sensor semantics live here — only raw register read/write.
 *
 * MMC5983MA SPI mode: CPOL=1, CPHA=1 (Mode 3), MSB first.
 * Max SPI clock: 10 MHz.
 *
 * @author MagSense Project
 * @license MIT
 */

#pragma once

#include <Arduino.h>
#include <SPI.h>
#include <stdint.h>

namespace MagSense {
namespace MMC5983MA {

/**
 * @brief Result codes for all transport and driver operations.
 */
enum class Result : uint8_t {
    Ok = 0,           ///< Operation succeeded
    Timeout,          ///< Operation timed out waiting for sensor
    InvalidDevice,    ///< Product ID mismatch
    SpiError,         ///< SPI bus-level error
    InvalidArgument,  ///< Caller passed invalid parameter
    NotInitialized,   ///< begin() was not called
};

/**
 * @brief Thin SPI transport wrapper for MMC5983MA.
 *
 * Owns a single CS pin and the SPIClass reference. All register
 * accesses go through readRegister() / writeRegister().
 *
 * Thread-safety: NOT thread-safe. The caller must ensure exclusive
 * access if used from multiple tasks/ISRs.
 */
class SpiTransport {
public:
    /// We default to 100 kHz to handle the massive capacitance of 5 sensors on jumper wires
    static constexpr uint32_t kMaxSpiFrequency = 100'000UL;

    /**
     * @brief Construct transport with a dedicated chip-select pin.
     * @param csPin   GPIO pin number for this sensor's CS line.
     * @param spi     SPIClass to use (default: SPI on ESP32).
     * @param freqHz  SPI clock in Hz. Clamped to kMaxSpiFrequency.
     */
    explicit SpiTransport(uint8_t csPin,
                          SPIClass& spi = SPI,
                          uint32_t freqHz = kMaxSpiFrequency);

    /// Non-copyable: one transport owns one CS pin.
    SpiTransport(const SpiTransport&) = delete;
    SpiTransport& operator=(const SpiTransport&) = delete;

    /**
     * @brief Initialise the CS pin. Must be called before any transfer.
     */
    void begin();

    /**
     * @brief Read a single 8-bit register.
     * @param reg     Register address.
     * @param[out] value  Byte read from sensor.
     * @return Result::Ok on success.
     */
    Result readRegister(uint8_t reg, uint8_t& value) const;

    /**
     * @brief Write a single 8-bit register.
     * @param reg    Register address.
     * @param value  Byte to write.
     * @return Result::Ok on success.
     */
    Result writeRegister(uint8_t reg, uint8_t value) const;

    /**
     * @brief Burst-read consecutive registers into a buffer.
     * @param startReg  First register address.
     * @param[out] buf  Destination buffer.
     * @param len       Number of bytes to read.
     * @return Result::Ok on success.
     */
    Result burstRead(uint8_t startReg, uint8_t* buf, size_t len) const;

private:
    uint8_t   m_csPin;
    SPIClass& m_spi;
    uint32_t  m_freqHz;

    /**
     * @brief Encode a register address into the MMC5983MA SPI address byte.
     *
     * MMC5983MA SPI frame format (datasheet Rev A, page 5):
     *   bit 0:    R/W flag (1 = read, 0 = write)
     *   bit 1:    don't care (0)
     *   bit 2-7:  register address AD[5:0]
     *
     * @param reg   6-bit register address (0x00–0x2F).
     * @param read  true for read, false for write.
     * @return Encoded address byte.
     */
    static constexpr uint8_t encodeAddress(uint8_t reg, bool read) {
        return static_cast<uint8_t>((reg & 0x7Fu) | (read ? 0x80u : 0x00u));
    }

    void assertCs()   const;
    void deassertCs() const;
};

} // namespace MMC5983MA
} // namespace MagSense
