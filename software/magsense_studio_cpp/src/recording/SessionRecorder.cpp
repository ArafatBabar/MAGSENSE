#include "recording/SessionRecorder.hpp"

#include <QDateTime>
#include <QDir>
#include <iomanip>

namespace magsense::recording {

SessionRecorder::~SessionRecorder() {
    stopRecording();
}

bool SessionRecorder::startRecording(const QString& directoryPath) {
    std::lock_guard<std::mutex> lock(m_fileMutex);
    if (m_stream.is_open()) {
        m_stream.close();
    }

    QDir dir(directoryPath);
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        return false;
    }

    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
    const QString fullPath = dir.filePath(QStringLiteral("magsense_native_%1.csv").arg(stamp));

    m_stream.open(fullPath.toStdString(), std::ios::out | std::ios::trunc);
    if (!m_stream.is_open()) {
        return false;
    }

    m_stream << "timestamp_s,seq,source_mode,active_mask,sample_rate_hz,board_temp_c,mcu_temp_c";
    for (int i = 0; i < 5; ++i) {
        m_stream << ",bx" << i << "_ut,by" << i << "_ut,bz" << i << "_ut";
    }
    m_stream << "\n";
    m_stream << std::fixed << std::setprecision(6);

    m_filePath = fullPath;
    m_rows.store(0);
    m_recording.store(true);
    return true;
}

void SessionRecorder::stopRecording() {
    m_recording.store(false);
    std::lock_guard<std::mutex> lock(m_fileMutex);
    if (m_stream.is_open()) {
        m_stream.flush();
        m_stream.close();
    }
}

void SessionRecorder::recordFrame(const magsense::core::MagFrame& frame) {
    if (!m_recording.load()) {
        return;
    }
    std::lock_guard<std::mutex> lock(m_fileMutex);
    if (!m_stream.is_open()) {
        return;
    }

    m_stream << frame.timestampS << ','
             << frame.seq << ','
             << magsense::core::sourceModeLabel(frame.sourceMode) << ','
             << static_cast<unsigned>(frame.activeMask) << ','
             << frame.sampleRateHz << ','
             << frame.boardTempC << ','
             << frame.mcuTempC;
    for (std::size_t i = 0; i < magsense::core::kSensorCount; ++i) {
        m_stream << ',' << frame.magXyzUt[i][0]
                 << ',' << frame.magXyzUt[i][1]
                 << ',' << frame.magXyzUt[i][2];
    }
    m_stream << '\n';
    m_rows.fetch_add(1);
}

QString SessionRecorder::currentFilePath() const {
    std::lock_guard<std::mutex> lock(m_fileMutex);
    return m_filePath;
}

} // namespace magsense::recording
