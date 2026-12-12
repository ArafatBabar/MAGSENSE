#include "core/Calibration.hpp"

#include <cmath>

namespace magsense::core {

CalibrationProcessor::CalibrationProcessor() {
    clearZero();
    clearEqualize();
    for (auto& row : m_gains) {
        row = {1.0f, 1.0f, 1.0f};
    }
}

std::array<std::array<float, 3>, kSensorCount> CalibrationProcessor::apply(
    const std::array<std::array<float, 3>, kSensorCount>& rawXyzUt) const {
    std::array<std::array<float, 3>, kSensorCount> out{};
    for (std::size_t s = 0; s < kSensorCount; ++s) {
        for (std::size_t a = 0; a < 3; ++a) {
            out[s][a] = (rawXyzUt[s][a] - m_offsetsUt[s][a] - m_equalizeOffsetsUt[s][a]) * m_gains[s][a];
        }
    }
    return out;
}

MagFrame CalibrationProcessor::applyFrame(const MagFrame& rawFrame) const {
    MagFrame cal = rawFrame;
    cal.magXyzUt = apply(rawFrame.magXyzUt);
    return cal;
}

void CalibrationProcessor::captureZero(
    const std::vector<std::array<std::array<float, 3>, kSensorCount>>& frames) {
    if (frames.empty()) {
        return;
    }
    if (frames.size() == 1) {
        captureZeroSingle(frames.front());
        return;
    }

    const double n = static_cast<double>(frames.size());
    std::array<std::array<double, 3>, kSensorCount> mean{};
    for (const auto& f : frames) {
        for (std::size_t s = 0; s < kSensorCount; ++s) {
            for (std::size_t a = 0; a < 3; ++a) {
                mean[s][a] += static_cast<double>(f[s][a]);
            }
        }
    }
    for (std::size_t s = 0; s < kSensorCount; ++s) {
        for (std::size_t a = 0; a < 3; ++a) {
            mean[s][a] /= n;
            m_offsetsUt[s][a] = static_cast<float>(mean[s][a]);
        }
    }

    std::array<std::array<double, 3>, kSensorCount> sqDiff{};
    for (const auto& f : frames) {
        for (std::size_t s = 0; s < kSensorCount; ++s) {
            for (std::size_t a = 0; a < 3; ++a) {
                const double d = static_cast<double>(f[s][a]) - mean[s][a];
                sqDiff[s][a] += d * d;
            }
        }
    }
    for (std::size_t s = 0; s < kSensorCount; ++s) {
        for (std::size_t a = 0; a < 3; ++a) {
            m_offsetStdUt[s][a] = static_cast<float>(std::sqrt(sqDiff[s][a] / (n - 1.0)));
        }
    }

    m_baselineSamples = static_cast<int>(frames.size());
    m_isZeroed = true;
}

void CalibrationProcessor::captureZeroSingle(
    const std::array<std::array<float, 3>, kSensorCount>& frame) {
    m_offsetsUt = frame;
    for (auto& row : m_offsetStdUt) {
        row = {0.0f, 0.0f, 0.0f};
    }
    m_baselineSamples = 1;
    m_isZeroed = true;
}

void CalibrationProcessor::clearZero() {
    for (auto& row : m_offsetsUt) {
        row = {0.0f, 0.0f, 0.0f};
    }
    for (auto& row : m_offsetStdUt) {
        row = {0.0f, 0.0f, 0.0f};
    }
    m_baselineSamples = 0;
    m_isZeroed = false;
}

void CalibrationProcessor::captureEqualize(
    const std::vector<std::array<std::array<float, 3>, kSensorCount>>& frames) {
    if (frames.empty()) {
        return;
    }
    const double n = static_cast<double>(frames.size());
    std::array<std::array<double, 3>, kSensorCount> sensorMean{};
    for (const auto& f : frames) {
        for (std::size_t s = 0; s < kSensorCount; ++s) {
            for (std::size_t a = 0; a < 3; ++a) {
                sensorMean[s][a] += static_cast<double>(f[s][a]);
            }
        }
    }
    std::array<double, 3> arrayMean{};
    for (std::size_t s = 0; s < kSensorCount; ++s) {
        for (std::size_t a = 0; a < 3; ++a) {
            sensorMean[s][a] /= n;
            arrayMean[a] += sensorMean[s][a];
        }
    }
    for (std::size_t a = 0; a < 3; ++a) {
        arrayMean[a] /= static_cast<double>(kSensorCount);
    }
    for (std::size_t s = 0; s < kSensorCount; ++s) {
        for (std::size_t a = 0; a < 3; ++a) {
            m_equalizeOffsetsUt[s][a] = static_cast<float>(sensorMean[s][a] - arrayMean[a]);
        }
    }
    m_isEqualized = true;
}

void CalibrationProcessor::clearEqualize() {
    for (auto& row : m_equalizeOffsetsUt) {
        row = {0.0f, 0.0f, 0.0f};
    }
    m_isEqualized = false;
}

void CalibrationProcessor::setGains(const std::array<std::array<float, 3>, kSensorCount>& gains) {
    m_gains = gains;
}

CalibrationSnapshot CalibrationProcessor::snapshot() const {
    CalibrationSnapshot snap;
    snap.isZeroed = m_isZeroed;
    snap.baselineSamples = m_baselineSamples;
    snap.offsetsUt = m_offsetsUt;
    snap.offsetStdUt = m_offsetStdUt;
    snap.gains = m_gains;
    return snap;
}

} // namespace magsense::core
