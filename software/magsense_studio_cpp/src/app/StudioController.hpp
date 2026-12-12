#pragma once

#include "core/Calibration.hpp"
#include "core/MagFrame.hpp"
#include "core/RingBuffer.hpp"
#include "hal/SimulationDataSource.hpp"
#include "hal/UsbDataSource.hpp"
#include "recording/SessionRecorder.hpp"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <atomic>
#include <chrono>
#include <mutex>

namespace magsense::app {

/// Central acquisition & application controller supporting both real STM32 USB-V2 hardware
/// and deterministic CPU simulation. Decouples high-rate acquisition from 30-60 FPS UI refresh.
class StudioController : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString connectionState READ connectionState NOTIFY stateChanged)
    Q_PROPERTY(bool simulationActive READ simulationActive NOTIFY stateChanged)
    Q_PROPERTY(bool hardwareActive READ hardwareActive NOTIFY stateChanged)
    Q_PROPERTY(bool sourceActive READ sourceActive NOTIFY stateChanged)
    Q_PROPERTY(bool streaming READ streaming NOTIFY stateChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY stateChanged)
    Q_PROPERTY(QString operatingMode READ operatingMode WRITE setOperatingMode NOTIFY stateChanged)
    Q_PROPERTY(int requestedRateHz READ requestedRateHz NOTIFY stateChanged)
    Q_PROPERTY(double actualRateHz READ actualRateHz NOTIFY telemetryUpdated)

    Q_PROPERTY(int activeSensorsCount READ activeSensorsCount NOTIFY telemetryUpdated)
    Q_PROPERTY(int activeMask READ activeMask NOTIFY telemetryUpdated)
    Q_PROPERTY(qulonglong latestSeq READ latestSeq NOTIFY telemetryUpdated)
    Q_PROPERTY(double latestTimestampS READ latestTimestampS NOTIFY telemetryUpdated)
    Q_PROPERTY(qulonglong droppedPackets READ droppedPackets NOTIFY telemetryUpdated)
    Q_PROPERTY(qulonglong totalPackets READ totalPackets NOTIFY telemetryUpdated)
    Q_PROPERTY(bool dataValid READ dataValid NOTIFY telemetryUpdated)
    Q_PROPERTY(double boardTempC READ boardTempC NOTIFY telemetryUpdated)
    Q_PROPERTY(double mcuTempC READ mcuTempC NOTIFY telemetryUpdated)

    Q_PROPERTY(double centerMagUt READ centerMagUt NOTIFY telemetryUpdated)
    Q_PROPERTY(double peakMagUt READ peakMagUt NOTIFY telemetryUpdated)
    Q_PROPERTY(double peakHoldUt READ peakHoldUt NOTIFY telemetryUpdated)
    Q_PROPERTY(double noiseRmsUt READ noiseRmsUt NOTIFY telemetryUpdated)
    Q_PROPERTY(double gradMagUtMm READ gradMagUtMm NOTIFY telemetryUpdated)
    Q_PROPERTY(double linkQualityPct READ linkQualityPct NOTIFY telemetryUpdated)
    Q_PROPERTY(qulonglong crcErrors READ crcErrors NOTIFY telemetryUpdated)
    Q_PROPERTY(qulonglong cobsErrors READ cobsErrors NOTIFY telemetryUpdated)
    Q_PROPERTY(QVariantList sensorRows READ sensorRows NOTIFY telemetryUpdated)

    // Earth Magnetic Compass (aligned array average - hard-iron offset)
    Q_PROPERTY(double compassHeadingDeg READ compassHeadingDeg NOTIFY telemetryUpdated)
    Q_PROPERTY(QString compassCardinal READ compassCardinal NOTIFY telemetryUpdated)
    Q_PROPERTY(double earthBxUt READ earthBxUt NOTIFY telemetryUpdated)
    Q_PROPERTY(double earthByUt READ earthByUt NOTIFY telemetryUpdated)
    Q_PROPERTY(double earthBzUt READ earthBzUt NOTIFY telemetryUpdated)
    Q_PROPERTY(double earthHorizUt READ earthHorizUt NOTIFY telemetryUpdated)
    Q_PROPERTY(double earthDipDeg READ earthDipDeg NOTIFY telemetryUpdated)
    Q_PROPERTY(bool compassCalibrating READ compassCalibrating NOTIFY stateChanged)
    Q_PROPERTY(bool compassCalibrated READ compassCalibrated NOTIFY stateChanged)
    Q_PROPERTY(int compassCalSamples READ compassCalSamples NOTIFY telemetryUpdated)

    Q_PROPERTY(bool isZeroed READ isZeroed NOTIFY stateChanged)
    Q_PROPERTY(bool sensorsEqualized READ sensorsEqualized NOTIFY stateChanged)
    Q_PROPERTY(int oversampleCount READ oversampleCount WRITE setOversampleCount NOTIFY stateChanged)
    Q_PROPERTY(int baselineSamples READ baselineSamples NOTIFY stateChanged)

    Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
    Q_PROPERTY(qulonglong recordedRows READ recordedRows NOTIFY recordingChanged)
    Q_PROPERTY(QString recordingFile READ recordingFile NOTIFY recordingChanged)
    Q_PROPERTY(QString lastExportPath READ lastExportPath NOTIFY exportCompleted)

    Q_PROPERTY(QVariantList usbPorts READ usbPorts NOTIFY portsChanged)
    Q_PROPERTY(QString selectedPort READ selectedPort WRITE selectUsbPort NOTIFY stateChanged)
    Q_PROPERTY(QString statusBanner READ statusBanner NOTIFY stateChanged)

    Q_PROPERTY(int boardOrientation READ boardOrientation WRITE setBoardOrientation NOTIFY stateChanged)
    Q_PROPERTY(QString boardOrientationLabel READ boardOrientationLabel NOTIFY stateChanged)
    Q_PROPERTY(QString terminalLog READ terminalLog NOTIFY terminalLogChanged)

    // Simulation parameters
    Q_PROPERTY(int simScenario READ simScenario WRITE setSimScenario NOTIFY simParamsChanged)
    Q_PROPERTY(double simSpeed READ simSpeed WRITE setSimSpeed NOTIFY simParamsChanged)
    Q_PROPERTY(double simNoiseUt READ simNoiseUt WRITE setSimNoiseUt NOTIFY simParamsChanged)
    Q_PROPERTY(double simStrength READ simStrength WRITE setSimStrength NOTIFY simParamsChanged)
    Q_PROPERTY(double simDipoleXMm READ simDipoleXMm NOTIFY simParamsChanged)
    Q_PROPERTY(double simDipoleYMm READ simDipoleYMm NOTIFY simParamsChanged)
    Q_PROPERTY(double simDipoleZMm READ simDipoleZMm NOTIFY simParamsChanged)
    Q_PROPERTY(int simSeed READ simSeed WRITE setSimSeed NOTIFY simParamsChanged)

    Q_PROPERTY(int uiRefreshHz READ uiRefreshHz WRITE setUiRefreshHz NOTIFY stateChanged)
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    Q_PROPERTY(int bufferCount READ bufferCount NOTIFY telemetryUpdated)
    Q_PROPERTY(int bufferCapacity READ bufferCapacity CONSTANT)

public:
    explicit StudioController(QObject* parent = nullptr);
    ~StudioController() override;

    void shutdown();

    bool latestSnapshot(magsense::core::MagFrame& outFrame) const;

    QString connectionState() const { return m_connectionState; }
    bool simulationActive() const { return m_simulationActive; }
    bool hardwareActive() const { return m_hardwareActive; }
    bool sourceActive() const { return m_simulationActive || m_hardwareActive; }
    bool streaming() const { return m_streaming; }
    bool paused() const { return m_paused; }
    QString operatingMode() const { return m_operatingMode; }
    int requestedRateHz() const { return m_requestedRateHz; }
    double actualRateHz() const { return m_actualRateHz; }

    int activeSensorsCount() const { return m_activeSensorsCount; }
    int activeMask() const { return m_activeMask; }
    qulonglong latestSeq() const { return m_latestSeq; }
    double latestTimestampS() const { return m_latestTimestampS; }
    qulonglong droppedPackets() const { return m_droppedPackets; }
    qulonglong totalPackets() const { return m_totalPackets; }
    bool dataValid() const { return m_dataValid; }
    double boardTempC() const { return m_boardTempC; }
    double mcuTempC() const { return m_mcuTempC; }

    double centerMagUt() const { return m_centerMagUt; }
    double peakMagUt() const { return m_peakMagUt; }
    double peakHoldUt() const { return m_peakHoldUt; }
    double noiseRmsUt() const { return m_noiseRmsUt; }
    double gradMagUtMm() const { return m_gradMagUtMm; }
    double linkQualityPct() const { return m_linkQualityPct; }
    qulonglong crcErrors() const { return m_crcErrors; }
    qulonglong cobsErrors() const { return m_cobsErrors; }
    QVariantList sensorRows() const { return m_sensorRows; }

    double compassHeadingDeg() const { return m_compassHeadingDeg; }
    QString compassCardinal() const { return m_compassCardinal; }
    double earthBxUt() const { return m_earthBxUt; }
    double earthByUt() const { return m_earthByUt; }
    double earthBzUt() const { return m_earthBzUt; }
    double earthHorizUt() const { return m_earthHorizUt; }
    double earthDipDeg() const { return m_earthDipDeg; }
    bool compassCalibrating() const { return m_compassCalibrating; }
    bool compassCalibrated() const { return m_compassCalibrated; }
    int compassCalSamples() const { return m_compassCalSamples; }

    bool isZeroed() const;
    bool sensorsEqualized() const;
    int oversampleCount() const { return m_oversampleCount.load(); }
    int baselineSamples() const;

    bool recording() const { return m_recorder.isRecording(); }
    qulonglong recordedRows() const { return static_cast<qulonglong>(m_recorder.recordedRows()); }
    QString recordingFile() const { return m_recorder.currentFilePath(); }
    QString lastExportPath() const { return m_lastExportPath; }

    QVariantList usbPorts() const { return m_usbPorts; }
    QString selectedPort() const { return m_usbSource.portName(); }
    QString statusBanner() const { return m_statusBanner; }

    int boardOrientation() const { return static_cast<int>(m_boardOrientation.load()); }
    QString boardOrientationLabel() const;
    QString terminalLog() const { return m_terminalLines.join(QStringLiteral("\n")); }

    int simScenario() const { return static_cast<int>(m_simSource.scenario()); }
    double simSpeed() const { return m_simSource.speedScale(); }
    double simNoiseUt() const { return m_simSource.noiseUt(); }
    double simStrength() const { return m_simSource.dipoleStrength(); }
    double simDipoleXMm() const { return m_simSource.dipoleXMm(); }
    double simDipoleYMm() const { return m_simSource.dipoleYMm(); }
    double simDipoleZMm() const { return m_simSource.dipoleZMm(); }
    int simSeed() const { return static_cast<int>(m_simSource.seed()); }

    int uiRefreshHz() const { return m_uiRefreshHz; }
    QString appVersion() const { return QStringLiteral("0.2.0-usb-term"); }
    int bufferCount() const { return static_cast<int>(m_ringBuffer.count()); }
    int bufferCapacity() const { return static_cast<int>(m_ringBuffer.capacity()); }

public slots:
    void enterSimulationMode();
    void exitToDisconnected();
    void startAcquisition();
    void pauseAcquisition();
    void stopAcquisition();
    void resetSimulation();

    void setSampleRateHz(int hz);
    void setOperatingMode(const QString& mode);
    void setUiRefreshHz(int hz);

    void setSimScenario(int scenarioIndex);
    void setSimSpeed(double speed);
    void setSimNoiseUt(double noiseUt);
    void setSimStrength(double strength);
    void setSimDipolePos(double xMm, double yMm, double zMm);
    void setSimSeed(int seed);

    void zeroBaseline();
    void clearBaseline();
    void equalizeSensors();
    void clearEqualizeSensors();
    void setOversampleCount(int count);
    void cycleOversample();
    void toggleCompassCalibration();
    void clearCompassCalibration();
    void toggleRecording();
    void refreshUsbPorts();
    void selectUsbPort(const QString& portName);
    void attemptHardwareConnect();
    void degaussHardware();
    void runHardwareDiagnostics();
    void setBoardOrientation(int orientIndex);
    void clearTerminalLog();
    void resetPeakHold();
    QString exportTelemetryCsv(const QString& targetDir = QString());
    QString formatFieldUt(double valueUt, int decimals = 1) const;

signals:
    void stateChanged();
    void telemetryUpdated();
    void recordingChanged();
    void portsChanged();
    void simParamsChanged();
    void terminalLogChanged();
    void uiRefreshTick();
    void exportCompleted(bool ok, const QString& path, const QString& message);

private slots:
    void onUiTimer();

private:
    void ingestRawFrame(const magsense::core::MagFrame& rawFrame);
    void resetDisplayedTelemetry();
    void appendLog(const QString& line);

    magsense::core::MultiChannelRingBuffer m_ringBuffer{2000};
    magsense::core::CalibrationProcessor m_calibration;
    magsense::hal::SimulationDataSource m_simSource;
    magsense::hal::UsbDataSource m_usbSource;
    magsense::hal::IDataSource* m_activeSource = nullptr;
    magsense::recording::SessionRecorder m_recorder;

    std::atomic<int> m_boardOrientation{static_cast<int>(magsense::core::BoardOrientation::UsbLeftAligned)};
    std::atomic<int> m_oversampleCount{1};

    mutable std::mutex m_frameMutex;
    magsense::core::MagFrame m_latestCalibratedFrame{};
    magsense::core::MagFrame m_latestAlignedFrame{};
    double m_peakHoldLocked = 0.0;
    bool m_hasLatestFrame = false;

    mutable std::mutex m_calibMutex;

    std::atomic<uint64_t> m_framesSinceTick{0};
    std::atomic<uint64_t> m_totalPacketsAtomic{0};
    std::atomic<uint64_t> m_droppedPacketsAtomic{0};
    uint64_t m_expectedNextSeq = 0;
    bool m_hasExpectedSeq = false;
    std::chrono::steady_clock::time_point m_rateWindowStart;
    std::atomic<uint64_t> m_rateWindowFrames{0};

    QTimer m_uiTimer;
    int m_uiRefreshHz = 33;

    // UI-thread cached QML state
    QString m_connectionState = QStringLiteral("Disconnected");
    bool m_simulationActive = false;
    bool m_hardwareActive = false;
    bool m_streaming = false;
    bool m_paused = false;
    QString m_operatingMode = QStringLiteral("Stationary");
    int m_requestedRateHz = 100;
    double m_actualRateHz = 0.0;

    int m_activeSensorsCount = 0;
    int m_activeMask = 0;
    qulonglong m_latestSeq = 0;
    double m_latestTimestampS = 0.0;
    qulonglong m_droppedPackets = 0;
    qulonglong m_totalPackets = 0;
    bool m_dataValid = false;
    double m_boardTempC = 0.0;
    double m_mcuTempC = 0.0;

    double m_centerMagUt = 0.0;
    double m_peakMagUt = 0.0;
    double m_peakHoldUt = 0.0;
    double m_noiseRmsUt = 0.0;
    double m_gradMagUtMm = 0.0;
    double m_linkQualityPct = 0.0;
    qulonglong m_crcErrors = 0;
    qulonglong m_cobsErrors = 0;
    QVariantList m_sensorRows;
    QString m_lastExportPath;

    // Compass & 360-degree hard-iron calibration state
    double m_compassHeadingDeg = 0.0;
    QString m_compassCardinal = QStringLiteral("N");
    double m_earthBxUt = 0.0;
    double m_earthByUt = 0.0;
    double m_earthBzUt = 0.0;
    double m_earthHorizUt = 0.0;
    double m_earthDipDeg = 0.0;
    bool m_compassCalibrating = false;
    bool m_compassCalibrated = false;
    int m_compassCalSamples = 0;
    std::array<float, 3> m_compassOffsetUt{};
    std::array<float, 3> m_compassMinUt{};
    std::array<float, 3> m_compassMaxUt{};
    QVariantList m_usbPorts;
    QString m_statusBanner = QStringLiteral("Standby. Attach Megnito USB or enter Simulation.");
    QStringList m_terminalLines;
};

} // namespace magsense::app
