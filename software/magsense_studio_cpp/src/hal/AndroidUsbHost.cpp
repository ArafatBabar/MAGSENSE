#include "hal/AndroidUsbHost.hpp"

#ifdef Q_OS_ANDROID

#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>
#include <QMetaObject>
#include <QPointer>
#include <QStringList>
#include <QVariantMap>

#include <iterator>
#include <mutex>

namespace magsense::hal {

namespace {

constexpr const char* kBridgeClass = "org/magsense/studio/MagSenseUsbBridge";

std::mutex g_instanceMutex;
AndroidUsbHost* g_activeHost = nullptr;
bool g_nativesRegistered = false;

void JNICALL nativeOnUsbData(JNIEnv* env, jclass /*clazz*/, jbyteArray dataArray) {
    if (env == nullptr || dataArray == nullptr) {
        return;
    }
    const jsize len = env->GetArrayLength(dataArray);
    if (len <= 0) {
        return;
    }

    QByteArray payload(static_cast<qsizetype>(len), Qt::Uninitialized);
    env->GetByteArrayRegion(dataArray, 0, len, reinterpret_cast<jbyte*>(payload.data()));
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return;
    }

    QPointer<AndroidUsbHost> target;
    {
        std::lock_guard<std::mutex> lock(g_instanceMutex);
        target = g_activeHost;
    }
    if (!target || QCoreApplication::instance() == nullptr) {
        return;
    }

    QMetaObject::invokeMethod(
        target.data(),
        [target, payload = std::move(payload)]() {
            if (!target) {
                return;
            }
            emit target->dataReceived(payload);
        },
        Qt::QueuedConnection);
}

void JNICALL nativeOnUsbState(JNIEnv* /*env*/, jclass /*clazz*/, jboolean connected, jstring statusText) {
    const QString status = (statusText != nullptr)
        ? QJniObject(statusText).toString()
        : QString();
    const bool isConn = (connected == JNI_TRUE);

    QPointer<AndroidUsbHost> target;
    {
        std::lock_guard<std::mutex> lock(g_instanceMutex);
        target = g_activeHost;
    }
    if (!target || QCoreApplication::instance() == nullptr) {
        return;
    }

    QMetaObject::invokeMethod(
        target.data(),
        [target, isConn, status]() {
            if (!target) {
                return;
            }
            emit target->stateChanged(isConn, status);
        },
        Qt::QueuedConnection);
}

QJniObject currentAndroidContext() {
    return QNativeInterface::QAndroidApplication::context();
}

} // namespace

AndroidUsbHost::AndroidUsbHost(QObject* parent)
    : QObject(parent) {
    {
        std::lock_guard<std::mutex> lock(g_instanceMutex);
        g_activeHost = this;
    }
    connect(this, &AndroidUsbHost::dataReceived, this, [this](const QByteArray& bytes) {
        if (m_dataCallback) {
            m_dataCallback(bytes);
        }
    });
    connect(this, &AndroidUsbHost::stateChanged, this, [this](bool connected, const QString& status) {
        if (m_stateCallback) {
            m_stateCallback(connected, status);
        }
    });
}

AndroidUsbHost::~AndroidUsbHost() {
    close();
    std::lock_guard<std::mutex> lock(g_instanceMutex);
    if (g_activeHost == this) {
        g_activeHost = nullptr;
    }
}

bool AndroidUsbHost::isSupported() {
    return true;
}

bool AndroidUsbHost::initialize() {
    if (m_initialized) {
        return true;
    }

    QJniEnvironment jniEnv;
    if (!jniEnv.isValid()) {
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(g_instanceMutex);
        if (!g_nativesRegistered) {
            const JNINativeMethod methods[] = {
                {"nativeOnUsbData", "([B)V", reinterpret_cast<void*>(&nativeOnUsbData)},
                {"nativeOnUsbState", "(ZLjava/lang/String;)V", reinterpret_cast<void*>(&nativeOnUsbState)},
            };
            if (!jniEnv.registerNativeMethods(kBridgeClass, methods, static_cast<int>(std::size(methods)))) {
                jniEnv.checkAndClearExceptions();
                return false;
            }
            g_nativesRegistered = true;
        }
    }

    const QJniObject ctx = currentAndroidContext();
    if (ctx.isValid()) {
        QJniObject::callStaticMethod<void>(
            kBridgeClass,
            "init",
            "(Landroid/content/Context;)V",
            ctx.object<jobject>());
        jniEnv.checkAndClearExceptions();
    }

    m_initialized = true;
    return true;
}

QVariantList AndroidUsbHost::scanDevices() const {
    QVariantList out;
    const QJniObject ctx = currentAndroidContext();
    if (!ctx.isValid()) {
        return out;
    }

    QJniEnvironment jniEnv;
    const QJniObject arrObj = QJniObject::callStaticObjectMethod(
        kBridgeClass,
        "scanDevices",
        "(Landroid/content/Context;)[Ljava/lang/String;",
        ctx.object<jobject>());
    if (jniEnv.checkAndClearExceptions() || !arrObj.isValid()) {
        return out;
    }

    auto* jArr = arrObj.object<jobjectArray>();
    const jsize count = jniEnv->GetArrayLength(jArr);
    for (jsize i = 0; i < count; ++i) {
        jobject elem = jniEnv->GetObjectArrayElement(jArr, i);
        const QString line = QJniObject::fromLocalRef(elem).toString();
        const QStringList parts = line.split(QLatin1Char('\t'));
        if (parts.size() >= 4) {
            QVariantMap item;
            item[QStringLiteral("portName")] = parts.at(0);
            item[QStringLiteral("description")] = parts.at(1);
            item[QStringLiteral("vidPid")] = parts.at(2);
            item[QStringLiteral("isStm")] = (parts.at(3) == QStringLiteral("1"));
            out.append(item);
        }
    }
    jniEnv.checkAndClearExceptions();
    return out;
}

bool AndroidUsbHost::open(const QString& deviceName) {
    if (!initialize()) {
        return false;
    }
    const QJniObject ctx = currentAndroidContext();
    if (!ctx.isValid()) {
        return false;
    }

    QJniEnvironment jniEnv;
    const QJniObject jName = QJniObject::fromString(deviceName);
    const jboolean opened = QJniObject::callStaticMethod<jboolean>(
        kBridgeClass,
        "open",
        "(Landroid/content/Context;Ljava/lang/String;)Z",
        ctx.object<jobject>(),
        jName.object<jstring>());
    if (jniEnv.checkAndClearExceptions()) {
        return false;
    }
    return opened == JNI_TRUE;
}

void AndroidUsbHost::close() {
    if (!m_initialized) {
        return;
    }
    QJniEnvironment jniEnv;
    QJniObject::callStaticMethod<void>(kBridgeClass, "close", "()V");
    jniEnv.checkAndClearExceptions();
}

bool AndroidUsbHost::writeBytes(const QByteArray& data) {
    if (data.isEmpty()) {
        return true;
    }
    if (!initialize()) {
        return false;
    }

    QJniEnvironment jniEnv;
    jbyteArray jArr = jniEnv->NewByteArray(static_cast<jsize>(data.size()));
    if (jArr == nullptr) {
        jniEnv.checkAndClearExceptions();
        return false;
    }
    jniEnv->SetByteArrayRegion(
        jArr,
        0,
        static_cast<jsize>(data.size()),
        reinterpret_cast<const jbyte*>(data.constData()));

    const jint written = QJniObject::callStaticMethod<jint>(
        kBridgeClass,
        "writeBytes",
        "([B)I",
        jArr);
    jniEnv->DeleteLocalRef(jArr);
    if (jniEnv.checkAndClearExceptions()) {
        return false;
    }
    return written == static_cast<jint>(data.size());
}

bool AndroidUsbHost::isConnected() const {
    QJniEnvironment jniEnv;
    const jboolean connected = QJniObject::callStaticMethod<jboolean>(
        kBridgeClass,
        "isConnected",
        "()Z");
    if (jniEnv.checkAndClearExceptions()) {
        return false;
    }
    return connected == JNI_TRUE;
}

void AndroidUsbHost::setDataCallback(DataCallback cb) {
    m_dataCallback = std::move(cb);
}

void AndroidUsbHost::setStateCallback(StateCallback cb) {
    m_stateCallback = std::move(cb);
}

} // namespace magsense::hal

#else

namespace magsense::hal {

AndroidUsbHost::AndroidUsbHost(QObject* parent)
    : QObject(parent) {}

AndroidUsbHost::~AndroidUsbHost() = default;

bool AndroidUsbHost::isSupported() {
    return false;
}

bool AndroidUsbHost::initialize() {
    return false;
}

QVariantList AndroidUsbHost::scanDevices() const {
    return {};
}

bool AndroidUsbHost::open(const QString& /*deviceName*/) {
    return false;
}

void AndroidUsbHost::close() {}

bool AndroidUsbHost::writeBytes(const QByteArray& /*data*/) {
    return false;
}

bool AndroidUsbHost::isConnected() const {
    return false;
}

void AndroidUsbHost::setDataCallback(DataCallback cb) {
    m_dataCallback = std::move(cb);
}

void AndroidUsbHost::setStateCallback(StateCallback cb) {
    m_stateCallback = std::move(cb);
}

} // namespace magsense::hal

#endif
