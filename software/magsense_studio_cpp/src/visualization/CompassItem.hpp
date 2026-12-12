#pragma once

#include "app/StudioController.hpp"

#include <QPainter>
#include <QQuickPaintedItem>

namespace magsense::visualization {

/// Real-time Earth magnetic North/South orientation compass driven by the aligned
/// 5-sensor MMC5983MA array mean vector (with optional 360-degree hard-iron spin calibration).
class CompassItem : public QQuickPaintedItem {
    Q_OBJECT

    Q_PROPERTY(QObject* controller READ controller WRITE setController NOTIFY controllerChanged)
    Q_PROPERTY(bool showReadout READ showReadout WRITE setShowReadout NOTIFY showReadoutChanged)

public:
    explicit CompassItem(QQuickItem* parent = nullptr);

    QObject* controller() const { return m_controller; }
    void setController(QObject* ctrl);

    bool showReadout() const { return m_showReadout; }
    void setShowReadout(bool show);

    void paint(QPainter* painter) override;

signals:
    void controllerChanged();
    void showReadoutChanged();

private:
    magsense::app::StudioController* m_controller = nullptr;
    bool m_showReadout = false;
};

} // namespace magsense::visualization
