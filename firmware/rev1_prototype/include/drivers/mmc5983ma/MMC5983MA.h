/**
 * @file MMC5983MA.h
 * @brief Production-quality MMC5983MA magnetometer driver — public API.
 *
 * This is the only file external code should include. The SpiTransport,
 * RegisterAccessor, and Registers layers are implementation details.
 *
 * ### Typical usage (one-shot mode)
 * @code
 *   MMC5983MA sensor(CS1_PIN);
 *   sensor.begin();
 *   sensor.setSETRESET(SRMode::Auto);
 *   sensor.setBandwidth(Bandwidth::Hz100);
 *   sensor.update();
 *   auto f = sensor.fieldUT();   // µT
 * @endcode
 *
 * ### Continuous mode
 * @code
 *   sensor.enableContinuousMode(ContinuousRate::Hz100);
 *   // In loop:
 *   if (sensor.dataReady()) {
 *       sensor.readFromSensor();
 *       auto f = sensor.fieldUT();
 *   }
 * @endcode
 *
 * @author MagSense Project
 * @license MIT
 */

#pragma once

#include "drivers/mmc5983ma/SpiTransport.h"
#include "drivers/mmc5983ma/RegisterAccessor.h"
#include "drivers/mmc5983ma/Registers.h"

namespace MagSense {
namespace MMC5983MA {

// ---------------------------------------------------------------------------
// Public enumerations (typed wrappers around register bit values)
// ---------------------------------------------------------------------------

/**
 * @brief ADC bandwidth selection.
 * Higher bandwidth = faster conversion, slightly more noise.
 * Datasheet Table 5-1.
 */
enum class Bandwidth : uint8_t {
    Hz100 = Reg::Ctrl1::kBw100Hz,  ///< 100 Hz BW, 6.6 ms conversion
    Hz200 = Reg::Ctrl1::kBw200Hz,  ///< 200 Hz BW, 3.5 ms conversion
    Hz400 = Reg::Ctrl1::kBw400Hz,  ///< 400 Hz BW, 2.0 ms conversion
    Hz800 = Reg::Ctrl1::kBw800Hz,  ///< 800 Hz BW, 0.5 ms conversion
};

/**
 * @brief Output data rate for continuous measurement mode.
 */
enum class ContinuousRate : uint8_t {
    Off    = Reg::Ctrl2::kCmmOff,    ///< Continuous mode disabled
    Hz1    = Reg::Ctrl2::kCmm1Hz,    ///< 1 Hz
    Hz10   = Reg::Ctrl2::kCmm10Hz,   ///< 10 Hz
    Hz20   = Reg::Ctrl2::kCmm20Hz,   ///< 20 Hz
    Hz50   = Reg::Ctrl2::kCmm50Hz,   ///< 50 Hz
    Hz100  = Reg::Ctrl2::kCmm100Hz,  ///< 100 Hz (requires BW ≥ 200 Hz)
    Hz200  = Reg::Ctrl2::kCmm200Hz,  ///< 200 Hz (requires BW ≥ 200 Hz)
    Hz1000 = Reg::Ctrl2::kCmm1000Hz, ///< 1000 Hz (requires BW = 800 Hz)
};

/**
 * @brief SET/RESET behaviour mode.
 */
enum class SRMode : uint8_t {
    None,  ///< No automatic SET/RESET
    Auto,  ///< Auto SET/RESET before every measurement (recommended)
};

// ---------------------------------------------------------------------------
// Magnetic field measurement result
// ---------------------------------------------------------------------------

/**
 * @brief Holds a single 3-axis magnetic field measurement.
 */
struct MagneticField {
    float x{0.0f};  ///< X-axis field
    float y{0.0f};  ///< Y-axis field
    float z{0.0f};  ///< Z-axis field
};

/**
 * @brief Raw 18-bit unsigned counts from the sensor.
 */
struct RawCounts {
    uint32_t x{0u};
    uint32_t y{0u};
    uint32_t z{0u};
};

// ---------------------------------------------------------------------------
// Main driver class
// ---------------------------------------------------------------------------

/**
 * @brief MMC5983MA magnetometer driver.
 *
 * Owns one SpiTransport (and therefore one CS pin). Wraps all sensor
 * operations behind a clean, unit-aware API.
 *
 * Instances are non-copyable (each owns a hardware resource).
 */
class MMC5983MA {
public:
    /**
     * @brief Construct a sensor object for a given CS pin.
     * @param csPin  GPIO pin number for this sensor's CS.
     * @param spi    SPIClass to use (default SPI — the ESP32 VSPI bus).
     */
    explicit MMC5983MA(uint8_t csPin, SPIClass& spi = SPI);

    /// Non-copyable.
    MMC5983MA(const MMC5983MA&) = delete;
    MMC5983MA& operator=(const MMC5983MA&) = delete;

    // -----------------------------------------------------------------------
    // Initialisation
    // -----------------------------------------------------------------------

    /**
     * @brief Initialise SPI, perform soft-reset, verify product ID.
     *
     * Must be called before any other method.
     * Performs: soft-reset → wait power-up → verify product ID.
     *
     * @return Result::Ok on success; Result::InvalidDevice if product ID mismatch.
     */
    Result begin();

    /**
     * @brief Configure SET/RESET behaviour.
     * @param mode  SRMode::Auto (recommended) or SRMode::None.
     * @return Result::Ok on success.
     */
    Result setSRMode(SRMode mode);

    /**
     * @brief Set ADC bandwidth.
     *
     * Must be set to match or exceed the continuous mode rate if CMM is used.
     * Default after reset: Bandwidth::Hz100.
     *
     * @param bw  Desired bandwidth.
     * @return Result::Ok on success.
     */
    Result setBandwidth(Bandwidth bw);

    /**
     * @brief Enable continuous measurement mode at the specified ODR.
     *
     * Ensure the bandwidth is compatible with the requested rate before calling.
     * To stop, call disableContinuousMode() or begin().
     *
     * @param rate  Desired output data rate.
     * @return Result::Ok on success.
     */
    Result enableContinuousMode(ContinuousRate rate);

    /**
     * @brief Disable continuous mode (return to one-shot).
     * @return Result::Ok on success.
     */
    Result disableContinuousMode();

    // -----------------------------------------------------------------------
    // Measurement (one-shot and polling)
    // -----------------------------------------------------------------------

    /**
     * @brief Perform a one-shot magnetic measurement and update internal cache.
     *
     * Blocks until the measurement completes or kMeasurementTimeoutMs elapses.
     * Use in one-shot mode only; in continuous mode, call readFromSensor() instead.
     *
     * @return Result::Ok on success; Result::Timeout on failure.
     */
    Result update();

    /**
     * @brief Check if a new measurement is ready (continuous mode polling).
     * @return true if the MEAS_M_DONE flag is set.
     */
    bool dataReady() const;

    /**
     * @brief Read latest magnetic data from sensor into internal cache.
     *
     * Does NOT trigger a new measurement — use in continuous mode after
     * dataReady() returns true.
     *
     * @return Result::Ok on success.
     */
    Result readFromSensor();

    /**
     * @brief Perform a one-shot temperature measurement.
     *
     * Temperature is rarely needed at high rate — call independently of update().
     * Blocks until complete.
     *
     * @return Result::Ok on success; Result::Timeout on failure.
     */
    Result updateTemperature();

    // -----------------------------------------------------------------------
    // Calibration helpers
    // -----------------------------------------------------------------------

    /**
     * @brief Issue a single SET pulse (magnetises internal flux concentrators).
     *
     * Call before taking a "SET reading" in the SET/RESET bridge-offset method.
     * @return Result::Ok on success.
     */
    Result performSET();

    /**
     * @brief Issue a single RESET pulse (demagnetises internal flux concentrators).
     *
     * Call before taking a "RESET reading" in the SET/RESET bridge-offset method.
     * @return Result::Ok on success.
     */
    Result performRESET();

    // -----------------------------------------------------------------------
    // Data access
    // -----------------------------------------------------------------------

    /**
     * @brief Return the last magnetic field measurement in µT.
     *
     * The cached value is from the most recent successful call to update()
     * or readFromSensor().
     *
     * @return MagneticField in microTesla.
     */
    MagneticField fieldUT()    const;

    /**
     * @brief Return the last magnetic field measurement in Gauss.
     * @return MagneticField in Gauss.
     */
    MagneticField fieldGauss() const;

    /**
     * @brief Return the raw 18-bit unsigned counts from the last measurement.
     *
     * Zero-field maps to 2^17 = 131072. Useful for debugging.
     * @return RawCounts.
     */
    RawCounts rawCounts() const;

    /**
     * @brief Return the last temperature reading in °C.
     *
     * Updated only by calls to updateTemperature().
     * @return Temperature in degrees Celsius.
     */
    float temperatureC() const;

    /**
     * @brief Return the last known result code from an update/read operation.
     * @return Most recent Result.
     */
    Result lastResult() const;

    /**
     * @brief Return the CS pin this sensor is bound to.
     * @return GPIO pin number.
     */
    uint8_t csPin() const;

private:
    /**
     * @brief Convert raw 18-bit unsigned count to signed field in Gauss.
     * @param rawCount  Unsigned 18-bit count.
     * @return Signed field in Gauss.
     */
    static float countsToGauss(uint32_t rawCount);

    /// Update the m_field cache from the stored m_raw counts.
    void updateFieldCache();

    SpiTransport     m_transport;
    RegisterAccessor m_accessor;

    RawCounts     m_raw{};
    MagneticField m_fieldGauss{};
    float         m_temperatureC{0.0f};
    Result        m_lastResult{Result::NotInitialized};
    bool          m_initialized{false};
    uint8_t       m_csPin;
};

} // namespace MMC5983MA
} // namespace MagSense

// ---------------------------------------------------------------------------
// Convenience alias at the global namespace level so existing code compiles:
//   MMC5983MA sensor(CS1_PIN);
// ---------------------------------------------------------------------------
using MMC5983MA = MagSense::MMC5983MA::MMC5983MA;
