/**
 * @file MMC5983MA.h
 * @brief Public API for the MMC5983MA 3-axis AMR magnetometer driver (Rev 2.0).
 *
 * Supports both synchronous one-shot acquisition and pipelined/simultaneous
 * multi-sensor trigger + burst readout over high-speed SPI1.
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

enum class Bandwidth : uint8_t {
    Hz100 = Reg::Ctrl1::kBw100Hz,
    Hz200 = Reg::Ctrl1::kBw200Hz,
    Hz400 = Reg::Ctrl1::kBw400Hz,
    Hz800 = Reg::Ctrl1::kBw800Hz,
};

enum class ContinuousRate : uint8_t {
    Off    = Reg::Ctrl2::kCmmOff,
    Hz1    = Reg::Ctrl2::kCmm1Hz,
    Hz10   = Reg::Ctrl2::kCmm10Hz,
    Hz20   = Reg::Ctrl2::kCmm20Hz,
    Hz50   = Reg::Ctrl2::kCmm50Hz,
    Hz100  = Reg::Ctrl2::kCmm100Hz,
    Hz200  = Reg::Ctrl2::kCmm200Hz,
    Hz1000 = Reg::Ctrl2::kCmm1000Hz,
};

enum class SRMode : uint8_t {
    None,
    Auto,
};

struct MagneticField {
    float x{0.0f};
    float y{0.0f};
    float z{0.0f};
};

struct RawCounts {
    uint32_t x{0u};
    uint32_t y{0u};
    uint32_t z{0u};
};

class MMC5983MA {
public:
    explicit MMC5983MA(uint32_t csPin,
                       SPIClass& spi = SPI,
                       uint32_t freqHz = SpiTransport::kDefaultSpiFreq);

    MMC5983MA(const MMC5983MA&) = delete;
    MMC5983MA& operator=(const MMC5983MA&) = delete;

    Result begin();
    Result readProductIdRaw(uint8_t& id) const;

    Result setSRMode(SRMode mode);
    Result setBandwidth(Bandwidth bw);
    Result enableContinuousMode(ContinuousRate rate);
    Result disableContinuousMode();

    /// Blocking one-shot update (trigger + wait + burst read)
    Result update();

    /// Non-blocking pipelined helpers for simultaneous multi-sensor capture
    Result triggerMeasurement();
    bool   dataReady() const;
    Result waitMeasurementDone(uint32_t timeoutMs = Reg::Timing::kMeasurementTimeoutMs) const;
    Result readFromSensor();

    /// Temperature measurement (on-chip MMC5983MA Tout sensor)
    Result updateTemperature();
    Result triggerTemperature();
    bool   tempReady() const;
    Result readTemperatureFromSensor();

    Result performSET();
    Result performRESET();

    MagneticField fieldUT() const;
    MagneticField fieldGauss() const;
    RawCounts     rawCounts() const;
    float         temperatureC() const;
    Result        lastResult() const;
    uint32_t      csPin() const;
    bool          isInitialized() const;

private:
    SpiTransport     m_transport;
    RegisterAccessor m_accessor;
    uint32_t         m_csPin;
    bool             m_initialized{false};
    Result           m_lastResult{Result::NotInitialized};
    RawCounts        m_raw{};
    MagneticField    m_fieldGauss{};
    float            m_temperatureC{25.0f};

    static float countsToGauss(uint32_t rawCount);
    void updateFieldCache();
};

} // namespace MMC5983MA
} // namespace MagSense
