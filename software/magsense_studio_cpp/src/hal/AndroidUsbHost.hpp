#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <functional>

namespace magsense::hal {

/// Cross-platform JNI wrapper for Android USB Host CDC-ACM transport
/// (`org.magsense.studio.MagSenseUsbBridge`).
/// Compiles cleanly as an empty stub on non-Android platforms so UsbDataSource
/// can integrate without platform-specific build divergence.
class AndroidUsbHost : public QObject {
    Q_OBJECT

public:
    using DataCallback = std::function<void(const QByteArray&)>;
    using StateCallback = std::function<void(bool connected, const QString& statusText)>;

    explicit AndroidUsbHost(QObject* parent = nullptr);
    ~AndroidUsbHost() override;

    static bool isSupported();

    bool initialize();
    QVariantList scanDevices() const;
    bool open(const QString& deviceName = QString());
    void close();
    bool writeBytes(const QByteArray& data);
    bool isConnected() const;

    void setDataCallback(DataCallback cb);
    void setStateCallback(StateCallback cb);

signals:
    void dataReceived(const QByteArray& bytes);
    void stateChanged(bool connected, const QString& statusText);

private:
    DataCallback m_dataCallback;
    StateCallback m_stateCallback;
    bool m_initialized = false;
};

} // namespace magsense::hal
