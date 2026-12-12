#pragma once

#include "app/StudioController.hpp"
#include "core/SpatialField.hpp"

#include <QImage>
#include <QPainter>
#include <QPointF>
#include <QQuickPaintedItem>
#include <QString>
#include <optional>

namespace magsense::visualization {

/// Interactive FLIR-style 2D Magnetic Field Camera rendered natively via Qt QPainter.
/// Supports zoomable FOV (60x60 mm up to 440x440 mm), RMB pan, asinh log contrast,
/// dipole overlay, and standard scientific colormaps.
class MagneticCameraItem : public QQuickPaintedItem {
    Q_OBJECT

    Q_PROPERTY(QObject* controller READ controller WRITE setController NOTIFY controllerChanged)
    Q_PROPERTY(QString quantityMode READ quantityMode WRITE setQuantityMode NOTIFY settingsChanged)
    Q_PROPERTY(QString colormapName READ colormapName WRITE setColormapName NOTIFY settingsChanged)
    Q_PROPERTY(QString interpMode READ interpMode WRITE setInterpMode NOTIFY settingsChanged)
    Q_PROPERTY(bool symmetricZero READ symmetricZero WRITE setSymmetricZero NOTIFY settingsChanged)
    Q_PROPERTY(bool showContours READ showContours WRITE setShowContours NOTIFY settingsChanged)
    Q_PROPERTY(bool showSensors READ showSensors WRITE setShowSensors NOTIFY settingsChanged)
    Q_PROPERTY(bool showHull READ showHull WRITE setShowHull NOTIFY settingsChanged)
    Q_PROPERTY(bool showVectors READ showVectors WRITE setShowVectors NOTIFY settingsChanged)
    Q_PROPERTY(double fovHalfExtentMm READ fovHalfExtentMm WRITE setFovHalfExtentMm NOTIFY settingsChanged)
    Q_PROPERTY(double viewCenterXMm READ viewCenterXMm NOTIFY settingsChanged)
    Q_PROPERTY(double viewCenterYMm READ viewCenterYMm NOTIFY settingsChanged)
    Q_PROPERTY(bool logScale READ logScale WRITE setLogScale NOTIFY settingsChanged)
    Q_PROPERTY(bool showDipoleOverlay READ showDipoleOverlay WRITE setShowDipoleOverlay NOTIFY settingsChanged)

    Q_PROPERTY(double lutMinUt READ lutMinUt NOTIFY telemetryChanged)
    Q_PROPERTY(double lutMaxUt READ lutMaxUt NOTIFY telemetryChanged)
    Q_PROPERTY(double gradMagUtMm READ gradMagUtMm NOTIFY telemetryChanged)
    Q_PROPERTY(double peakUt READ peakUt NOTIFY telemetryChanged)
    Q_PROPERTY(bool dipoleLocked READ dipoleLocked NOTIFY telemetryChanged)
    Q_PROPERTY(double dipoleXMm READ dipoleXMm NOTIFY telemetryChanged)
    Q_PROPERTY(double dipoleYMm READ dipoleYMm NOTIFY telemetryChanged)
    Q_PROPERTY(double dipoleZMm READ dipoleZMm NOTIFY telemetryChanged)

    Q_PROPERTY(double probeXMm READ probeXMm NOTIFY telemetryChanged)
    Q_PROPERTY(double probeYMm READ probeYMm NOTIFY telemetryChanged)
    Q_PROPERTY(double probeValueUt READ probeValueUt NOTIFY telemetryUpdatedOnly)
    Q_PROPERTY(double probeGradUtMm READ probeGradUtMm NOTIFY telemetryUpdatedOnly)
    Q_PROPERTY(QString probeProvenance READ probeProvenance NOTIFY telemetryUpdatedOnly)
    Q_PROPERTY(double probeConfidencePct READ probeConfidencePct NOTIFY telemetryUpdatedOnly)

public:
    explicit MagneticCameraItem(QQuickItem* parent = nullptr);

    QObject* controller() const { return m_controller; }
    void setController(QObject* ctrl);

    QString quantityMode() const { return m_quantityMode; }
    void setQuantityMode(const QString& mode);

    QString colormapName() const { return m_colormapName; }
    void setColormapName(const QString& name);

    QString interpMode() const { return m_interpMode; }
    void setInterpMode(const QString& mode);

    bool symmetricZero() const { return m_symmetricZero; }
    void setSymmetricZero(bool sym);

    bool showContours() const { return m_showContours; }
    void setShowContours(bool show);

    bool showSensors() const { return m_showSensors; }
    void setShowSensors(bool show);

    bool showHull() const { return m_showHull; }
    void setShowHull(bool show);

    bool showVectors() const { return m_showVectors; }
    void setShowVectors(bool show);

    double fovHalfExtentMm() const { return m_fovHalfExtentMm; }
    void setFovHalfExtentMm(double halfExtentMm);
    double viewCenterXMm() const { return m_viewCenterXMm; }
    double viewCenterYMm() const { return m_viewCenterYMm; }

    bool logScale() const { return m_logScale; }
    void setLogScale(bool enabled);

    bool showDipoleOverlay() const { return m_showDipoleOverlay; }
    void setShowDipoleOverlay(bool show);

    double lutMinUt() const { return m_lutMinUt; }
    double lutMaxUt() const { return m_lutMaxUt; }
    double gradMagUtMm() const { return m_gradMagUtMm; }
    double peakUt() const { return m_peakUt; }
    bool dipoleLocked() const { return m_lastFit.fitValid; }
    double dipoleXMm() const { return m_lastFit.posMm.x(); }
    double dipoleYMm() const { return m_lastFit.posMm.y(); }
    double dipoleZMm() const { return m_lastFit.posMm.z(); }

    double probeXMm() const { return m_probeXMm; }
    double probeYMm() const { return m_probeYMm; }
    double probeValueUt() const { return m_probeValueUt; }
    double probeGradUtMm() const { return m_probeGradUtMm; }
    QString probeProvenance() const { return m_probeProvenance; }
    double probeConfidencePct() const { return m_probeConfidencePct; }

    void paint(QPainter* painter) override;

public slots:
    void refreshData();
    void setProbeMm(double xMm, double yMm);
    void resetView();
    void zoomBy(double factor);

signals:
    void controllerChanged();
    void settingsChanged();
    void telemetryChanged();
    void telemetryUpdatedOnly();

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void mouseUngrabEvent() override;
    void wheelEvent(QWheelEvent* event) override;
    void itemChange(ItemChange change, const ItemChangeData& value) override;

private:
    QRgb mapScalarColor(double norm) const;
    QRectF fieldPlotRect() const;
    QPointF mmToPx(double xMm, double yMm, const QRectF& plotRect) const;
    void updateProbeFromMouse(const QPointF& pos);

    magsense::app::StudioController* m_controller = nullptr;
    QString m_quantityMode = QStringLiteral("mag");
    QString m_colormapName = QStringLiteral("Inferno");
    QString m_interpMode = QStringLiteral("Hybrid");
    bool m_symmetricZero = false;
    bool m_showContours = false;
    bool m_showSensors = true;
    bool m_showHull = false;
    bool m_showVectors = true;
    bool m_logScale = false;
    bool m_showDipoleOverlay = true;
    bool m_probeMovedByUser = false;

    double m_fovHalfExtentMm = 30.0;
    double m_viewCenterXMm = 0.0;
    double m_viewCenterYMm = 0.0;
    Qt::MouseButton m_dragBtn = Qt::NoButton;
    bool m_panning = false;
    QPointF m_lastMousePos;

    magsense::core::DipoleFitResult m_lastFit;
    magsense::core::HeatmapResult m_lastHeatmap;
    magsense::core::VectorField2D m_lastVectorField;
    bool m_hasVectorField = false;
    magsense::core::MagFrame m_lastFrame;
    bool m_hasData = false;
    QImage m_heatmapImage;

    double m_lutMinUt = 0.0;
    double m_lutMaxUt = 100.0;
    double m_gradMagUtMm = 0.0;
    double m_peakUt = 0.0;

    double m_probeXMm = 6.0;
    double m_probeYMm = 6.0;
    double m_probeValueUt = 0.0;
    double m_probeGradUtMm = 0.0;
    QString m_probeProvenance = QStringLiteral("INTERP_HULL");
    double m_probeConfidencePct = 0.0;
};

} // namespace magsense::visualization
