#include "visualization/Field3DItem.hpp"
#include "visualization/RenderUtils.hpp"

#include <Eigen/Geometry>
#include <QFont>
#include <QMouseEvent>
#include <QPen>
#include <QWheelEvent>
#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

namespace magsense::visualization {

namespace {

constexpr double kDeg2Rad = 3.14159265358979323846 / 180.0;

struct LidarStop {
    double pos;
    int r;
    int g;
    int b;
};

QColor evalLidarPalette(const LidarStop* stops, int count, double frac, int alpha) {
    const double u = std::clamp(frac, 0.0, 1.0);
    for (int i = 0; i < count - 1; ++i) {
        if (u <= stops[i + 1].pos) {
            const double span = std::max(1e-6, stops[i + 1].pos - stops[i].pos);
            const double f = (u - stops[i].pos) / span;
            const int r = static_cast<int>(stops[i].r + f * (stops[i + 1].r - stops[i].r));
            const int g = static_cast<int>(stops[i].g + f * (stops[i + 1].g - stops[i].g));
            const int b = static_cast<int>(stops[i].b + f * (stops[i + 1].b - stops[i].b));
            return QColor(r, g, b, alpha);
        }
    }
    const auto& last = stops[count - 1];
    return QColor(last.r, last.g, last.b, alpha);
}

struct LidarColorLut {
    std::array<QColor, 256> pointColors;
    std::array<QPen, 256> vectorPens;
};

template <std::size_t N>
LidarColorLut buildLidarLut(const LidarStop (&stops)[N]) {
    LidarColorLut lut;
    for (int i = 0; i < 256; ++i) {
        const double frac = static_cast<double>(i) / 255.0;
        const int alphaPt = static_cast<int>(45.0 + 195.0 * std::pow(frac, 0.75));
        lut.pointColors[static_cast<std::size_t>(i)] = evalLidarPalette(stops, static_cast<int>(N), frac, alphaPt);
        const QColor vecCol = evalLidarPalette(stops, static_cast<int>(N), frac, 155);
        lut.vectorPens[static_cast<std::size_t>(i)] = QPen(vecCol, 1.1);
    }
    return lut;
}

const LidarColorLut& lidarColorLut(const QString& palette) {
    if (palette == QLatin1String("Inferno")) {
        static constexpr LidarStop stops[] = {
            {0.00,  36,  14,  88},
            {0.35, 160,  46,  92},
            {0.70, 238, 128,  42},
            {1.00, 252, 244, 168},
        };
        static const LidarColorLut lut = buildLidarLut(stops);
        return lut;
    }
    if (palette == QLatin1String("Viridis")) {
        static constexpr LidarStop stops[] = {
            {0.00,  68,   1,  84},
            {0.33,  59,  82, 139},
            {0.66,  33, 145, 140},
            {1.00, 253, 231,  37},
        };
        static const LidarColorLut lut = buildLidarLut(stops);
        return lut;
    }
    // Standard Ouster / CloudCompare Turbo LiDAR intensity LUT
    static constexpr LidarStop stops[] = {
        {0.00,  58,  92, 210},
        {0.25,  48, 186, 224},
        {0.50,  86, 224, 132},
        {0.75, 245, 192,  52},
        {1.00, 232,  56,  42},
    };
    static const LidarColorLut lut = buildLidarLut(stops);
    return lut;
}

struct CameraBasis {
    Eigen::Vector3d target{0.0, 0.0, 12.0};
    Eigen::Vector3d camDir;
    Eigen::Vector3d right;
    Eigen::Vector3d up;
    double focal = 100.0;
    double originX = 0.0;
    double originY = 0.0;
    double distanceMm = 150.0;

    static CameraBasis make(double azimuthDeg, double elevationDeg, double distanceMm,
                            double panXPx, double panYPx, double w, double h, double targetZMm) {
        CameraBasis b;
        b.target = Eigen::Vector3d(0.0, 0.0, targetZMm);
        const double az = azimuthDeg * kDeg2Rad;
        const double el = elevationDeg * kDeg2Rad;
        b.camDir = Eigen::Vector3d(std::cos(el) * std::cos(az), std::cos(el) * std::sin(az), std::sin(el));
        const Eigen::Vector3d worldUp(0.0, 0.0, 1.0);
        b.right = worldUp.cross(b.camDir);
        if (b.right.norm() < 1e-6) {
            b.right = Eigen::Vector3d(std::sin(az), -std::cos(az), 0.0);
        } else {
            b.right.normalize();
        }
        b.up = b.camDir.cross(b.right).normalized();
        b.focal = std::min(w, h) * 1.15;
        b.originX = w * 0.5 + panXPx;
        b.originY = h * 0.56 + panYPx;
        b.distanceMm = distanceMm;
        return b;
    }

    void project(const Eigen::Vector3d& ptMm, double& outX, double& outY, double& outDepth) const {
        const Eigen::Vector3d rel = ptMm - target;
        const double cx = rel.dot(right);
        const double cy = rel.dot(up);
        const double cz = rel.dot(camDir);
        const double depth = std::max(15.0, distanceMm - cz);
        outX = originX + (cx / depth) * focal;
        outY = originY - (cy / depth) * focal;
        outDepth = depth;
    }
};

} // namespace

Field3DItem::Field3DItem(QQuickItem* parent)
    : QQuickPaintedItem(parent) {
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    setAntialiasing(true);
}

void Field3DItem::setController(QObject* ctrl) {
    auto* typed = qobject_cast<magsense::app::StudioController*>(ctrl);
    if (typed == m_controller) {
        return;
    }
    if (m_controller != nullptr) {
        disconnect(m_controller, &magsense::app::StudioController::uiRefreshTick,
                   this, &Field3DItem::refreshData);
    }
    m_controller = typed;
    if (m_controller != nullptr) {
        connect(m_controller, &magsense::app::StudioController::uiRefreshTick,
                this, &Field3DItem::refreshData);
        refreshData();
    }
    emit controllerChanged();
}

void Field3DItem::setQuantityMode(const QString& mode) {
    if (mode != m_quantityMode &&
        (mode == QLatin1String("mag") || mode == QLatin1String("bx") ||
         mode == QLatin1String("by") || mode == QLatin1String("bz"))) {
        m_quantityMode = mode;
        emit settingsChanged();
        refreshData();
    }
}

void Field3DItem::setColormapName(const QString& name) {
    if (name != m_colormapName &&
        (name == QLatin1String("Turbo") || name == QLatin1String("Inferno") || name == QLatin1String("Viridis"))) {
        m_colormapName = name;
        emit settingsChanged();
        update();
    }
}

void Field3DItem::setShowPointCloud(bool show) {
    if (show != m_showPointCloud) {
        m_showPointCloud = show;
        emit settingsChanged();
        update();
    }
}

void Field3DItem::setShowVectors(bool show) {
    if (show != m_showVectors) {
        m_showVectors = show;
        emit settingsChanged();
        update();
    }
}

void Field3DItem::setShowSensors(bool show) {
    if (show != m_showSensors) {
        m_showSensors = show;
        emit settingsChanged();
        update();
    }
}

void Field3DItem::setShowDipoleModel(bool show) {
    if (show != m_showDipoleModel) {
        m_showDipoleModel = show;
        emit settingsChanged();
        update();
    }
}

void Field3DItem::setVolumeSpanMm(double spanMm) {
    const double clamped = std::clamp(spanMm, 50.0, 360.0);
    if (std::abs(clamped - m_volumeSpanMm) > 1e-4) {
        m_volumeSpanMm = clamped;
        m_zMaxMm = (clamped <= 70.0) ? 38.0 : (clamped * 0.80);
        const double maxDist = (clamped > 70.0) ? std::max(290.0, clamped * 2.5) : 290.0;
        m_distanceMm = std::clamp(clamped * 2.1, 75.0, maxDist);
        m_panXPx = 0.0;
        m_panYPx = 0.0;
        emit settingsChanged();
        emit cameraChanged();
        refreshData();
    }
}

void Field3DItem::setGridNx(int nx) {
    const int clamped = std::clamp(nx, 8, 22);
    if (clamped != m_gridNx) {
        m_gridNx = clamped;
        emit settingsChanged();
        refreshData();
    }
}

void Field3DItem::setGridNz(int nz) {
    const int clamped = std::clamp(nz, 5, 16);
    if (clamped != m_gridNz) {
        m_gridNz = clamped;
        emit settingsChanged();
        refreshData();
    }
}

void Field3DItem::setLogScale(bool enabled) {
    if (enabled != m_logScale) {
        m_logScale = enabled;
        emit settingsChanged();
        update();
    }
}

void Field3DItem::setShowTrail(bool show) {
    if (show != m_showTrail) {
        m_showTrail = show;
        emit settingsChanged();
        update();
    }
}

void Field3DItem::clearTrail() {
    m_tracker.reset();
    m_tracked = {};
    emit telemetryChanged();
    update();
}

void Field3DItem::resetCamera() {
    setViewPreset(QStringLiteral("iso"));
}

void Field3DItem::zoomBy(double deltaMm) {
    setDistanceMm(m_distanceMm + deltaMm);
}

void Field3DItem::setDistanceMm(double distanceMm) {
    const double maxDist = (m_volumeSpanMm > 70.0) ? std::max(290.0, m_volumeSpanMm * 2.5) : 290.0;
    const double clamped = std::clamp(distanceMm, 75.0, maxDist);
    if (std::abs(clamped - m_distanceMm) > 1e-6) {
        m_distanceMm = clamped;
        emit cameraChanged();
        update();
    }
}

void Field3DItem::setViewPreset(const QString& preset) {
    const double maxDist = (m_volumeSpanMm > 70.0) ? std::max(290.0, m_volumeSpanMm * 2.5) : 290.0;
    const double baseDist = std::clamp(m_volumeSpanMm * 2.1, 148.0, maxDist);
    if (preset == QLatin1String("top")) {
        m_azimuthDeg = 0.0; m_elevationDeg = 88.0; m_distanceMm = baseDist;
    } else if (preset == QLatin1String("front")) {
        m_azimuthDeg = 0.0; m_elevationDeg = 6.0; m_distanceMm = baseDist;
    } else if (preset == QLatin1String("side")) {
        m_azimuthDeg = 90.0; m_elevationDeg = 6.0; m_distanceMm = baseDist;
    } else {
        m_azimuthDeg = 42.0; m_elevationDeg = 26.0; m_distanceMm = baseDist;
    }
    m_panXPx = 0.0;
    m_panYPx = 0.0;
    emit cameraChanged();
    update();
}

void Field3DItem::refreshData() {
    if (m_controller == nullptr || !isVisible()) {
        return;
    }

    magsense::core::MagFrame frame;
    if (!m_controller->latestSnapshot(frame) || !m_controller->sourceActive()) {
        m_hasData = false;
        m_lastFit = {};
        m_tracked = {};
        m_lastVol = {};
        emit telemetryChanged();
        update();
        return;
    }

    m_lastFrame = frame;
    m_lastFit = magsense::core::estimate3dDipoleFit(frame.magXyzUt, m_tracker.warmStartPos(), frame.activeMask);
    m_tracked = m_tracker.update(m_lastFit, frame.timestampS);

    auto compMode = magsense::core::FieldComponentMode::Magnitude;
    if (m_quantityMode == QLatin1String("bz")) {
        compMode = magsense::core::FieldComponentMode::Bz;
    } else if (m_quantityMode == QLatin1String("bx") || m_quantityMode == QLatin1String("by")) {
        compMode = magsense::core::FieldComponentMode::Bxy;
    }

    const double halfExt = m_volumeSpanMm * 0.5;
    m_lastVol = magsense::core::reconstructLidarPointCloud3D(
        m_lastFit, frame.magXyzUt, compMode, frame.activeMask,
        m_gridNx, m_gridNz, halfExt, m_zMaxMm);
    m_hasData = true;
    emit telemetryChanged();
    update();
}

Field3DItem::ProjectedPt Field3DItem::projectPoint(const Eigen::Vector3d& ptMm, double w, double h) const {
    const double targetZ = std::max(12.0, m_zMaxMm * 0.34);
    const CameraBasis basis = CameraBasis::make(m_azimuthDeg, m_elevationDeg, m_distanceMm, m_panXPx, m_panYPx, w, h, targetZ);
    ProjectedPt out{};
    basis.project(ptMm, out.x, out.y, out.depth);
    return out;
}

void Field3DItem::drawAxesAndBoard(QPainter& p, double w, double h) const {
    const double ext = m_volumeSpanMm * 0.5;
    const double step = (m_volumeSpanMm > 200.0) ? 50.0 : ((m_volumeSpanMm > 90.0) ? 20.0 : 10.0);

    // Subtle floor reference grid across active volume
    p.setPen(QPen(QColor(30, 41, 59, 155), 0.8));
    for (double g = -ext + step; g <= ext - step + 0.1; g += step) {
        if (std::abs(g) < 1e-3) continue;
        const auto gx0 = projectPoint({g, -ext, 0.0}, w, h);
        const auto gx1 = projectPoint({g,  ext, 0.0}, w, h);
        p.drawLine(QPointF(gx0.x, gx0.y), QPointF(gx1.x, gx1.y));
        const auto gy0 = projectPoint({-ext, g, 0.0}, w, h);
        const auto gy1 = projectPoint({ ext, g, 0.0}, w, h);
        p.drawLine(QPointF(gy0.x, gy0.y), QPointF(gy1.x, gy1.y));
    }

    // Outer volume bounding prism edges
    p.setPen(QPen(QColor(38, 50, 68, 175), 1.0));
    const auto b00 = projectPoint({-ext, -ext, 0.0}, w, h);
    const auto b10 = projectPoint({ ext, -ext, 0.0}, w, h);
    const auto b11 = projectPoint({ ext,  ext, 0.0}, w, h);
    const auto b01 = projectPoint({-ext,  ext, 0.0}, w, h);
    p.drawLine(QPointF(b00.x, b00.y), QPointF(b10.x, b10.y));
    p.drawLine(QPointF(b10.x, b10.y), QPointF(b11.x, b11.y));
    p.drawLine(QPointF(b11.x, b11.y), QPointF(b01.x, b01.y));
    p.drawLine(QPointF(b01.x, b01.y), QPointF(b00.x, b00.y));

    if (m_volumeSpanMm > 70.0) {
        const auto t00 = projectPoint({-ext, -ext, m_zMaxMm}, w, h);
        const auto t10 = projectPoint({ ext, -ext, m_zMaxMm}, w, h);
        const auto t11 = projectPoint({ ext,  ext, m_zMaxMm}, w, h);
        const auto t01 = projectPoint({-ext,  ext, m_zMaxMm}, w, h);
        p.setPen(QPen(QColor(38, 50, 68, 95), 0.8));
        p.drawLine(QPointF(t00.x, t00.y), QPointF(t10.x, t10.y));
        p.drawLine(QPointF(t10.x, t10.y), QPointF(t11.x, t11.y));
        p.drawLine(QPointF(t11.x, t11.y), QPointF(t01.x, t01.y));
        p.drawLine(QPointF(t01.x, t01.y), QPointF(t00.x, t00.y));
        p.drawLine(QPointF(b00.x, b00.y), QPointF(t00.x, t00.y));
        p.drawLine(QPointF(b10.x, b10.y), QPointF(t10.x, t10.y));
        p.drawLine(QPointF(b11.x, b11.y), QPointF(t11.x, t11.y));
        p.drawLine(QPointF(b01.x, b01.y), QPointF(t01.x, t01.y));

        // Inner 60x60mm PCB physical outline at z=0
        p.setPen(QPen(QColor(148, 163, 184, 110), 1.0, Qt::DashLine));
        const auto p00 = projectPoint({-30.0, -30.0, 0.0}, w, h);
        const auto p10 = projectPoint({ 30.0, -30.0, 0.0}, w, h);
        const auto p11 = projectPoint({ 30.0,  30.0, 0.0}, w, h);
        const auto p01 = projectPoint({-30.0,  30.0, 0.0}, w, h);
        p.drawLine(QPointF(p00.x, p00.y), QPointF(p10.x, p10.y));
        p.drawLine(QPointF(p10.x, p10.y), QPointF(p11.x, p11.y));
        p.drawLine(QPointF(p11.x, p11.y), QPointF(p01.x, p01.y));
        p.drawLine(QPointF(p01.x, p01.y), QPointF(p00.x, p00.y));
    }

    p.setPen(QPen(QColor(148, 163, 184, 160), 1.3));
    const auto x1 = projectPoint({-20.0, 0.0, 0.0}, w, h);
    const auto x2 = projectPoint({ 20.0, 0.0, 0.0}, w, h);
    const auto y1 = projectPoint({0.0, -20.0, 0.0}, w, h);
    const auto y2 = projectPoint({0.0,  20.0, 0.0}, w, h);
    p.drawLine(QPointF(x1.x, x1.y), QPointF(x2.x, x2.y));
    p.drawLine(QPointF(y1.x, y1.y), QPointF(y2.x, y2.y));

    // Standard R/G/B +X/+Y/+Z axis triad scaled gently with volume
    const double triadXy = std::max(28.0, ext * 0.72);
    const double triadZ  = std::max(28.0, m_zMaxMm * 0.72);
    const auto o  = projectPoint({0.0, 0.0, 0.0}, w, h);
    const auto ax = projectPoint({triadXy, 0.0, 0.0}, w, h);
    const auto ay = projectPoint({0.0, triadXy, 0.0}, w, h);
    const auto az = projectPoint({0.0, 0.0, triadZ}, w, h);

    p.setFont(instrumentMonoFont(8.5, QFont::Bold));
    p.setPen(QPen(QColor(QStringLiteral("#F43F5E")), 1.6));
    p.drawLine(QPointF(o.x, o.y), QPointF(ax.x, ax.y));
    p.drawText(QPointF(ax.x + 3, ax.y), QStringLiteral("+X"));

    p.setPen(QPen(QColor(QStringLiteral("#10B981")), 1.6));
    p.drawLine(QPointF(o.x, o.y), QPointF(ay.x, ay.y));
    p.drawText(QPointF(ay.x + 3, ay.y), QStringLiteral("+Y"));

    p.setPen(QPen(QColor(QStringLiteral("#00E5FF")), 1.6));
    p.drawLine(QPointF(o.x, o.y), QPointF(az.x, az.y));
    p.drawText(QPointF(az.x + 3, az.y), QStringLiteral("+Z"));
}

void Field3DItem::paint(QPainter* painter) {
    const double w = std::max(64.0, width());
    const double h = std::max(64.0, height());
    painter->fillRect(boundingRect(), QColor(QStringLiteral("#0B0F14")));
    painter->setRenderHint(QPainter::Antialiasing, true);

    drawAxesAndBoard(*painter, w, h);

    if (!m_hasData) {
        painter->setPen(QColor(QStringLiteral("#94A3B8")));
        painter->setFont(instrumentMonoFont(9.5));
        painter->drawText(boundingRect(), Qt::AlignBottom | Qt::AlignHCenter,
                          QStringLiteral("NO ACTIVE STREAM — Connect USB or enable Simulation\n"));
        return;
    }

    // 1. LiDAR-style depth-sorted 3D point cloud (and optional sparse flux vectors)
    if (!m_lastVol.pointsMm.empty() && (m_showPointCloud || m_showVectors)) {
        const double targetZ = std::max(12.0, m_zMaxMm * 0.34);
        const CameraBasis basis = CameraBasis::make(m_azimuthDeg, m_elevationDeg, m_distanceMm, m_panXPx, m_panYPx, w, h, targetZ);
        const std::size_t nPts = m_lastVol.pointsMm.size();
        thread_local std::vector<std::size_t> order;
        thread_local std::vector<ProjectedPt> proj;
        order.resize(nPts);
        std::iota(order.begin(), order.end(), std::size_t{0});
        proj.resize(nPts);
        for (std::size_t i = 0; i < nPts; ++i) {
            basis.project(m_lastVol.pointsMm[i], proj[i].x, proj[i].y, proj[i].depth);
        }
        std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
            return proj[a].depth > proj[b].depth;
        });

        const double span = std::max(1e-3, m_lastVol.maxUt - m_lastVol.minUt);
        const double invSpan = 1.0 / span;
        const double logKnee = std::max(2.5, span * 0.06);
        const double logDenom = std::max(1e-6, std::asinh(span / logKnee));
        const auto& lut = lidarColorLut(m_colormapName);
        const double cullFrac = m_logScale ? 0.03 : ((m_volumeSpanMm > 70.0) ? 0.04 : 0.07);
        const double depthScale = std::max(140.0, m_distanceMm * 0.92);

        if (m_showPointCloud) {
            painter->setPen(Qt::NoPen);
            for (std::size_t idx : order) {
                const double rawDiff = std::max(0.0, m_lastVol.scalarsUt[idx] - m_lastVol.minUt);
                const double frac = m_logScale
                    ? std::clamp(std::asinh(rawDiff / logKnee) / logDenom, 0.0, 1.0)
                    : std::clamp(rawDiff * invSpan, 0.0, 1.0);
                if (m_lastFit.fitValid && frac < cullFrac) {
                    continue;
                }
                const int lutIdx = std::clamp(static_cast<int>(frac * 255.0 + 0.5), 0, 255);
                const double radiusPx = 1.4 + 2.5 * frac * (depthScale / std::max(60.0, proj[idx].depth));
                painter->setBrush(lut.pointColors[static_cast<std::size_t>(lutIdx)]);
                painter->drawEllipse(QPointF(proj[idx].x, proj[idx].y), radiusPx, radiusPx);
            }
        }

        if (m_showVectors) {
            const double vMax = std::max(50.0, m_lastVol.maxUt);
            const double invVMax = 1.0 / vMax;
            const double vecBaseMm = std::max(3.5, m_volumeSpanMm * 0.055);
            const double vecGainMm = std::max(5.5, m_volumeSpanMm * 0.09);
            const int qMode = (m_quantityMode == QLatin1String("bx")) ? 1
                            : (m_quantityMode == QLatin1String("by")) ? 2
                            : (m_quantityMode == QLatin1String("bz")) ? 3 : 0;
            for (std::size_t k = 0; k < order.size(); k += 5) {
                const std::size_t idx = order[k];
                const double rawDiff = std::max(0.0, m_lastVol.scalarsUt[idx] - m_lastVol.minUt);
                const double frac = m_logScale
                    ? std::clamp(std::asinh(rawDiff / logKnee) / logDenom, 0.0, 1.0)
                    : std::clamp(rawDiff * invSpan, 0.0, 1.0);
                Eigen::Vector3d v = m_lastVol.vectorsUt[idx];
                if (qMode == 1) v = Eigen::Vector3d(v.x(), 0.0, 0.0);
                else if (qMode == 2) v = Eigen::Vector3d(0.0, v.y(), 0.0);
                else if (qMode == 3) v = Eigen::Vector3d(0.0, 0.0, v.z());
                const double vn = std::max(v.norm(), 1e-6);
                const double lenMm = vecBaseMm + vecGainMm * std::clamp(vn * invVMax, 0.0, 1.0);
                double tx = 0.0;
                double ty = 0.0;
                double td = 0.0;
                basis.project(m_lastVol.pointsMm[idx] + (v / vn) * lenMm, tx, ty, td);
                const int lutIdx = std::clamp(static_cast<int>(frac * 255.0 + 0.5), 0, 255);
                painter->setPen(lut.vectorPens[static_cast<std::size_t>(lutIdx)]);
                painter->drawLine(QPointF(proj[idx].x, proj[idx].y), QPointF(tx, ty));
            }
        }
    }

    // 2. Direct measured 5-sensor nodes and vectors on z=0
    if (m_showSensors) {
        double maxNorm = 40.0;
        for (std::size_t i = 0; i < 5; ++i) {
            if ((m_lastFrame.activeMask & (1u << i)) != 0u) {
                const auto& m = m_lastFrame.magXyzUt[i];
                maxNorm = std::max(maxNorm, static_cast<double>(std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2])));
            }
        }
        const double scaleMm = std::max(13.0, m_volumeSpanMm * 0.16) / maxNorm;
        const bool compact = (m_volumeSpanMm > 110.0);
        painter->setFont(instrumentMonoFont(compact ? 7.5 : 8.5, QFont::Bold));

        for (std::size_t i = 0; i < 5; ++i) {
            const bool active = ((m_lastFrame.activeMask & (1u << i)) != 0u);
            const Eigen::Vector3d pos(magsense::core::kSensorPositionsMm[i][0],
                                      magsense::core::kSensorPositionsMm[i][1], 0.0);
            const auto p0 = projectPoint(pos, w, h);
            if (!active) {
                painter->setPen(QPen(QColor(QStringLiteral("#E05A5A")), 1.8));
                painter->drawLine(QPointF(p0.x - 4.0, p0.y - 4.0), QPointF(p0.x + 4.0, p0.y + 4.0));
                painter->drawLine(QPointF(p0.x + 4.0, p0.y - 4.0), QPointF(p0.x - 4.0, p0.y + 4.0));
                painter->drawText(QPointF(p0.x + 7.0, p0.y + 3.0), QStringLiteral("S%1 OFF").arg(i));
                continue;
            }
            const auto& m = m_lastFrame.magXyzUt[i];
            Eigen::Vector3d vec(m[0], m[1], m[2]);
            if (m_quantityMode == QLatin1String("bx")) vec = Eigen::Vector3d(m[0], 0.0, 0.0);
            else if (m_quantityMode == QLatin1String("by")) vec = Eigen::Vector3d(0.0, m[1], 0.0);
            else if (m_quantityMode == QLatin1String("bz")) vec = Eigen::Vector3d(0.0, 0.0, m[2]);

            const auto p1 = projectPoint(pos + vec * scaleMm, w, h);
            painter->setPen(QPen(QColor(228, 232, 238, 230), 1.8));
            painter->drawLine(QPointF(p0.x, p0.y), QPointF(p1.x, p1.y));
            painter->setBrush(QColor(QStringLiteral("#E4E6E8")));
            painter->drawEllipse(QPointF(p0.x, p0.y), compact ? 2.8 : 4.0, compact ? 2.8 : 4.0);
            if (!compact || i == 0) {
                painter->drawText(QPointF(p0.x + 7.0, p0.y + 3.0),
                                  QStringLiteral("S%1 %2").arg(i).arg(vec.norm(), 0, 'f', 1));
            }
        }
    }

    // 3. Real-time Kalman 3D motion trail, velocity vector & uncertainty whiskers
    if (m_showTrail && m_tracked.trailMm.size() >= 2) {
        const std::size_t nTrail = m_tracked.trailMm.size();
        for (std::size_t i = 1; i < nTrail; ++i) {
            const auto a = projectPoint(m_tracked.trailMm[i - 1], w, h);
            const auto b = projectPoint(m_tracked.trailMm[i], w, h);
            const int alpha = static_cast<int>(45 + (190 * i) / std::max<std::size_t>(1, nTrail - 1));
            painter->setPen(QPen(QColor(245, 158, 11, alpha), 1.8));
            painter->drawLine(QPointF(a.x, a.y), QPointF(b.x, b.y));
        }
    }

    // 4. Tracked dipole focal marker + covariance crosshair
    if (m_showDipoleModel && (m_tracked.locked || m_lastFit.fitValid)) {
        const Eigen::Vector3d dispPos = m_tracked.locked ? m_tracked.posMm : m_lastFit.posMm;
        const Eigen::Vector3d sig = m_tracked.locked ? m_tracked.sigmaPosMm : m_lastFit.sigmaPosMm;
        const auto dp = projectPoint(dispPos, w, h);
        const auto drop = projectPoint({dispPos.x(), dispPos.y(), 0.0}, w, h);
        painter->setPen(QPen(QColor(245, 192, 82, 130), 1.0, Qt::DashLine));
        painter->drawLine(QPointF(dp.x, dp.y), QPointF(drop.x, drop.y));

        // 1-sigma 3D uncertainty whiskers (clipped to readable mm)
        const double sx = std::clamp(sig.x(), 1.5, 45.0);
        const double sy = std::clamp(sig.y(), 1.5, 45.0);
        const double sz = std::clamp(sig.z(), 1.5, 60.0);
        const auto sx0 = projectPoint(dispPos - Eigen::Vector3d(sx, 0, 0), w, h);
        const auto sx1 = projectPoint(dispPos + Eigen::Vector3d(sx, 0, 0), w, h);
        const auto sy0 = projectPoint(dispPos - Eigen::Vector3d(0, sy, 0), w, h);
        const auto sy1 = projectPoint(dispPos + Eigen::Vector3d(0, sy, 0), w, h);
        const auto sz0 = projectPoint(dispPos - Eigen::Vector3d(0, 0, sz), w, h);
        const auto sz1 = projectPoint(dispPos + Eigen::Vector3d(0, 0, sz), w, h);
        painter->setPen(QPen(QColor(245, 192, 82, 145), 1.1));
        painter->drawLine(QPointF(sx0.x, sx0.y), QPointF(sx1.x, sx1.y));
        painter->drawLine(QPointF(sy0.x, sy0.y), QPointF(sy1.x, sy1.y));
        painter->drawLine(QPointF(sz0.x, sz0.y), QPointF(sz1.x, sz1.y));

        if (m_tracked.locked && m_tracked.speedMmPerS > 4.0) {
            const Eigen::Vector3d vTip = dispPos + m_tracked.velMmPerS * 0.25;
            const auto vp = projectPoint(vTip, w, h);
            painter->setPen(QPen(QColor(56, 189, 248, 220), 2.0));
            painter->drawLine(QPointF(dp.x, dp.y), QPointF(vp.x, vp.y));
        }

        painter->setPen(QPen(QColor(QStringLiteral("#F59E0B")), 1.8));
        painter->setBrush(QColor(245, 158, 11, 70));
        painter->drawEllipse(QPointF(dp.x, dp.y), 6.5, 6.5);
        painter->setFont(instrumentMonoFont(8.5, QFont::Bold));
        painter->drawText(QPointF(dp.x + 10.0, dp.y + 3.0),
                          QStringLiteral("TRACK (%1,%2,%3) R2=%4")
                              .arg(dispPos.x(), 0, 'f', 0)
                              .arg(dispPos.y(), 0, 'f', 0)
                              .arg(dispPos.z(), 0, 'f', 0)
                              .arg(m_lastFit.r2, 0, 'f', 2));
    }
}

void Field3DItem::mousePressEvent(QMouseEvent* event) {
    m_dragBtn = event->button();
    m_lastMousePos = event->position();
    event->accept();
}

void Field3DItem::mouseMoveEvent(QMouseEvent* event) {
    if (m_dragBtn == Qt::NoButton) {
        return;
    }
    const QPointF cur = event->position();
    const double dx = cur.x() - m_lastMousePos.x();
    const double dy = cur.y() - m_lastMousePos.y();
    m_lastMousePos = cur;

    const bool panMode = (m_dragBtn == Qt::RightButton) ||
                         ((event->modifiers() & Qt::ShiftModifier) != 0);
    if (panMode) {
        m_panXPx += dx;
        m_panYPx += dy;
    } else if (m_dragBtn == Qt::LeftButton) {
        m_azimuthDeg = std::fmod(m_azimuthDeg - dx * 0.45 + 360.0, 360.0);
        m_elevationDeg = std::clamp(m_elevationDeg + dy * 0.45, -85.0, 89.0);
    }
    emit cameraChanged();
    update();
    event->accept();
}

void Field3DItem::mouseReleaseEvent(QMouseEvent* event) {
    m_dragBtn = Qt::NoButton;
    event->accept();
}

void Field3DItem::mouseDoubleClickEvent(QMouseEvent* event) {
    resetCamera();
    event->accept();
}

void Field3DItem::mouseUngrabEvent() {
    m_dragBtn = Qt::NoButton;
}

void Field3DItem::wheelEvent(QWheelEvent* event) {
    const double delta = event->angleDelta().y() / 120.0;
    const double step = std::max(10.0, m_distanceMm * 0.12);
    setDistanceMm(m_distanceMm - delta * step);
    event->accept();
}

void Field3DItem::itemChange(ItemChange change, const ItemChangeData& value) {
    if (change == ItemVisibleHasChanged && value.boolValue) {
        refreshData();
    }
    QQuickPaintedItem::itemChange(change, value);
}

} // namespace magsense::visualization
