/**
 * @file RegisterAccessor.h
 * @brief Read-modify-write helpers for MMC5983MA registers.
 *
 * Provides typed, named operations on the register map using the
 * SpiTransport underneath. The sensor layer calls this; it never
 * calls the transport directly.
 *
 * Control registers 0–3 are WRITE-ONLY per the datasheet.  Shadow
 * copies are maintained here so we can do modify-then-write without
 * reading back undefined data.
 *
 * @author MagSense Project
 * @license MIT
 */

#pragma once

#include "drivers/mmc5983ma/SpiTransport.h"
#include "drivers/mmc5983ma/Registers.h"

namespace MagSense {
namespace MMC5983MA {

/**
 * @brief Provides named register operations on top of SpiTransport.
 *
 * Every public method maps to one or more register-level operations and
 * carries the semantic meaning (e.g., "set bandwidth" vs "write byte 0x01").
 *
 * Control registers 0, 1, 2, 3 are WRITE-ONLY (datasheet Rev A pages 14-16).
 * Shadow copies are kept so that modify-then-write works correctly.
 */
class RegisterAccessor {
public:
    /**
     * @brief Construct with an already-initialised transport reference.
     * @param transport  Initialised SpiTransport for this sensor.
     */
    explicit RegisterAccessor(const SpiTransport& transport);

    /// Non-copyable (owns shadow state coupled to one hardware device).
    RegisterAccessor(const RegisterAccessor&) = delete;
    RegisterAccessor& operator=(const RegisterAccessor&) = delete;

    // -----------------------------------------------------------------------
    // Identity & status
    // -----------------------------------------------------------------------

    /**
     * @brief Read and verify the product ID register.
     * @return Result::Ok if ID == 0x30; Result::InvalidDevice otherwise.
     */
    Result verifyProductId() const;

    /**
     * @brief Read the STATUS register.
     * @param[out] status  Raw STATUS byte.
     * @return Result::Ok on success.
     */
    Result readStatus(uint8_t& status) const;

    /**
     * @brief Poll STATUS until MEAS_M_DONE is set, or timeout.
     * @param timeoutMs  Max wait time in milliseconds.
     * @return Result::Ok when done; Result::Timeout if exceeded.
     */
    Result waitMagMeasDone(uint32_t timeoutMs = Reg::Timing::kMeasurementTimeoutMs) const;

    /**
     * @brief Poll STATUS until MEAS_T_DONE is set, or timeout.
     * @param timeoutMs  Max wait time in milliseconds.
     * @return Result::Ok when done; Result::Timeout if exceeded.
     */
    Result waitTempMeasDone(uint32_t timeoutMs = Reg::Timing::kMeasurementTimeoutMs) const;

    // -----------------------------------------------------------------------
    // Control operations
    // -----------------------------------------------------------------------

    /**
     * @brief Issue a SET command (magnetises sensor's internal coil in +direction).
     * Blocks for kSetResetUs after writing.
     * @return Result::Ok on success.
     */
    Result issueSET();

    /**
     * @brief Issue a RESET command (magnetises sensor's internal coil in -direction).
     * Blocks for kSetResetUs after writing.
     * @return Result::Ok on success.
     */
    Result issueRESET();

    /**
     * @brief Enable or disable automatic SET/RESET before each measurement.
     * @param enable  true = auto SR enabled.
     * @return Result::Ok on success.
     */
    Result setAutoSREnabled(bool enable);

    /**
     * @brief Trigger a single one-shot magnetic measurement.
     * Does not wait for completion; call waitMagMeasDone() afterwards.
     * @return Result::Ok on success.
     */
    Result triggerMagMeasurement();

    /**
     * @brief Trigger a single one-shot temperature measurement.
     * Does not wait for completion; call waitTempMeasDone() afterwards.
     * @return Result::Ok on success.
     */
    Result triggerTempMeasurement();

    /**
     * @brief Set the ADC bandwidth.
     * @param bwBits  One of Reg::Ctrl1::kBwXXXHz constants.
     * @return Result::Ok on success; Result::InvalidArgument if bwBits > 3.
     */
    Result setBandwidth(uint8_t bwBits);

    /**
     * @brief Configure and enable continuous measurement mode.
     * @param freqBits  One of Reg::Ctrl2::kCmmXXXHz constants.
     * @return Result::Ok on success.
     */
    Result enableContinuousMode(uint8_t freqBits);

    /**
     * @brief Disable continuous measurement mode (return to one-shot).
     * @return Result::Ok on success.
     */
    Result disableContinuousMode();

    /**
     * @brief Issue a soft reset. All registers return to default values.
     * Also resets shadow copies to 0x00.
     * Caller must wait kPowerUpMs before issuing further commands.
     * @return Result::Ok on success.
     */
    Result softReset();

    // -----------------------------------------------------------------------
    // Data readout
    // -----------------------------------------------------------------------

    /**
     * @brief Read raw 18-bit X/Y/Z counts in a single burst transaction.
     *
     * Reads registers 0x00-0x06 (7 bytes) and assembles the 18-bit values.
     * Zero-field corresponds to 2^17 = 131072 counts (datasheet).
     *
     * @param[out] rawX  18-bit unsigned X count.
     * @param[out] rawY  18-bit unsigned Y count.
     * @param[out] rawZ  18-bit unsigned Z count.
     * @return Result::Ok on success.
     */
    Result readRawMagCounts(uint32_t& rawX, uint32_t& rawY, uint32_t& rawZ) const;

    /**
     * @brief Read the raw 8-bit temperature register.
     * @param[out] rawTemp  Raw byte from TOUT register.
     * @return Result::Ok on success.
     */
    Result readRawTemperature(uint8_t& rawTemp) const;

private:
    const SpiTransport& m_transport;

    // Shadow copies of write-only control registers (datasheet Rev A, pages 14-16).
    // All reset to 0x00 after power-up or soft-reset.
    uint8_t m_shadowCtrl0{0x00u};  ///< Internal Control 0 (0x09) - write-only
    uint8_t m_shadowCtrl1{0x00u};  ///< Internal Control 1 (0x0A) - write-only
    uint8_t m_shadowCtrl2{0x00u};  ///< Internal Control 2 (0x0B) - write-only
    uint8_t m_shadowCtrl3{0x00u};  ///< Internal Control 3 (0x0C) - write-only
};

} // namespace MMC5983MA
} // namespace MagSense
