#include "app/StudioController.hpp"
#include "core/SpatialField.hpp"
#include "hal/SimulationDataSource.hpp"
#include "visualization/CompassItem.hpp"
#include "visualization/Field3DItem.hpp"
#include "visualization/MagneticCameraItem.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <QUrl>
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

using namespace magsense;

namespace {

void require(bool cond, const std::string& msg) {
    if (!cond) {
        throw std::runtime_error("PIPELINE TEST FAILED: " + msg);
    }
}

void pumpEventsMs(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

void testDeterministicScenarios() {
    hal::SimulationDataSource sim;
    std::array<float, 3> zeroNoise[core::kSensorCount]{};

    sim.setSeed(42);
    sim.setScenario(hal::SimScenario::UniformField);
    const auto fUnif = sim.generateSampleAt(1.0, 0, zeroNoise);
    const double diffX = std::abs(fUnif.magXyzUt[0][0] - fUnif.magXyzUt[3][0]);
    require(diffX < 1e-4, "UniformField must give identical noise-free field across sensors");

    sim.setScenario(hal::SimScenario::LocalizedSource);
    sim.setDipolePositionMm(15.0, 0.0, 22.0);
    sim.setDipoleStrength(1.5);
    const auto fLoc = sim.generateSampleAt(1.0, 1, zeroNoise);
    const auto magsLoc = fLoc.magnitudesUt();
    require(magsLoc[3] > magsLoc[4], "LocalizedSource at +X must make Right [3] > Left [4]");

    sim.setScenario(hal::SimScenario::MovingSource);
    const auto fMov1 = sim.generateSampleAt(0.5, 2, zeroNoise);
    const auto fMov2 = sim.generateSampleAt(2.0, 3, zeroNoise);
    require(std::abs(fMov1.magXyzUt[3][2] - fMov2.magXyzUt[3][2]) > 1.0, "MovingSource evolves with time");

    sim.setScenario(hal::SimScenario::DipoleField);
    const auto fDip = sim.generateSampleAt(0.25, 4, zeroNoise);
    require(fDip.activeMask == 0x1F && fDip.valid, "DipoleField valid 5 sensors");

    sim.setScenario(hal::SimScenario::BackgroundNoise);
    const auto fBg = sim.generateSampleAt(1.0, 5, zeroNoise);
    require(std::abs(fBg.magXyzUt[0][2] - 40.4f) < 1e-3, "BackgroundNoise base Earth Bz");
}

void testHighRateAcquisitionAndUiDecoupling() {
    app::StudioController ctrl;
    require(ctrl.connectionState() == QStringLiteral("Disconnected"), "Starts Disconnected without fake hardware");
    require(ctrl.activeSensorsCount() == 0, "0 sensors when Disconnected");

    ctrl.enterSimulationMode();
    require(ctrl.simulationActive() && ctrl.connectionState() == QStringLiteral("Simulation Mode"), "Simulation Mode entered");

    // Verify 1000 Hz target rate on worker thread without blocking UI event loop
    ctrl.setSampleRateHz(1000);
    pumpEventsMs(500);
    const qulonglong total = ctrl.totalPackets();
    std::cout << "[PIPELINE] 1000Hz Sim in ~500ms: totalPackets=" << total
              << " actualRateHz=" << ctrl.actualRateHz()
              << " bufferCount=" << ctrl.bufferCount() << "/" << ctrl.bufferCapacity()
              << " dropped=" << ctrl.droppedPackets() << std::endl;
    require(total >= 250, "High-rate simulation worker thread must sustain rapid throughput");
    require(ctrl.actualRateHz() >= 400.0, "Measured simulation rate reported cleanly");
    require(ctrl.bufferCount() <= ctrl.bufferCapacity(), "Ring buffer capacity must remain strictly bounded");
    require(ctrl.droppedPackets() == 0, "Zero dropped sequence frames in Simulation");

    // Verify CSV SessionRecorder in temporary dir
    QTemporaryDir tmpDir;
    require(tmpDir.isValid(), "Temp dir created for CSV recording check");
    recording::SessionRecorder rec;
    require(rec.startRecording(tmpDir.path()), "CSV recording started");
    core::MagFrame snap{};
    require(ctrl.latestSnapshot(snap), "Snapshot available");
    rec.recordFrame(snap);
    rec.stopRecording();
    require(rec.recordedRows() == 1 && !rec.currentFilePath().isEmpty(), "CSV recorded 1 row");

    // Pause, resume, zero-tare, stop lifecycle
    ctrl.pauseAcquisition();
    require(ctrl.paused() && !ctrl.streaming(), "Pause works");
    ctrl.startAcquisition();
    require(!ctrl.paused() && ctrl.streaming(), "Resume works");
    ctrl.zeroBaseline();
    require(ctrl.isZeroed() && ctrl.baselineSamples() > 0, "Zero baseline active");
    ctrl.clearBaseline();
    require(!ctrl.isZeroed(), "Zero baseline cleared");
    ctrl.stopAcquisition();
    require(!ctrl.streaming(), "Stop works");

    ctrl.shutdown();
}

void testQmlAndVisualizers() {
    app::StudioController ctrl;
    ctrl.enterSimulationMode();
    ctrl.setSampleRateHz(200);
    pumpEventsMs(120);

    QQmlApplicationEngine engine;
    QList<QQmlError> qmlWarnings;
    QObject::connect(&engine, &QQmlApplicationEngine::warnings, &engine, [&](const QList<QQmlError>& errs) {
        qmlWarnings.append(errs);
    });
    engine.rootContext()->setContextProperty(QStringLiteral("studioController"), &ctrl);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (!qmlWarnings.isEmpty()) {
        for (const auto& w : qmlWarnings) {
            std::cerr << "QML Warning: " << w.toString().toStdString() << "\n";
        }
        if (engine.rootObjects().isEmpty()) {
            throw std::runtime_error("Main.qml failed to load due to QML errors above");
        }
        throw std::runtime_error("Unexpected QML warnings during Main.qml load");
    }
    require(!engine.rootObjects().isEmpty(), "Main.qml loaded cleanly");

    auto* win = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    require(win != nullptr, "Root object is QQuickWindow");

    // Exercise responsive bottom-nav switching across all 5 tabs and narrow portrait, mobile landscape, and desktop sizes
    const QString shotDir = qEnvironmentVariable("MAGSENSE_SCREENSHOT_DIR");
    if (!shotDir.isEmpty()) {
        QDir().mkpath(shotDir);
        win->show();
    }
    const QList<QSize> viewportSizes = shotDir.isEmpty()
        ? QList<QSize>{ QSize(412, 820), QSize(880, 400), QSize(1360, 860) }
        : QList<QSize>{ QSize(880, 400), QSize(1920, 1080) };
    for (const QSize& sz : viewportSizes) {
        win->resize(sz);
        pumpEventsMs(shotDir.isEmpty() ? 25 : 80);
        for (int tab = 0; tab < 5; ++tab) {
            win->setProperty("currentTab", tab);
            int waitMs = 30;
            if (!shotDir.isEmpty()) {
                if (sz.width() >= 1920 && (tab == 1 || tab == 3)) {
                    waitMs = 2600; // Populate live trace / 5-ch oscilloscope waves cleanly across 1080p canvas
                } else {
                    waitMs = 180;
                }
            }
            pumpEventsMs(waitMs);
            if (!shotDir.isEmpty()) {
                const QString tag = QStringLiteral("%1_%2x%3_tab%4.png")
                                        .arg(sz.width() >= 1200 ? QStringLiteral("desk") : QStringLiteral("mob"))
                                        .arg(sz.width())
                                        .arg(sz.height())
                                        .arg(tab);
                win->grabWindow().save(QDir(shotDir).filePath(tag));
            }
        }
    }
    if (!qmlWarnings.isEmpty()) {
        for (const auto& w : qmlWarnings) {
            std::cerr << "QML Warning after layout/tab exercise: " << w.toString().toStdString() << "\n";
        }
        throw std::runtime_error("Unexpected QML runtime warnings across viewports/tabs");
    }

    // Direct QPainter verification of 2D Camera & 3D View under scenario changes
    visualization::MagneticCameraItem cam;
    cam.setController(&ctrl);
    cam.setVisible(true);
    cam.setSize(QSizeF(640, 520));
    cam.refreshData();
    require(cam.peakUt() > 10.0, "2D Magnetic Camera computed peak field");

    visualization::Field3DItem f3d;
    f3d.setController(&ctrl);
    f3d.setVisible(true);
    f3d.setSize(QSizeF(640, 520));
    f3d.refreshData();

    visualization::CompassItem compass;
    compass.setController(&ctrl);
    compass.setVisible(true);
    compass.setSize(QSizeF(280, 220));

    visualization::MagneticCameraItem polCam;
    polCam.setController(&ctrl);
    polCam.setVisible(true);
    polCam.setQuantityMode(QStringLiteral("bz"));
    polCam.setColormapName(QStringLiteral("CoolWarm"));
    polCam.setSymmetricZero(true);
    polCam.setSize(QSizeF(640, 520));
    polCam.refreshData();

    QImage img(640, 520, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::black);
    QPainter painter(&img);
    cam.paint(&painter);
    polCam.paint(&painter);
    f3d.paint(&painter);
    compass.paint(&painter);
    painter.end();

    // Verify 3D touch zoom helper clamps cleanly within [75, 290] mm
    const double d0 = f3d.distanceMm();
    f3d.zoomBy(-20.0);
    require(std::abs(f3d.distanceMm() - (d0 - 20.0)) < 1e-6, "Field3DItem::zoomBy zooms in");
    f3d.zoomBy(-500.0);
    require(std::abs(f3d.distanceMm() - 75.0) < 1e-6, "Field3DItem::zoomBy clamps min 75 mm");
    f3d.zoomBy(500.0);
    require(std::abs(f3d.distanceMm() - 290.0) < 1e-6, "Field3DItem::zoomBy clamps max 290 mm");

    // Verify zoomed-out 2D wide FOV (320x320 mm), log scale, oversampling, and 300x300x240 mm 3D volume
    ctrl.setSimDipolePos(75.0, -45.0, 125.0);
    ctrl.setSimStrength(6.0);
    ctrl.cycleOversample();
    require(ctrl.oversampleCount() == 4, "Oversample cycles 1 -> 4");
    ctrl.equalizeSensors();
    require(ctrl.sensorsEqualized(), "equalizeSensors activates inter-sensor matching");

    cam.setFovHalfExtentMm(160.0);
    cam.setLogScale(true);
    cam.refreshData();
    require(std::abs(cam.fovHalfExtentMm() - 160.0) < 1e-5 && cam.logScale(), "2D Camera zoomed out to 320mm FOV with logScale");

    f3d.setVolumeSpanMm(300.0);
    f3d.setGridNx(20);
    f3d.setGridNz(12);
    f3d.setLogScale(true);
    f3d.refreshData();
    require(f3d.pointCount() == 4800, "3D LiDAR expands to 20x20x12 = 4800 points");
    require(f3d.distanceMm() > 290.0, "3D camera distance expands cleanly for 300 mm volume");

    QImage wideImg(640, 520, QImage::Format_ARGB32_Premultiplied);
    wideImg.fill(Qt::black);
    QPainter wp(&wideImg);
    cam.paint(&wp);
    f3d.paint(&wp);
    wp.end();

    ctrl.shutdown();
}

void testInstrumentationExportAndVectorProbe() {
    app::StudioController ctrl;

    // 1. Unit auto-scaling helper uT vs mT
    const QString fmtUt = ctrl.formatFieldUt(184.24, 1);
    require(fmtUt == QStringLiteral("184.2 \u00B5T"), "formatFieldUt formats < 1000 as uT");
    const QString fmtMt = ctrl.formatFieldUt(1420.0, 1);
    require(fmtMt == QStringLiteral("1.42 mT"), "formatFieldUt auto-scales >= 1000 to mT");

    // 2. Peak-hold, RMS noise floor, and link quality under stationary noise simulation
    ctrl.enterSimulationMode();
    ctrl.setSimScenario(static_cast<int>(hal::SimScenario::BackgroundNoise));
    ctrl.setSimNoiseUt(0.45);
    ctrl.setSampleRateHz(250);
    pumpEventsMs(250);

    require(ctrl.peakHoldUt() >= ctrl.peakMagUt() && ctrl.peakHoldUt() > 10.0,
            "peakHoldUt tracks >= current peakMagUt");
    require(ctrl.noiseRmsUt() > 0.15 && ctrl.noiseRmsUt() < 1.2,
            "noiseRmsUt reflects 0.45 uT stationary sensor jitter");
    require(std::abs(ctrl.linkQualityPct() - 100.0) < 1e-3,
            "linkQualityPct is 100% with 5/5 sensors and 0 packet/CRC/COBS errors");

    // Reset peak-hold while paused so it drops deterministically to 0.0
    ctrl.pauseAcquisition();
    ctrl.resetPeakHold();
    require(ctrl.peakHoldUt() == 0.0, "resetPeakHold clears peakHoldUt to 0");

    // Resume and verify peakHoldUt re-latches on incoming frames
    ctrl.startAcquisition();
    pumpEventsMs(120);
    require(ctrl.peakHoldUt() > 10.0, "peakHoldUt re-latches after resuming acquisition");

    // 3. Probe coordinate & field sampling on MagneticCameraItem
    visualization::MagneticCameraItem cam;
    cam.setController(&ctrl);
    cam.setVisible(true);
    cam.setSize(QSizeF(500, 500));
    cam.refreshData();
    cam.setProbeMm(12.0, -8.0);
    require(std::abs(cam.probeXMm() - 12.0) < 1e-5 && std::abs(cam.probeYMm() + 8.0) < 1e-5,
            "probeXMm/probeYMm updated to tapped coordinates");
    require(cam.probeValueUt() > 10.0 && !cam.probeProvenance().isEmpty(),
            "probeValueUt and provenance populated at tapped coordinates");

    // 4. Quick CSV telemetry snapshot export + signal
    QTemporaryDir tmpDir;
    require(tmpDir.isValid(), "Temp dir valid for exportTelemetryCsv");
    bool sigOk = false;
    QString sigPath;
    QObject::connect(&ctrl, &app::StudioController::exportCompleted, &ctrl,
                     [&](bool ok, const QString& path, const QString&) {
                         sigOk = ok;
                         sigPath = path;
                     });
    const QString exported = ctrl.exportTelemetryCsv(tmpDir.path());
    require(sigOk && !exported.isEmpty() && exported == sigPath && ctrl.lastExportPath() == exported,
            "exportTelemetryCsv succeeds and emits exportCompleted");
    QFile f(exported);
    require(f.exists() && f.open(QIODevice::ReadOnly | QIODevice::Text), "Exported CSV readable");
    QTextStream ts(&f);
    const QString header = ts.readLine();
    require(header.contains(QStringLiteral("timestamp_s")) && header.contains(QStringLiteral("mag4_ut")),
            "Exported CSV contains expected telemetry columns");
    int dataLines = 0;
    while (!ts.atEnd()) {
        if (!ts.readLine().trimmed().isEmpty()) {
            ++dataLines;
        }
    }
    require(dataLines >= 10, "Exported CSV contains ring-buffer snapshot rows");

    ctrl.shutdown();
}

void testBoardOrientationAlignment() {
    core::MagFrame hw{};
    hw.sourceMode = core::SourceMode::UsbHardware;
    hw.activeMask = 0x1Du; // Center[0], Top[2], Right[3], Left[4] online; Bottom[1] offline
    hw.magXyzUt[0] = {10.0f, 20.0f, -30.0f};
    hw.magXyzUt[1] = {0.0f, 0.0f, 0.0f};
    hw.magXyzUt[2] = {1.0f, 2.0f, 3.0f};
    hw.magXyzUt[3] = {4.0f, 5.0f, 6.0f};
    hw.magXyzUt[4] = {-7.0f, 8.0f, -9.0f};

    // UsbLeftAligned: Bx = +by_ic, By = -bx_ic, Bz = -bz_ic, same mask 0x1D
    const auto left = core::alignHardwareFrameToBoard(hw, core::BoardOrientation::UsbLeftAligned);
    require(left.activeMask == 0x1Du, "UsbLeftAligned keeps activeMask");
    require(std::abs(left.magXyzUt[0][0] - 20.0f) < 1e-5f &&
            std::abs(left.magXyzUt[0][1] + 10.0f) < 1e-5f &&
            std::abs(left.magXyzUt[0][2] - 30.0f) < 1e-5f,
            "UsbLeftAligned transforms Center IC axes to board XYZ");

    // UsbTopUpright: IC3(hw=1) moves to Left(slot=4), bit 4 becomes 0 -> mask = 0x0F
    const auto top = core::alignHardwareFrameToBoard(hw, core::BoardOrientation::UsbTopUpright);
    require(top.activeMask == 0x0Fu, "UsbTopUpright remaps missing IC3 to Left (slot 4)");
    require(std::abs(top.magXyzUt[1][0] + 4.0f) < 1e-5f &&
            std::abs(top.magXyzUt[1][1] + 5.0f) < 1e-5f &&
            std::abs(top.magXyzUt[1][2] + 6.0f) < 1e-5f,
            "UsbTopUpright maps IC5(hw=3) to Bottom(slot=1) with -X,-Y,-Z");

    // Simulation frame must never be altered by hardware PCB alignment
    core::MagFrame sim = hw;
    sim.sourceMode = core::SourceMode::Simulation;
    const auto simAligned = core::alignHardwareFrameToBoard(sim, core::BoardOrientation::UsbLeftAligned);
    require(std::abs(simAligned.magXyzUt[0][0] - 10.0f) < 1e-5f, "Simulation frames stay in synthetic board XYZ");
}

void testThermalAndLidarReconstruction() {
    hal::SimulationDataSource sim;
    std::array<float, 3> zeroNoise[core::kSensorCount]{};
    sim.setScenario(hal::SimScenario::DipoleField);
    sim.setDipolePositionMm(8.0, -4.0, 22.0);
    sim.setDipoleStrength(1.8);
    const auto frame = sim.generateSampleAt(0.5, 10, zeroNoise);

    // 1. 96x96 2D RBF / Physics-Hybrid Thermal reconstruction (both 5-ch and 4-ch degraded 0x1D)
    const auto hm5 = core::reconstructCameraHeatmap2D(frame.magXyzUt, 0, 0x1Fu, core::CameraInterpMode::PhysicsRbfHybrid, 96);
    const auto hm4 = core::reconstructCameraHeatmap2D(frame.magXyzUt, 0, 0x1Du, core::CameraInterpMode::MultiquadricRbf, 96);
    require(hm5.rows == 96 && hm5.cols == 96, "2D thermal map has 96x96 resolution");
    require(hm4.rows == 96 && hm4.cols == 96, "4-sensor RBF thermal map has 96x96 resolution");
    require(std::isfinite(hm5.stats.surfaceMaxUt) && hm5.stats.surfaceMaxUt > 10.0f, "2D thermal map captures dipole peak");
    // Verify active sensor accuracy at exact (0,0) and (+20,0) coordinates via samplePointProbe
    const float centerEst = core::samplePointProbe(hm4.surface, 0.0f, 0.0f).valueUt;
    const float centerMeas = frame.magnitudesUt()[0];
    if (std::abs(centerEst - centerMeas) >= 1.5f) {
        throw std::runtime_error("RBF center mismatch: est=" + std::to_string(centerEst) + " meas=" + std::to_string(centerMeas));
    }
    const float rightEst = core::samplePointProbe(hm5.surface, 20.0f, 0.0f).valueUt;
    const float rightMeas = frame.magnitudesUt()[3];
    if (std::abs(rightEst - rightMeas) >= 1.5f) {
        throw std::runtime_error("Hybrid right mismatch: est=" + std::to_string(rightEst) + " meas=" + std::to_string(rightMeas));
    }

    // 2. Dense 13x13x8 = 1,352 LiDAR 3D volumetric point cloud reconstruction
    const auto fit = core::estimate3dDipoleFit(frame.magXyzUt, std::nullopt, 0x1Du);
    const auto pc = core::reconstructLidarPointCloud3D(fit, frame.magXyzUt, core::FieldComponentMode::Magnitude, 0x1Du, 13, 8);
    require(pc.pointsMm.size() == 1352u, "3D LiDAR point cloud produces 13x13x8=1352 points");
    require(std::isfinite(pc.minUt) && std::isfinite(pc.maxUt) && pc.maxUt > pc.minUt, "3D LiDAR scalar span valid");
}

} // namespace

int main(int argc, char* argv[]) {
    Q_INIT_RESOURCE(qml);
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    QGuiApplication app(argc, argv);

    qmlRegisterType<visualization::MagneticCameraItem>("MagSense.Native", 1, 0, "MagneticCameraItem");
    qmlRegisterType<visualization::Field3DItem>("MagSense.Native", 1, 0, "Field3DItem");
    qmlRegisterType<visualization::CompassItem>("MagSense.Native", 1, 0, "CompassItem");

    if (argc > 1 && std::string(argv[1]) == "--live-usb") {
        app::StudioController ctrl;
        ctrl.attemptHardwareConnect();
        if (!ctrl.hardwareActive()) {
            std::cerr << "LIVE_USB_SKIPPED: " << ctrl.statusBanner().toStdString() << "\n";
            return 2;
        }
        pumpEventsMs(350);
        core::MagFrame snap{};
        const bool ok = ctrl.latestSnapshot(snap);
        std::cout << "[LIVE_USB] port=" << ctrl.selectedPort().toStdString()
                  << " packets=" << ctrl.totalPackets()
                  << " rateHz=" << ctrl.actualRateHz()
                  << " mask=0x" << std::hex << ctrl.activeMask() << std::dec
                  << " sensors=" << ctrl.activeSensorsCount() << "/5"
                  << " align=" << ctrl.boardOrientationLabel().toStdString() << "\n";
        if (ok) {
            for (std::size_t i = 0; i < core::kSensorCount; ++i) {
                std::cout << "  [" << i << "] " << core::kSensorNames[i]
                          << " active=" << (((snap.activeMask & (1u << i)) != 0u) ? 1 : 0)
                          << " B=(" << snap.magXyzUt[i][0] << ", " << snap.magXyzUt[i][1]
                          << ", " << snap.magXyzUt[i][2] << ") uT\n";
            }
        }
        ctrl.shutdown();
        return ok ? 0 : 1;
    }

    try {
        testDeterministicScenarios();
        testBoardOrientationAlignment();
        testThermalAndLidarReconstruction();
        testHighRateAcquisitionAndUiDecoupling();
        testQmlAndVisualizers();
        testInstrumentationExportAndVectorProbe();
        std::cout << "ALL_PIPELINE_AND_QML_TESTS_PASSED\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << "\n";
        return 1;
    }
}
