#pragma once

#include "app/StudioController.hpp"
#include "core/SpatialField.hpp"

#include <Eigen/Core>
#include <QPointF>
#include <QPainter>
#include <QQuickPaintedItem>
#include <QString>
#include <optional>
#include <vector>

namespace magsense::visualization {

/// LiDAR-style 3D volumetric Magnetic Field Point Cloud & Flux Vector visualizer.
/// Reconstructs an expandable RBF + Biot-Savart 3D point cloud (default 16x16x10 = 2,560 points,
/// expandable up to 300x300x240 mm) with real-time 6-state Kalman 3D magnet tracking.
class Field3DItem : public QQuickPaintedItem {
    Q_OBJECT

    Q_PROPERTY(QObject* controller READ controller WRITE setController NOTIFY controllerChanged)
    Q_PROPERTY(QString quantityMode READ quantityMode WRITE setQuantityMode NOTIFY settingsChanged)
    Q_PROPERTY(QString colormapName READ colormapName WRITE setColormapName NOTIFY settingsChanged)
    Q_PROPERTY(bool showPointCloud READ showPointCloud WRITE setShowPointCloud NOTIFY settingsChanged)
    Q_PROPERTY(bool showVectors READ showVectors WRITE setShowVectors NOTIFY settingsChanged)
    Q_PROPERTY(bool showSensors READ showSensors WRITE setShowSensors NOTIFY settingsChanged)
    Q_PROPERTY(bool showDipoleModel READ showDipoleModel WRITE setShowDipoleModel NOTIFY settingsChanged)
    Q_PROPERTY(double volumeSpanMm READ volumeSpanMm WRITE setVolumeSpanMm NOTIFY settingsChanged)
    Q_PROPERTY(double zMaxMm READ zMaxMm NOTIFY settingsChanged)
    Q_PROPERTY(int gridNx READ gridNx WRITE setGridNx NOTIFY settingsChanged)
    Q_PROPERTY(int gridNz READ gridNz WRITE setGridNz NOTIFY settingsChanged)
    Q_PROPERTY(bool logScale READ logScale WRITE setLogScale NOTIFY settingsChanged)
    Q_PROPERTY(bool showTrail READ showTrail WRITE setShowTrail NOTIFY settingsChanged)

    Q_PROPERTY(double azimuthDeg READ azimuthDeg NOTIFY cameraChanged)
    Q_PROPERTY(double elevationDeg READ elevationDeg NOTIFY cameraChanged)
    Q_PROPERTY(double distanceMm READ distanceMm WRITE setDistanceMm NOTIFY cameraChanged)

    Q_PROPERTY(bool fitValid READ fitValid NOTIFY telemetryChanged)
    Q_PROPERTY(double dipoleXMm READ dipoleXMm NOTIFY telemetryChanged)
    Q_PROPERTY(double dipoleYMm READ dipoleYMm NOTIFY telemetryChanged)
    Q_PROPERTY(double dipoleZMm READ dipoleZMm NOTIFY telemetryChanged)
    Q_PROPERTY(double speedMmPerS READ speedMmPerS NOTIFY telemetryChanged)
    Q_PROPERTY(double sigmaXMm READ sigmaXMm NOTIFY telemetryChanged)
    Q_PROPERTY(double sigmaYMm READ sigmaYMm NOTIFY telemetryChanged)
    Q_PROPERTY(double sigmaZMm READ sigmaZMm NOTIFY telemetryChanged)
    Q_PROPERTY(double dipoleR2 READ dipoleR2 NOTIFY telemetryChanged)
    Q_PROPERTY(double dipoleConfPct READ dipoleConfPct NOTIFY telemetryChanged)
    Q_PROPERTY(int pointCount READ pointCount NOTIFY telemetryChanged)
    Q_PROPERTY(double volumePeakUt READ volumePeakUt NOTIFY telemetryChanged)

public:
    explicit Field3DItem(QQuickItem* parent = nullptr);

    QObject* controller() const { return m_controller; }
    void setController(QObject* ctrl);

    QString quantityMode() const { return m_quantityMode; }
    void setQuantityMode(const QString& mode);

    QString colormapName() const { return m_colormapName; }
    void setColormapName(const QString& name);

    bool showPointCloud() const { return m_showPointCloud; }
    void setShowPointCloud(bool show);

    bool showVectors() const { return m_showVectors; }
    void setShowVectors(bool show);

    bool showSensors() const { return m_showSensors; }
    void setShowSensors(bool show);

    bool showDipoleModel() const { return m_showDipoleModel; }
    void setShowDipoleModel(bool show);

    double volumeSpanMm() const { return m_volumeSpanMm; }
    void setVolumeSpanMm(double spanMm);
    double zMaxMm() const { return m_zMaxMm; }
    int gridNx() const { return m_gridNx; }
    void setGridNx(int nx);
    int gridNz() const { return m_gridNz; }
    void setGridNz(int nz);
    bool logScale() const { return m_logScale; }
    void setLogScale(bool enabled);
    bool showTrail() const { return m_showTrail; }
    void setShowTrail(bool show);

    double azimuthDeg() const { return m_azimuthDeg; }
    double elevationDeg() const { return m_elevationDeg; }
    double distanceMm() const { return m_distanceMm; }

    bool fitValid() const { return m_tracked.locked || m_lastFit.fitValid; }
    double dipoleXMm() const { return m_tracked.locked ? m_tracked.posMm.x() : m_lastFit.posMm.x(); }
    double dipoleYMm() const { return m_tracked.locked ? m_tracked.posMm.y() : m_lastFit.posMm.y(); }
    double dipoleZMm() const { return m_tracked.locked ? m_tracked.posMm.z() : m_lastFit.posMm.z(); }
    double speedMmPerS() const { return m_tracked.locked ? m_tracked.speedMmPerS : 0.0; }
    double sigmaXMm() const { return m_tracked.locked ? m_tracked.sigmaPosMm.x() : m_lastFit.sigmaPosMm.x(); }
    double sigmaYMm() const { return m_tracked.locked ? m_tracked.sigmaPosMm.y() : m_lastFit.sigmaPosMm.y(); }
    double sigmaZMm() const { return m_tracked.locked ? m_tracked.sigmaPosMm.z() : m_lastFit.sigmaPosMm.z(); }
    double dipoleR2() const { return m_lastFit.r2; }
    double dipoleConfPct() const { return m_tracked.locked ? m_tracked.confidencePct : m_lastFit.confidencePct; }
    int pointCount() const { return static_cast<int>(m_lastVol.pointsMm.size()); }
    double volumePeakUt() const { return m_lastVol.maxUt; }

    void paint(QPainter* painter) override;

public slots:
    void refreshData();
    void resetCamera();
    void clearTrail();
    void setViewPreset(const QString& preset);
    void zoomBy(double deltaMm);
    void setDistanceMm(double distanceMm);

signals:
    void controllerChanged();
    void settingsChanged();
    void cameraChanged();
    void telemetryChanged();

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void mouseUngrabEvent() override;
    void wheelEvent(QWheelEvent* event) override;
    void itemChange(ItemChange change, const ItemChangeData& value) override;

private:
    struct ProjectedPt {
        double x;
        double y;
        double depth;
    };

    ProjectedPt projectPoint(const Eigen::Vector3d& ptMm, double w, double h) const;
    void drawAxesAndBoard(QPainter& p, double w, double h) const;

    magsense::app::StudioController* m_controller = nullptr;
    QString m_quantityMode = QStringLiteral("mag");
    QString m_colormapName = QStringLiteral("Turbo");
    bool m_showPointCloud = true;
    bool m_showVectors = false;
    bool m_showSensors = true;
    bool m_showDipoleModel = true;
    double m_volumeSpanMm = 60.0;
    double m_zMaxMm = 38.0;
    int m_gridNx = 16;
    int m_gridNz = 10;
    bool m_logScale = false;
    bool m_showTrail = true;

    double m_azimuthDeg = 42.0;
    double m_elevationDeg = 26.0;
    double m_distanceMm = 150.0;
    double m_panXPx = 0.0;
    double m_panYPx = 0.0;

    Qt::MouseButton m_dragBtn = Qt::NoButton;
    QPointF m_lastMousePos;

    bool m_hasData = false;
    magsense::core::MagFrame m_lastFrame;
    magsense::core::DipoleTracker3D m_tracker;
    magsense::core::TrackedDipoleState m_tracked;
    magsense::core::DipoleFitResult m_lastFit;
    magsense::core::FieldVolumeResult m_lastVol;
};

} // namespace magsense::visualization
