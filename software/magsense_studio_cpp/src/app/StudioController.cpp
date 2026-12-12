#include "app/StudioController.hpp"
#include "core/SpatialField.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTextStream>
#include <QVariantMap>
#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>

namespace magsense::app {

namespace {

struct ControllerUiCache {
    uint64_t lastTotalPackets = 0;
    uint64_t lastUiSeq = 0;
    uint64_t calibOrOrientGen = 0;
    uint64_t lastProcessedGen = 0;
    bool hasProcessedFrame = false;
};

std::mutex g_uiCacheMutex;
std::unordered_map<const StudioController*, ControllerUiCache> g_uiCacheMap;

void bumpControllerCacheGen(const StudioController* self, bool resetFrame) {
    std::lock_guard<std::mutex> lock(g_uiCacheMutex);
    auto& cache = g_uiCacheMap[self];
    ++cache.calibOrOrientGen;
    if (resetFrame) {
        cache.hasProcessedFrame = false;
        cache.lastTotalPackets = 0;
        cache.lastUiSeq = 0;
    }
}

void computeCrossPeakAndGrad(const std::array<float, magsense::core::kSensorCount>& mags,
                             uint8_t activeMask,
                             double& outPeakUt,
                             double& outGradMagUtMm) {
    const uint8_t mask = static_cast<uint8_t>(activeMask & 0x1Fu);
    std::array<bool, magsense::core::kSensorCount> active{};
    std::array<float, magsense::core::kSensorCount> vals = mags;

    float activeSum = 0.0f;
    int activeCnt = 0;
    float actMax = -std::numeric_limits<float>::infinity();
    for (std::size_t i = 0; i < magsense::core::kSensorCount; ++i) {
        active[i] = (mask & (1u << i)) != 0u;
        if (active[i]) {
            activeSum += vals[i];
            ++activeCnt;
            if (vals[i] > actMax) {
                actMax = vals[i];
            }
        }
    }

    if (activeCnt == 0) {
        actMax = mags[0];
    } else {
        const float fallbackVal = active[0] ? vals[0] : (activeSum / static_cast<float>(activeCnt));
        for (std::size_t i = 0; i < magsense::core::kSensorCount; ++i) {
            if (!active[i]) {
                vals[i] = fallbackVal;
            }
        }
    }

    float gradX = 0.0f;
    if (active[3] && active[4])      gradX = (vals[3] - vals[4]) / 40.0f;
    else if (active[3] && active[0]) gradX = (vals[3] - vals[0]) / 20.0f;
    else if (active[0] && active[4]) gradX = (vals[0] - vals[4]) / 20.0f;

    float gradY = 0.0f;
    if (active[2] && active[1])      gradY = (vals[2] - vals[1]) / 40.0f;
    else if (active[2] && active[0]) gradY = (vals[2] - vals[0]) / 20.0f;
    else if (active[0] && active[1]) gradY = (vals[0] - vals[1]) / 20.0f;

    outPeakUt = static_cast<double>(actMax);
    outGradMagUtMm = static_cast<double>(std::hypot(gradX, gradY));
}

} // namespace

StudioController::StudioController(QObject* parent)
    : QObject(parent)
    , m_rateWindowStart(std::chrono::steady_clock::now()) {
    m_simSource.setDirectFrameSink([this](const magsense::core::MagFrame& frame) {
        ingestRawFrame(frame);
    });
    m_usbSource.setDirectFrameSink([this](const magsense::core::MagFrame& frame) {
        ingestRawFrame(frame);
    });

    connect(&m_usbSource, &magsense::hal::UsbDataSource::diagnosticMessage,
            this, [this](const QString& line) {
                appendLog(line);
            });
    connect(&m_usbSource, &magsense::hal::IDataSource::statusChanged,
            this, [this](bool connected, const QString& status) {
                if (connected && !m_hardwareActive && !m_simulationActive
                    && m_connectionState == QStringLiteral("Connecting")) {
                    m_activeSource = &m_usbSource;
                    m_hardwareActive = true;
                    m_streaming = true;
                    m_paused = false;
                    m_rateWindowStart = std::chrono::steady_clock::now();
                    m_connectionState = QStringLiteral("Connected");
                    m_statusBanner = QStringLiteral("USB-V2 connected: %1 @ %2 Hz")
                                         .arg(m_usbSource.portName())
                                         .arg(m_requestedRateHz);
                    appendLog(QStringLiteral("[USB] Connected %1 @ %2 Hz | align=%3")
                              .arg(m_usbSource.portName())
                              .arg(m_requestedRateHz)
                              .arg(boardOrientationLabel()));
                    emit stateChanged();
                    emit telemetryUpdated();
                } else if (!connected && m_connectionState == QStringLiteral("Connecting")
                           && !status.isEmpty()) {
                    m_statusBanner = status;
                    emit stateChanged();
                }
            });
    connect(&m_usbSource, &magsense::hal::UsbDataSource::errorOccurred,
            this, [this](const QString& err) {
                appendLog(QStringLiteral("[USB-ERR] ") + err);
                if (m_hardwareActive && !m_usbSource.isRunning() && !m_usbSource.isPaused()) {
                    m_hardwareActive = false;
                    m_streaming = false;
                    m_paused = false;
                    m_actualRateHz = 0.0;
                    m_connectionState = QStringLiteral("Disconnected");
                    m_statusBanner = err;
                    emit stateChanged();
                    emit telemetryUpdated();
                }
            });

    m_activeSource = &m_simSource;

    connect(&m_uiTimer, &QTimer::timeout, this, &StudioController::onUiTimer);
    m_uiTimer.start(1000 / m_uiRefreshHz);

    resetDisplayedTelemetry();
    refreshUsbPorts();
    appendLog(QStringLiteral("[SYS] MagSense Studio ready | Axis align=%1").arg(boardOrientationLabel()));
}

StudioController::~StudioController() {
    shutdown();
    std::lock_guard<std::mutex> lock(g_uiCacheMutex);
    g_uiCacheMap.erase(this);
}

void StudioController::shutdown() {
    m_uiTimer.stop();
    m_simSource.stop();
    m_usbSource.stop();
    m_recorder.stopRecording();
}

void StudioController::appendLog(const QString& line) {
    const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
    m_terminalLines.append(QStringLiteral("[%1] %2").arg(ts, line));
    while (m_terminalLines.size() > 90) {
        m_terminalLines.removeFirst();
    }
    emit terminalLogChanged();
}

void StudioController::clearTerminalLog() {
    m_terminalLines.clear();
    emit terminalLogChanged();
}

QString StudioController::boardOrientationLabel() const {
    return QString::fromLatin1(magsense::core::boardOrientationLabel(
        static_cast<magsense::core::BoardOrientation>(m_boardOrientation.load())));
}

bool StudioController::latestSnapshot(magsense::core::MagFrame& outFrame) const {
    const int avgN = std::clamp(m_oversampleCount.load(), 1, 16);
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        if (!m_hasLatestFrame) {
            return false;
        }
        outFrame = m_latestCalibratedFrame;
    }
    if (avgN > 1) {
        const auto frames = m_ringBuffer.getChronological(static_cast<std::size_t>(avgN));
        if (frames.size() >= 2) {
            std::array<std::array<double, 3>, magsense::core::kSensorCount> accum{};
            std::array<int, magsense::core::kSensorCount> counts{};
            for (const auto& rf : frames) {
                for (std::size_t s = 0; s < magsense::core::kSensorCount; ++s) {
                    if ((rf.activeMask & (1u << s)) != 0u) {
                        accum[s][0] += static_cast<double>(rf.magXyzUt[s][0]);
                        accum[s][1] += static_cast<double>(rf.magXyzUt[s][1]);
                        accum[s][2] += static_cast<double>(rf.magXyzUt[s][2]);
                        ++counts[s];
                    }
                }
            }
            for (std::size_t s = 0; s < magsense::core::kSensorCount; ++s) {
                if (counts[s] > 0) {
                    const double inv = 1.0 / static_cast<double>(counts[s]);
                    outFrame.magXyzUt[s][0] = static_cast<float>(accum[s][0] * inv);
                    outFrame.magXyzUt[s][1] = static_cast<float>(accum[s][1] * inv);
                    outFrame.magXyzUt[s][2] = static_cast<float>(accum[s][2] * inv);
                }
            }
        }
    }
    return true;
}

void StudioController::resetDisplayedTelemetry() {
    QVariantList rows;
    for (std::size_t i = 0; i < magsense::core::kSensorCount; ++i) {
        QVariantMap m;
        m[QStringLiteral("index")] = static_cast<int>(i);
        m[QStringLiteral("name")] = QString::fromLatin1(magsense::core::kSensorNames[i]);
        m[QStringLiteral("xMm")] = static_cast<double>(magsense::core::kSensorPositionsMm[i][0]);
        m[QStringLiteral("yMm")] = static_cast<double>(magsense::core::kSensorPositionsMm[i][1]);
        m[QStringLiteral("bx")] = 0.0;
        m[QStringLiteral("by")] = 0.0;
        m[QStringLiteral("bz")] = 0.0;
        m[QStringLiteral("mag")] = 0.0;
        m[QStringLiteral("active")] = false;
        rows.append(m);
    }
    m_sensorRows = rows;
    m_activeSensorsCount = 0;
    m_activeMask = 0;
    m_latestSeq = 0;
    m_latestTimestampS = 0.0;
    m_droppedPackets = 0;
    m_totalPackets = 0;
    m_dataValid = false;
    m_boardTempC = 0.0;
    m_mcuTempC = 0.0;
    m_centerMagUt = 0.0;
    m_peakMagUt = 0.0;
    m_peakHoldUt = 0.0;
    m_noiseRmsUt = 0.0;
    m_gradMagUtMm = 0.0;
    m_linkQualityPct = 0.0;
    m_crcErrors = 0;
    m_cobsErrors = 0;
    m_compassHeadingDeg = 0.0;
    m_compassCardinal = QStringLiteral("--");
    m_earthBxUt = 0.0;
    m_earthByUt = 0.0;
    m_earthBzUt = 0.0;
    m_earthHorizUt = 0.0;
    m_earthDipDeg = 0.0;
    m_actualRateHz = 0.0;
}

void StudioController::ingestRawFrame(const magsense::core::MagFrame& rawFrame) {
    if (m_hasExpectedSeq && rawFrame.seq > m_expectedNextSeq) {
        m_droppedPacketsAtomic.fetch_add(rawFrame.seq - m_expectedNextSeq);
    }
    m_expectedNextSeq = rawFrame.seq + 1;
    m_hasExpectedSeq = true;
    m_totalPacketsAtomic.fetch_add(1);
    m_rateWindowFrames.fetch_add(1);
    m_framesSinceTick.fetch_add(1);

    const auto orient = static_cast<magsense::core::BoardOrientation>(m_boardOrientation.load());
    const magsense::core::MagFrame aligned = magsense::core::alignHardwareFrameToBoard(rawFrame, orient);

    magsense::core::MagFrame calibrated;
    {
        std::lock_guard<std::mutex> lock(m_calibMutex);
        calibrated = m_calibration.applyFrame(aligned);
    }

    double framePeak = 0.0;
    for (std::size_t i = 0; i < magsense::core::kSensorCount; ++i) {
        if ((calibrated.activeMask & (1u << i)) != 0u) {
            const double bx = calibrated.magXyzUt[i][0];
            const double by = calibrated.magXyzUt[i][1];
            const double bz = calibrated.magXyzUt[i][2];
            const double mag = std::sqrt(bx * bx + by * by + bz * bz);
            if (mag > framePeak) {
                framePeak = mag;
            }
        }
    }

    m_ringBuffer.push(calibrated);
    m_recorder.recordFrame(aligned);

    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        m_latestAlignedFrame = aligned;
        m_latestCalibratedFrame = calibrated;
        if (framePeak > m_peakHoldLocked) {
            m_peakHoldLocked = framePeak;
        }
        m_hasLatestFrame = true;
    }
}

void StudioController::onUiTimer() {
    bool rateUpdated = false;
    const auto now = std::chrono::steady_clock::now();
    const double dt = std::chrono::duration<double>(now - m_rateWindowStart).count();
    if (dt >= 0.35) {
        const uint64_t frames = m_rateWindowFrames.exchange(0);
        const double newRate = m_streaming ? (static_cast<double>(frames) / dt) : 0.0;
        if (std::abs(newRate - m_actualRateHz) > 1e-6) {
            m_actualRateHz = newRate;
            rateUpdated = true;
        }
        m_rateWindowStart = now;
    }

    if (!sourceActive()) {
        if (rateUpdated) {
            emit telemetryUpdated();
        }
        if (m_recorder.isRecording()) {
            emit recordingChanged();
        }
        return;
    }

    const uint64_t newFrames = m_framesSinceTick.exchange(0);
    const uint64_t totalPkts = m_totalPacketsAtomic.load();
    const uint64_t crcErr = m_hardwareActive ? m_usbSource.crcErrors() : 0ull;
    const uint64_t cobsErr = m_hardwareActive ? m_usbSource.cobsErrors() : 0ull;

    ControllerUiCache cacheSnapshot{};
    {
        std::lock_guard<std::mutex> lock(g_uiCacheMutex);
        cacheSnapshot = g_uiCacheMap[this];
    }

    const bool frameUnchanged = cacheSnapshot.hasProcessedFrame
        && (newFrames == 0)
        && (totalPkts == cacheSnapshot.lastTotalPackets)
        && (cacheSnapshot.lastProcessedGen == cacheSnapshot.calibOrOrientGen);

    if (frameUnchanged) {
        const bool errChanged = (static_cast<qulonglong>(crcErr) != m_crcErrors)
                             || (static_cast<qulonglong>(cobsErr) != m_cobsErrors);
        if (errChanged) {
            m_crcErrors = static_cast<qulonglong>(crcErr);
            m_cobsErrors = static_cast<qulonglong>(cobsErr);
            const double sensorRatio = static_cast<double>(m_activeSensorsCount) / static_cast<double>(magsense::core::kSensorCount);
            const double goodPkts = static_cast<double>(m_totalPackets);
            const double badPkts = static_cast<double>(m_droppedPackets + m_crcErrors + m_cobsErrors);
            const double pktRatio = (goodPkts + badPkts > 0.0) ? (goodPkts / (goodPkts + badPkts)) : 1.0;
            m_linkQualityPct = std::clamp(100.0 * sensorRatio * pktRatio, 0.0, 100.0);
        }
        if (rateUpdated || errChanged) {
            emit telemetryUpdated();
        }
        if (m_recorder.isRecording()) {
            emit recordingChanged();
        }
        return;
    }

    magsense::core::MagFrame f;
    if (latestSnapshot(f)) {
        if (cacheSnapshot.hasProcessedFrame
            && (f.seq == cacheSnapshot.lastUiSeq)
            && (totalPkts == cacheSnapshot.lastTotalPackets)
            && (cacheSnapshot.lastProcessedGen == cacheSnapshot.calibOrOrientGen)) {
            if (rateUpdated) {
                emit telemetryUpdated();
            }
            if (m_recorder.isRecording()) {
                emit recordingChanged();
            }
            return;
        }

        const auto mags = f.magnitudesUt();
        double peakUt = 0.0;
        double gradMag = 0.0;
        computeCrossPeakAndGrad(mags, f.activeMask, peakUt, gradMag);

        m_activeSensorsCount = f.activeSensorCount();
        m_activeMask = f.activeMask;
        m_latestSeq = static_cast<qulonglong>(f.seq);
        m_latestTimestampS = f.timestampS;
        m_droppedPackets = static_cast<qulonglong>(m_droppedPacketsAtomic.load());
        m_totalPackets = static_cast<qulonglong>(totalPkts);
        m_dataValid = f.valid;
        m_boardTempC = f.boardTempC;
        m_mcuTempC = f.mcuTempC;
        m_centerMagUt = mags[0];
        m_peakMagUt = peakUt;
        {
            std::lock_guard<std::mutex> lock(m_frameMutex);
            m_peakHoldUt = std::max(m_peakHoldLocked, m_peakMagUt);
            m_peakHoldLocked = m_peakHoldUt;
        }
        m_gradMagUtMm = gradMag;

        // Rolling 32-frame DC-invariant 3-axis RMS noise floor (uT)
        const auto recent = m_ringBuffer.getChronological(32);
        if (recent.size() >= 4) {
            double sensorRmsSum = 0.0;
            int sensorRmsCount = 0;
            for (std::size_t s = 0; s < magsense::core::kSensorCount; ++s) {
                double sx = 0.0, sy = 0.0, sz = 0.0;
                int n = 0;
                for (const auto& rf : recent) {
                    if ((rf.activeMask & (1u << s)) != 0u) {
                        sx += rf.magXyzUt[s][0];
                        sy += rf.magXyzUt[s][1];
                        sz += rf.magXyzUt[s][2];
                        ++n;
                    }
                }
                if (n >= 4) {
                    const double mx = sx / n;
                    const double my = sy / n;
                    const double mz = sz / n;
                    double vx = 0.0, vy = 0.0, vz = 0.0;
                    for (const auto& rf : recent) {
                        if ((rf.activeMask & (1u << s)) != 0u) {
                            const double dx = rf.magXyzUt[s][0] - mx;
                            const double dy = rf.magXyzUt[s][1] - my;
                            const double dz = rf.magXyzUt[s][2] - mz;
                            vx += dx * dx;
                            vy += dy * dy;
                            vz += dz * dz;
                        }
                    }
                    const double denom = static_cast<double>(n - 1);
                    const double sRms = std::sqrt(((vx + vy + vz) / denom) / 3.0);
                    sensorRmsSum += sRms;
                    ++sensorRmsCount;
                }
            }
            m_noiseRmsUt = (sensorRmsCount > 0) ? (sensorRmsSum / sensorRmsCount) : 0.0;
        } else {
            m_noiseRmsUt = 0.0;
        }

        m_crcErrors = static_cast<qulonglong>(crcErr);
        m_cobsErrors = static_cast<qulonglong>(cobsErr);
        const double sensorRatio = static_cast<double>(m_activeSensorsCount) / static_cast<double>(magsense::core::kSensorCount);
        const double goodPkts = static_cast<double>(m_totalPackets);
        const double badPkts = static_cast<double>(m_droppedPackets + m_crcErrors + m_cobsErrors);
        const double pktRatio = (goodPkts + badPkts > 0.0) ? (goodPkts / (goodPkts + badPkts)) : 1.0;
        m_linkQualityPct = std::clamp(100.0 * sensorRatio * pktRatio, 0.0, 100.0);

        QVariantList rows;
        rows.reserve(static_cast<qsizetype>(magsense::core::kSensorCount));
        for (std::size_t i = 0; i < magsense::core::kSensorCount; ++i) {
            QVariantMap m;
            m[QStringLiteral("index")] = static_cast<int>(i);
            m[QStringLiteral("name")] = QString::fromLatin1(magsense::core::kSensorNames[i]);
            m[QStringLiteral("xMm")] = static_cast<double>(magsense::core::kSensorPositionsMm[i][0]);
            m[QStringLiteral("yMm")] = static_cast<double>(magsense::core::kSensorPositionsMm[i][1]);
            m[QStringLiteral("bx")] = static_cast<double>(f.magXyzUt[i][0]);
            m[QStringLiteral("by")] = static_cast<double>(f.magXyzUt[i][1]);
            m[QStringLiteral("bz")] = static_cast<double>(f.magXyzUt[i][2]);
            m[QStringLiteral("mag")] = static_cast<double>(mags[i]);
            m[QStringLiteral("active")] = ((f.activeMask & (1u << i)) != 0u);
            rows.append(m);
        }
        m_sensorRows = rows;

        // Compute Earth magnetic compass from un-zeroed aligned frame (unaffected by anomaly tare)
        magsense::core::MagFrame rawAligned{};
        {
            std::lock_guard<std::mutex> lock(m_frameMutex);
            rawAligned = m_latestAlignedFrame;
        }
        double sumX = 0.0, sumY = 0.0, sumZ = 0.0;
        int nAct = 0;
        for (std::size_t i = 0; i < magsense::core::kSensorCount; ++i) {
            if ((rawAligned.activeMask & (1u << i)) != 0u) {
                sumX += rawAligned.magXyzUt[i][0];
                sumY += rawAligned.magXyzUt[i][1];
                sumZ += rawAligned.magXyzUt[i][2];
                ++nAct;
            }
        }
        if (nAct > 0) {
            const float mx = static_cast<float>(sumX / nAct);
            const float my = static_cast<float>(sumY / nAct);
            const float mz = static_cast<float>(sumZ / nAct);

            if (m_compassCalibrating) {
                if (m_compassCalSamples == 0) {
                    m_compassMinUt = {mx, my, mz};
                    m_compassMaxUt = {mx, my, mz};
                } else {
                    m_compassMinUt[0] = std::min(m_compassMinUt[0], mx);
                    m_compassMinUt[1] = std::min(m_compassMinUt[1], my);
                    m_compassMinUt[2] = std::min(m_compassMinUt[2], mz);
                    m_compassMaxUt[0] = std::max(m_compassMaxUt[0], mx);
                    m_compassMaxUt[1] = std::max(m_compassMaxUt[1], my);
                    m_compassMaxUt[2] = std::max(m_compassMaxUt[2], mz);
                }
                ++m_compassCalSamples;
                m_compassOffsetUt[0] = 0.5f * (m_compassMinUt[0] + m_compassMaxUt[0]);
                m_compassOffsetUt[1] = 0.5f * (m_compassMinUt[1] + m_compassMaxUt[1]);
                m_compassOffsetUt[2] = 0.5f * (m_compassMinUt[2] + m_compassMaxUt[2]);
                m_compassCalibrated = true;
            }

            m_earthBxUt = mx - m_compassOffsetUt[0];
            m_earthByUt = my - m_compassOffsetUt[1];
            m_earthBzUt = mz - m_compassOffsetUt[2];
            m_earthHorizUt = std::hypot(m_earthBxUt, m_earthByUt);
            constexpr double kRad2Deg = 180.0 / 3.14159265358979323846;
            m_earthDipDeg = std::atan2(-m_earthBzUt, std::max(1e-3, m_earthHorizUt)) * kRad2Deg;
            double hdg = std::atan2(-m_earthBxUt, m_earthByUt) * kRad2Deg;
            if (hdg < 0.0) hdg += 360.0;
            m_compassHeadingDeg = hdg;
            static constexpr const char* kDirs[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
            const int dIdx = static_cast<int>(std::floor((hdg + 22.5) / 45.0)) % 8;
            m_compassCardinal = QLatin1String(kDirs[dIdx]);
        }

        {
            std::lock_guard<std::mutex> lock(g_uiCacheMutex);
            auto& cache = g_uiCacheMap[this];
            cache.lastTotalPackets = totalPkts;
            cache.lastUiSeq = f.seq;
            cache.lastProcessedGen = cacheSnapshot.calibOrOrientGen;
            cache.hasProcessedFrame = true;
        }
    } else {
        if (rateUpdated) {
            emit telemetryUpdated();
        }
        if (m_recorder.isRecording()) {
            emit recordingChanged();
        }
        return;
    }

    emit telemetryUpdated();
    if (m_recorder.isRecording()) {
        emit recordingChanged();
    }
    emit uiRefreshTick();
}

void StudioController::enterSimulationMode() {
    if (m_hardwareActive) {
        m_usbSource.stop();
        m_hardwareActive = false;
    }
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        m_hasLatestFrame = false;
        m_peakHoldLocked = 0.0;
    }
    m_peakHoldUt = 0.0;
    m_noiseRmsUt = 0.0;
    m_linkQualityPct = 0.0;
    m_crcErrors = 0;
    m_cobsErrors = 0;
    m_ringBuffer.clear();
    m_totalPacketsAtomic.store(0);
    m_droppedPacketsAtomic.store(0);
    m_framesSinceTick.store(0);
    m_hasExpectedSeq = false;
    bumpControllerCacheGen(this, true);
    m_activeSource = &m_simSource;
    m_simulationActive = true;
    m_connectionState = QStringLiteral("Simulation Mode");
    m_statusBanner = QStringLiteral("Simulation Mode active — synthetic 5-sensor field running.");
    appendLog(QStringLiteral("[MODE] Switched to Simulation (%1 Hz)").arg(m_requestedRateHz));
    startAcquisition();
}

void StudioController::exitToDisconnected() {
    stopAcquisition();
    m_simulationActive = false;
    m_hardwareActive = false;
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        m_hasLatestFrame = false;
        m_peakHoldLocked = 0.0;
    }
    m_ringBuffer.clear();
    m_framesSinceTick.store(0);
    bumpControllerCacheGen(this, true);
    m_connectionState = QStringLiteral("Disconnected");
    m_statusBanner = QStringLiteral("Disconnected. Attach Megnito USB or enter Simulation.");
    resetDisplayedTelemetry();
    appendLog(QStringLiteral("[MODE] Disconnected"));
    emit stateChanged();
    emit telemetryUpdated();
    emit uiRefreshTick();
}

void StudioController::startAcquisition() {
    if (m_hardwareActive) {
        m_activeSource = &m_usbSource;
        m_usbSource.start();
        if (!m_usbSource.isRunning()) {
            m_hardwareActive = false;
            m_streaming = false;
            m_paused = false;
            m_connectionState = QStringLiteral("Disconnected");
            emit stateChanged();
            return;
        }
        m_connectionState = QStringLiteral("Connected");
        m_statusBanner = QStringLiteral("USB-V2 live on %1 @ %2 Hz").arg(m_usbSource.portName()).arg(m_requestedRateHz);
    } else {
        m_activeSource = &m_simSource;
        if (!m_simulationActive) {
            m_simulationActive = true;
            m_connectionState = QStringLiteral("Simulation Mode");
        }
        m_simSource.start();
        m_statusBanner = QStringLiteral("Simulation streaming at %1 Hz").arg(m_requestedRateHz);
    }
    m_streaming = true;
    m_paused = false;
    m_rateWindowStart = std::chrono::steady_clock::now();
    m_rateWindowFrames.store(0);
    emit stateChanged();
}

void StudioController::pauseAcquisition() {
    if (!sourceActive()) {
        return;
    }
    if (m_hardwareActive) {
        m_usbSource.pause();
        m_statusBanner = QStringLiteral("USB-V2 paused (%1)").arg(m_usbSource.portName());
    } else {
        m_simSource.pause();
        m_statusBanner = QStringLiteral("Simulation paused");
    }
    m_streaming = false;
    m_paused = true;
    m_actualRateHz = 0.0;
    emit stateChanged();
    emit telemetryUpdated();
}

void StudioController::stopAcquisition() {
    m_simSource.stop();
    m_usbSource.stop();
    m_streaming = false;
    m_paused = false;
    m_actualRateHz = 0.0;
    m_hasExpectedSeq = false;
    if (m_hardwareActive) {
        m_hardwareActive = false;
        m_connectionState = QStringLiteral("Disconnected");
    }
    m_statusBanner = m_simulationActive
        ? QStringLiteral("Simulation stopped (standby)")
        : QStringLiteral("Disconnected");
    emit stateChanged();
    emit telemetryUpdated();
}

void StudioController::resetSimulation() {
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        m_peakHoldLocked = 0.0;
    }
    m_peakHoldUt = 0.0;
    m_noiseRmsUt = 0.0;
    m_ringBuffer.clear();
    m_totalPacketsAtomic.store(0);
    m_droppedPacketsAtomic.store(0);
    m_rateWindowFrames.store(0);
    m_framesSinceTick.store(0);
    m_hasExpectedSeq = false;
    bumpControllerCacheGen(this, true);
    m_simSource.resetSimulation();
    emit telemetryUpdated();
    emit uiRefreshTick();
}

void StudioController::setSampleRateHz(int hz) {
    const int clamped = std::clamp(hz, 10, 1000);
    m_requestedRateHz = clamped;
    m_simSource.setSampleRateHz(clamped);
    m_usbSource.setSampleRateHz(clamped);
    m_rateWindowStart = std::chrono::steady_clock::now();
    m_rateWindowFrames.store(0);
    if (m_streaming) {
        m_statusBanner = m_hardwareActive
            ? QStringLiteral("USB-V2 live on %1 @ %2 Hz").arg(m_usbSource.portName()).arg(clamped)
            : QStringLiteral("Simulation streaming at %1 Hz").arg(clamped);
    }
    emit stateChanged();
}

void StudioController::setOperatingMode(const QString& mode) {
    const QString normalized = (mode.compare(QStringLiteral("Scanning"), Qt::CaseInsensitive) == 0)
        ? QStringLiteral("Scanning")
        : QStringLiteral("Stationary");
    if (normalized != m_operatingMode) {
        m_operatingMode = normalized;
        emit stateChanged();
    }
}

void StudioController::setUiRefreshHz(int hz) {
    const int clamped = std::clamp(hz, 15, 60);
    if (clamped != m_uiRefreshHz) {
        m_uiRefreshHz = clamped;
        m_uiTimer.setInterval(1000 / m_uiRefreshHz);
        emit stateChanged();
    }
}

void StudioController::setSimScenario(int scenarioIndex) {
    const int clamped = std::clamp(scenarioIndex, 0, 4);
    m_simSource.setScenario(static_cast<magsense::hal::SimScenario>(clamped));
    emit simParamsChanged();
}

void StudioController::setSimSpeed(double speed) {
    m_simSource.setSpeedScale(speed);
    emit simParamsChanged();
}

void StudioController::setSimNoiseUt(double noiseUt) {
    m_simSource.setNoiseUt(noiseUt);
    emit simParamsChanged();
}

void StudioController::setSimStrength(double strength) {
    m_simSource.setDipoleStrength(strength);
    emit simParamsChanged();
}

void StudioController::setSimDipolePos(double xMm, double yMm, double zMm) {
    m_simSource.setDipolePositionMm(xMm, yMm, zMm);
    emit simParamsChanged();
}

void StudioController::setSimSeed(int seed) {
    m_simSource.setSeed(static_cast<uint64_t>(std::max(0, seed)));
    emit simParamsChanged();
}

bool StudioController::isZeroed() const {
    std::lock_guard<std::mutex> lock(m_calibMutex);
    return m_calibration.isZeroed();
}

bool StudioController::sensorsEqualized() const {
    std::lock_guard<std::mutex> lock(m_calibMutex);
    return m_calibration.isEqualized();
}

int StudioController::baselineSamples() const {
    std::lock_guard<std::mutex> lock(m_calibMutex);
    return m_calibration.baselineSamples();
}

void StudioController::zeroBaseline() {
    const auto recent = m_ringBuffer.getChronological(25);
    if (recent.empty()) {
        appendLog(QStringLiteral("[CAL] No frames in buffer to zero-tare."));
        return;
    }
    std::vector<std::array<std::array<float, 3>, magsense::core::kSensorCount>> rawList;
    rawList.reserve(recent.size());
    {
        std::lock_guard<std::mutex> lock(m_calibMutex);
        const auto& offs = m_calibration.offsetsUt();
        for (const auto& f : recent) {
            auto r = f.magXyzUt;
            for (std::size_t s = 0; s < 5; ++s) {
                for (std::size_t a = 0; a < 3; ++a) {
                    r[s][a] += offs[s][a];
                }
            }
            rawList.push_back(r);
        }
        m_calibration.captureZero(rawList);
    }
    appendLog(QStringLiteral("[CAL] Zero-tare captured (%1 frames).").arg(static_cast<int>(recent.size())));
    bumpControllerCacheGen(this, false);
    resetPeakHold();
    emit stateChanged();
    emit uiRefreshTick();
}

void StudioController::clearBaseline() {
    {
        std::lock_guard<std::mutex> lock(m_calibMutex);
        m_calibration.clearZero();
    }
    appendLog(QStringLiteral("[CAL] Zero-tare offsets cleared."));
    bumpControllerCacheGen(this, false);
    resetPeakHold();
    emit stateChanged();
    emit uiRefreshTick();
}

void StudioController::equalizeSensors() {
    const auto recent = m_ringBuffer.getChronological(24);
    if (recent.empty()) {
        appendLog(QStringLiteral("[CAL] No frames in buffer to equalize sensors."));
        return;
    }
    std::vector<std::array<std::array<float, 3>, magsense::core::kSensorCount>> list;
    list.reserve(recent.size());
    {
        std::lock_guard<std::mutex> lock(m_calibMutex);
        const auto& eqOff = m_calibration.equalizeOffsetsUt();
        for (const auto& f : recent) {
            auto r = f.magXyzUt;
            for (std::size_t s = 0; s < 5; ++s) {
                for (std::size_t a = 0; a < 3; ++a) {
                    r[s][a] += eqOff[s][a];
                }
            }
            list.push_back(r);
        }
        m_calibration.captureEqualize(list);
    }
    appendLog(QStringLiteral("[CAL] Cross-sensor uniform-field equalization locked (%1 frames).").arg(static_cast<int>(recent.size())));
    bumpControllerCacheGen(this, false);
    resetPeakHold();
    emit stateChanged();
    emit uiRefreshTick();
}

void StudioController::clearEqualizeSensors() {
    {
        std::lock_guard<std::mutex> lock(m_calibMutex);
        m_calibration.clearEqualize();
    }
    appendLog(QStringLiteral("[CAL] Cross-sensor equalization cleared."));
    bumpControllerCacheGen(this, false);
    resetPeakHold();
    emit stateChanged();
    emit uiRefreshTick();
}

void StudioController::setOversampleCount(int count) {
    int snapped = 1;
    if (count >= 12) snapped = 16;
    else if (count >= 6) snapped = 8;
    else if (count >= 3) snapped = 4;
    if (snapped != m_oversampleCount.load()) {
        m_oversampleCount.store(snapped);
        appendLog(QStringLiteral("[DSP] Boxcar oversample averaging -> %1x").arg(snapped));
        bumpControllerCacheGen(this, false);
        emit stateChanged();
        emit uiRefreshTick();
    }
}

void StudioController::cycleOversample() {
    const int cur = m_oversampleCount.load();
    int next = 4;
    if (cur == 4) next = 8;
    else if (cur == 8) next = 16;
    else if (cur >= 16) next = 1;
    setOversampleCount(next);
}

void StudioController::toggleCompassCalibration() {
    if (m_compassCalibrating) {
        m_compassCalibrating = false;
        appendLog(QStringLiteral("[COMPASS] Spin calibration saved (offset X=%1 Y=%2 Z=%3 uT, %4 samples)")
                  .arg(m_compassOffsetUt[0], 0, 'f', 1)
                  .arg(m_compassOffsetUt[1], 0, 'f', 1)
                  .arg(m_compassOffsetUt[2], 0, 'f', 1)
                  .arg(m_compassCalSamples));
    } else {
        m_compassCalSamples = 0;
        m_compassCalibrating = true;
        appendLog(QStringLiteral("[COMPASS] Spin-360 hard-iron calibration started: rotate board flat 360 deg, then click save."));
    }
    emit stateChanged();
}

void StudioController::clearCompassCalibration() {
    m_compassCalibrating = false;
    m_compassCalibrated = false;
    m_compassCalSamples = 0;
    m_compassOffsetUt = {};
    appendLog(QStringLiteral("[COMPASS] Hard-iron offset cleared."));
    emit stateChanged();
    emit uiRefreshTick();
}

void StudioController::toggleRecording() {
    if (m_recorder.isRecording()) {
        m_recorder.stopRecording();
        emit recordingChanged();
        return;
    }
    const QString recDir = QCoreApplication::applicationDirPath() + QStringLiteral("/recordings");
    m_recorder.startRecording(recDir);
    emit recordingChanged();
}

void StudioController::refreshUsbPorts() {
    m_usbPorts = m_usbSource.scanAvailablePorts();
    if (m_usbSource.portName().isEmpty() && !m_usbPorts.isEmpty()) {
        m_usbSource.setPortName(m_usbPorts.first().toMap().value(QStringLiteral("portName")).toString());
        emit stateChanged();
    }
    emit portsChanged();
}

void StudioController::selectUsbPort(const QString& portName) {
    if (portName != m_usbSource.portName()) {
        m_usbSource.setPortName(portName);
        emit stateChanged();
    }
}

void StudioController::attemptHardwareConnect() {
    refreshUsbPorts();
    if (m_simulationActive) {
        m_simSource.stop();
        m_simulationActive = false;
    }
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        m_hasLatestFrame = false;
        m_peakHoldLocked = 0.0;
    }
    m_peakHoldUt = 0.0;
    m_noiseRmsUt = 0.0;
    m_linkQualityPct = 0.0;
    m_crcErrors = 0;
    m_cobsErrors = 0;
    m_ringBuffer.clear();
    m_totalPacketsAtomic.store(0);
    m_droppedPacketsAtomic.store(0);
    m_rateWindowFrames.store(0);
    m_framesSinceTick.store(0);
    m_hasExpectedSeq = false;
    bumpControllerCacheGen(this, true);
    {
        std::lock_guard<std::mutex> lock(m_calibMutex);
        m_calibration.clearZero();
    }

    m_connectionState = QStringLiteral("Connecting");
    m_statusBanner = QStringLiteral("Opening USB CDC %1...").arg(m_usbSource.resolvePreferredPort());
    emit stateChanged();

    m_activeSource = &m_usbSource;
    m_usbSource.start();
    if (m_usbSource.isRunning()) {
        m_hardwareActive = true;
        m_streaming = true;
        m_paused = false;
        m_rateWindowStart = std::chrono::steady_clock::now();
        m_connectionState = QStringLiteral("Connected");
        m_statusBanner = QStringLiteral("USB-V2 connected: %1 @ %2 Hz").arg(m_usbSource.portName()).arg(m_requestedRateHz);
        appendLog(QStringLiteral("[USB] Connected %1 @ %2 Hz | align=%3")
                  .arg(m_usbSource.portName()).arg(m_requestedRateHz).arg(boardOrientationLabel()));
    } else {
        m_hardwareActive = false;
        m_streaming = false;
        m_paused = false;
        const bool awaitingPermission = m_usbSource.statusText().contains(QStringLiteral("PERMISSION"), Qt::CaseInsensitive);
        m_connectionState = awaitingPermission ? QStringLiteral("Connecting") : QStringLiteral("Disconnected");
        m_statusBanner = m_usbSource.statusText();
        appendLog(awaitingPermission
                      ? QStringLiteral("[USB] %1").arg(m_usbSource.statusText())
                      : QStringLiteral("[USB] Connect failed: %1").arg(m_usbSource.statusText()));
    }
    emit stateChanged();
    emit telemetryUpdated();
}

void StudioController::degaussHardware() {
    if (!m_hardwareActive) {
        appendLog(QStringLiteral("[WARN] Degauss ('Z') requires active USB hardware."));
        return;
    }
    m_usbSource.sendDegauss();
}

void StudioController::runHardwareDiagnostics() {
    if (!m_hardwareActive) {
        refreshUsbPorts();
        appendLog(QStringLiteral("[INFO] Hardware not connected. Scanned %1 port(s).").arg(m_usbPorts.size()));
        return;
    }
    appendLog(QStringLiteral("[CMD] Requesting 'I' hardware diagnostics..."));
    m_usbSource.requestDiagnostics(m_streaming);
}

void StudioController::setBoardOrientation(int orientIndex) {
    const int clamped = std::clamp(orientIndex, 0, 2);
    if (clamped != m_boardOrientation.load()) {
        m_boardOrientation.store(clamped);
        {
            std::lock_guard<std::mutex> lock(m_calibMutex);
            m_calibration.clearZero();
        }
        m_ringBuffer.clear();
        bumpControllerCacheGen(this, false);
        resetPeakHold();
        appendLog(QStringLiteral("[ALIGN] Sensor axis frame -> %1 (zero cleared)").arg(boardOrientationLabel()));
        emit stateChanged();
        emit uiRefreshTick();
    }
}

void StudioController::resetPeakHold() {
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        m_peakHoldLocked = 0.0;
    }
    m_peakHoldUt = 0.0;
    emit telemetryUpdated();
}

QString StudioController::formatFieldUt(double valueUt, int decimals) const {
    const int dec = std::clamp(decimals, 0, 4);
    if (!std::isfinite(valueUt)) {
        return QStringLiteral("--");
    }
    if (std::abs(valueUt) >= 1000.0) {
        return QStringLiteral("%1 mT").arg(valueUt / 1000.0, 0, 'f', std::max(dec, 2));
    }
    return QStringLiteral("%1 \u00B5T").arg(valueUt, 0, 'f', dec);
}

QString StudioController::exportTelemetryCsv(const QString& targetDir) {
    auto frames = m_ringBuffer.getChronological();
    if (frames.empty()) {
        magsense::core::MagFrame snap{};
        if (latestSnapshot(snap)) {
            frames.push_back(snap);
        }
    }
    if (frames.empty()) {
        const QString msg = QStringLiteral("Export skipped: no telemetry frames in buffer.");
        m_statusBanner = msg;
        appendLog(QStringLiteral("[EXPORT] ") + msg);
        emit stateChanged();
        emit exportCompleted(false, QString(), msg);
        return {};
    }

    QStringList candidateDirs;
    if (!targetDir.isEmpty()) {
        candidateDirs.append(targetDir);
    } else {
        const QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        if (!docs.isEmpty()) {
            candidateDirs.append(docs + QStringLiteral("/MagSenseStudio"));
        }
        const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (!appData.isEmpty()) {
            candidateDirs.append(appData + QStringLiteral("/exports"));
        }
        const QString cacheDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        if (!cacheDir.isEmpty()) {
            candidateDirs.append(cacheDir + QStringLiteral("/exports"));
        }
        candidateDirs.append(QDir::tempPath() + QStringLiteral("/MagSenseStudio"));
    }

    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"));
    const QString fileName = QStringLiteral("magsense_snapshot_%1.csv").arg(stamp);

    QString savedPath;
    for (const QString& dirPath : candidateDirs) {
        QDir dir(dirPath);
        if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
            continue;
        }
        const QString fullPath = dir.filePath(fileName);
        QFile file(fullPath);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
            continue;
        }
        QTextStream out(&file);
        out.setRealNumberNotation(QTextStream::FixedNotation);
        out.setRealNumberPrecision(6);
        out << "timestamp_s,seq,source_mode,active_mask,sample_rate_hz,board_temp_c,mcu_temp_c";
        for (int i = 0; i < 5; ++i) {
            out << ",bx" << i << "_ut,by" << i << "_ut,bz" << i << "_ut,mag" << i << "_ut";
        }
        out << "\n";

        for (const auto& f : frames) {
            const auto mags = f.magnitudesUt();
            out << f.timestampS << ','
                << f.seq << ','
                << magsense::core::sourceModeLabel(f.sourceMode) << ','
                << static_cast<unsigned>(f.activeMask) << ','
                << f.sampleRateHz << ','
                << f.boardTempC << ','
                << f.mcuTempC;
            for (std::size_t i = 0; i < magsense::core::kSensorCount; ++i) {
                out << ',' << f.magXyzUt[i][0]
                    << ',' << f.magXyzUt[i][1]
                    << ',' << f.magXyzUt[i][2]
                    << ',' << mags[i];
            }
            out << '\n';
        }
        out.flush();
        file.close();
        savedPath = fullPath;
        break;
    }

    if (savedPath.isEmpty()) {
        const QString msg = QStringLiteral("Export failed: no writable storage directory.");
        m_statusBanner = msg;
        appendLog(QStringLiteral("[EXPORT-ERR] ") + msg);
        emit stateChanged();
        emit exportCompleted(false, QString(), msg);
        return {};
    }

    m_lastExportPath = savedPath;
    const QString msg = QStringLiteral("Exported %1 frame(s) to %2")
                            .arg(static_cast<int>(frames.size()))
                            .arg(QFileInfo(savedPath).fileName());
    m_statusBanner = msg;
    appendLog(QStringLiteral("[EXPORT] %1 (%2)").arg(msg, savedPath));
    emit stateChanged();
    emit exportCompleted(true, savedPath, msg);
    return savedPath;
}

} // namespace magsense::app
