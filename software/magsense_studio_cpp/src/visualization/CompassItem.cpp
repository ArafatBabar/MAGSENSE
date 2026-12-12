#include "visualization/CompassItem.hpp"

#include <QFont>
#include <QPen>
#include <QPolygonF>
#include <algorithm>
#include <array>
#include <cmath>

namespace magsense::visualization {

namespace {
constexpr double kDeg2Rad = 3.14159265358979323846 / 180.0;

struct TickTrig {
    double cosA;
    double sinA;
    bool major;
    bool mid;
};

const std::array<TickTrig, 24>& dialTickTable() {
    static const std::array<TickTrig, 24> table = []() {
        std::array<TickTrig, 24> out{};
        for (int idx = 0; idx < 24; ++idx) {
            const int deg = idx * 15;
            const double a = (static_cast<double>(deg) - 90.0) * kDeg2Rad;
            out[static_cast<std::size_t>(idx)] = {
                std::cos(a),
                std::sin(a),
                (deg % 90) == 0,
                (deg % 45) == 0
            };
        }
        return out;
    }();
    return table;
}
} // namespace

CompassItem::CompassItem(QQuickItem* parent)
    : QQuickPaintedItem(parent) {
    setAntialiasing(true);
}

void CompassItem::setController(QObject* ctrl) {
    auto* typed = qobject_cast<magsense::app::StudioController*>(ctrl);
    if (typed == m_controller) {
        return;
    }
    if (m_controller != nullptr) {
        disconnect(m_controller, nullptr, this, nullptr);
    }
    m_controller = typed;
    if (m_controller != nullptr) {
        connect(m_controller, &magsense::app::StudioController::telemetryUpdated,
                this, [this]() { update(); });
    }
    emit controllerChanged();
    update();
}

void CompassItem::setShowReadout(bool show) {
    if (show != m_showReadout) {
        m_showReadout = show;
        emit showReadoutChanged();
        update();
    }
}

void CompassItem::paint(QPainter* painter) {
    const double w = std::max(80.0, width());
    const double h = std::max(80.0, height());
    painter->fillRect(boundingRect(), QColor(QStringLiteral("#121315")));
    painter->setRenderHint(QPainter::Antialiasing, true);

    const bool active = (m_controller != nullptr) && m_controller->sourceActive();
    const double headingDeg = active ? m_controller->compassHeadingDeg() : 0.0;
    const QString cardinal = active ? m_controller->compassCardinal() : QStringLiteral("--");
    const double bhUt = active ? m_controller->earthHorizUt() : 0.0;
    const double dipDeg = active ? m_controller->earthDipDeg() : 0.0;
    const bool calActive = (m_controller != nullptr) && m_controller->compassCalibrating();
    const bool calDone = (m_controller != nullptr) && m_controller->compassCalibrated();

    const bool drawFoot = m_showReadout;
    const bool compactFoot = (w < 165.0 || h < 150.0);
    const double dia = drawFoot
        ? std::max(56.0, std::min(w - (compactFoot ? 16.0 : 24.0), h - (compactFoot ? 34.0 : 56.0)))
        : std::max(56.0, std::min(w, h) - 14.0);
    const double rad = dia * 0.5;
    const QPointF ctr(w * 0.5, drawFoot ? ((compactFoot ? 11.0 : 16.0) + rad) : (h * 0.5 + 3.0));

    // Outer stepped monochrome bezel
    painter->setPen(QPen(QColor(QStringLiteral("#3A3D43")), 1.5));
    painter->setBrush(QColor(QStringLiteral("#0A0A0B")));
    painter->drawEllipse(ctr, rad, rad);

    painter->setPen(QPen(QColor(QStringLiteral("#25282D")), 1.0));
    painter->drawEllipse(ctr, rad * 0.78, rad * 0.78);

    // Degree tick ring (every 15 deg, emphasized every 45/90)
    const QPen majorTickPen(QColor(0xE5, 0xE7, 0xEB), 1.6);
    const QPen minorTickPen(QColor(0x55, 0x5A, 0x62), 1.0);
    const double rOut = rad - 3.0;
    for (const auto& t : dialTickTable()) {
        const double rIn = rad - (t.major ? 12.0 : (t.mid ? 8.0 : 5.0));
        painter->setPen(t.major ? majorTickPen : minorTickPen);
        painter->drawLine(QPointF(ctr.x() + t.cosA * rIn, ctr.y() + t.sinA * rIn),
                          QPointF(ctr.x() + t.cosA * rOut, ctr.y() + t.sinA * rOut));
    }

    // Board Top (+Y) lubber reference marker at 12 o'clock
    QPolygonF lubber;
    lubber << QPointF(ctr.x(), ctr.y() - rad + 1.0)
           << QPointF(ctr.x() - 5.0, ctr.y() - rad - 7.0)
           << QPointF(ctr.x() + 5.0, ctr.y() - rad - 7.0);
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(QStringLiteral("#E5E7EB")));
    painter->drawPolygon(lubber);

    // Fixed N / E / S / W board-frame cardinal indicators (rotated by -headingDeg so dial tracks Earth North)
    const double northAngleRad = (-headingDeg - 90.0) * kDeg2Rad;
    struct CardLbl { const char* txt; double offDeg; QColor col; };
    const CardLbl cards[4] = {
        {"N",   0.0, QColor(QStringLiteral("#EF4444"))},
        {"E",  90.0, QColor(QStringLiteral("#9CA3AF"))},
        {"S", 180.0, QColor(QStringLiteral("#60A5FA"))},
        {"W", 270.0, QColor(QStringLiteral("#9CA3AF"))},
    };
    painter->setFont(QFont(QStringLiteral("Consolas"), 11, QFont::Bold));
    for (const auto& c : cards) {
        const double a = northAngleRad + c.offDeg * kDeg2Rad;
        const double rTxt = rad * 0.65;
        const QPointF pt(ctr.x() + std::cos(a) * rTxt, ctr.y() + std::sin(a) * rTxt);
        painter->setPen(c.col);
        painter->drawText(QRectF(pt.x() - 10.0, pt.y() - 10.0, 20.0, 20.0),
                          Qt::AlignCenter, QLatin1String(c.txt));
    }

    // Rotating Magnetic North (red) / South (blue-steel) needle
    if (active && bhUt > 0.2) {
        const double nx = std::cos(northAngleRad);
        const double ny = std::sin(northAngleRad);
        const double px = -ny;
        const double py = nx;
        const double tipLen = rad * 0.56;
        const double tailLen = rad * 0.46;
        const double halfW = 6.5;

        QPolygonF northPoly;
        northPoly << QPointF(ctr.x() + nx * tipLen, ctr.y() + ny * tipLen)
                  << QPointF(ctr.x() + px * halfW,  ctr.y() + py * halfW)
                  << QPointF(ctr.x() - px * halfW,  ctr.y() - py * halfW);
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(QStringLiteral("#E05A5A"))); // North-seeking pole (Red)
        painter->drawPolygon(northPoly);

        QPolygonF southPoly;
        southPoly << QPointF(ctr.x() - nx * tailLen, ctr.y() - ny * tailLen)
                  << QPointF(ctr.x() + px * halfW,   ctr.y() + py * halfW)
                  << QPointF(ctr.x() - px * halfW,   ctr.y() - py * halfW);
        painter->setBrush(QColor(QStringLiteral("#5A6270"))); // South pole (Steel gray)
        painter->drawPolygon(southPoly);

        painter->setBrush(QColor(QStringLiteral("#FFFFFF")));
        painter->drawEllipse(ctr, 3.5, 3.5);
    } else {
        painter->setPen(QColor(QStringLiteral("#6B7280")));
        painter->setFont(QFont(QStringLiteral("Consolas"), 10));
        painter->drawText(QRectF(ctr.x() - 40.0, ctr.y() - 10.0, 80.0, 20.0),
                          Qt::AlignCenter, QStringLiteral("NO SIGNAL"));
    }

    // Optional digital heading & Earth pole telemetry below dial (hidden when QML displays azimuth beside dial)
    if (drawFoot) {
        const double footY = ctr.y() + rad + (compactFoot ? 3.0 : 6.0);
        painter->setPen(QColor(QStringLiteral("#FFFFFF")));
        painter->setFont(QFont(QStringLiteral("Segoe UI"), compactFoot ? 12 : 15, QFont::Bold));
        const QString hdgTxt = active
            ? QStringLiteral("%1° %2").arg(std::round(headingDeg), 3, 'f', 0, QLatin1Char('0')).arg(cardinal)
            : QStringLiteral("---°");
        painter->drawText(QRectF(4.0, footY, w - 8.0, 20.0), Qt::AlignHCenter | Qt::AlignTop, hdgTxt);

        if (!compactFoot || (footY + 34.0 <= h)) {
            painter->setPen(QColor(calActive ? QStringLiteral("#E0A444") : (calDone ? QStringLiteral("#D1D5DB") : QStringLiteral("#8E959F"))));
            painter->setFont(QFont(QStringLiteral("Consolas"), compactFoot ? 8 : 9));
            QString metaTxt;
            if (compactFoot) {
                metaTxt = calActive
                    ? QStringLiteral("SPIN CAL (%1)").arg(m_controller->compassCalSamples())
                    : QStringLiteral("%1uT %2").arg(bhUt, 0, 'f', 1).arg(calDone ? "CAL" : "RAW");
            } else {
                metaTxt = calActive
                    ? QStringLiteral("SPIN 360° (%1 samples)").arg(m_controller->compassCalSamples())
                    : QStringLiteral("Bh=%1 uT  Dip=%2° %3").arg(bhUt, 0, 'f', 1).arg(dipDeg, 0, 'f', 0).arg(calDone ? "[CAL]" : "[RAW]");
            }
            painter->drawText(QRectF(4.0, footY + (compactFoot ? 17.0 : 23.0), w - 8.0, 16.0), Qt::AlignHCenter | Qt::AlignTop, metaTxt);
        }
    }
}

} // namespace magsense::visualization
