#pragma once

#include "core/MagFrame.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace magsense::core {

struct CalibrationSnapshot {
    bool isZeroed = false;
    int baselineSamples = 0;
    std::array<std::array<float, 3>, kSensorCount> offsetsUt{};
    std::array<std::array<float, 3>, kSensorCount> offsetStdUt{};
    std::array<std::array<float, 3>, kSensorCount> gains{};
};

/// Exact C++20 port of Python CalibrationProcessor (processing/calibration.py).
/// Applies `calibrated = (raw - offsetsUt) * gains` while preserving upstream raw frames.
class CalibrationProcessor {
public:
    CalibrationProcessor();

    std::array<std::array<float, 3>, kSensorCount> apply(
        const std::array<std::array<float, 3>, kSensorCount>& rawXyzUt) const;

    MagFrame applyFrame(const MagFrame& rawFrame) const;

    /// Compute per-axis sample mean offsets and sample std (ddof = 1 when N > 1) over recent frames.
    void captureZero(const std::vector<std::array<std::array<float, 3>, kSensorCount>>& frames);
    void captureZeroSingle(const std::array<std::array<float, 3>, kSensorCount>& frame);
    void clearZero();

    /// Capture inter-sensor equalization offsets from uniform-field samples (matches S1..S4 mean to array mean
    /// while preserving total Earth vector magnitude & heading).
    void captureEqualize(const std::vector<std::array<std::array<float, 3>, kSensorCount>>& frames);
    void clearEqualize();

    void setGains(const std::array<std::array<float, 3>, kSensorCount>& gains);

    bool isZeroed() const { return m_isZeroed; }
    bool isEqualized() const { return m_isEqualized; }
    int baselineSamples() const { return m_baselineSamples; }
    const std::array<std::array<float, 3>, kSensorCount>& offsetsUt() const { return m_offsetsUt; }
    const std::array<std::array<float, 3>, kSensorCount>& equalizeOffsetsUt() const { return m_equalizeOffsetsUt; }
    const std::array<std::array<float, 3>, kSensorCount>& offsetStdUt() const { return m_offsetStdUt; }
    const std::array<std::array<float, 3>, kSensorCount>& gains() const { return m_gains; }
    CalibrationSnapshot snapshot() const;

private:
    std::array<std::array<float, 3>, kSensorCount> m_offsetsUt{};
    std::array<std::array<float, 3>, kSensorCount> m_equalizeOffsetsUt{};
    std::array<std::array<float, 3>, kSensorCount> m_offsetStdUt{};
    std::array<std::array<float, 3>, kSensorCount> m_gains{};
    int m_baselineSamples = 0;
    bool m_isZeroed = false;
    bool m_isEqualized = false;
};

} // namespace magsense::core
