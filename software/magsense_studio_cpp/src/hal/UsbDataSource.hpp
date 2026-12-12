#pragma once

#include "core/ProtocolV2.hpp"
#include "hal/AndroidUsbHost.hpp"
#include "hal/IDataSource.hpp"

#include <QByteArray>
#ifndef __ANDROID__
#include <QSerialPort>
#endif
#include <QString>
#include <QVariantList>
#include <cstdint>
#include <functional>
#include <vector>

namespace magsense::hal {

/// Real USB CDC hardware transport implementing IDataSource.
/// Desktop: uses Qt6::SerialPort. Android: uses AndroidUsbHost (JNI USB CDC-ACM).
/// Streams 82-byte COBS + CRC-16 SensorPacketV2 frames from Megnito Rev 2.0 STM32G431CB
/// and supports live rate changes ('1'..'5'), degauss ('Z'), and diagnostics ('I').
class UsbDataSource : public IDataSource {
    Q_OBJECT

public:
    using DirectFrameSink = std::function<void(const magsense::core::MagFrame&)>;

    explicit UsbDataSource(QObject* parent = nullptr);
    ~UsbDataSource() override;

    void setDirectFrameSink(DirectFrameSink sink) { m_directSink = std::move(sink); }

    void setPortName(const QString& portName);
    QString portName() const { return m_portName; }

    QVariantList scanAvailablePorts() const;
    QString resolvePreferredPort() const;

    void start() override;
    void pause() override;
    void stop() override;
    void setSampleRateHz(int hz) override;

    bool sendDegauss();
    bool requestDiagnostics(bool resumeAfter = false);

    bool isRunning() const override { return m_running; }
    bool isPaused() const override { return m_paused; }
    int sampleRateHz() const override { return m_sampleRateHz; }
    magsense::core::SourceMode sourceMode() const override { return magsense::core::SourceMode::UsbHardware; }
    QString statusText() const override { return m_statusText; }

    uint64_t crcErrors() const { return m_crcErrors; }
    uint64_t cobsErrors() const { return m_cobsErrors; }

signals:
    void diagnosticMessage(const QString& line);

private:
#ifdef __ANDROID__
    void onAndroidData(const QByteArray& chunk);
    void onAndroidState(bool connected, const QString& status);
#else
    void onReadyRead();
    void onSerialError(QSerialPort::SerialPortError error);
#endif

    bool isTransportOpen() const;
    bool ensurePortOpen();
    void resetParserState();
    void processIncomingChunk(const QByteArray& chunk);
    void writeCommandByte(char cmd);
    void sendRateCommand(int hz);
    void flushAsciiDiagnostics();
    void compactRxBufferIfNeeded();

#ifdef __ANDROID__
    AndroidUsbHost* m_androidHost = nullptr;
    bool m_startAfterPermission = false;
#else
    QSerialPort* m_serial = nullptr;
#endif
    QString m_portName;
    int m_sampleRateHz = 100;
    bool m_running = false;
    bool m_paused = false;
    bool m_expectAscii = false;
    bool m_resumeAfterDiag = false;
    QString m_statusText = QStringLiteral("DISCONNECTED");

    QByteArray m_rxBuffer;
    qsizetype m_rxCursor = 0;
    std::vector<uint8_t> m_decodeBuf;
    magsense::protocol::TimestampUnwrapper m_tsUnwrapper;
    bool m_hasSeq = false;
    uint16_t m_lastRawSeq16 = 0u;
    uint64_t m_seqAccum = 0u;
    uint64_t m_crcErrors = 0u;
    uint64_t m_cobsErrors = 0u;
    DirectFrameSink m_directSink;
};

} // namespace magsense::hal
