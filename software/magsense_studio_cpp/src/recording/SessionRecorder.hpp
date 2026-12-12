#pragma once

#include "core/MagFrame.hpp"

#include <QString>
#include <atomic>
#include <fstream>
#include <mutex>

namespace magsense::recording {

/// Basic CSV session logger for Phase 1, designed behind a clean interface
/// so HDF5 recording can be added in Phase 2 without touching acquisition or UI.
class SessionRecorder {
public:
    SessionRecorder() = default;
    ~SessionRecorder();

    bool startRecording(const QString& directoryPath);
    void stopRecording();
    void recordFrame(const magsense::core::MagFrame& frame);

    bool isRecording() const { return m_recording.load(); }
    uint64_t recordedRows() const { return m_rows.load(); }
    QString currentFilePath() const;

private:
    std::atomic<bool> m_recording{false};
    std::atomic<uint64_t> m_rows{0};
    mutable std::mutex m_fileMutex;
    std::ofstream m_stream;
    QString m_filePath;
};

} // namespace magsense::recording
