#include "core/Calibration.hpp"
#include "core/MagFrame.hpp"
#include "core/ProtocolV2.hpp"
#include "core/RingBuffer.hpp"
#include "core/SpatialField.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace magsense::core;
using namespace magsense::protocol;

namespace {

void require(bool cond, const std::string& msg) {
    if (!cond) {
        throw std::runtime_error("TEST FAILED: " + msg);
    }
}

void requireNear(double a, double b, double tol, const std::string& msg) {
    if (std::abs(a - b) > tol) {
        throw std::runtime_error(msg + " (got " + std::to_string(a) + ", expected " + std::to_string(b) + ")");
    }
}

std::array<std::array<float, 3>, kSensorCount> synthDipoleFrame(
    const Eigen::Vector3d& dipolePosMm,
    const Eigen::Vector3d& momentScaled,
    const Eigen::Vector3d& ambientUt) {
    std::array<std::array<float, 3>, kSensorCount> out{};
    for (std::size_t i = 0; i < kSensorCount; ++i) {
        const Eigen::Vector3d sPos(kSensorPositionsMm[i][0], kSensorPositionsMm[i][1], 0.0);
        const Eigen::Vector3d r = sPos - dipolePosMm;
        const double rn = r.norm();
        const Eigen::Vector3d rhat = r / rn;
        const Eigen::Vector3d b =
            (3.0 * rhat.dot(momentScaled) * rhat - momentScaled) / (rn * rn * rn) + ambientUt;
        out[i] = {static_cast<float>(b.x()), static_cast<float>(b.y()), static_cast<float>(b.z())};
    }
    return out;
}

void testCalibration() {
    CalibrationProcessor cal;
    require(!cal.isZeroed(), "Initial calibration should not be zeroed");

    std::vector<std::array<std::array<float, 3>, kSensorCount>> baseline = {
        {{{10.f, 20.f, 30.f}, {1.f, 2.f, 3.f}, {0.f, 0.f, 0.f}, {-5.f, 5.f, 0.f}, {2.f, -2.f, 4.f}}},
        {{{12.f, 22.f, 34.f}, {3.f, 4.f, 5.f}, {2.f, 0.f, 2.f}, {-3.f, 7.f, 2.f}, {4.f, 0.f, 6.f}}},
    };
    cal.captureZero(baseline);
    require(cal.isZeroed(), "captureZero must set isZeroed");
    require(cal.baselineSamples() == 2, "baselineSamples == 2");
    requireNear(cal.offsetsUt()[0][0], 11.0, 1e-5, "mean offset x");
    requireNear(cal.offsetStdUt()[0][0], std::sqrt(2.0), 1e-4, "sample std ddof=1");

    const auto corrected = cal.apply(baseline[1]);
    requireNear(corrected[0][0], 1.0, 1e-5, "apply zero-tare x");
    requireNear(corrected[0][2], 2.0, 1e-5, "apply zero-tare z");

    cal.clearZero();
    require(!cal.isZeroed(), "clearZero resets flag");
    requireNear(cal.offsetsUt()[0][0], 0.0, 1e-6, "clearZero zeroes offsets");
}

void testSpatialInterpolationAndGradient() {
    // Center=50, Bottom=40, Top=60, Right=70, Left=30 -> gx = 1.0, gy = 0.5
    const std::array<float, kSensorCount> vals = {50.0f, 40.0f, 60.0f, 70.0f, 30.0f};
    const auto hm = interpolateCrossHeatmap(vals, 8, 0x1Fu);
    require(hm.rows == 24 && hm.cols == 24, "24x24 surface dimensions");
    requireNear(hm.stats.gradXUtMm, 1.0, 1e-5, "gradX");
    requireNear(hm.stats.gradYUtMm, 0.5, 1e-5, "gradY");
    requireNear(hm.stats.gradMagUtMm, std::hypot(1.0, 0.5), 1e-5, "gradMag");

    // Provenance check: Direct vs InterpHull vs Extrapolated
    const auto pDirect = samplePointProbe(hm.surface, 20.0f, 0.0f);
    require(pDirect.provenance == ProbeProvenance::Direct && pDirect.isDirectSensor, "Direct sensor at (20, 0)");
    require(pDirect.nearestSensor == "Right", "Nearest sensor is Right");

    const auto pHull = samplePointProbe(hm.surface, 6.0f, 6.0f);
    require(pHull.provenance == ProbeProvenance::InterpHull && pHull.withinHull && !pHull.isDirectSensor, "InterpHull at (6, 6)");

    const auto pExtrap = samplePointProbe(hm.surface, 25.0f, 25.0f);
    require(pExtrap.provenance == ProbeProvenance::Extrapolated && !pExtrap.withinHull, "Extrapolated at (25, 25)");

    // Degraded mask 0x1D (Bottom offline emitting 0.0) must not drag surface min to 0.0
    const std::array<float, kSensorCount> degVals = {50.0f, 0.0f, 60.0f, 70.0f, 30.0f};
    const auto hmDeg = interpolateCrossHeatmap(degVals, 8, 0x1Du);
    require(hmDeg.stats.minUt >= 29.9f, "Active min ignores offline Bottom");
    require(hmDeg.stats.surfaceMinUt > 20.0f, "No 0 uT cliff in interpolated surface");
    requireNear(hmDeg.stats.gradYUtMm, (60.0 - 50.0) / 20.0, 1e-5, "Degraded gradY uses (Top - Center) / 20");

    // Transect check
    const auto tr = sampleTransectSlice(hm.surface, -20.0f, 0.0f, 20.0f, 0.0f, 64);
    require(tr.valuesUt.size() == 64, "Transect sample count");
    requireNear(tr.lengthMm, 40.0, 1e-4, "Transect length 40 mm");
}

void testDipoleModel() {
    const Eigen::Vector3d truePos(7.0, -4.0, 25.0);
    const Eigen::Vector3d trueMom(0.475e6, 0.0, 1.9e6);
    const Eigen::Vector3d trueAmb(22.8, 14.3, 40.4);
    const auto meas = synthDipoleFrame(truePos, trueMom, trueAmb);

    const auto fit = estimate3dDipoleFit(meas, std::nullopt, 0x1Fu);
    require(fit.isModelEstimate, "Dipole fit must always carry model-estimate provenance");
    require(fit.fitValid, "Synthetic dipole fit must succeed");
    require(fit.r2 > 0.99, "Dipole R^2 > 0.99");
    require((fit.posMm - truePos).norm() < 0.75, "Recovered dipole position within 0.75 mm");

    // 4-sensor degraded fit (mask = 0x1D)
    auto measDeg = meas;
    measDeg[1] = {0.f, 0.f, 0.f};
    const auto fitDeg = estimate3dDipoleFit(measDeg, std::nullopt, 0x1Du);
    require(fitDeg.fitValid && fitDeg.r2 > 0.98, "4-sensor 0x1D dipole fit still valid");

    // Weak/uniform ambient check
    std::array<std::array<float, 3>, kSensorCount> flat{};
    for (auto& s : flat) s = {20.f, 10.f, 40.f};
    const auto fitFlat = estimate3dDipoleFit(flat, std::nullopt, 0x1Fu);
    require(!fitFlat.fitValid && fitFlat.poleLabel == "No Anomaly", "Uniform field must reject dipole fit");

    // 3D Volume evaluation (at 70% density: 6x6x4 = 144 points)
    const auto vol = evaluate3dFieldVolume(fitDeg, measDeg, FieldComponentMode::Magnitude, 70.0, {0.71, 0.0, 0.71}, 14.0, true, 0x1Du);
    require(vol.pointsMm.size() == 6 * 6 * 4, "Volume grid 6x6x4 at 70% density");
    require(vol.measMinUt > 10.0, "Active measMinUt excludes offline Bottom 0.0");
}

void testProtocolAndRingBuffer() {
    SensorPacketV2 pkt{};
    pkt.magic = kPacketMagic;
    pkt.version = kPacketVersion;
    pkt.seq = 42u;
    pkt.timestampUs = 0xFFFFFF00u;
    pkt.temperatureC = 26.5f;
    pkt.mcuTempC = 33.1f;
    for (std::size_t i = 0; i < 5; ++i) {
        pkt.magX[i] = 10.0f + static_cast<float>(i);
        pkt.magY[i] = -5.0f;
        pkt.magZ[i] = 45.0f;
    }
    pkt.activeSensorsBitmask = 0x1Du;
    pkt.hwFlags = 0x58u;
    pkt.sampleRateHz = 200u;
    pkt.crc16 = crc16Ccitt(reinterpret_cast<const uint8_t*>(&pkt), sizeof(pkt) - sizeof(pkt.crc16));

    const auto encoded = cobsEncode(reinterpret_cast<const uint8_t*>(&pkt), sizeof(pkt));
    std::vector<uint8_t> decoded;
    require(cobsDecode(encoded.data(), encoded.size(), decoded), "COBS decode");
    require(decoded.size() == sizeof(SensorPacketV2), "Decoded packet length 82 B");

    TimestampUnwrapper unwrapper;
    MagFrame f1{};
    require(parsePacketV2(decoded.data(), decoded.size(), f1, &unwrapper) == ParseError::Ok, "Parse packet 1");
    requireNear(f1.timestampS, 0.0, 1e-9, "First unwrapped ts == 0");

    // Simulate wraparound across 2^32 us boundary (+5120 us)
    pkt.seq = 43u;
    pkt.timestampUs = static_cast<uint32_t>(0xFFFFFF00u + 5120u);
    pkt.crc16 = crc16Ccitt(reinterpret_cast<const uint8_t*>(&pkt), sizeof(pkt) - sizeof(pkt.crc16));
    MagFrame f2{};
    require(parsePacketV2(reinterpret_cast<const uint8_t*>(&pkt), sizeof(pkt), f2, &unwrapper) == ParseError::Ok, "Parse wrapped packet");
    requireNear(f2.timestampS, 0.005120, 1e-9, "Unwrapped wraparound ts");

    // Corrupt byte must fail CRC
    auto corrupt = decoded;
    corrupt[12] ^= 0xFFu;
    MagFrame fBad{};
    require(parsePacketV2(corrupt.data(), corrupt.size(), fBad, nullptr) == ParseError::BadCrc, "Corrupt CRC rejected");

    // Ring buffer wraparound check
    MultiChannelRingBuffer rb(4);
    for (int k = 0; k < 7; ++k) {
        MagFrame mf;
        mf.seq = static_cast<uint64_t>(k);
        mf.timestampS = k * 0.01;
        rb.push(mf);
    }
    require(rb.count() == 4, "Bounded capacity 4");
    require(rb.overwrittenCount() == 3, "Overwrote 3 oldest");
    const auto chrono = rb.getChronological();
    require(chrono.size() == 4 && chrono.front().seq == 3 && chrono.back().seq == 6, "Chronological wrap order");
}

void testVectorField2DAndProbe() {
    const Eigen::Vector3d truePos(6.0, 4.0, 24.0);
    const Eigen::Vector3d trueMom(0.3e6, -0.2e6, 1.5e6);
    const Eigen::Vector3d trueAmb(18.0, -12.0, 42.0);
    const auto meas = synthDipoleFrame(truePos, trueMom, trueAmb);

    const auto vf = reconstructCameraVectorField2D(meas, 0x1Fu, CameraInterpMode::PhysicsRbfHybrid, 96);
    require(vf.rows == 96 && vf.cols == 96, "VectorField2D has 96x96 grid");

    // At sensor [0] (0, 0) and [3] (+20, 0), sampled vector must match measured components
    const auto p0 = sampleVectorProbe(vf, 0.0f, 0.0f);
    requireNear(p0.bxUt, meas[0][0], 1.2, "Vector probe Bx at Center (0,0)");
    requireNear(p0.byUt, meas[0][1], 1.2, "Vector probe By at Center (0,0)");
    requireNear(p0.bzUt, meas[0][2], 1.2, "Vector probe Bz at Center (0,0)");
    const double expectedMag0 = std::sqrt(p0.bxUt * p0.bxUt + p0.byUt * p0.byUt + p0.bzUt * p0.bzUt);
    requireNear(p0.magUt, expectedMag0, 1e-4, "Vector probe |B| equals norm(Bx,By,Bz)");

    const auto pRight = sampleVectorProbe(vf, 20.0f, 0.0f);
    requireNear(pRight.bxUt, meas[3][0], 1.5, "Vector probe Bx at Right (20,0)");
    requireNear(pRight.bzUt, meas[3][2], 1.5, "Vector probe Bz at Right (20,0)");
}

void testFarFieldTrackingAndWideFov() {
    // 1. Cross-sensor equalization preserves Earth mean while canceling static per-sensor offsets
    CalibrationProcessor eqCal;
    const std::array<float, 3> earthVec{22.0f, 14.0f, 40.0f};
    std::vector<std::array<std::array<float, 3>, kSensorCount>> burst(4);
    for (auto& frm : burst) {
        frm[0] = {earthVec[0] + 0.0f,  earthVec[1] + 0.0f, earthVec[2] + 0.0f};
        frm[1] = {earthVec[0] + 1.5f,  earthVec[1] - 0.5f, earthVec[2] + 0.5f};
        frm[2] = {earthVec[0] - 1.0f,  earthVec[1] + 0.5f, earthVec[2] - 0.5f};
        frm[3] = {earthVec[0] - 0.5f,  earthVec[1] + 0.0f, earthVec[2] + 1.0f};
        frm[4] = {earthVec[0] + 0.0f,  earthVec[1] + 0.0f, earthVec[2] - 1.0f};
    }
    eqCal.captureEqualize(burst);
    require(eqCal.isEqualized(), "captureEqualize sets equalized flag");
    const auto eqOut = eqCal.apply(burst[0]);
    for (std::size_t s = 0; s < kSensorCount; ++s) {
        requireNear(eqOut[s][0], earthVec[0], 1e-4, "Equalized Bx matches uniform Earth mean");
        requireNear(eqOut[s][2], earthVec[2], 1e-4, "Equalized Bz matches uniform Earth mean");
    }

    // 2. Far-field 3D dipole localization beyond legacy 62 mm clamp
    const Eigen::Vector3d farPos(65.0, -45.0, 125.0);
    const Eigen::Vector3d farMom(1.5e6, -0.5e6, 9.5e6);
    const Eigen::Vector3d amb(22.8, 14.3, 40.4);
    const auto farMeas = synthDipoleFrame(farPos, farMom, amb);
    const auto farFit = estimate3dDipoleFit(farMeas, std::nullopt, 0x1Fu);
    require(farFit.fitValid && farFit.r2 > 0.99, "Far-field 125 mm dipole fit must succeed");
    require((farFit.posMm - farPos).norm() < 5.0,
            "Far-field dipole position recovered within 5 mm (got " +
            std::to_string(farFit.posMm.x()) + "," +
            std::to_string(farFit.posMm.y()) + "," +
            std::to_string(farFit.posMm.z()) + ")");

    // 3. Kalman 3D tracker smoothing and trail accumulation across moving trajectory
    DipoleTracker3D tracker;
    for (int step = 0; step < 8; ++step) {
        const Eigen::Vector3d p(40.0 + step * 6.0, -20.0 + step * 3.0, 95.0);
        const auto fm = synthDipoleFrame(p, farMom, amb);
        const auto fRes = estimate3dDipoleFit(fm, tracker.warmStartPos(), 0x1Fu);
        const auto st = tracker.update(fRes, step * 0.05);
        require(st.locked, "Tracker must lock along smooth trajectory");
    }
    require(tracker.state().trailMm.size() >= 4, "Tracker records multi-point 3D trail");
    require(tracker.state().speedMmPerS > 20.0, "Tracker estimates non-zero 3D speed");

    // 4. Wide-FOV 2D heatmap & expanded 3D LiDAR point cloud (16x16x10 = 2560 pts)
    const auto hmWide = reconstructCameraHeatmap2D(farMeas, 0, 0x1Fu, CameraInterpMode::PhysicsRbfHybrid, 96, 160.0f, 0.0f, 0.0f, farFit);
    require(hmWide.rows == 96 && hmWide.cols == 96, "Wide 2D heatmap is 96x96");
    require(std::isfinite(hmWide.surface(0, 0)) && hmWide.stats.surfaceMaxUt > 0.0f, "Wide 2D heatmap stays finite");

    const auto volWide = reconstructLidarPointCloud3D(farFit, farMeas, FieldComponentMode::Magnitude, 0x1Fu, 16, 10, 150.0, 240.0);
    require(volWide.pointsMm.size() == 2560, "Expanded 3D LiDAR grid has 16x16x10 = 2560 points");
    requireNear(volWide.pointsMm.back().x(), 150.0, 1e-4, "Wide 3D volume reaches +150 mm X");
    requireNear(volWide.pointsMm.back().z(), 240.0, 1e-4, "Wide 3D volume reaches 240 mm Z");
}

} // namespace

int main() {
    try {
        testCalibration();
        testSpatialInterpolationAndGradient();
        testDipoleModel();
        testProtocolAndRingBuffer();
        testVectorField2DAndProbe();
        testFarFieldTrackingAndWideFov();
        std::cout << "ALL_CPP_CORE_TESTS_PASSED\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << "\n";
        return 1;
    }
}
