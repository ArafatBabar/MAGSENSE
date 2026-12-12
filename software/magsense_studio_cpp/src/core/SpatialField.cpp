#include "core/SpatialField.hpp"

#include <Eigen/Cholesky>
#include <Eigen/Dense>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace magsense::core {

namespace {

double cubicBsplineBasis(double t) {
    const double at = std::abs(t);
    if (at < 1.0) {
        return (2.0 / 3.0) - at * at + 0.5 * (at * at * at);
    }
    if (at < 2.0) {
        const double u = 2.0 - at;
        return (u * u * u) / 6.0;
    }
    return 0.0;
}

/// Build the separable 1D interpolation operator matching scipy.ndimage.zoom(..., order=3, grid_mode=True, mode='nearest')
Eigen::MatrixXd buildCubicZoomOperator3x(int upscaleFactor) {
    static std::mutex cacheMutex;
    static std::unordered_map<int, Eigen::MatrixXd> cache;
    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        auto it = cache.find(upscaleFactor);
        if (it != cache.end()) {
            return it->second;
        }
    }

    const int outN = 3 * upscaleFactor;
    constexpr int npad = 12;
    constexpr int nLen = 3 + 2 * npad; // 27
    const double z1 = -2.0 + std::sqrt(3.0);

    Eigen::MatrixXd W(outN, 3);
    for (int k = 0; k < 3; ++k) {
        std::array<double, 3> e{0.0, 0.0, 0.0};
        e[static_cast<std::size_t>(k)] = 1.0;

        std::array<double, nLen> p{};
        for (int i = 0; i < npad; ++i) p[static_cast<std::size_t>(i)] = e[0];
        for (int i = 0; i < 3; ++i)    p[static_cast<std::size_t>(npad + i)] = e[static_cast<std::size_t>(i)];
        for (int i = 0; i < npad; ++i) p[static_cast<std::size_t>(npad + 3 + i)] = e[2];

        std::array<double, nLen> cp{};
        cp[0] = p[0] / (1.0 - z1);
        for (int i = 1; i < nLen; ++i) {
            cp[static_cast<std::size_t>(i)] = p[static_cast<std::size_t>(i)] + z1 * cp[static_cast<std::size_t>(i - 1)];
        }

        std::array<double, nLen> cm{};
        cm[nLen - 1] = (z1 / (z1 - 1.0)) * cp[nLen - 1];
        for (int i = nLen - 2; i >= 0; --i) {
            cm[static_cast<std::size_t>(i)] = z1 * (cm[static_cast<std::size_t>(i + 1)] - cp[static_cast<std::size_t>(i)]);
        }

        for (int r = 0; r < outN; ++r) {
            const double x = (static_cast<double>(r) + 0.5) / static_cast<double>(upscaleFactor) - 0.5 + static_cast<double>(npad);
            const int j0 = static_cast<int>(std::floor(x));
            double val = 0.0;
            for (int m = j0 - 1; m <= j0 + 2; ++m) {
                const int mc = std::clamp(m, 0, nLen - 1);
                val += 6.0 * cm[static_cast<std::size_t>(mc)] * cubicBsplineBasis(x - static_cast<double>(m));
            }
            W(r, k) = val;
        }
    }

    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        cache.emplace(upscaleFactor, W);
    }
    return W;
}

std::pair<double, double> mmToGridRc(
    float xMm,
    float yMm,
    int nRows,
    int nCols,
    float halfExtentMm = kArrayHalfExtentMm,
    float centerXMm = 0.0f,
    float centerYMm = 0.0f) {
    const double ext = std::max(5.0, static_cast<double>(halfExtentMm));
    const double xc = std::clamp(static_cast<double>(xMm), static_cast<double>(centerXMm) - ext, static_cast<double>(centerXMm) + ext);
    const double yc = std::clamp(static_cast<double>(yMm), static_cast<double>(centerYMm) - ext, static_cast<double>(centerYMm) + ext);
    const double col = ((xc - (static_cast<double>(centerXMm) - ext)) / (2.0 * ext)) * nCols - 0.5;
    const double row = (((static_cast<double>(centerYMm) + ext) - yc) / (2.0 * ext)) * nRows - 0.5;
    return {
        std::clamp(row, 0.0, static_cast<double>(nRows - 1)),
        std::clamp(col, 0.0, static_cast<double>(nCols - 1))
    };
}

double bilinearSample(const Eigen::MatrixXf& surface, double row, double col) {
    const int nRows = static_cast<int>(surface.rows());
    const int nCols = static_cast<int>(surface.cols());
    const int r0 = static_cast<int>(std::floor(row));
    const int c0 = static_cast<int>(std::floor(col));
    const int r1 = std::min(r0 + 1, nRows - 1);
    const int c1 = std::min(c0 + 1, nCols - 1);
    const double dr = row - static_cast<double>(r0);
    const double dc = col - static_cast<double>(c0);

    const double v00 = static_cast<double>(surface(r0, c0));
    const double v01 = static_cast<double>(surface(r0, c1));
    const double v10 = static_cast<double>(surface(r1, c0));
    const double v11 = static_cast<double>(surface(r1, c1));
    return v00 * (1.0 - dr) * (1.0 - dc)
         + v01 * (1.0 - dr) * dc
         + v10 * dr * (1.0 - dc)
         + v11 * dr * dc;
}

struct VarProCandidateResult {
    double sse = 0.0;
    Eigen::Matrix<double, 6, 1> theta = Eigen::Matrix<double, 6, 1>::Zero();
    Eigen::VectorXd resid;
};

VarProCandidateResult varproSolveSingleCandidate(
    const Eigen::Vector3d& candMm,
    const std::vector<Eigen::Vector3d>& activeSensorPos3d,
    const Eigen::VectorXd& bFlat) {
    const int nS = static_cast<int>(activeSensorPos3d.size());
    Eigen::MatrixXd aMat(3 * nS, 6);
    const Eigen::Matrix3d eye3 = Eigen::Matrix3d::Identity();

    // Scale dipole Green columns by median r^3 so momentum and ambient columns are both O(1)
    // regardless of whether the magnet is at 15 mm or 300 mm range.
    double sumR = 0.0;
    for (int i = 0; i < nS; ++i) {
        sumR += (activeSensorPos3d[static_cast<std::size_t>(i)] - candMm).norm();
    }
    const double meanR = std::max(10.0, sumR / std::max(1, nS));
    const double scaleR3 = meanR * meanR * meanR;

    for (int i = 0; i < nS; ++i) {
        const Eigen::Vector3d r = activeSensorPos3d[static_cast<std::size_t>(i)] - candMm;
        const double rn = r.norm();
        const double rnSafe = std::max(rn, 1.0);
        const Eigen::Vector3d rhat = r / rnSafe;
        const double r3 = std::max(rn * rn * rn, 1.0);
        const Eigen::Matrix3d g = (3.0 * (rhat * rhat.transpose()) - eye3) * (scaleR3 / r3);

        aMat.block<3, 3>(3 * i, 0) = g;
        aMat.block<3, 3>(3 * i, 3) = eye3;
    }

    Eigen::Matrix<double, 6, 6> ata = aMat.transpose() * aMat;
    ata.diagonal().array() += 1e-12;
    const Eigen::Matrix<double, 6, 1> atb = aMat.transpose() * bFlat;

    VarProCandidateResult out;
    Eigen::Matrix<double, 6, 1> scaledTheta = ata.ldlt().solve(atb);
    out.resid = aMat * scaledTheta - bFlat;
    out.sse = out.resid.squaredNorm();
    scaledTheta.head<3>() *= scaleR3;
    out.theta = scaledTheta;
    return out;
}

} // namespace

HeatmapResult interpolateCrossHeatmap(
    const std::array<float, kSensorCount>& sensorValues,
    int upscaleFactor,
    uint8_t activeMask) {
    const int u = std::max(1, upscaleFactor);
    std::array<float, kSensorCount> vals = sensorValues;

    const uint8_t mask = static_cast<uint8_t>(activeMask & 0x1Fu);
    std::array<bool, kSensorCount> active{};
    std::vector<int> activeIdxs;
    activeIdxs.reserve(kSensorCount);
    for (std::size_t i = 0; i < kSensorCount; ++i) {
        active[i] = (mask & (1u << i)) != 0u;
        if (active[i]) {
            activeIdxs.push_back(static_cast<int>(i));
        }
    }
    if (activeIdxs.empty()) {
        activeIdxs.push_back(0);
    }

    float fallbackVal = 0.0f;
    if (active[0]) {
        fallbackVal = vals[0];
    } else {
        float sum = 0.0f;
        for (int idx : activeIdxs) {
            sum += vals[static_cast<std::size_t>(idx)];
        }
        fallbackVal = sum / static_cast<float>(activeIdxs.size());
    }
    for (std::size_t i = 0; i < kSensorCount; ++i) {
        if (!active[i]) {
            vals[i] = fallbackVal;
        }
    }

    Eigen::Matrix3d grid = Eigen::Matrix3d::Zero();
    grid(0, 1) = vals[2]; // Top
    grid(2, 1) = vals[1]; // Bottom
    grid(1, 0) = vals[4]; // Left
    grid(1, 2) = vals[3]; // Right
    grid(1, 1) = vals[0]; // Center

    grid(0, 0) = 0.5 * (grid(0, 1) + grid(1, 0));
    grid(0, 2) = 0.5 * (grid(0, 1) + grid(1, 2));
    grid(2, 0) = 0.5 * (grid(2, 1) + grid(1, 0));
    grid(2, 2) = 0.5 * (grid(2, 1) + grid(1, 2));

    const Eigen::MatrixXd W = buildCubicZoomOperator3x(u);
    const Eigen::MatrixXd surfD = W * grid * W.transpose();

    HeatmapResult res;
    res.rows = static_cast<int>(surfD.rows());
    res.cols = static_cast<int>(surfD.cols());
    res.surface = surfD.cast<float>();

    float gradX = 0.0f;
    if (active[3] && active[4])      gradX = (vals[3] - vals[4]) / 40.0f;
    else if (active[3] && active[0]) gradX = (vals[3] - vals[0]) / 20.0f;
    else if (active[0] && active[4]) gradX = (vals[0] - vals[4]) / 20.0f;

    float gradY = 0.0f;
    if (active[2] && active[1])      gradY = (vals[2] - vals[1]) / 40.0f;
    else if (active[2] && active[0]) gradY = (vals[2] - vals[0]) / 20.0f;
    else if (active[0] && active[1]) gradY = (vals[0] - vals[1]) / 20.0f;

    int pkR = 0;
    int pkC = 0;
    const float surfMax = res.surface.maxCoeff(&pkR, &pkC);
    const float surfMin = res.surface.minCoeff();

    const float pkXMm = -kArrayHalfExtentMm + ((static_cast<float>(pkC) + 0.5f) / static_cast<float>(res.cols)) * (2.0f * kArrayHalfExtentMm);
    const float pkYMm =  kArrayHalfExtentMm - ((static_cast<float>(pkR) + 0.5f) / static_cast<float>(res.rows)) * (2.0f * kArrayHalfExtentMm);

    float actMin = std::numeric_limits<float>::infinity();
    float actMax = -std::numeric_limits<float>::infinity();
    int peakSensorIdx = activeIdxs.front();
    for (int idx : activeIdxs) {
        const float v = vals[static_cast<std::size_t>(idx)];
        if (v < actMin) actMin = v;
        if (v > actMax) {
            actMax = v;
            peakSensorIdx = idx;
        }
    }

    res.stats.minUt = actMin;
    res.stats.maxUt = actMax;
    res.stats.surfaceMinUt = surfMin;
    res.stats.surfaceMaxUt = surfMax;
    res.stats.peakSensorIdx = peakSensorIdx;
    res.stats.peakXMm = pkXMm;
    res.stats.peakYMm = pkYMm;
    res.stats.gradXUtMm = gradX;
    res.stats.gradYUtMm = gradY;
    res.stats.gradMagUtMm = std::hypot(gradX, gradY);
    return res;
}

PointProbeResult samplePointProbe(
    const Eigen::MatrixXf& surface,
    float xMm,
    float yMm,
    float halfExtentMm,
    float centerXMm,
    float centerYMm) {
    const int nRows = static_cast<int>(surface.rows());
    const int nCols = static_cast<int>(surface.cols());
    auto [row, col] = mmToGridRc(xMm, yMm, nRows, nCols, halfExtentMm, centerXMm, centerYMm);
    const double val = bilinearSample(surface, row, col);

    constexpr float h = 1.0f;
    auto [rxp, cxp] = mmToGridRc(xMm + h, yMm, nRows, nCols, halfExtentMm, centerXMm, centerYMm);
    auto [rxm, cxm] = mmToGridRc(xMm - h, yMm, nRows, nCols, halfExtentMm, centerXMm, centerYMm);
    auto [ryp, cyp] = mmToGridRc(xMm, yMm + h, nRows, nCols, halfExtentMm, centerXMm, centerYMm);
    auto [rym, cym] = mmToGridRc(xMm, yMm - h, nRows, nCols, halfExtentMm, centerXMm, centerYMm);

    const double vxp = bilinearSample(surface, rxp, cxp);
    const double vxm = bilinearSample(surface, rxm, cxm);
    const double vyp = bilinearSample(surface, ryp, cyp);
    const double vym = bilinearSample(surface, rym, cym);
    const double gradMag = std::hypot((vxp - vxm) / (2.0 * h), (vyp - vym) / (2.0 * h));

    const float ext = std::max(5.0f, halfExtentMm);
    const float xc = std::clamp(xMm, centerXMm - ext, centerXMm + ext);
    const float yc = std::clamp(yMm, centerYMm - ext, centerYMm + ext);

    int nearestIdx = 0;
    float nearestDist = std::numeric_limits<float>::infinity();
    for (std::size_t i = 0; i < kSensorCount; ++i) {
        const float d = std::hypot(kSensorPositionsMm[i][0] - xc, kSensorPositionsMm[i][1] - yc);
        if (d < nearestDist) {
            nearestDist = d;
            nearestIdx = static_cast<int>(i);
        }
    }

    const bool isDirect = nearestDist <= 2.5f;
    const bool withinHull = (std::abs(xc) + std::abs(yc)) <= (20.0f + 1e-6f);

    PointProbeResult out;
    out.xMm = xc;
    out.yMm = yc;
    out.valueUt = static_cast<float>(val);
    out.gradUtMm = static_cast<float>(gradMag);
    out.isDirectSensor = isDirect;
    out.withinHull = withinHull;
    out.nearestSensor = kSensorNames[static_cast<std::size_t>(nearestIdx)];
    out.nearestDistMm = nearestDist;

    if (isDirect) {
        out.provenance = ProbeProvenance::Direct;
        out.estUncertaintyUt = 0.06f;
        out.confidencePct = 99.8f;
    } else if (withinHull) {
        out.provenance = ProbeProvenance::InterpHull;
        out.estUncertaintyUt = static_cast<float>(std::min(35.0, 0.06 + 0.22 * gradMag * nearestDist));
        out.confidencePct = static_cast<float>(std::clamp(97.0 - 1.35 * nearestDist, 55.0, 97.0));
    } else {
        out.provenance = ProbeProvenance::Extrapolated;
        const double hullExcess = (std::abs(xc) + std::abs(yc)) - 20.0;
        out.estUncertaintyUt = static_cast<float>(std::min(50.0, 0.12 + (0.42 * gradMag + 0.08) * (nearestDist + 0.5 * hullExcess)));
        out.confidencePct = static_cast<float>(std::clamp(74.0 - 1.6 * nearestDist - 0.9 * hullExcess, 15.0, 74.0));
    }
    return out;
}

TransectResult sampleTransectSlice(
    const Eigen::MatrixXf& surface,
    float axMm,
    float ayMm,
    float bxMm,
    float byMm,
    int numSamples) {
    const int n = std::max(2, numSamples);
    const int nRows = static_cast<int>(surface.rows());
    const int nCols = static_cast<int>(surface.cols());

    TransectResult res;
    res.valuesUt.reserve(static_cast<std::size_t>(n));
    float vmin = std::numeric_limits<float>::infinity();
    float vmax = -std::numeric_limits<float>::infinity();

    for (int i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(n - 1);
        const float x = axMm + static_cast<float>(t) * (bxMm - axMm);
        const float y = ayMm + static_cast<float>(t) * (byMm - ayMm);
        auto [row, col] = mmToGridRc(x, y, nRows, nCols);
        const float val = static_cast<float>(bilinearSample(surface, row, col));
        res.valuesUt.push_back(val);
        if (val < vmin) vmin = val;
        if (val > vmax) vmax = val;
    }

    res.lengthMm = std::hypot(bxMm - axMm, byMm - ayMm);
    res.peakUt = vmax;
    res.minUt = vmin;
    const float halfLvl = vmin + 0.5f * (vmax - vmin);
    int above = 0;
    for (float v : res.valuesUt) {
        if (v >= halfLvl) {
            ++above;
        }
    }
    res.fwhmMm = (static_cast<float>(above) / static_cast<float>(std::max(1, n - 1))) * res.lengthMm;
    return res;
}

DipoleFitResult estimate3dDipoleFit(
    const std::array<std::array<float, 3>, kSensorCount>& magXyzUt,
    const std::optional<Eigen::Vector3d>& warmStartMm,
    uint8_t activeMask) {
    const uint8_t mask = static_cast<uint8_t>(activeMask & 0x1Fu);
    std::vector<int> activeIdxs;
    activeIdxs.reserve(kSensorCount);
    for (std::size_t i = 0; i < kSensorCount; ++i) {
        if ((mask & (1u << i)) != 0u) {
            activeIdxs.push_back(static_cast<int>(i));
        }
    }

    DipoleFitResult out;
    out.isModelEstimate = true;

    if (activeIdxs.size() < 3) {
        Eigen::Vector3d amb = Eigen::Vector3d::Zero();
        for (int idx : activeIdxs) {
            const auto& v = magXyzUt[static_cast<std::size_t>(idx)];
            amb += Eigen::Vector3d(v[0], v[1], v[2]);
        }
        if (!activeIdxs.empty()) {
            amb /= static_cast<double>(activeIdxs.size());
        }
        out.fitValid = false;
        out.ambientUt = amb;
        out.poleLabel = "<3 Sensors";
        return out;
    }

    const int nS = static_cast<int>(activeIdxs.size());
    std::vector<Eigen::Vector3d> posAct;
    posAct.reserve(activeIdxs.size());
    Eigen::VectorXd bFlat(3 * nS);
    Eigen::Vector3d meanVec = Eigen::Vector3d::Zero();

    for (int row = 0; row < nS; ++row) {
        const int sIdx = activeIdxs[static_cast<std::size_t>(row)];
        posAct.emplace_back(kSensorPositionsMm[static_cast<std::size_t>(sIdx)][0],
                            kSensorPositionsMm[static_cast<std::size_t>(sIdx)][1],
                            0.0);
        const auto& m = magXyzUt[static_cast<std::size_t>(sIdx)];
        bFlat(3 * row + 0) = m[0];
        bFlat(3 * row + 1) = m[1];
        bFlat(3 * row + 2) = m[2];
        meanVec += Eigen::Vector3d(m[0], m[1], m[2]);
    }
    meanVec /= static_cast<double>(nS);

    double anomSpan = 0.0;
    double sst = 0.0;
    for (int row = 0; row < nS; ++row) {
        const Eigen::Vector3d diff = bFlat.segment<3>(3 * row) - meanVec;
        anomSpan = std::max(anomSpan, diff.norm());
        sst += diff.squaredNorm();
    }

    if (anomSpan < 1.2 || sst < 1e-6) {
        out.fitValid = false;
        out.ambientUt = meanVec;
        out.poleLabel = "No Anomaly";
        return out;
    }

    auto clampCandidate = [](const Eigen::Vector3d& p) -> Eigen::Vector3d {
        return Eigen::Vector3d(
            std::clamp(p.x(), -240.0, 240.0),
            std::clamp(p.y(), -240.0, 240.0),
            std::clamp(p.z(), 6.0, 320.0));
    };

    auto localRefine = [&](Eigen::Vector3d cur, const std::vector<double>& steps)
        -> std::pair<Eigen::Vector3d, VarProCandidateResult> {
        VarProCandidateResult best{};
        best.sse = std::numeric_limits<double>::infinity();
        for (double step : steps) {
            const std::array<double, 3> offsets{-step, 0.0, step};
            Eigen::Vector3d nextPos = cur;
            for (double ox : offsets) {
                for (double oy : offsets) {
                    for (double oz : offsets) {
                        const Eigen::Vector3d cand = clampCandidate(cur + Eigen::Vector3d(ox, oy, oz));
                        const VarProCandidateResult res = varproSolveSingleCandidate(cand, posAct, bFlat);
                        if (res.sse < best.sse) {
                            best = res;
                            nextPos = cand;
                        }
                    }
                }
            }
            cur = nextPos;
        }
        return {cur, best};
    };

    Eigen::Vector3d bestPos = Eigen::Vector3d::Zero();
    VarProCandidateResult bestRes{};
    bool usedWarm = false;

    if (warmStartMm.has_value()) {
        const Eigen::Vector3d w = clampCandidate(*warmStartMm);
        const double zScale = std::max(1.0, w.z() / 35.0);
        auto [posW, resW] = localRefine(w, {3.0 * zScale, 1.2 * zScale, 0.45});
        if (1.0 - (resW.sse / std::max(sst, 1e-9)) > 0.88) {
            bestPos = posW;
            bestRes = resW;
            usedWarm = true;
        }
    }

    if (!usedWarm) {
        Eigen::Vector3d bestCoarse(0.0, 0.0, 26.0);
        double bestCoarseSse = std::numeric_limits<double>::infinity();
        for (int ix = 0; ix < 5; ++ix) {
            const double x = -28.0 + 14.0 * ix;
            for (int iy = 0; iy < 5; ++iy) {
                const double y = -28.0 + 14.0 * iy;
                for (int iz = 0; iz < 4; ++iz) {
                    const double z = 14.0 + (28.0 / 3.0) * iz;
                    const Eigen::Vector3d cand(x, y, z);
                    const auto res = varproSolveSingleCandidate(cand, posAct, bFlat);
                    if (res.sse < bestCoarseSse) {
                        bestCoarseSse = res.sse;
                        bestCoarse = cand;
                    }
                }
            }
        }
        // Far-field 5x5x3 coarse shell (supports real magnets out to ~320 mm without local-trap capture)
        constexpr std::array<double, 5> farXy{-130.0, -65.0, 0.0, 65.0, 130.0};
        constexpr std::array<double, 3> farZ{70.0, 135.0, 220.0};
        Eigen::Vector3d altCoarse = bestCoarse;
        double altCoarseSse = std::numeric_limits<double>::infinity();
        for (double x : farXy) {
            for (double y : farXy) {
                for (double z : farZ) {
                    const Eigen::Vector3d cand(x, y, z);
                    const auto res = varproSolveSingleCandidate(cand, posAct, bFlat);
                    if (res.sse < bestCoarseSse) {
                        if ((cand - bestCoarse).norm() > 40.0) {
                            altCoarse = bestCoarse;
                            altCoarseSse = bestCoarseSse;
                        }
                        bestCoarseSse = res.sse;
                        bestCoarse = cand;
                    } else if (res.sse < altCoarseSse && (cand - bestCoarse).norm() > 40.0) {
                        altCoarseSse = res.sse;
                        altCoarse = cand;
                    }
                }
            }
        }

        auto polishSeed = [&](const Eigen::Vector3d& seed) -> std::pair<Eigen::Vector3d, VarProCandidateResult> {
            const bool isFarSeed = (seed.z() > 55.0)
                                || (std::abs(seed.x()) > 40.0)
                                || (std::abs(seed.y()) > 40.0);
            if (isFarSeed) {
                return localRefine(seed, {16.0, 6.0, 2.2, 0.8, 0.3});
            }
            return localRefine(seed, {6.0, 2.5, 1.0, 0.4});
        };

        std::tie(bestPos, bestRes) = polishSeed(bestCoarse);
        if (altCoarseSse < std::numeric_limits<double>::infinity() && altCoarseSse < bestCoarseSse * 3.5) {
            auto [altPos, altRes] = polishSeed(altCoarse);
            if (altRes.sse < bestRes.sse) {
                bestPos = altPos;
                bestRes = altRes;
            }
        }
    }

    // 8-iteration damped Levenberg-Marquardt polish + Jacobian position covariance
    double lambda = 1e-4;
    Eigen::Matrix3d jtjLast = Eigen::Matrix3d::Identity();
    for (int iter = 0; iter < 8; ++iter) {
        const double eps = std::clamp(bestPos.z() * 0.005, 0.08, 0.8);
        Eigen::MatrixXd J(3 * nS, 3);
        for (int k = 0; k < 3; ++k) {
            Eigen::Vector3d dp = Eigen::Vector3d::Zero();
            dp(k) = eps;
            const auto rp = varproSolveSingleCandidate(clampCandidate(bestPos + dp), posAct, bFlat);
            const auto rm = varproSolveSingleCandidate(clampCandidate(bestPos - dp), posAct, bFlat);
            J.col(k) = (rp.resid - rm.resid) / (2.0 * eps);
        }
        jtjLast = J.transpose() * J;
        Eigen::Matrix3d damped = jtjLast;
        damped.diagonal().array() += lambda * std::max(1e-3, jtjLast.diagonal().mean()) + 1e-10;
        Eigen::Vector3d step = damped.ldlt().solve(-(J.transpose() * bestRes.resid));
        if (!step.allFinite()) {
            break;
        }
        if (step.norm() > 28.0) {
            step = step.normalized() * 28.0;
        }
        if (step.norm() < 1e-3) {
            break;
        }
        const Eigen::Vector3d candPos = clampCandidate(bestPos + step);
        const auto candRes = varproSolveSingleCandidate(candPos, posAct, bFlat);
        if (candRes.sse < bestRes.sse) {
            bestPos = candPos;
            bestRes = candRes;
            lambda = std::max(1e-6, lambda * 0.3);
        } else {
            lambda *= 4.0;
        }
    }

    const double r2 = std::clamp(1.0 - (bestRes.sse / std::max(sst, 1e-9)), 0.0, 1.0);
    const double rmsUt = std::sqrt(bestRes.sse / static_cast<double>(std::max(1, 3 * nS - 9)));
    const Eigen::Vector3d momentScaled = bestRes.theta.head<3>();
    const Eigen::Vector3d ambientUt = bestRes.theta.tail<3>();
    const double momentMam2 = momentScaled.norm() / 1.0e5;
    const double snrFactor = std::min(1.0, anomSpan / 12.0);

    Eigen::Matrix3d regJtj = jtjLast;
    regJtj.diagonal().array() += 1e-5;
    const Eigen::Matrix3d covNorm = regJtj.inverse();
    const double measFloorUt = std::max(0.25, rmsUt);
    Eigen::Vector3d sigmaPos(
        std::clamp(measFloorUt * std::sqrt(std::max(0.0, covNorm(0, 0))), 0.15, 90.0),
        std::clamp(measFloorUt * std::sqrt(std::max(0.0, covNorm(1, 1))), 0.15, 90.0),
        std::clamp(measFloorUt * std::sqrt(std::max(0.0, covNorm(2, 2))), 0.20, 120.0));

    out.fitValid = (r2 >= 0.60);
    out.posMm = bestPos;
    out.momentScaled = momentScaled;
    out.momentMam2 = momentMam2;
    out.ambientUt = ambientUt;
    out.sigmaPosMm = sigmaPos;
    out.poleLabel = (momentScaled.z() >= 0.0) ? "S-Pole" : "N-Pole";
    out.r2 = r2;
    out.residualRmsUt = rmsUt;
    out.uncertaintyMm = std::clamp(sigmaPos.norm(), 0.15, 120.0);
    out.confidencePct = std::clamp(100.0 * (0.85 * r2 + 0.15 * snrFactor), 0.0, 99.9);
    return out;
}

DipoleTracker3D::DipoleTracker3D() {
    reset();
}

void DipoleTracker3D::reset() {
    m_initialized = false;
    m_lastTimestampS = 0.0;
    m_lastMeasTimestampS = 0.0;
    m_x.setZero();
    m_p.setIdentity();
    m_state = TrackedDipoleState{};
}

std::optional<Eigen::Vector3d> DipoleTracker3D::warmStartPos() const {
    if (!m_initialized || !m_state.locked) {
        return std::nullopt;
    }
    return m_state.posMm;
}

TrackedDipoleState DipoleTracker3D::update(const DipoleFitResult& fit, double timestampS) {
    if (!m_initialized) {
        if (fit.fitValid) {
            m_initialized = true;
            m_lastTimestampS = timestampS;
            m_lastMeasTimestampS = timestampS;
            m_x.head<3>() = fit.posMm;
            m_x.tail<3>().setZero();
            m_p = Eigen::Matrix<double, 6, 6>::Zero();
            m_p(0, 0) = std::max(0.5, fit.sigmaPosMm.x() * fit.sigmaPosMm.x());
            m_p(1, 1) = std::max(0.5, fit.sigmaPosMm.y() * fit.sigmaPosMm.y());
            m_p(2, 2) = std::max(0.8, fit.sigmaPosMm.z() * fit.sigmaPosMm.z());
            m_p(3, 3) = 900.0;
            m_p(4, 4) = 900.0;
            m_p(5, 5) = 900.0;
            m_state.locked = true;
            m_state.posMm = fit.posMm;
            m_state.velMmPerS = Eigen::Vector3d::Zero();
            m_state.sigmaPosMm = fit.sigmaPosMm;
            m_state.speedMmPerS = 0.0;
            m_state.r2 = fit.r2;
            m_state.confidencePct = fit.confidencePct;
            m_state.poleLabel = fit.poleLabel;
            m_state.trailMm = {fit.posMm};
        } else {
            m_state.locked = false;
            m_state.poleLabel = fit.poleLabel;
        }
        return m_state;
    }

    const double dt = std::clamp(timestampS - m_lastTimestampS, 1e-3, 0.25);
    m_lastTimestampS = timestampS;

    Eigen::Matrix<double, 6, 6> F = Eigen::Matrix<double, 6, 6>::Identity();
    F(0, 3) = dt;
    F(1, 4) = dt;
    F(2, 5) = dt;

    constexpr double accelVar = 9000.0;
    const double dt2 = dt * dt;
    const double dt3 = dt2 * dt * 0.5;
    const double dt4 = dt2 * dt2 * 0.25;
    Eigen::Matrix<double, 6, 6> Q = Eigen::Matrix<double, 6, 6>::Zero();
    for (int a = 0; a < 3; ++a) {
        Q(a, a)         = dt4 * accelVar;
        Q(a, a + 3)     = dt3 * accelVar;
        Q(a + 3, a)     = dt3 * accelVar;
        Q(a + 3, a + 3) = dt2 * accelVar;
    }

    m_x = F * m_x;
    m_p = F * m_p * F.transpose() + Q;

    if (fit.fitValid) {
        const Eigen::Vector3d innov = fit.posMm - m_x.head<3>();
        if (innov.norm() > 140.0 && fit.r2 < 0.85) {
            if ((timestampS - m_lastMeasTimestampS) > 0.65) {
                reset();
            }
            return m_state;
        }

        m_lastMeasTimestampS = timestampS;
        Eigen::Matrix<double, 3, 6> H = Eigen::Matrix<double, 3, 6>::Zero();
        H(0, 0) = 1.0;
        H(1, 1) = 1.0;
        H(2, 2) = 1.0;

        Eigen::Matrix3d R = Eigen::Matrix3d::Zero();
        R(0, 0) = std::max(0.25, fit.sigmaPosMm.x() * fit.sigmaPosMm.x());
        R(1, 1) = std::max(0.25, fit.sigmaPosMm.y() * fit.sigmaPosMm.y());
        R(2, 2) = std::max(0.35, fit.sigmaPosMm.z() * fit.sigmaPosMm.z());

        const Eigen::Matrix3d S = H * m_p * H.transpose() + R;
        const Eigen::Matrix<double, 6, 3> K = m_p * H.transpose() * S.inverse();
        m_x = m_x + K * innov;
        const Eigen::Matrix<double, 6, 6> I6 = Eigen::Matrix<double, 6, 6>::Identity();
        m_p = (I6 - K * H) * m_p;

        m_x(0) = std::clamp(m_x(0), -240.0, 240.0);
        m_x(1) = std::clamp(m_x(1), -240.0, 240.0);
        m_x(2) = std::clamp(m_x(2), 6.0, 320.0);

        m_state.locked = true;
        m_state.posMm = m_x.head<3>();
        m_state.velMmPerS = m_x.tail<3>();
        m_state.speedMmPerS = m_state.velMmPerS.norm();
        m_state.sigmaPosMm = Eigen::Vector3d(
            std::sqrt(std::max(0.01, m_p(0, 0))),
            std::sqrt(std::max(0.01, m_p(1, 1))),
            std::sqrt(std::max(0.01, m_p(2, 2))));
        m_state.r2 = fit.r2;
        m_state.confidencePct = fit.confidencePct;
        m_state.poleLabel = fit.poleLabel;

        if (m_state.trailMm.empty() || (m_state.posMm - m_state.trailMm.back()).norm() >= 2.5) {
            m_state.trailMm.push_back(m_state.posMm);
            if (m_state.trailMm.size() > 48) {
                m_state.trailMm.erase(m_state.trailMm.begin());
            }
        }
    } else if ((timestampS - m_lastMeasTimestampS) > 0.65) {
        m_state.locked = false;
        m_state.velMmPerS.setZero();
        m_state.speedMmPerS = 0.0;
        m_state.poleLabel = fit.poleLabel;
        m_initialized = false;
    }

    return m_state;
}

FieldVolumeResult evaluate3dFieldVolume(
    const DipoleFitResult& dipoleFit,
    const std::array<std::array<float, 3>, kSensorCount>& measuredMagXyzUt,
    FieldComponentMode componentMode,
    double densityPct,
    const Eigen::Vector3d& cutNormal,
    double sliceThicknessMm,
    bool sliceEnabled,
    uint8_t activeMask) {
    const double tDens = std::clamp((densityPct - 20.0) / 80.0, 0.0, 1.0);
    auto roundEven = [](double v) -> int {
        const double fl = std::floor(v);
        const double frac = v - fl;
        if (frac > 0.5 + 1e-12) return static_cast<int>(fl) + 1;
        if (frac < 0.5 - 1e-12) return static_cast<int>(fl);
        const long long i = static_cast<long long>(fl);
        return (i % 2 == 0) ? static_cast<int>(i) : static_cast<int>(i + 1);
    };
    const int nXy = roundEven(4.0 + 4.0 * tDens);
    const int nZ  = roundEven(3.0 + 2.0 * tDens);

    Eigen::Vector3d nVec = cutNormal;
    if (nVec.norm() < 1e-6) {
        nVec = Eigen::Vector3d(0.0, 0.0, 1.0);
    } else {
        nVec.normalize();
    }
    const Eigen::Vector3d planeOrigin(0.0, 0.0, 20.0);

    FieldVolumeResult vol;
    vol.cutNormalUnit = nVec;
    vol.planeOriginMm = planeOrigin;
    vol.activeMask = static_cast<uint8_t>(activeMask & 0x1Fu);

    const std::size_t nTotal = static_cast<std::size_t>(nXy * nXy * nZ);
    vol.pointsMm.reserve(nTotal);
    vol.vectorsUt.reserve(nTotal);
    vol.scalarsUt.reserve(nTotal);
    vol.inSlice.reserve(nTotal);

    double sMin = std::numeric_limits<double>::infinity();
    double sMax = -std::numeric_limits<double>::infinity();
    const double halfSlice = 0.5 * std::max(1.5, sliceThicknessMm);

    for (int ix = 0; ix < nXy; ++ix) {
        const double x = -38.0 + (76.0 * ix) / std::max(1, nXy - 1);
        for (int iy = 0; iy < nXy; ++iy) {
            const double y = -38.0 + (76.0 * iy) / std::max(1, nXy - 1);
            for (int iz = 0; iz < nZ; ++iz) {
                const double z = 5.0 + (37.0 * iz) / std::max(1, nZ - 1);
                const Eigen::Vector3d pt(x, y, z);
                const Eigen::Vector3d r = pt - dipoleFit.posMm;
                const double rn = r.norm();
                const double rnSafe = std::max(rn, 13.5);
                const Eigen::Vector3d rhat = r / std::max(rn, 1e-6);
                const double mDotR = rhat.dot(dipoleFit.momentScaled);
                const Eigen::Vector3d bVec =
                    (3.0 * mDotR * rhat - dipoleFit.momentScaled) / (rnSafe * rnSafe * rnSafe)
                    + dipoleFit.ambientUt;

                double sc = 0.0;
                if (componentMode == FieldComponentMode::Bz) {
                    sc = bVec.z();
                } else if (componentMode == FieldComponentMode::Bxy) {
                    sc = std::hypot(bVec.x(), bVec.y());
                } else {
                    sc = bVec.norm();
                }

                sMin = std::min(sMin, sc);
                sMax = std::max(sMax, sc);

                const bool inside = !sliceEnabled || (std::abs((pt - planeOrigin).dot(nVec)) <= halfSlice);
                vol.pointsMm.push_back(pt);
                vol.vectorsUt.push_back(bVec);
                vol.scalarsUt.push_back(sc);
                vol.inSlice.push_back(inside);
            }
        }
    }

    if (sMax - sMin < 1e-3) {
        sMax = sMin + 1.0;
    }
    vol.minUt = sMin;
    vol.maxUt = sMax;

    const double invSpan = 16.0 / (sMax - sMin);
    for (double sc : vol.scalarsUt) {
        int bin = static_cast<int>(std::floor((sc - sMin) * invSpan));
        if (bin < 0) bin = 0;
        if (bin > 15) bin = 15;
        vol.histCounts[static_cast<std::size_t>(bin)] += 1;
    }

    double mMin = std::numeric_limits<double>::infinity();
    double mMax = -std::numeric_limits<double>::infinity();
    bool anyActive = false;
    for (std::size_t i = 0; i < kSensorCount; ++i) {
        if ((vol.activeMask & (1u << i)) == 0u) continue;
        anyActive = true;
        const auto& m = measuredMagXyzUt[i];
        double ms = 0.0;
        if (componentMode == FieldComponentMode::Bz) ms = m[2];
        else if (componentMode == FieldComponentMode::Bxy) ms = std::hypot(m[0], m[1]);
        else ms = std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
        mMin = std::min(mMin, ms);
        mMax = std::max(mMax, ms);
    }
    if (!anyActive) {
        mMin = mMax = 0.0;
    }
    vol.measMinUt = mMin;
    vol.measMaxUt = mMax;
    return vol;
}

namespace {

constexpr double kRbfShapeMm = 15.0;
constexpr double kRbfShape2 = kRbfShapeMm * kRbfShapeMm;
constexpr double kRbfReg = 1e-4;

struct RbfWeights {
    std::array<double, kSensorCount> w{};
    double c0 = 0.0;
};

using RbfInvMatrix = std::array<std::array<double, kSensorCount>, kSensorCount + 1>;

RbfInvMatrix computeRbfInverse(const std::array<int, kSensorCount>& activeIdxs, int nAct) {
    RbfInvMatrix inv{};
    if (nAct <= 0) {
        return inv;
    }
    if (nAct == 1) {
        inv[kSensorCount][0] = 1.0; // c0 = vals[0], w[0] = 0.0
        return inv;
    }

    Eigen::MatrixXd A = Eigen::MatrixXd::Zero(nAct + 1, nAct + 1);
    for (int i = 0; i < nAct; ++i) {
        const auto& pi = kSensorPositionsMm[static_cast<std::size_t>(activeIdxs[static_cast<std::size_t>(i)])];
        for (int j = 0; j < nAct; ++j) {
            const auto& pj = kSensorPositionsMm[static_cast<std::size_t>(activeIdxs[static_cast<std::size_t>(j)])];
            const double dx = static_cast<double>(pi[0]) - static_cast<double>(pj[0]);
            const double dy = static_cast<double>(pi[1]) - static_cast<double>(pj[1]);
            A(i, j) = std::sqrt(dx * dx + dy * dy + kRbfShape2);
        }
        A(i, i) += kRbfReg;
        A(i, nAct) = 1.0;
        A(nAct, i) = 1.0;
    }

    const Eigen::MatrixXd aInv = A.fullPivLu().inverse();
    for (int i = 0; i < nAct; ++i) {
        for (int j = 0; j < nAct; ++j) {
            inv[static_cast<std::size_t>(i)][static_cast<std::size_t>(j)] = aInv(i, j);
        }
    }
    for (int j = 0; j < nAct; ++j) {
        inv[kSensorCount][static_cast<std::size_t>(j)] = aInv(nAct, j);
    }
    return inv;
}

RbfWeights solveRbfWeights(const RbfInvMatrix& inv,
                           const std::array<double, kSensorCount>& vals,
                           int nAct) {
    RbfWeights out;
    if (nAct <= 0) {
        return out;
    }
    double c0 = 0.0;
    for (int j = 0; j < nAct; ++j) {
        c0 += inv[kSensorCount][static_cast<std::size_t>(j)] * vals[static_cast<std::size_t>(j)];
    }
    out.c0 = c0;
    for (int i = 0; i < nAct; ++i) {
        double wi = 0.0;
        for (int j = 0; j < nAct; ++j) {
            wi += inv[static_cast<std::size_t>(i)][static_cast<std::size_t>(j)] * vals[static_cast<std::size_t>(j)];
        }
        out.w[static_cast<std::size_t>(i)] = wi;
    }
    return out;
}

struct CachedKernel2D {
    int n = 0;
    int nAct = 0;
    double halfExtentMm = 30.0;
    double centerXMm = 0.0;
    double centerYMm = 0.0;
    std::array<int, kSensorCount> activeIdxs{};
    RbfInvMatrix rbfInvA{};
    std::vector<double> xCoords;
    std::vector<double> yCoords;
    std::vector<double> rbfAtten;
    std::vector<double> phi; // (n * n) x nAct, row-major
};

std::shared_ptr<const CachedKernel2D> getKernel2D(
    int n,
    uint8_t mask,
    float halfExtentMm = kArrayHalfExtentMm,
    float centerXMm = 0.0f,
    float centerYMm = 0.0f) {
    const double ext = std::clamp(static_cast<double>(halfExtentMm), 15.0, 220.0);
    const double cx = std::clamp(static_cast<double>(centerXMm), -200.0, 200.0);
    const double cy = std::clamp(static_cast<double>(centerYMm), -200.0, 200.0);
    const uint64_t qExt = static_cast<uint64_t>(std::llround(ext * 2.0));
    const uint64_t qCx = static_cast<uint64_t>(std::llround((cx + 250.0) * 2.0));
    const uint64_t qCy = static_cast<uint64_t>(std::llround((cy + 250.0) * 2.0));
    const uint64_t key = (static_cast<uint64_t>(n) << 44u)
                       | (static_cast<uint64_t>(mask) << 36u)
                       | (qExt << 24u)
                       | (qCx << 12u)
                       | qCy;
    thread_local uint64_t tlsKey = ~uint64_t{0};
    thread_local std::shared_ptr<const CachedKernel2D> tlsPtr;
    if (tlsKey == key && tlsPtr) {
        return tlsPtr;
    }

    static std::mutex cacheMutex;
    static std::unordered_map<uint64_t, std::shared_ptr<const CachedKernel2D>> cache;
    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        auto it = cache.find(key);
        if (it != cache.end()) {
            tlsKey = key;
            tlsPtr = it->second;
            return tlsPtr;
        }
        if (cache.size() > 64) {
            cache.clear();
        }
    }

    auto kern = std::make_shared<CachedKernel2D>();
    kern->n = n;
    kern->halfExtentMm = ext;
    kern->centerXMm = cx;
    kern->centerYMm = cy;
    int nAct = 0;
    for (std::size_t i = 0; i < kSensorCount; ++i) {
        if ((mask & (1u << i)) != 0u) {
            kern->activeIdxs[static_cast<std::size_t>(nAct)] = static_cast<int>(i);
            ++nAct;
        }
    }
    kern->nAct = nAct;
    kern->rbfInvA = computeRbfInverse(kern->activeIdxs, nAct);

    kern->xCoords.resize(static_cast<std::size_t>(n));
    kern->yCoords.resize(static_cast<std::size_t>(n));
    const double step = (2.0 * ext) / static_cast<double>(n);
    for (int i = 0; i < n; ++i) {
        kern->xCoords[static_cast<std::size_t>(i)] = (cx - ext) + step * (static_cast<double>(i) + 0.5);
        kern->yCoords[static_cast<std::size_t>(i)] = (cy + ext) - step * (static_cast<double>(i) + 0.5);
    }

    const std::size_t nSq = static_cast<std::size_t>(n) * static_cast<std::size_t>(n);
    kern->rbfAtten.assign(nSq, 1.0);
    const bool wideView = (ext > 32.0) || (std::hypot(cx, cy) > 2.0);
    if (nAct > 0) {
        const std::size_t stride = static_cast<std::size_t>(nAct);
        kern->phi.resize(nSq * stride);
        for (int r = 0; r < n; ++r) {
            const double y = kern->yCoords[static_cast<std::size_t>(r)];
            for (int c = 0; c < n; ++c) {
                const double x = kern->xCoords[static_cast<std::size_t>(c)];
                const std::size_t idx = static_cast<std::size_t>(r) * static_cast<std::size_t>(n) + static_cast<std::size_t>(c);
                if (wideView) {
                    const double rCross = std::hypot(x, y);
                    if (rCross > 28.0) {
                        const double d = (rCross - 28.0) / 38.0;
                        kern->rbfAtten[idx] = std::exp(-d * d);
                    }
                }
                const std::size_t base = idx * stride;
                for (int k = 0; k < nAct; ++k) {
                    const auto& sp = kSensorPositionsMm[static_cast<std::size_t>(kern->activeIdxs[static_cast<std::size_t>(k)])];
                    const double dx = x - static_cast<double>(sp[0]);
                    const double dy = y - static_cast<double>(sp[1]);
                    kern->phi[base + static_cast<std::size_t>(k)] = std::sqrt(dx * dx + dy * dy + kRbfShape2);
                }
            }
        }
    }

    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        const auto it = cache.emplace(key, std::move(kern)).first;
        tlsKey = key;
        tlsPtr = it->second;
        return tlsPtr;
    }
}

struct CachedKernel3D {
    int nx = 0;
    int nz = 0;
    int nAct = 0;
    double halfExtentMm = 30.0;
    double zMaxMm = 38.0;
    std::array<int, kSensorCount> activeIdxs{};
    RbfInvMatrix rbfInvA{};
    std::vector<Eigen::Vector3d> points;
    std::vector<double> atten;
    std::vector<double> phi; // (nx * nx * nz) x nAct, row-major
};

std::shared_ptr<const CachedKernel3D> getKernel3D(
    int nx,
    int nz,
    uint8_t mask,
    double halfExtentMm = 30.0,
    double zMaxMm = 38.0) {
    const double ext = std::clamp(halfExtentMm, 20.0, 200.0);
    const double zMax = std::clamp(zMaxMm, 25.0, 300.0);
    const uint64_t qExt = static_cast<uint64_t>(std::llround(ext));
    const uint64_t qZ   = static_cast<uint64_t>(std::llround(zMax));
    const uint64_t key = (static_cast<uint64_t>(nx) << 40u)
                       | (static_cast<uint64_t>(nz) << 28u)
                       | (static_cast<uint64_t>(mask) << 20u)
                       | (qExt << 10u)
                       | qZ;
    thread_local uint64_t tlsKey = ~uint64_t{0};
    thread_local std::shared_ptr<const CachedKernel3D> tlsPtr;
    if (tlsKey == key && tlsPtr) {
        return tlsPtr;
    }

    static std::mutex cacheMutex;
    static std::unordered_map<uint64_t, std::shared_ptr<const CachedKernel3D>> cache;
    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        auto it = cache.find(key);
        if (it != cache.end()) {
            tlsKey = key;
            tlsPtr = it->second;
            return tlsPtr;
        }
        if (cache.size() > 32) {
            cache.clear();
        }
    }

    auto kern = std::make_shared<CachedKernel3D>();
    kern->nx = nx;
    kern->nz = nz;
    kern->halfExtentMm = ext;
    kern->zMaxMm = zMax;
    int nAct = 0;
    for (std::size_t i = 0; i < kSensorCount; ++i) {
        if ((mask & (1u << i)) != 0u) {
            kern->activeIdxs[static_cast<std::size_t>(nAct)] = static_cast<int>(i);
            ++nAct;
        }
    }
    kern->nAct = nAct;
    kern->rbfInvA = computeRbfInverse(kern->activeIdxs, nAct);

    const std::size_t nTotal = static_cast<std::size_t>(nx) * static_cast<std::size_t>(nx) * static_cast<std::size_t>(nz);
    kern->points.resize(nTotal);
    kern->atten.resize(nTotal);
    const std::size_t stride = static_cast<std::size_t>(nAct);
    if (nAct > 0) {
        kern->phi.resize(nTotal * stride);
    }

    const double zDecay = std::max(28.0, 0.72 * zMax);
    std::size_t p = 0;
    for (int ix = 0; ix < nx; ++ix) {
        const double x = -ext + (2.0 * ext * ix) / std::max(1, nx - 1);
        for (int iy = 0; iy < nx; ++iy) {
            const double y = -ext + (2.0 * ext * iy) / std::max(1, nx - 1);
            const double rCross = std::hypot(x, y);
            const double xyAtten = (ext > 35.0 && rCross > 28.0) ? std::exp(-std::pow((rCross - 28.0) / 42.0, 2.0)) : 1.0;
            for (int iz = 0; iz < nz; ++iz) {
                const double z = (zMax * iz) / std::max(1, nz - 1);
                kern->points[p] = Eigen::Vector3d(x, y, z);
                kern->atten[p] = std::exp(-z / zDecay) * xyAtten;
                if (nAct > 0) {
                    const double z2 = z * z;
                    const std::size_t base = p * stride;
                    for (int k = 0; k < nAct; ++k) {
                        const auto& sp = kSensorPositionsMm[static_cast<std::size_t>(kern->activeIdxs[static_cast<std::size_t>(k)])];
                        const double dx = x - static_cast<double>(sp[0]);
                        const double dy = y - static_cast<double>(sp[1]);
                        kern->phi[base + static_cast<std::size_t>(k)] = std::sqrt(dx * dx + dy * dy + z2 + kRbfShape2);
                    }
                }
                ++p;
            }
        }
    }

    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        const auto it = cache.emplace(key, std::move(kern)).first;
        tlsKey = key;
        tlsPtr = it->second;
        return tlsPtr;
    }
}

double extractScalar(const std::array<float, 3>& xyz, int quantityMode) {
    if (quantityMode == 1) return xyz[0];
    if (quantityMode == 2) return xyz[1];
    if (quantityMode == 3) return xyz[2];
    return std::sqrt(static_cast<double>(xyz[0]) * xyz[0] +
                     static_cast<double>(xyz[1]) * xyz[1] +
                     static_cast<double>(xyz[2]) * xyz[2]);
}

Eigen::Vector3d evalDipoleModel(const DipoleFitResult& fit, const Eigen::Vector3d& pt) {
    const Eigen::Vector3d r = pt - fit.posMm;
    const double rn = r.norm();
    const double rnSafe = std::max(rn, 12.0);
    const Eigen::Vector3d rhat = r / std::max(rn, 1e-6);
    const double mDotR = rhat.dot(fit.momentScaled);
    return (3.0 * mDotR * rhat - fit.momentScaled) / (rnSafe * rnSafe * rnSafe) + fit.ambientUt;
}

} // namespace

HeatmapResult reconstructCameraHeatmap2D(
    const std::array<std::array<float, 3>, kSensorCount>& magXyzUt,
    int quantityMode,
    uint8_t activeMask,
    CameraInterpMode interpMode,
    int gridSize,
    float halfExtentMm,
    float centerXMm,
    float centerYMm,
    const std::optional<DipoleFitResult>& externalFit) {
    std::array<float, kSensorCount> scalars{};
    for (std::size_t i = 0; i < kSensorCount; ++i) {
        scalars[i] = static_cast<float>(extractScalar(magXyzUt[i], quantityMode));
    }
    if (interpMode == CameraInterpMode::BicubicLegacy) {
        return interpolateCrossHeatmap(scalars, std::max(4, gridSize / 3), activeMask);
    }

    const int n = std::clamp(gridSize, 32, 160);
    const uint8_t mask = static_cast<uint8_t>(activeMask & 0x1Fu);
    const auto kern = getKernel2D(n, mask, halfExtentMm, centerXMm, centerYMm);
    const int nAct = kern->nAct;

    HeatmapResult res;
    res.rows = n;
    res.cols = n;
    res.surface = Eigen::MatrixXf(n, n);

    if (nAct == 0) {
        res.surface.setZero();
        res.stats.minUt = 0.0f;
        res.stats.maxUt = 0.0f;
        res.stats.surfaceMinUt = 0.0f;
        res.stats.surfaceMaxUt = 0.0f;
        res.stats.peakSensorIdx = 0;
        res.stats.peakXMm = 0.0f;
        res.stats.peakYMm = 0.0f;
        return res;
    }

    std::array<double, kSensorCount> actVals{};
    double vMin = std::numeric_limits<double>::infinity();
    double vMax = -std::numeric_limits<double>::infinity();
    int peakIdx = 0;
    for (int k = 0; k < nAct; ++k) {
        const int sIdx = kern->activeIdxs[static_cast<std::size_t>(k)];
        const double sc = static_cast<double>(scalars[static_cast<std::size_t>(sIdx)]);
        actVals[static_cast<std::size_t>(k)] = sc;
        if (sc < vMin) vMin = sc;
        if (sc > vMax) {
            vMax = sc;
            peakIdx = sIdx;
        }
    }

    DipoleFitResult fit{};
    if (interpMode == CameraInterpMode::PhysicsRbfHybrid && nAct >= 3) {
        fit = externalFit.has_value() ? *externalFit : estimate3dDipoleFit(magXyzUt, std::nullopt, mask);
    }

    std::array<double, kSensorCount> rbfTargets = actVals;
    if (fit.fitValid) {
        for (int k = 0; k < nAct; ++k) {
            const int sIdx = kern->activeIdxs[static_cast<std::size_t>(k)];
            const Eigen::Vector3d sPos(kSensorPositionsMm[static_cast<std::size_t>(sIdx)][0],
                                       kSensorPositionsMm[static_cast<std::size_t>(sIdx)][1],
                                       0.0);
            const Eigen::Vector3d bMod = evalDipoleModel(fit, sPos);
            double modSc = 0.0;
            if (quantityMode == 1) modSc = bMod.x();
            else if (quantityMode == 2) modSc = bMod.y();
            else if (quantityMode == 3) modSc = bMod.z();
            else modSc = bMod.norm();
            rbfTargets[static_cast<std::size_t>(k)] -= modSc;
        }
    }

    const RbfWeights rbf = solveRbfWeights(kern->rbfInvA, rbfTargets, nAct);

    double sMin = std::numeric_limits<double>::infinity();
    double sMax = -std::numeric_limits<double>::infinity();
    int maxR = n / 2;
    int maxC = n / 2;
    const std::size_t stride = static_cast<std::size_t>(nAct);
    const double* phiData = kern->phi.data();
    const double* attenData = kern->rbfAtten.data();

    for (int r = 0; r < n; ++r) {
        const double y = kern->yCoords[static_cast<std::size_t>(r)];
        const std::size_t rowIdx = static_cast<std::size_t>(r) * static_cast<std::size_t>(n);
        const std::size_t rowOffset = rowIdx * stride;
        for (int c = 0; c < n; ++c) {
            const double* phiRow = phiData + rowOffset + static_cast<std::size_t>(c) * stride;
            double rbfVal = rbf.c0;
            for (int k = 0; k < nAct; ++k) {
                rbfVal += rbf.w[static_cast<std::size_t>(k)] * phiRow[k];
            }
            const double atten = attenData[rowIdx + static_cast<std::size_t>(c)];
            double val = fit.fitValid
                ? ((rbfVal - rbf.c0) * atten + rbf.c0 * atten)
                : ((rbfVal - rbf.c0) * atten + rbf.c0);
            if (fit.fitValid) {
                const double x = kern->xCoords[static_cast<std::size_t>(c)];
                const Eigen::Vector3d bMod = evalDipoleModel(fit, Eigen::Vector3d(x, y, 0.0));
                if (quantityMode == 1) val += bMod.x();
                else if (quantityMode == 2) val += bMod.y();
                else if (quantityMode == 3) val += bMod.z();
                else val += bMod.norm();
            }
            if (quantityMode == 0) {
                val = std::max(0.0, val);
            }
            res.surface(r, c) = static_cast<float>(val);
            if (val < sMin) sMin = val;
            if (val > sMax) {
                sMax = val;
                maxR = r;
                maxC = c;
            }
        }
    }

    res.stats.minUt = static_cast<float>(vMin);
    res.stats.maxUt = static_cast<float>(vMax);
    res.stats.surfaceMinUt = static_cast<float>(sMin);
    res.stats.surfaceMaxUt = static_cast<float>(sMax);
    res.stats.peakSensorIdx = peakIdx;
    res.stats.peakXMm = static_cast<float>(kern->xCoords[static_cast<std::size_t>(maxC)]);
    res.stats.peakYMm = static_cast<float>(kern->yCoords[static_cast<std::size_t>(maxR)]);

    const double stepMm = (2.0 * kern->halfExtentMm) / n;
    const int rc = n / 2;
    const int cc = n / 2;
    const float gx = static_cast<float>((res.surface(rc, std::min(n - 1, cc + 1)) - res.surface(rc, std::max(0, cc - 1))) / (2.0 * stepMm));
    const float gy = static_cast<float>((res.surface(std::max(0, rc - 1), cc) - res.surface(std::min(n - 1, rc + 1), cc)) / (2.0 * stepMm));
    res.stats.gradXUtMm = gx;
    res.stats.gradYUtMm = gy;
    res.stats.gradMagUtMm = std::hypot(gx, gy);
    return res;
}

VectorField2D reconstructCameraVectorField2D(
    const std::array<std::array<float, 3>, kSensorCount>& magXyzUt,
    uint8_t activeMask,
    CameraInterpMode interpMode,
    int gridSize,
    float halfExtentMm,
    float centerXMm,
    float centerYMm,
    const std::optional<DipoleFitResult>& externalFit) {
    if (interpMode == CameraInterpMode::BicubicLegacy) {
        std::array<float, kSensorCount> sx{}, sy{}, sz{};
        for (std::size_t i = 0; i < kSensorCount; ++i) {
            sx[i] = magXyzUt[i][0];
            sy[i] = magXyzUt[i][1];
            sz[i] = magXyzUt[i][2];
        }
        const int u = std::max(4, gridSize / 3);
        const auto hx = interpolateCrossHeatmap(sx, u, activeMask);
        const auto hy = interpolateCrossHeatmap(sy, u, activeMask);
        const auto hz = interpolateCrossHeatmap(sz, u, activeMask);
        VectorField2D out;
        out.rows = hx.rows;
        out.cols = hx.cols;
        out.bx = hx.surface;
        out.by = hy.surface;
        out.bz = hz.surface;
        return out;
    }

    const int n = std::clamp(gridSize, 32, 160);
    const uint8_t mask = static_cast<uint8_t>(activeMask & 0x1Fu);
    const auto kern = getKernel2D(n, mask, halfExtentMm, centerXMm, centerYMm);
    const int nAct = kern->nAct;

    VectorField2D out;
    out.rows = n;
    out.cols = n;
    out.bx = Eigen::MatrixXf(n, n);
    out.by = Eigen::MatrixXf(n, n);
    out.bz = Eigen::MatrixXf(n, n);

    if (nAct == 0) {
        out.bx.setZero();
        out.by.setZero();
        out.bz.setZero();
        return out;
    }

    std::array<double, kSensorCount> vx{}, vy{}, vz{};
    for (int k = 0; k < nAct; ++k) {
        const int sIdx = kern->activeIdxs[static_cast<std::size_t>(k)];
        vx[static_cast<std::size_t>(k)] = magXyzUt[static_cast<std::size_t>(sIdx)][0];
        vy[static_cast<std::size_t>(k)] = magXyzUt[static_cast<std::size_t>(sIdx)][1];
        vz[static_cast<std::size_t>(k)] = magXyzUt[static_cast<std::size_t>(sIdx)][2];
    }

    DipoleFitResult fit{};
    if (interpMode == CameraInterpMode::PhysicsRbfHybrid && nAct >= 3) {
        fit = externalFit.has_value() ? *externalFit : estimate3dDipoleFit(magXyzUt, std::nullopt, mask);
    }

    if (fit.fitValid) {
        for (int k = 0; k < nAct; ++k) {
            const int sIdx = kern->activeIdxs[static_cast<std::size_t>(k)];
            const Eigen::Vector3d sPos(kSensorPositionsMm[static_cast<std::size_t>(sIdx)][0],
                                       kSensorPositionsMm[static_cast<std::size_t>(sIdx)][1],
                                       0.0);
            const Eigen::Vector3d bMod = evalDipoleModel(fit, sPos);
            vx[static_cast<std::size_t>(k)] -= bMod.x();
            vy[static_cast<std::size_t>(k)] -= bMod.y();
            vz[static_cast<std::size_t>(k)] -= bMod.z();
        }
    }

    const RbfWeights rbfX = solveRbfWeights(kern->rbfInvA, vx, nAct);
    const RbfWeights rbfY = solveRbfWeights(kern->rbfInvA, vy, nAct);
    const RbfWeights rbfZ = solveRbfWeights(kern->rbfInvA, vz, nAct);

    const std::size_t stride = static_cast<std::size_t>(nAct);
    const double* phiData = kern->phi.data();
    const double* attenData = kern->rbfAtten.data();

    for (int r = 0; r < n; ++r) {
        const double y = kern->yCoords[static_cast<std::size_t>(r)];
        const std::size_t rowIdx = static_cast<std::size_t>(r) * static_cast<std::size_t>(n);
        const std::size_t rowOffset = rowIdx * stride;
        for (int c = 0; c < n; ++c) {
            const double* phiRow = phiData + rowOffset + static_cast<std::size_t>(c) * stride;
            double bx = rbfX.c0;
            double by = rbfY.c0;
            double bz = rbfZ.c0;
            for (int k = 0; k < nAct; ++k) {
                const double p = phiRow[k];
                bx += rbfX.w[static_cast<std::size_t>(k)] * p;
                by += rbfY.w[static_cast<std::size_t>(k)] * p;
                bz += rbfZ.w[static_cast<std::size_t>(k)] * p;
            }
            const double atten = attenData[rowIdx + static_cast<std::size_t>(c)];
            if (fit.fitValid) {
                bx *= atten;
                by *= atten;
                bz *= atten;
                const double x = kern->xCoords[static_cast<std::size_t>(c)];
                const Eigen::Vector3d bMod = evalDipoleModel(fit, Eigen::Vector3d(x, y, 0.0));
                bx += bMod.x();
                by += bMod.y();
                bz += bMod.z();
            } else {
                bx = (bx - rbfX.c0) * atten + rbfX.c0;
                by = (by - rbfY.c0) * atten + rbfY.c0;
                bz = (bz - rbfZ.c0) * atten + rbfZ.c0;
            }
            out.bx(r, c) = static_cast<float>(bx);
            out.by(r, c) = static_cast<float>(by);
            out.bz(r, c) = static_cast<float>(bz);
        }
    }
    return out;
}

VectorProbeResult sampleVectorProbe(
    const VectorField2D& field,
    float xMm,
    float yMm,
    float halfExtentMm,
    float centerXMm,
    float centerYMm) {
    VectorProbeResult out;
    const float ext = std::max(5.0f, halfExtentMm);
    out.xMm = std::clamp(xMm, centerXMm - ext, centerXMm + ext);
    out.yMm = std::clamp(yMm, centerYMm - ext, centerYMm + ext);
    if (field.rows <= 0 || field.cols <= 0 ||
        field.bx.rows() != field.rows || field.bx.cols() != field.cols) {
        return out;
    }
    auto [row, col] = mmToGridRc(out.xMm, out.yMm, field.rows, field.cols, halfExtentMm, centerXMm, centerYMm);
    out.bxUt = static_cast<float>(bilinearSample(field.bx, row, col));
    out.byUt = static_cast<float>(bilinearSample(field.by, row, col));
    out.bzUt = static_cast<float>(bilinearSample(field.bz, row, col));
    out.magUt = std::sqrt(out.bxUt * out.bxUt + out.byUt * out.byUt + out.bzUt * out.bzUt);
    return out;
}

FieldVolumeResult reconstructLidarPointCloud3D(
    const DipoleFitResult& dipoleFit,
    const std::array<std::array<float, 3>, kSensorCount>& magXyzUt,
    FieldComponentMode componentMode,
    uint8_t activeMask,
    int nXy,
    int nZ,
    double halfExtentMm,
    double zMaxMm) {
    const uint8_t mask = static_cast<uint8_t>(activeMask & 0x1Fu);
    const int nx = std::max(5, nXy);
    const int nz = std::max(3, nZ);
    const auto kern = getKernel3D(nx, nz, mask, halfExtentMm, zMaxMm);
    const int nAct = kern->nAct;

    std::array<double, kSensorCount> rx{}, ry{}, rz{};
    for (int k = 0; k < nAct; ++k) {
        const int sIdx = kern->activeIdxs[static_cast<std::size_t>(k)];
        Eigen::Vector3d bMeas(magXyzUt[static_cast<std::size_t>(sIdx)][0],
                              magXyzUt[static_cast<std::size_t>(sIdx)][1],
                              magXyzUt[static_cast<std::size_t>(sIdx)][2]);
        if (dipoleFit.fitValid) {
            const Eigen::Vector3d sPos(kSensorPositionsMm[static_cast<std::size_t>(sIdx)][0],
                                       kSensorPositionsMm[static_cast<std::size_t>(sIdx)][1],
                                       0.0);
            bMeas -= evalDipoleModel(dipoleFit, sPos);
        }
        rx[static_cast<std::size_t>(k)] = bMeas.x();
        ry[static_cast<std::size_t>(k)] = bMeas.y();
        rz[static_cast<std::size_t>(k)] = bMeas.z();
    }

    const RbfWeights rbfX = solveRbfWeights(kern->rbfInvA, rx, nAct);
    const RbfWeights rbfY = solveRbfWeights(kern->rbfInvA, ry, nAct);
    const RbfWeights rbfZ = solveRbfWeights(kern->rbfInvA, rz, nAct);

    const std::size_t nTotal = kern->points.size();
    FieldVolumeResult vol;
    vol.activeMask = mask;
    vol.pointsMm = kern->points;
    vol.vectorsUt.resize(nTotal);
    vol.scalarsUt.resize(nTotal);
    vol.inSlice.assign(nTotal, true);

    double sMin = std::numeric_limits<double>::infinity();
    double sMax = -std::numeric_limits<double>::infinity();
    const std::size_t stride = static_cast<std::size_t>(nAct);
    const double* phiData = kern->phi.data();
    const double* attenData = kern->atten.data();

    for (std::size_t p = 0; p < nTotal; ++p) {
        Eigen::Vector3d bVec(0.0, 0.0, 0.0);
        if (nAct > 0) {
            const double* phiRow = phiData + p * stride;
            double vx = rbfX.c0;
            double vy = rbfY.c0;
            double vz = rbfZ.c0;
            for (int k = 0; k < nAct; ++k) {
                const double pv = phiRow[k];
                vx += rbfX.w[static_cast<std::size_t>(k)] * pv;
                vy += rbfY.w[static_cast<std::size_t>(k)] * pv;
                vz += rbfZ.w[static_cast<std::size_t>(k)] * pv;
            }
            const double atten = attenData[p];
            bVec = Eigen::Vector3d(vx * atten, vy * atten, vz * atten);
        }
        if (dipoleFit.fitValid) {
            bVec += evalDipoleModel(dipoleFit, kern->points[p]);
        }

        double sc = 0.0;
        if (componentMode == FieldComponentMode::Bz) {
            sc = bVec.z();
        } else if (componentMode == FieldComponentMode::Bxy) {
            sc = std::hypot(bVec.x(), bVec.y());
        } else {
            sc = bVec.norm();
        }

        sMin = std::min(sMin, sc);
        sMax = std::max(sMax, sc);
        vol.vectorsUt[p] = bVec;
        vol.scalarsUt[p] = sc;
    }

    if (sMax - sMin < 1e-3) {
        sMax = sMin + 1.0;
    }
    vol.minUt = sMin;
    vol.maxUt = sMax;
    return vol;
}

} // namespace magsense::core
