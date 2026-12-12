#pragma once

#include "core/MagFrame.hpp"

#include <Eigen/Core>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace magsense::core {

inline constexpr float kArrayHalfExtentMm = 30.0f; // [-30, +30] mm covers 40 mm cross + 10 mm margin

struct HeatmapStats {
    float minUt = 0.0f;
    float maxUt = 0.0f;
    float surfaceMinUt = 0.0f;
    float surfaceMaxUt = 0.0f;
    int peakSensorIdx = 0;
    float peakXMm = 0.0f;
    float peakYMm = 0.0f;
    float gradXUtMm = 0.0f;
    float gradYUtMm = 0.0f;
    float gradMagUtMm = 0.0f;
};

struct HeatmapResult {
    int rows = 0;
    int cols = 0;
    Eigen::MatrixXf surface; // rows x cols (row 0 = +Y, col 0 = -X)
    HeatmapStats stats;
};

enum class ProbeProvenance : uint8_t {
    Direct       = 0,
    InterpHull   = 1,
    Extrapolated = 2
};

inline const char* provenanceLabel(ProbeProvenance p) {
    switch (p) {
        case ProbeProvenance::Direct:       return "DIRECT";
        case ProbeProvenance::InterpHull:   return "INTERP_HULL";
        case ProbeProvenance::Extrapolated: return "EXTRAPOLATED";
    }
    return "UNKNOWN";
}

struct PointProbeResult {
    float xMm = 0.0f;
    float yMm = 0.0f;
    float valueUt = 0.0f;
    float gradUtMm = 0.0f;
    bool isDirectSensor = false;
    bool withinHull = false;
    ProbeProvenance provenance = ProbeProvenance::Extrapolated;
    float estUncertaintyUt = 0.0f;
    float confidencePct = 0.0f;
    std::string nearestSensor;
    float nearestDistMm = 0.0f;
};

struct TransectResult {
    std::vector<float> valuesUt;
    float lengthMm = 0.0f;
    float peakUt = 0.0f;
    float minUt = 0.0f;
    float fwhmMm = 0.0f;
};

struct DipoleFitResult {
    bool fitValid = false;
    bool isModelEstimate = true; // Always true: coplanar array cannot directly sample z != 0
    Eigen::Vector3d posMm{0.0, 0.0, 26.0};
    Eigen::Vector3d momentScaled{0.0, 0.0, 0.0};
    double momentMam2 = 0.0;
    Eigen::Vector3d ambientUt{0.0, 0.0, 0.0};
    Eigen::Vector3d sigmaPosMm{5.0, 5.0, 5.0};
    std::string poleLabel = "No Anomaly";
    double r2 = 0.0;
    double residualRmsUt = 0.0;
    double uncertaintyMm = 99.9;
    double confidencePct = 0.0;
};

struct TrackedDipoleState {
    bool locked = false;
    Eigen::Vector3d posMm{0.0, 0.0, 26.0};
    Eigen::Vector3d velMmPerS{0.0, 0.0, 0.0};
    Eigen::Vector3d sigmaPosMm{5.0, 5.0, 5.0};
    double speedMmPerS = 0.0;
    double r2 = 0.0;
    double confidencePct = 0.0;
    std::string poleLabel = "No Anomaly";
    std::vector<Eigen::Vector3d> trailMm;
};

/// Real-time 6-state constant-velocity 3D Kalman tracker [x, y, z, vx, vy, vz]
/// fusing covariance-weighted VarPro+LM dipole fits across frames.
class DipoleTracker3D {
public:
    DipoleTracker3D();

    void reset();
    TrackedDipoleState update(const DipoleFitResult& fit, double timestampS);
    const TrackedDipoleState& state() const { return m_state; }
    std::optional<Eigen::Vector3d> warmStartPos() const;

private:
    bool m_initialized = false;
    double m_lastTimestampS = 0.0;
    double m_lastMeasTimestampS = 0.0;
    Eigen::Matrix<double, 6, 1> m_x = Eigen::Matrix<double, 6, 1>::Zero();
    Eigen::Matrix<double, 6, 6> m_p = Eigen::Matrix<double, 6, 6>::Identity();
    TrackedDipoleState m_state{};
};

enum class FieldComponentMode : uint8_t {
    Magnitude = 0, // |B|
    Bz        = 1,
    Bxy       = 2
};

struct FieldVolumeResult {
    std::vector<Eigen::Vector3d> pointsMm;
    std::vector<Eigen::Vector3d> vectorsUt;
    std::vector<double> scalarsUt;
    std::vector<bool> inSlice;
    Eigen::Vector3d cutNormalUnit{0.0, 0.0, 1.0};
    Eigen::Vector3d planeOriginMm{0.0, 0.0, 20.0};
    std::array<int, 16> histCounts{};
    double minUt = 0.0;
    double maxUt = 1.0;
    double measMinUt = 0.0;
    double measMaxUt = 0.0;
    uint8_t activeMask = 0x1Fu;
};

/// Exact C++20/Eigen port of spatial_field.py::interpolate_cross_heatmap.
HeatmapResult interpolateCrossHeatmap(
    const std::array<float, kSensorCount>& sensorValues,
    int upscaleFactor = 24,
    uint8_t activeMask = 0x1Fu);

/// Exact C++20 port of spatial_field.py::sample_point_probe (supports variable FOV zoom/pan).
PointProbeResult samplePointProbe(
    const Eigen::MatrixXf& surface,
    float xMm,
    float yMm,
    float halfExtentMm = kArrayHalfExtentMm,
    float centerXMm = 0.0f,
    float centerYMm = 0.0f);

/// Exact C++20 port of spatial_field.py::sample_transect_slice.
TransectResult sampleTransectSlice(
    const Eigen::MatrixXf& surface,
    float axMm,
    float ayMm,
    float bxMm,
    float byMm,
    int numSamples = 64);

/// Exact C++20/Eigen port of spatial_field.py::estimate_3d_dipole_fit.
DipoleFitResult estimate3dDipoleFit(
    const std::array<std::array<float, 3>, kSensorCount>& magXyzUt,
    const std::optional<Eigen::Vector3d>& warmStartMm = std::nullopt,
    uint8_t activeMask = 0x1Fu);

/// Exact C++20/Eigen port of spatial_field.py::evaluate_3d_field_volume.
FieldVolumeResult evaluate3dFieldVolume(
    const DipoleFitResult& dipoleFit,
    const std::array<std::array<float, 3>, kSensorCount>& measuredMagXyzUt,
    FieldComponentMode componentMode = FieldComponentMode::Magnitude,
    double densityPct = 70.0,
    const Eigen::Vector3d& cutNormal = {0.71, 0.0, 0.71},
    double sliceThicknessMm = 14.0,
    bool sliceEnabled = true,
    uint8_t activeMask = 0x1Fu);

enum class CameraInterpMode : uint8_t {
    PhysicsRbfHybrid = 0,
    MultiquadricRbf  = 1,
    BicubicLegacy    = 2
};

struct VectorField2D {
    int rows = 0;
    int cols = 0;
    Eigen::MatrixXf bx;
    Eigen::MatrixXf by;
    Eigen::MatrixXf bz;
};

struct VectorProbeResult {
    float xMm = 0.0f;
    float yMm = 0.0f;
    float bxUt = 0.0f;
    float byUt = 0.0f;
    float bzUt = 0.0f;
    float magUt = 0.0f;
};

/// High-resolution thermal-camera style 2D scalar field reconstruction (default 96x96)
/// over [center - halfExtent, center + halfExtent] mm using Physics-Informed Dipole + RBF.
HeatmapResult reconstructCameraHeatmap2D(
    const std::array<std::array<float, 3>, kSensorCount>& magXyzUt,
    int quantityMode = 0, // 0=|B|, 1=Bx, 2=By, 3=Bz
    uint8_t activeMask = 0x1Fu,
    CameraInterpMode interpMode = CameraInterpMode::PhysicsRbfHybrid,
    int gridSize = 96,
    float halfExtentMm = kArrayHalfExtentMm,
    float centerXMm = 0.0f,
    float centerYMm = 0.0f,
    const std::optional<DipoleFitResult>& externalFit = std::nullopt);

/// Reconstruct full 3-component (Bx, By, Bz) 2D surface in a single pass.
VectorField2D reconstructCameraVectorField2D(
    const std::array<std::array<float, 3>, kSensorCount>& magXyzUt,
    uint8_t activeMask = 0x1Fu,
    CameraInterpMode interpMode = CameraInterpMode::PhysicsRbfHybrid,
    int gridSize = 96,
    float halfExtentMm = kArrayHalfExtentMm,
    float centerXMm = 0.0f,
    float centerYMm = 0.0f,
    const std::optional<DipoleFitResult>& externalFit = std::nullopt);

/// Bilinearly sample full 3-axis vector (Bx, By, Bz, |B|) at (xMm, yMm) from VectorField2D.
VectorProbeResult sampleVectorProbe(
    const VectorField2D& field,
    float xMm,
    float yMm,
    float halfExtentMm = kArrayHalfExtentMm,
    float centerXMm = 0.0f,
    float centerYMm = 0.0f);

/// LiDAR-style dense 3D volumetric point cloud reconstruction anchored at z=0
/// and propagated across [-halfExtentMm, +halfExtentMm]^2 x [0, zMaxMm].
FieldVolumeResult reconstructLidarPointCloud3D(
    const DipoleFitResult& dipoleFit,
    const std::array<std::array<float, 3>, kSensorCount>& magXyzUt,
    FieldComponentMode componentMode = FieldComponentMode::Magnitude,
    uint8_t activeMask = 0x1Fu,
    int nXy = 13,
    int nZ = 8,
    double halfExtentMm = 30.0,
    double zMaxMm = 38.0);

} // namespace magsense::core
