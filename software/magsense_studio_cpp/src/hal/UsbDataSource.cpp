#include "hal/UsbDataSource.hpp"

#ifndef __ANDROID__
#include <QSerialPortInfo>
#endif
#include <QTimer>
#include <QVariantMap>
#include <algorithm>
#include <cstring>

namespace magsense::hal {

namespace {

bool isLikelyAsciiDiagnostic(const char* data, qsizetype len) {
    if (data == nullptr || len <= 0) {
        return false;
    }
    int printable = 0;
    for (qsizetype i = 0; i < len; ++i) {
        const auto ch = static_cast<unsigned char>(data[i]);
        if ((ch >= 0x20u && ch <= 0x7Eu) || ch == '\r' || ch == '\n' || ch == '\t') {
            ++printable;
        } else {
            return false;
        }
    }
    return printable > 2;
}

} // namespace

UsbDataSource::UsbDataSource(QObject* parent)
    : IDataSource(parent)
#ifdef __ANDROID__
    , m_androidHost(new AndroidUsbHost(this)) {
    m_rxBuffer.reserve(4096);
    m_decodeBuf.reserve(256);
    m_androidHost->initialize();
    connect(m_androidHost, &AndroidUsbHost::dataReceived, this, &UsbDataSource::onAndroidData);
    connect(m_androidHost, &AndroidUsbHost::stateChanged, this, &UsbDataSource::onAndroidState);
}
#else
    , m_serial(new QSerialPort(this)) {
    m_rxBuffer.reserve(4096);
    m_decodeBuf.reserve(256);
    connect(m_serial, &QSerialPort::readyRead, this, &UsbDataSource::onReadyRead);
    connect(m_serial, &QSerialPort::errorOccurred, this, &UsbDataSource::onSerialError);
}
#endif

UsbDataSource::~UsbDataSource() {
    stop();
}

void UsbDataSource::setPortName(const QString& portName) {
    if (portName != m_portName) {
        if (isTransportOpen()) {
            stop();
        }
        m_portName = portName;
    }
}

bool UsbDataSource::isTransportOpen() const {
#ifdef __ANDROID__
    return m_androidHost != nullptr && m_androidHost->isConnected();
#else
    return m_serial != nullptr && m_serial->isOpen();
#endif
}

void UsbDataSource::resetParserState() {
    m_rxBuffer.resize(0);
    m_rxCursor = 0;
    m_tsUnwrapper.reset();
    m_hasSeq = false;
    m_lastRawSeq16 = 0u;
    m_seqAccum = 0u;
    m_crcErrors = 0u;
    m_cobsErrors = 0u;
}

QVariantList UsbDataSource::scanAvailablePorts() const {
#ifdef __ANDROID__
    QVariantList out = (m_androidHost != nullptr) ? m_androidHost->scanDevices() : QVariantList{};
#else
    QVariantList out;
    const auto ports = QSerialPortInfo::availablePorts();
    for (const QSerialPortInfo& info : ports) {
        QVariantMap item;
        const bool isStm = (info.vendorIdentifier() == 0x0483u)
                        || info.description().contains(QStringLiteral("STM"), Qt::CaseInsensitive)
                        || info.manufacturer().contains(QStringLiteral("MagSense"), Qt::CaseInsensitive);
        item[QStringLiteral("portName")] = info.portName();
        item[QStringLiteral("description")] = info.description().isEmpty() ? info.portName() : info.description();
        item[QStringLiteral("vidPid")] = info.hasVendorIdentifier()
            ? QStringLiteral("%1:%2").arg(info.vendorIdentifier(), 4, 16, QLatin1Char('0')).arg(info.productIdentifier(), 4, 16, QLatin1Char('0')).toUpper()
            : QStringLiteral("N/A");
        item[QStringLiteral("isStm")] = isStm;
        out.append(item);
    }
#endif
    std::sort(out.begin(), out.end(), [](const QVariant& a, const QVariant& b) {
        const auto ma = a.toMap();
        const auto mb = b.toMap();
        if (ma.value(QStringLiteral("isStm")).toBool() != mb.value(QStringLiteral("isStm")).toBool()) {
            return ma.value(QStringLiteral("isStm")).toBool();
        }
        return ma.value(QStringLiteral("portName")).toString() < mb.value(QStringLiteral("portName")).toString();
    });
    return out;
}

QString UsbDataSource::resolvePreferredPort() const {
    if (!m_portName.isEmpty()) {
        return m_portName;
    }
    const QVariantList ports = scanAvailablePorts();
    for (const QVariant& v : ports) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("isStm")).toBool()) {
            return m.value(QStringLiteral("portName")).toString();
        }
    }
    if (!ports.isEmpty()) {
        return ports.first().toMap().value(QStringLiteral("portName")).toString();
    }
    return {};
}

bool UsbDataSource::ensurePortOpen() {
    if (isTransportOpen()) {
        return true;
    }

    const QString targetPort = resolvePreferredPort();
    if (targetPort.isEmpty()) {
        m_statusText = QStringLiteral("NO USB CDC PORTS DETECTED");
        emit statusChanged(false, m_statusText);
        emit errorOccurred(QStringLiteral("No USB CDC device detected. Attach Megnito USB-C."));
        return false;
    }

    m_portName = targetPort;
#ifdef __ANDROID__
    m_startAfterPermission = true;
    if (m_androidHost == nullptr || !m_androidHost->open(targetPort)) {
        // Async permission prompt may now be in flight; keep m_startAfterPermission true if status mentions PERMISSION
        if (m_statusText.isEmpty() || m_statusText == QStringLiteral("DISCONNECTED")) {
            m_statusText = QStringLiteral("REQUESTING USB PERMISSION...");
            emit statusChanged(false, m_statusText);
        }
        return false;
    }
    m_startAfterPermission = false;
    resetParserState();
    return true;
#else
    m_serial->setPortName(targetPort);
    m_serial->setBaudRate(QSerialPort::Baud115200);
    m_serial->setDataBits(QSerialPort::Data8);
    m_serial->setParity(QSerialPort::NoParity);
    m_serial->setStopBits(QSerialPort::OneStop);
    m_serial->setFlowControl(QSerialPort::NoFlowControl);

    if (!m_serial->open(QIODevice::ReadWrite)) {
        m_statusText = QStringLiteral("OPEN FAILED (%1)").arg(targetPort);
        emit statusChanged(false, m_statusText);
        emit errorOccurred(QStringLiteral("Failed to open %1: %2").arg(targetPort, m_serial->errorString()));
        return false;
    }

    m_serial->setDataTerminalReady(true);
    m_serial->setRequestToSend(false);
    m_serial->clear(QSerialPort::AllDirections);
    resetParserState();
    return true;
#endif
}

void UsbDataSource::writeCommandByte(char cmd) {
    if (!isTransportOpen()) {
        return;
    }
    const char buf[1] = {cmd};
#ifdef __ANDROID__
    if (m_androidHost != nullptr) {
        m_androidHost->writeBytes(QByteArray(buf, 1));
    }
#else
    m_serial->write(buf, 1);
    m_serial->flush();
#endif
}

void UsbDataSource::sendRateCommand(int hz) {
    char cmd = '2'; // 100 Hz default
    if (hz <= 50) cmd = '1';
    else if (hz <= 100) cmd = '2';
    else if (hz <= 200) cmd = '3';
    else if (hz <= 400) cmd = '4';
    else cmd = '5';
    writeCommandByte(cmd);
}

void UsbDataSource::start() {
    if (!ensurePortOpen()) {
        return;
    }
    m_expectAscii = false;
    m_running = true;
    m_paused = false;
    sendRateCommand(m_sampleRateHz);
    writeCommandByte('S');
    m_statusText = QStringLiteral("USB LIVE (%1 @ %2 Hz)").arg(m_portName).arg(m_sampleRateHz);
    emit statusChanged(true, m_statusText);
}

void UsbDataSource::pause() {
    if (isTransportOpen()) {
        m_expectAscii = true;
        writeCommandByte('P');
    }
    m_running = false;
    m_paused = true;
    m_statusText = isTransportOpen()
        ? QStringLiteral("USB PAUSED (%1)").arg(m_portName)
        : QStringLiteral("DISCONNECTED");
    emit statusChanged(false, m_statusText);
}

void UsbDataSource::stop() {
#ifdef __ANDROID__
    m_startAfterPermission = false;
    if (isTransportOpen()) {
        writeCommandByte('P');
        m_androidHost->close();
    }
#else
    if (m_serial->isOpen()) {
        writeCommandByte('P');
        m_serial->close();
    }
#endif
    m_running = false;
    m_paused = false;
    m_expectAscii = false;
    m_rxBuffer.resize(0);
    m_rxCursor = 0;
    m_statusText = QStringLiteral("DISCONNECTED");
    emit statusChanged(false, m_statusText);
}

void UsbDataSource::setSampleRateHz(int hz) {
    m_sampleRateHz = std::clamp(hz, 50, 1000);
    if (isTransportOpen()) {
        sendRateCommand(m_sampleRateHz);
        if (m_running) {
            m_statusText = QStringLiteral("USB LIVE (%1 @ %2 Hz)").arg(m_portName).arg(m_sampleRateHz);
            emit statusChanged(true, m_statusText);
        }
    }
}

bool UsbDataSource::sendDegauss() {
    if (!ensurePortOpen()) {
        return false;
    }
    writeCommandByte('Z');
    emit diagnosticMessage(QStringLiteral("[CMD] Sent 'Z' (Degauss SET pulse) on %1").arg(m_portName));
    return true;
}

bool UsbDataSource::requestDiagnostics(bool resumeAfter) {
    if (!ensurePortOpen()) {
        return false;
    }
    const bool wasRunning = m_running;
    m_resumeAfterDiag = resumeAfter || wasRunning;
    if (wasRunning) {
        m_running = false;
        writeCommandByte('P');
    }
    m_expectAscii = true;
    QTimer::singleShot(45, this, [this]() {
        if (!isTransportOpen()) {
            return;
        }
        m_rxBuffer.resize(0);
        m_rxCursor = 0;
        writeCommandByte('I');
        if (m_resumeAfterDiag) {
            QTimer::singleShot(280, this, [this]() {
                if (isTransportOpen() && m_resumeAfterDiag) {
                    m_resumeAfterDiag = false;
                    start();
                }
            });
        }
    });
    return true;
}

void UsbDataSource::compactRxBufferIfNeeded() {
    const qsizetype sz = m_rxBuffer.size();
    if (m_rxCursor <= 0) {
        return;
    }
    if (m_rxCursor >= sz) {
        m_rxBuffer.resize(0);
        m_rxCursor = 0;
        return;
    }
    if (m_rxCursor >= 4096) {
        const qsizetype unread = sz - m_rxCursor;
        std::memmove(m_rxBuffer.data(), m_rxBuffer.constData() + m_rxCursor, static_cast<std::size_t>(unread));
        m_rxBuffer.resize(unread);
        m_rxCursor = 0;
    }
}

void UsbDataSource::flushAsciiDiagnostics() {
    qsizetype nlIdx = m_rxBuffer.indexOf('\n', m_rxCursor);
    while (nlIdx >= 0) {
        const qsizetype lineLen = nlIdx - m_rxCursor;
        const QString line = QString::fromUtf8(m_rxBuffer.constData() + m_rxCursor, lineLen).trimmed();
        m_rxCursor = nlIdx + 1;
        if (!line.isEmpty()) {
            emit diagnosticMessage(line);
        }
        nlIdx = m_rxBuffer.indexOf('\n', m_rxCursor);
    }
    compactRxBufferIfNeeded();
}

void UsbDataSource::processIncomingChunk(const QByteArray& chunk) {
    if (!chunk.isEmpty()) {
        m_rxBuffer.append(chunk);
    }
    if ((m_rxBuffer.size() - m_rxCursor) > 65536) {
        m_rxCursor = m_rxBuffer.size() - 16384;
        compactRxBufferIfNeeded();
    }

    const qsizetype unreadLen = m_rxBuffer.size() - m_rxCursor;
    if (unreadLen <= 0) {
        return;
    }

    if (m_expectAscii && !m_running && m_rxBuffer.indexOf('\0', m_rxCursor) < 0) {
        if (isLikelyAsciiDiagnostic(m_rxBuffer.constData() + m_rxCursor, unreadLen)) {
            flushAsciiDiagnostics();
        }
        return;
    }

    qsizetype delim = m_rxBuffer.indexOf('\0', m_rxCursor);
    while (delim >= 0) {
        const qsizetype pktLen = delim - m_rxCursor;
        const char* pktPtr = m_rxBuffer.constData() + m_rxCursor;
        m_rxCursor = delim + 1;

        if (pktLen > 0) {
            const auto* ptr = reinterpret_cast<const uint8_t*>(pktPtr);
            const auto len = static_cast<std::size_t>(pktLen);
            if (magsense::protocol::cobsDecode(ptr, len, m_decodeBuf)) {
                magsense::core::MagFrame frame{};
                const auto err = magsense::protocol::parsePacketV2(
                    m_decodeBuf.data(), m_decodeBuf.size(), frame, &m_tsUnwrapper);
                if (err == magsense::protocol::ParseError::Ok) {
                    const uint16_t rawSeq16 = static_cast<uint16_t>(frame.seq & 0xFFFFu);
                    if (!m_hasSeq) {
                        m_hasSeq = true;
                        m_lastRawSeq16 = rawSeq16;
                        m_seqAccum = rawSeq16;
                    } else {
                        const uint16_t delta16 = static_cast<uint16_t>(rawSeq16 - m_lastRawSeq16);
                        m_lastRawSeq16 = rawSeq16;
                        m_seqAccum += static_cast<uint64_t>(delta16);
                    }
                    frame.seq = m_seqAccum;
                    if (m_directSink) {
                        m_directSink(frame);
                    }
                    emit frameReady(frame);
                } else if (err == magsense::protocol::ParseError::BadCrc) {
                    ++m_crcErrors;
                } else if (isLikelyAsciiDiagnostic(pktPtr, pktLen)) {
                    const QString txt = QString::fromUtf8(pktPtr, pktLen).trimmed();
                    if (!txt.isEmpty()) {
                        emit diagnosticMessage(txt);
                    }
                }
            } else {
                if (isLikelyAsciiDiagnostic(pktPtr, pktLen)) {
                    const QString txt = QString::fromUtf8(pktPtr, pktLen).trimmed();
                    if (!txt.isEmpty()) {
                        emit diagnosticMessage(txt);
                    }
                } else {
                    ++m_cobsErrors;
                }
            }
        }
        delim = m_rxBuffer.indexOf('\0', m_rxCursor);
    }

    compactRxBufferIfNeeded();

    const qsizetype remLen = m_rxBuffer.size() - m_rxCursor;
    if (m_expectAscii && !m_running && remLen > 0
        && isLikelyAsciiDiagnostic(m_rxBuffer.constData() + m_rxCursor, remLen)) {
        flushAsciiDiagnostics();
    }
}

#ifdef __ANDROID__
void UsbDataSource::onAndroidData(const QByteArray& chunk) {
    processIncomingChunk(chunk);
}

void UsbDataSource::onAndroidState(bool connected, const QString& status) {
    if (connected) {
        resetParserState();
        if (m_startAfterPermission) {
            m_startAfterPermission = false;
            m_expectAscii = false;
            m_running = true;
            m_paused = false;
            sendRateCommand(m_sampleRateHz);
            writeCommandByte('S');
            m_statusText = QStringLiteral("USB LIVE (%1 @ %2 Hz)").arg(m_portName).arg(m_sampleRateHz);
            emit statusChanged(true, m_statusText);
        } else if (!status.isEmpty()) {
            m_statusText = status;
            emit statusChanged(true, m_statusText);
        }
        return;
    }

    const QString msg = status.isEmpty() ? QStringLiteral("USB DISCONNECTED") : status;
    m_statusText = msg;
    if (msg.contains(QStringLiteral("DENIED"), Qt::CaseInsensitive)
        || msg.contains(QStringLiteral("FAILED"), Qt::CaseInsensitive)) {
        m_startAfterPermission = false;
    }
    if (m_running) {
        m_running = false;
        m_paused = false;
        emit statusChanged(false, m_statusText);
        emit diagnosticMessage(QStringLiteral("[ERR] ") + msg);
        emit errorOccurred(msg);
    } else {
        emit statusChanged(false, m_statusText);
        if (!msg.contains(QStringLiteral("PERMISSION"), Qt::CaseInsensitive)
            && msg != QStringLiteral("DISCONNECTED")) {
            emit diagnosticMessage(QStringLiteral("[USB] ") + msg);
        }
    }
}
#else
void UsbDataSource::onReadyRead() {
    processIncomingChunk(m_serial->readAll());
}

void UsbDataSource::onSerialError(QSerialPort::SerialPortError error) {
    if (error == QSerialPort::NoError || error == QSerialPort::TimeoutError) {
        return;
    }
    const QString msg = QStringLiteral("Serial error (%1): %2").arg(m_portName, m_serial->errorString());
    if (m_running) {
        m_running = false;
        m_paused = false;
        if (m_serial->isOpen()) {
            m_serial->close();
        }
        m_statusText = QStringLiteral("USB LOST (%1)").arg(m_portName);
        emit statusChanged(false, m_statusText);
    }
    emit diagnosticMessage(QStringLiteral("[ERR] ") + msg);
    emit errorOccurred(msg);
}
#endif

} // namespace magsense::hal
