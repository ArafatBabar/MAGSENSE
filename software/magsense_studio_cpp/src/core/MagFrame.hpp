#pragma once

#include <array>
#include <cmath>
#include <cstdint>

namespace magsense::core {

inline constexpr std::size_t kSensorCount = 5;
inline constexpr float kArrayBaselineMm = 20.0f;

inline constexpr std::array<const char*, kSensorCount> kSensorNames = {
    "Center", "Bottom", "Top", "Right", "Left"
};

/// 2D physical cross geometry on the z = 0 PCB plane in millimeters (matches frame.py & BoardConfig.h)
inline constexpr std::array<std::array<float, 2>, kSensorCount> kSensorPositionsMm = {{
    {  0.0f,   0.0f},  // [0] Center (IC1)
    {  0.0f, -20.0f},  // [1] Bottom (IC3)
    {  0.0f, +20.0f},  // [2] Top    (IC4)
    {+20.0f,   0.0f},  // [3] Right  (IC5)
    {-20.0f,   0.0f},  // [4] Left   (IC6)
}};

enum class SourceMode : uint8_t {
    Disconnected = 0,
    Simulation   = 1,
    UsbHardware  = 2,
    Replay       = 3,
    BufferScrub  = 4
};

/// Physical orientation of the Megnito Rev 2.0 PCB (where all 5 MMC5983MAs share 0 deg F.Cu mounting):
///   - UsbLeftAligned: Board rotated 90 deg CCW so USB-C J5 is on the Left (matches BoardConfig.h Center/Bottom/Top/Right/Left)
///   - UsbTopUpright:  Board upright (silkscreen legible, USB-C J5 at Top)
///   - RawIcAxes:      Un-rotated IC register axes (for raw chip diagnostics)
enum class BoardOrientation : uint8_t {
    UsbLeftAligned = 0,
    UsbTopUpright  = 1,
    RawIcAxes      = 2
};

inline const char* boardOrientationLabel(BoardOrientation orient) {
    switch (orient) {
        case BoardOrientation::UsbLeftAligned: return "USB-C Left (Rev2 Aligned)";
        case BoardOrientation::UsbTopUpright:  return "USB-C Top (Silkscreen Upright)";
        case BoardOrientation::RawIcAxes:      return "Raw Sensor IC Axes";
    }
    return "USB-C Left (Rev2 Aligned)";
}

inline const char* sourceModeLabel(SourceMode mode) {
    switch (mode) {
        case SourceMode::Disconnected: return "DISCONNECTED";
        case SourceMode::Simulation:   return "SIM";
        case SourceMode::UsbHardware:  return "USB-V2";
        case SourceMode::Replay:       return "REPLAY";
        case SourceMode::BufferScrub:  return "BUFFER-SCRUB";
    }
    return "UNKNOWN";
}

struct MagFrame {
    double timestampS = 0.0;
    uint64_t seq = 0;
    std::array<std::array<float, 3>, kSensorCount> magXyzUt{}; // microTesla (uT)
    float boardTempC = 25.0f;
    float mcuTempC = 30.0f;
    uint8_t activeMask = 0x1Fu;
    uint16_t sampleRateHz = 100u;
    SourceMode sourceMode = SourceMode::Simulation;
    uint8_t hwFlags = 0u;
    bool valid = true;

    std::array<float, kSensorCount> magnitudesUt() const {
        std::array<float, kSensorCount> mags{};
        for (std::size_t i = 0; i < kSensorCount; ++i) {
            const float x = magXyzUt[i][0];
            const float y = magXyzUt[i][1];
            const float z = magXyzUt[i][2];
            mags[i] = std::sqrt(x * x + y * y + z * z);
        }
        return mags;
    }

    int activeSensorCount() const {
        int cnt = 0;
        for (std::size_t i = 0; i < kSensorCount; ++i) {
            if ((activeMask & (1u << i)) != 0u) {
                ++cnt;
            }
        }
        return cnt;
    }
};

/// Transform raw MMC5983MA chip-frame measurements from Megnito Rev 2.0 into the board/UI (X, Y, Z)
/// frame (+X Right, +Y Top, +Z Out of top PCB face) per MMC5983MA Datasheet pp. 9 & 20 + KiCad F.Cu.
inline MagFrame alignHardwareFrameToBoard(const MagFrame& raw, BoardOrientation orient) {
    if (raw.sourceMode != SourceMode::UsbHardware || orient == BoardOrientation::RawIcAxes) {
        return raw;
    }

    MagFrame out = raw;
    if (orient == BoardOrientation::UsbLeftAligned) {
        // PCB rotated 90 deg CCW: +X_board = +Y_ic, +Y_board = -X_ic, +Z_board = -Z_ic
        for (std::size_t i = 0; i < kSensorCount; ++i) {
            const float bx = raw.magXyzUt[i][0];
            const float by = raw.magXyzUt[i][1];
            const float bz = raw.magXyzUt[i][2];
            out.magXyzUt[i][0] = +by;
            out.magXyzUt[i][1] = -bx;
            out.magXyzUt[i][2] = -bz;
        }
        return out;
    }

    // UsbTopUpright: silkscreen legible, USB-C J5 at Top.
    // Remap physical slots [Center, Bottom, Top, Right, Left] <- HW [IC1(0), IC5(3), IC6(4), IC4(2), IC3(1)]
    // and orient chip axes (+X_board = -X_ic, +Y_board = -Y_ic, +Z_board = -Z_ic).
    static constexpr std::array<std::size_t, kSensorCount> kHwForSlot = {0u, 3u, 4u, 2u, 1u};
    uint8_t newMask = 0u;
    for (std::size_t slot = 0; slot < kSensorCount; ++slot) {
        const std::size_t hw = kHwForSlot[slot];
        if ((raw.activeMask & (1u << hw)) != 0u) {
            newMask |= static_cast<uint8_t>(1u << slot);
        }
        out.magXyzUt[slot][0] = -raw.magXyzUt[hw][0];
        out.magXyzUt[slot][1] = -raw.magXyzUt[hw][1];
        out.magXyzUt[slot][2] = -raw.magXyzUt[hw][2];
    }
    out.activeMask = newMask;
    return out;
}

} // namespace magsense::core
