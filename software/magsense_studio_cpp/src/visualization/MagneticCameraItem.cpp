#include "visualization/MagneticCameraItem.hpp"

#include <QFont>
#include <QLineF>
#include <QMouseEvent>
#include <QPen>
#include <QWheelEvent>
#include <algorithm>
#include <array>
#include <cmath>

namespace magsense::visualization {

namespace {

struct RgbStop {
    double pos;
    int r;
    int g;
    int b;
};

QRgb evalPalette(const RgbStop* stops, int count, double t) {
    const double u = std::clamp(t, 0.0, 1.0);
    for (int i = 0; i < count - 1; ++i) {
        if (u <= stops[i + 1].pos) {
            const double span = std::max(1e-6, stops[i + 1].pos - stops[i].pos);
            const double f = (u - stops[i].pos) / span;
            const int r = static_cast<int>(stops[i].r + f * (stops[i + 1].r - stops[i].r));
            const int g = static_cast<int>(stops[i].g + f * (stops[i + 1].g - stops[i].g));
            const int b = static_cast<int>(stops[i].b + f * (stops[i + 1].b - stops[i].b));
            return qRgb(r, g, b);
        }
    }
    const auto& last = stops[count - 1];
    return qRgb(last.r, last.g, last.b);
}

template <std::size_t N>
std::array<QRgb, 256> buildPaletteLut(const RgbStop (&stops)[N]) {
    std::array<QRgb, 256> lut{};
    for (int i = 0; i < 256; ++i) {
        lut[static_cast<std::size_t>(i)] = evalPalette(stops, static_cast<int>(N), static_cast<double>(i) / 255.0);
    }
    return lut;
}

const std::array<QRgb, 256>& colormapLut(const QString& name) {
    if (name == QLatin1String("Turbo")) {
        static constexpr RgbStop stops[] = {
            {0.00,  48,  18,  59},
            {0.20,  62, 130, 240},
            {0.42,  40, 210, 175},
            {0.64, 210, 232,  55},
            {0.84, 248, 125,  32},
            {1.00, 180,  22,  18},
        };
        static const auto lut = buildPaletteLut(stops);
        return lut;
    }
    if (name == QLatin1String("Viridis")) {
        static constexpr RgbStop stops[] = {
            {0.00,  68,   1,  84},
            {0.25,  59,  82, 139},
            {0.50,  33, 145, 140},
            {0.75,  94, 201,  98},
            {1.00, 253, 231,  37},
        };
        static const auto lut = buildPaletteLut(stops);
        return lut;
    }
    if (name == QLatin1String("WhiteHot")) {
        static constexpr RgbStop stops[] = {
            {0.00,  16,  16,  18},
            {0.50, 128, 130, 134},
            {1.00, 248, 248, 250},
        };
        static const auto lut = buildPaletteLut(stops);
        return lut;
    }
    if (name == QLatin1String("CoolWarm")) {
        // Scientific diverging North/South polarity LUT: South (-B) Blue -> Zero Neutral -> North (+B) Red
        static constexpr RgbStop stops[] = {
            {0.00,  36, 102, 212},
            {0.25,  72, 148, 224},
            {0.50, 214, 218, 224},
            {0.75, 226, 112,  82},
            {1.00, 204,  38,  38},
        };
        static const auto lut = buildPaletteLut(stops);
        return lut;
    }
    // Standard FLIR Ironbow / Inferno thermal gradient
    static constexpr RgbStop stops[] = {
        {0.00,   8,   6,  20},
        {0.24,  76,  18, 108},
        {0.50, 172,  52,  90},
        {0.76, 238, 132,  42},
        {1.00, 252, 246, 172},
    };
    static const auto lut = buildPaletteLut(stops);
    return lut;
}

struct GridSampleNode {
    double gx = 0.0;
    double gy = 0.0;
    std::array<double, magsense::core::kSensorCount> weights{};
};

const std::array<GridSampleNode, 25>& vectorGridNodes() {
    static const std::array<GridSampleNode, 25> nodes = []() {
        std::array<GridSampleNode, 25> out{};
        std::size_t idx = 0;
        for (int gx = -20; gx <= 20; gx += 10) {
            for (int gy = -20; gy <= 20; gy += 10) {
                GridSampleNode node{};
                node.gx = static_cast<double>(gx);
                node.gy = static_cast<double>(gy);
                for (std::size_t i = 0; i < magsense::core::kSensorCount; ++i) {
                    const double dx = node.gx - static_cast<double>(magsense::core::kSensorPositionsMm[i][0]);
                    const double dy = node.gy - static_cast<double>(magsense::core::kSensorPositionsMm[i][1]);
                    node.weights[i] = 1.0 / (dx * dx + dy * dy + 25.0);
                }
                out[idx++] = node;
            }
        }
        return out;
    }();
    return nodes;
}

QPointF edgeCross(double x0, double y0, double v0, double x1, double y1, double v1, float level) {
    const double dv = v1 - v0;
    const double t = (std::abs(dv) > 1e-6) ? std::clamp((level - v0) / dv, 0.0, 1.0) : 0.5;
    return QPointF(x0 + t * (x1 - x0), y0 + t * (y1 - y0));
}

} // namespace

MagneticCameraItem::MagneticCameraItem(QQuickItem* parent)
    : QQuickPaintedItem(parent) {
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    setAntialiasing(true);
}

void MagneticCameraItem::setController(QObject* ctrl) {
    auto* typed = qobject_cast<magsense::app::StudioController*>(ctrl);
    if (typed == m_controller) {
        return;
    }
    if (m_controller != nullptr) {
        disconnect(m_controller, &magsense::app::StudioController::uiRefreshTick,
                   this, &MagneticCameraItem::refreshData);
    }
    m_controller = typed;
    if (m_controller != nullptr) {
        connect(m_controller, &magsense::app::StudioController::uiRefreshTick,
                this, &MagneticCameraItem::refreshData);
        refreshData();
    }
    emit controllerChanged();
}

void MagneticCameraItem::setQuantityMode(const QString& mode) {
    if (mode != m_quantityMode &&
        (mode == QLatin1String("mag") || mode == QLatin1String("bx") ||
         mode == QLatin1String("by") || mode == QLatin1String("bz"))) {
        m_quantityMode = mode;
        emit settingsChanged();
        refreshData();
    }
}

void MagneticCameraItem::setColormapName(const QString& name) {
    if (name != m_colormapName &&
        (name == QLatin1String("Inferno") || name == QLatin1String("Turbo") ||
         name == QLatin1String("Viridis") || name == QLatin1String("WhiteHot") ||
         name == QLatin1String("CoolWarm"))) {
        m_colormapName = name;
        emit settingsChanged();
        refreshData();
    }
}

void MagneticCameraItem::setInterpMode(const QString& mode) {
    if (mode != m_interpMode &&
        (mode == QLatin1String("Hybrid") || mode == QLatin1String("RBF") ||
         mode == QLatin1String("Bicubic"))) {
        m_interpMode = mode;
        emit settingsChanged();
        refreshData();
    }
}

void MagneticCameraItem::setSymmetricZero(bool sym) {
    if (sym != m_symmetricZero) {
        m_symmetricZero = sym;
        emit settingsChanged();
        refreshData();
    }
}

void MagneticCameraItem::setShowContours(bool show) {
    if (show != m_showContours) {
        m_showContours = show;
        emit settingsChanged();
        update();
    }
}

void MagneticCameraItem::setShowSensors(bool show) {
    if (show != m_showSensors) {
        m_showSensors = show;
        emit settingsChanged();
        update();
    }
}

void MagneticCameraItem::setShowHull(bool show) {
    if (show != m_showHull) {
        m_showHull = show;
        emit settingsChanged();
        update();
    }
}

void MagneticCameraItem::setShowVectors(bool show) {
    if (show != m_showVectors) {
        m_showVectors = show;
        emit settingsChanged();
        refreshData();
    }
}

void MagneticCameraItem::setFovHalfExtentMm(double halfExtentMm) {
    const double clamped = std::clamp(halfExtentMm, 15.0, 220.0);
    if (std::abs(clamped - m_fovHalfExtentMm) > 1e-4) {
        m_fovHalfExtentMm = clamped;
        emit settingsChanged();
        refreshData();
    }
}

void MagneticCameraItem::setLogScale(bool enabled) {
    if (enabled != m_logScale) {
        m_logScale = enabled;
        emit settingsChanged();
        refreshData();
    }
}

void MagneticCameraItem::setShowDipoleOverlay(bool show) {
    if (show != m_showDipoleOverlay) {
        m_showDipoleOverlay = show;
        emit settingsChanged();
        update();
    }
}

void MagneticCameraItem::resetView() {
    m_fovHalfExtentMm = 30.0;
    m_viewCenterXMm = 0.0;
    m_viewCenterYMm = 0.0;
    emit settingsChanged();
    refreshData();
}

void MagneticCameraItem::zoomBy(double factor) {
    setFovHalfExtentMm(m_fovHalfExtentMm * factor);
}

void MagneticCameraItem::setProbeMm(double xMm, double yMm) {
    m_probeXMm = std::clamp(xMm, m_viewCenterXMm - m_fovHalfExtentMm, m_viewCenterXMm + m_fovHalfExtentMm);
    m_probeYMm = std::clamp(yMm, m_viewCenterYMm - m_fovHalfExtentMm, m_viewCenterYMm + m_fovHalfExtentMm);
    m_probeMovedByUser = true;
    if (m_hasData) {
        const auto p = magsense::core::samplePointProbe(
            m_lastHeatmap.surface,
            static_cast<float>(m_probeXMm),
            static_cast<float>(m_probeYMm),
            static_cast<float>(m_fovHalfExtentMm),
            static_cast<float>(m_viewCenterXMm),
            static_cast<float>(m_viewCenterYMm));
        m_probeValueUt = p.valueUt;
        m_probeGradUtMm = p.gradUtMm;
        m_probeProvenance = QString::fromLatin1(magsense::core::provenanceLabel(p.provenance));
        m_probeConfidencePct = p.confidencePct;
        emit telemetryChanged();
        emit telemetryUpdatedOnly();
    }
    update();
}

QRgb MagneticCameraItem::mapScalarColor(double norm) const {
    const auto& lut = colormapLut(m_colormapName);
    const double u = (norm >= 0.0) ? ((norm <= 1.0) ? norm : 1.0) : 0.0;
    const int idx = std::clamp(static_cast<int>(u * 255.0 + 0.5), 0, 255);
    return lut[static_cast<std::size_t>(idx)];
}

void MagneticCameraItem::refreshData() {
    if (m_controller == nullptr || !isVisible()) {
        return;
    }

    magsense::core::MagFrame frame;
    if (!m_controller->latestSnapshot(frame) || !m_controller->sourceActive()) {
        m_hasData = false;
        m_lutMinUt = 0.0;
        m_lutMaxUt = 1.0;
        m_gradMagUtMm = 0.0;
        m_peakUt = 0.0;
        emit telemetryChanged();
        update();
        return;
    }

    int qIdx = 0;
    if (m_quantityMode == QLatin1String("bx")) qIdx = 1;
    else if (m_quantityMode == QLatin1String("by")) qIdx = 2;
    else if (m_quantityMode == QLatin1String("bz")) qIdx = 3;

    auto iMode = magsense::core::CameraInterpMode::PhysicsRbfHybrid;
    if (m_interpMode == QLatin1String("RBF")) iMode = magsense::core::CameraInterpMode::MultiquadricRbf;
    else if (m_interpMode == QLatin1String("Bicubic")) iMode = magsense::core::CameraInterpMode::BicubicLegacy;

    std::optional<magsense::core::DipoleFitResult> fitOpt;
    if (iMode == magsense::core::CameraInterpMode::PhysicsRbfHybrid) {
        m_lastFit = magsense::core::estimate3dDipoleFit(frame.magXyzUt, std::nullopt, frame.activeMask);
        fitOpt = m_lastFit;
    } else {
        m_lastFit = {};
    }

    // 96x96 smooth thermal-style surface across zoomable FOV
    m_lastHeatmap = magsense::core::reconstructCameraHeatmap2D(
        frame.magXyzUt, qIdx, frame.activeMask, iMode, 96,
        static_cast<float>(m_fovHalfExtentMm),
        static_cast<float>(m_viewCenterXMm),
        static_cast<float>(m_viewCenterYMm),
        fitOpt);

    const bool wideView = (m_fovHalfExtentMm > 32.0) || (std::hypot(m_viewCenterXMm, m_viewCenterYMm) > 2.0);
    if (m_showVectors && wideView) {
        m_lastVectorField = magsense::core::reconstructCameraVectorField2D(
            frame.magXyzUt, frame.activeMask, iMode, 40,
            static_cast<float>(m_fovHalfExtentMm),
            static_cast<float>(m_viewCenterXMm),
            static_cast<float>(m_viewCenterYMm),
            fitOpt);
        m_hasVectorField = true;
    } else {
        m_hasVectorField = false;
    }

    m_lastFrame = frame;
    m_hasData = true;

    double vmin = m_lastHeatmap.stats.surfaceMinUt;
    double vmax = m_lastHeatmap.stats.surfaceMaxUt;
    const bool symMode = m_symmetricZero || (m_colormapName == QLatin1String("CoolWarm"));
    if (symMode) {
        const double absMax = std::max({std::abs(vmin), std::abs(vmax), 5.0});
        vmin = -absMax;
        vmax = absMax;
    } else if (m_quantityMode == QLatin1String("mag")) {
        vmin = std::max(0.0, vmin);
    }
    if ((vmax - vmin) < 1e-3) {
        vmax = vmin + 1.0;
    }
    m_lutMinUt = vmin;
    m_lutMaxUt = vmax;
    m_gradMagUtMm = m_lastHeatmap.stats.gradMagUtMm;
    m_peakUt = m_lastHeatmap.stats.maxUt;

    const int rows = m_lastHeatmap.rows;
    const int cols = m_lastHeatmap.cols;
    if (m_heatmapImage.size() != QSize(cols, rows)) {
        m_heatmapImage = QImage(cols, rows, QImage::Format_RGB32);
    }
    const auto& lut = colormapLut(m_colormapName);
    const bool isMag = (qIdx == 0);
    const double span = vmax - vmin;
    const double invSpan = 1.0 / span;
    const double symKnee = std::max(2.5, vmax * 0.08);
    const double symDenom = std::max(1e-6, std::asinh(vmax / symKnee));
    const double linKnee = std::max(2.5, span * 0.07);
    const double linDenom = std::max(1e-6, std::asinh(span / linKnee));

    for (int r = 0; r < rows; ++r) {
        QRgb* line = reinterpret_cast<QRgb*>(m_heatmapImage.scanLine(r));
        for (int c = 0; c < cols; ++c) {
            double val = m_lastHeatmap.surface(r, c);
            if (isMag && val < 0.0) {
                val = 0.0;
            }
            double norm = 0.0;
            if (m_logScale) {
                if (symMode) {
                    norm = 0.5 + 0.5 * (std::asinh(val / symKnee) / symDenom);
                } else {
                    norm = std::asinh(std::max(0.0, val - vmin) / linKnee) / linDenom;
                }
            } else {
                norm = (val - vmin) * invSpan;
            }
            const double u = (norm >= 0.0) ? ((norm <= 1.0) ? norm : 1.0) : 0.0;
            const int idx = std::clamp(static_cast<int>(u * 255.0 + 0.5), 0, 255);
            line[c] = lut[static_cast<std::size_t>(idx)];
        }
    }

    const auto probe = magsense::core::samplePointProbe(
        m_lastHeatmap.surface,
        static_cast<float>(m_probeXMm),
        static_cast<float>(m_probeYMm),
        static_cast<float>(m_fovHalfExtentMm),
        static_cast<float>(m_viewCenterXMm),
        static_cast<float>(m_viewCenterYMm));
    m_probeValueUt = probe.valueUt;
    m_probeGradUtMm = probe.gradUtMm;
    m_probeProvenance = QString::fromLatin1(magsense::core::provenanceLabel(probe.provenance));
    m_probeConfidencePct = probe.confidencePct;

    emit telemetryChanged();
    emit telemetryUpdatedOnly();
    update();
}

QRectF MagneticCameraItem::fieldPlotRect() const {
    const double padL = 28.0;
    const double padR = 12.0;
    const double padT = 12.0;
    const double padB = 22.0;
    const double availW = std::max(40.0, width() - padL - padR);
    const double availH = std::max(40.0, height() - padT - padB);
    const double side = std::min(availW, availH);
    const double x0 = padL + (availW - side) * 0.5;
    const double y0 = padT + (availH - side) * 0.5;
    return QRectF(x0, y0, side, side);
}

QPointF MagneticCameraItem::mmToPx(double xMm, double yMm, const QRectF& plotRect) const {
    const double span = 2.0 * std::max(5.0, m_fovHalfExtentMm);
    const double u = (xMm - (m_viewCenterXMm - m_fovHalfExtentMm)) / span;
    const double v = ((m_viewCenterYMm + m_fovHalfExtentMm) - yMm) / span;
    return QPointF(plotRect.left() + u * plotRect.width(),
                   plotRect.top() + v * plotRect.height());
}

void MagneticCameraItem::paint(QPainter* painter) {
    painter->fillRect(boundingRect(), QColor(QStringLiteral("#0B0B0C")));
    const QRectF rect = fieldPlotRect();

    if (!m_hasData || m_heatmapImage.isNull()) {
        painter->setPen(QColor(QStringLiteral("#2A2D32")));
        painter->setBrush(QColor(QStringLiteral("#121315")));
        painter->drawRect(rect);
        painter->setPen(QColor(QStringLiteral("#858A91")));
        painter->setFont(QFont(QStringLiteral("Consolas"), 10));
        painter->drawText(rect, Qt::AlignCenter,
                          QStringLiteral("[NO STREAM]\nconnect usb or start sim for 2d field camera"));
        return;
    }

    painter->save();
    painter->setClipRect(rect);

    // 1. Clean artifact-free interpolated thermal heatmap image
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter->drawImage(rect, m_heatmapImage);

    // PCB 60x60mm reference footprint when zoomed out so physical array size stays clear
    const bool wideView = (m_fovHalfExtentMm > 32.0) || (std::hypot(m_viewCenterXMm, m_viewCenterYMm) > 2.0);
    if (wideView) {
        const QPointF pTL = mmToPx(-30.0,  30.0, rect);
        const QPointF pBR = mmToPx( 30.0, -30.0, rect);
        painter->setPen(QPen(QColor(180, 192, 210, 110), 1.0, Qt::DashLine));
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(QRectF(pTL, pBR));
    }

    // 2. Smooth Marching Squares iso-contours (no stair-step stubs)
    if (m_showContours && m_lastHeatmap.rows > 4) {
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(QPen(QColor(255, 255, 255, 72), 1.0));
        const int rows = m_lastHeatmap.rows;
        const int cols = m_lastHeatmap.cols;
        const int stride = 2; // smooth every 2 cells for clean curves
        const double cellW = rect.width() / std::max(1, cols - 1);
        const double cellH = rect.height() / std::max(1, rows - 1);
        const double span = m_lutMaxUt - m_lutMinUt;

        for (int lvl = 1; lvl <= 4; ++lvl) {
            const float thresh = static_cast<float>(m_lutMinUt + (span * lvl) / 5.0);
            for (int r = 0; r < rows - stride; r += stride) {
                for (int c = 0; c < cols - stride; c += stride) {
                    const float v00 = m_lastHeatmap.surface(r, c);
                    const float v10 = m_lastHeatmap.surface(r, c + stride);
                    const float v11 = m_lastHeatmap.surface(r + stride, c + stride);
                    const float v01 = m_lastHeatmap.surface(r + stride, c);
                    const int mask = ((v00 >= thresh) ? 1 : 0) |
                                     ((v10 >= thresh) ? 2 : 0) |
                                     ((v11 >= thresh) ? 4 : 0) |
                                     ((v01 >= thresh) ? 8 : 0);
                    if (mask == 0 || mask == 15) {
                        continue;
                    }
                    const double xL = rect.left() + c * cellW;
                    const double xR = rect.left() + (c + stride) * cellW;
                    const double yT = rect.top() + r * cellH;
                    const double yB = rect.top() + (r + stride) * cellH;
                    std::array<QPointF, 4> pts;
                    int cnt = 0;
                    if (((mask & 1) != 0) != ((mask & 2) != 0)) pts[cnt++] = edgeCross(xL, yT, v00, xR, yT, v10, thresh);
                    if (((mask & 2) != 0) != ((mask & 4) != 0)) pts[cnt++] = edgeCross(xR, yT, v10, xR, yB, v11, thresh);
                    if (((mask & 4) != 0) != ((mask & 8) != 0)) pts[cnt++] = edgeCross(xR, yB, v11, xL, yB, v01, thresh);
                    if (((mask & 8) != 0) != ((mask & 1) != 0)) pts[cnt++] = edgeCross(xL, yB, v01, xL, yT, v00, thresh);
                    if (cnt >= 2) {
                        painter->drawLine(pts[0], pts[1]);
                    }
                    if (cnt == 4) {
                        painter->drawLine(pts[2], pts[3]);
                    }
                }
            }
        }
    }

    // Optional sensor support convex hull (off by default to keep thermal view clean)
    if (m_showHull) {
        QPolygonF hull;
        hull << mmToPx(  0.0, +20.0, rect)
             << mmToPx(+20.0,   0.0, rect)
             << mmToPx(  0.0, -20.0, rect)
             << mmToPx(-20.0,   0.0, rect);
        painter->setPen(QPen(QColor(220, 224, 230, 110), 1.0, Qt::DashLine));
        painter->setBrush(Qt::NoBrush);
        painter->drawPolygon(hull);
    }

    // 3. In-plane (Bx, By) direction vector field overlay (scales cleanly with zoom)
    if (m_showVectors) {
        if (m_hasVectorField && m_lastVectorField.rows > 4) {
            std::array<QLineF, 36> lines;
            std::array<QPointF, 36> tips;
            int vecCount = 0;
            double maxBxy = 8.0;
            const double stepMm = m_fovHalfExtentMm * 0.36;
            struct SampleV { double gx; double gy; double vx; double vy; double mag; };
            std::array<SampleV, 25> samples{};
            int sCnt = 0;
            for (int ix = -2; ix <= 2; ++ix) {
                for (int iy = -2; iy <= 2; ++iy) {
                    const double gx = m_viewCenterXMm + ix * stepMm;
                    const double gy = m_viewCenterYMm + iy * stepMm;
                    const auto vp = magsense::core::sampleVectorProbe(
                        m_lastVectorField,
                        static_cast<float>(gx),
                        static_cast<float>(gy),
                        static_cast<float>(m_fovHalfExtentMm),
                        static_cast<float>(m_viewCenterXMm),
                        static_cast<float>(m_viewCenterYMm));
                    const double magXy = std::hypot(vp.bxUt, vp.byUt);
                    maxBxy = std::max(maxBxy, magXy);
                    samples[static_cast<std::size_t>(sCnt++)] = {gx, gy, vp.bxUt, vp.byUt, magXy};
                }
            }
            const double invMaxBxy = 1.0 / maxBxy;
            const double arrowMaxMm = m_fovHalfExtentMm * 0.21;
            const double arrowMinMm = m_fovHalfExtentMm * 0.065;
            for (int k = 0; k < sCnt; ++k) {
                const auto& sv = samples[static_cast<std::size_t>(k)];
                if (sv.mag < 0.35) continue;
                const double lenMm = arrowMinMm + (arrowMaxMm - arrowMinMm) * std::clamp(sv.mag * invMaxBxy, 0.0, 1.0);
                const QPointF p0 = mmToPx(sv.gx, sv.gy, rect);
                const QPointF p1 = mmToPx(sv.gx + (sv.vx / sv.mag) * lenMm,
                                          sv.gy + (sv.vy / sv.mag) * lenMm, rect);
                lines[static_cast<std::size_t>(vecCount)] = QLineF(p0, p1);
                tips[static_cast<std::size_t>(vecCount)] = p1;
                ++vecCount;
            }
            if (vecCount > 0) {
                painter->setRenderHint(QPainter::Antialiasing, true);
                painter->setPen(QPen(QColor(240, 244, 248, 170), 1.15));
                painter->drawLines(lines.data(), vecCount);
                painter->setBrush(QColor(240, 244, 248, 220));
                painter->setPen(Qt::NoPen);
                for (int k = 0; k < vecCount; ++k) {
                    painter->drawEllipse(tips[static_cast<std::size_t>(k)], 1.8, 1.8);
                }
            }
        } else {
            double maxBxy = 12.0;
            for (std::size_t i = 0; i < magsense::core::kSensorCount; ++i) {
                if ((m_lastFrame.activeMask & (1u << i)) != 0u) {
                    maxBxy = std::max(maxBxy, static_cast<double>(std::hypot(m_lastFrame.magXyzUt[i][0], m_lastFrame.magXyzUt[i][1])));
                }
            }
            const auto& nodes = vectorGridNodes();
            std::array<QLineF, 25> lines;
            std::array<QPointF, 25> tips;
            int vecCount = 0;
            const double invMaxBxy = 1.0 / maxBxy;
            for (const auto& node : nodes) {
                double wxSum = 0.0;
                double vx = 0.0;
                double vy = 0.0;
                for (std::size_t i = 0; i < magsense::core::kSensorCount; ++i) {
                    if ((m_lastFrame.activeMask & (1u << i)) == 0u) {
                        continue;
                    }
                    const double w = node.weights[i];
                    wxSum += w;
                    vx += w * static_cast<double>(m_lastFrame.magXyzUt[i][0]);
                    vy += w * static_cast<double>(m_lastFrame.magXyzUt[i][1]);
                }
                if (wxSum <= 0.0) continue;
                vx /= wxSum;
                vy /= wxSum;
                const double magXy = std::hypot(vx, vy);
                if (magXy < 0.8) continue;

                const double lenMm = 2.0 + 4.4 * std::clamp(magXy * invMaxBxy, 0.0, 1.0);
                const QPointF p0 = mmToPx(node.gx, node.gy, rect);
                const QPointF p1 = mmToPx(node.gx + (vx / magXy) * lenMm,
                                          node.gy + (vy / magXy) * lenMm, rect);
                lines[static_cast<std::size_t>(vecCount)] = QLineF(p0, p1);
                tips[static_cast<std::size_t>(vecCount)] = p1;
                ++vecCount;
            }
            if (vecCount > 0) {
                painter->setRenderHint(QPainter::Antialiasing, true);
                painter->setPen(QPen(QColor(240, 244, 248, 170), 1.15));
                painter->drawLines(lines.data(), vecCount);
                painter->setBrush(QColor(240, 244, 248, 220));
                painter->setPen(Qt::NoPen);
                for (int k = 0; k < vecCount; ++k) {
                    painter->drawEllipse(tips[static_cast<std::size_t>(k)], 1.8, 1.8);
                }
            }
        }
    }

    // 4. Minimalist sensor fiducials (compact markers when deeply zoomed out)
    if (m_showSensors) {
        painter->setRenderHint(QPainter::Antialiasing, true);
        const bool compactTags = (m_fovHalfExtentMm > 55.0);
        painter->setFont(QFont(QStringLiteral("Consolas"), compactTags ? 8 : 10, QFont::Bold));
        for (std::size_t i = 0; i < magsense::core::kSensorCount; ++i) {
            const bool active = ((m_lastFrame.activeMask & (1u << i)) != 0u);
            const QPointF sp = mmToPx(magsense::core::kSensorPositionsMm[i][0],
                                      magsense::core::kSensorPositionsMm[i][1], rect);
            if (active) {
                painter->setPen(QPen(QColor(245, 246, 248, 235), 1.5));
                painter->setBrush(QColor(12, 13, 15, 190));
                painter->drawEllipse(sp, compactTags ? 2.8 : 4.2, compactTags ? 2.8 : 4.2);
            } else {
                painter->setPen(QPen(QColor(QStringLiteral("#E86161")), 1.8));
                painter->drawLine(QPointF(sp.x() - 3.8, sp.y() - 3.8), QPointF(sp.x() + 3.8, sp.y() + 3.8));
                painter->drawLine(QPointF(sp.x() + 3.8, sp.y() - 3.8), QPointF(sp.x() - 3.8, sp.y() + 3.8));
            }
            if (compactTags && i != 0) {
                continue; // Avoid overlapping labels when 40mm cross shrinks in wide FOV
            }

            double chVal = 0.0;
            if (m_quantityMode == QLatin1String("bx")) chVal = m_lastFrame.magXyzUt[i][0];
            else if (m_quantityMode == QLatin1String("by")) chVal = m_lastFrame.magXyzUt[i][1];
            else if (m_quantityMode == QLatin1String("bz")) chVal = m_lastFrame.magXyzUt[i][2];
            else {
                const auto& m = m_lastFrame.magXyzUt[i];
                chVal = std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
            }

            const QString tag = active
                ? QStringLiteral("S%1 %2").arg(i).arg(chVal, 0, 'f', 1)
                : QStringLiteral("S%1 OFF").arg(i);
            const double tx = (i == 4) ? (sp.x() - 68.0) : (sp.x() + 7.0);
            const double ty = (i == 1) ? (sp.y() + 14.0) : (sp.y() - 5.0);
            painter->setPen(QColor(0, 0, 0, 225));
            painter->drawText(QPointF(tx + 1.0, ty + 1.0), tag);
            painter->setPen(active ? QColor(QStringLiteral("#FFFFFF")) : QColor(QStringLiteral("#E86161")));
            painter->drawText(QPointF(tx, ty), tag);
        }
    }

    // 4b. Estimated 3D Dipole XY target indicator (helps locate magnets outside 40mm cross)
    if (m_showDipoleOverlay && m_lastFit.fitValid && wideView) {
        const QPointF dp = mmToPx(m_lastFit.posMm.x(), m_lastFit.posMm.y(), rect);
        painter->setPen(QPen(QColor(QStringLiteral("#F59E0B")), 1.6));
        painter->setBrush(QColor(245, 158, 11, 55));
        painter->drawEllipse(dp, 6.0, 6.0);
        painter->drawLine(QPointF(dp.x() - 9.0, dp.y()), QPointF(dp.x() + 9.0, dp.y()));
        painter->drawLine(QPointF(dp.x(), dp.y() - 9.0), QPointF(dp.x(), dp.y() + 9.0));
        painter->setFont(QFont(QStringLiteral("Consolas"), 8.5, QFont::Bold));
        const QString dTag = QStringLiteral("MAG Z=%1mm").arg(m_lastFit.posMm.z(), 0, 'f', 0);
        painter->setPen(QColor(0, 0, 0, 220));
        painter->drawText(QPointF(dp.x() + 9.0, dp.y() - 5.0), dTag);
        painter->setPen(QColor(QStringLiteral("#FBBF24")));
        painter->drawText(QPointF(dp.x() + 8.0, dp.y() - 6.0), dTag);
    }

    // 5. Subtle probe reticle only after user clicks/drags on canvas
    if (m_probeMovedByUser) {
        const QPointF pp = mmToPx(m_probeXMm, m_probeYMm, rect);
        painter->setPen(QPen(QColor(255, 255, 255, 190), 1.0));
        painter->drawLine(QPointF(pp.x() - 5.0, pp.y()), QPointF(pp.x() + 5.0, pp.y()));
        painter->drawLine(QPointF(pp.x(), pp.y() - 5.0), QPointF(pp.x(), pp.y() + 5.0));
    }

    painter->restore();

    // Clean single outer border & dynamic axis ticks
    painter->setPen(QPen(QColor(QStringLiteral("#2D3035")), 1.0));
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(rect);

    double stepTick = 20.0;
    if (m_fovHalfExtentMm > 110.0) stepTick = 80.0;
    else if (m_fovHalfExtentMm > 50.0) stepTick = 40.0;

    painter->setFont(QFont(QStringLiteral("Consolas"), 8));
    painter->setPen(QColor(QStringLiteral("#6E737A")));
    const double xMin = m_viewCenterXMm - m_fovHalfExtentMm;
    const double xMax = m_viewCenterXMm + m_fovHalfExtentMm;
    const double yMin = m_viewCenterYMm - m_fovHalfExtentMm;
    const double yMax = m_viewCenterYMm + m_fovHalfExtentMm;
    const double xFirst = std::ceil(xMin / stepTick) * stepTick;
    for (double tx = xFirst; tx <= xMax + 0.1; tx += stepTick) {
        const QPointF px = mmToPx(tx, yMin, rect);
        if (px.x() >= rect.left() + 8.0 && px.x() <= rect.right() - 8.0) {
            painter->drawText(QPointF(px.x() - 12.0, rect.bottom() + 13.0), QStringLiteral("%1").arg(tx, 0, 'f', 0));
        }
    }
    const double yFirst = std::ceil(yMin / stepTick) * stepTick;
    for (double ty = yFirst; ty <= yMax + 0.1; ty += stepTick) {
        const QPointF py = mmToPx(xMin, ty, rect);
        if (py.y() >= rect.top() + 8.0 && py.y() <= rect.bottom() - 8.0) {
            painter->drawText(QPointF(2.0, py.y() + 3.0), QStringLiteral("%1").arg(ty, 0, 'f', 0));
        }
    }
}

void MagneticCameraItem::updateProbeFromMouse(const QPointF& pos) {
    const QRectF rect = fieldPlotRect();
    const double u = std::clamp((pos.x() - rect.left()) / std::max(1.0, rect.width()), 0.0, 1.0);
    const double v = std::clamp((pos.y() - rect.top()) / std::max(1.0, rect.height()), 0.0, 1.0);
    const double span = 2.0 * m_fovHalfExtentMm;
    setProbeMm((m_viewCenterXMm - m_fovHalfExtentMm) + u * span,
               (m_viewCenterYMm + m_fovHalfExtentMm) - v * span);
}

void MagneticCameraItem::mousePressEvent(QMouseEvent* event) {
    m_dragBtn = event->button();
    m_lastMousePos = event->position();
    m_panning = (m_dragBtn == Qt::RightButton) || ((event->modifiers() & Qt::ShiftModifier) != 0);
    if (!m_panning) {
        updateProbeFromMouse(event->position());
    }
    event->accept();
}

void MagneticCameraItem::mouseMoveEvent(QMouseEvent* event) {
    if (m_panning) {
        const QPointF cur = event->position();
        const QRectF rect = fieldPlotRect();
        const double scaleMmPerPx = (2.0 * m_fovHalfExtentMm) / std::max(1.0, rect.width());
        const double dx = cur.x() - m_lastMousePos.x();
        const double dy = cur.y() - m_lastMousePos.y();
        m_lastMousePos = cur;
        m_viewCenterXMm = std::clamp(m_viewCenterXMm - dx * scaleMmPerPx, -180.0, 180.0);
        m_viewCenterYMm = std::clamp(m_viewCenterYMm + dy * scaleMmPerPx, -180.0, 180.0);
        emit settingsChanged();
        refreshData();
    } else if ((event->buttons() & Qt::LeftButton) != 0) {
        updateProbeFromMouse(event->position());
    }
    event->accept();
}

void MagneticCameraItem::mouseReleaseEvent(QMouseEvent* event) {
    m_dragBtn = Qt::NoButton;
    m_panning = false;
    event->accept();
}

void MagneticCameraItem::mouseDoubleClickEvent(QMouseEvent* event) {
    resetView();
    event->accept();
}

void MagneticCameraItem::mouseUngrabEvent() {
    m_dragBtn = Qt::NoButton;
    m_panning = false;
}

void MagneticCameraItem::wheelEvent(QWheelEvent* event) {
    const double steps = event->angleDelta().y() / 120.0;
    const double factor = std::pow(0.84, steps);
    setFovHalfExtentMm(m_fovHalfExtentMm * factor);
    event->accept();
}

void MagneticCameraItem::itemChange(ItemChange change, const ItemChangeData& value) {
    if (change == ItemVisibleHasChanged && value.boolValue) {
        refreshData();
    }
    QQuickPaintedItem::itemChange(change, value);
}

} // namespace magsense::visualization
