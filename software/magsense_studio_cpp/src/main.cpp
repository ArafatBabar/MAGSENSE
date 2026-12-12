#include "app/StudioController.hpp"
#include "visualization/CompassItem.hpp"
#include "visualization/Field3DItem.hpp"
#include "visualization/MagneticCameraItem.hpp"

#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

int main(int argc, char* argv[]) {
    Q_INIT_RESOURCE(qml);
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("MagSense Studio"));
    app.setApplicationDisplayName(QStringLiteral("MagSense Studio"));
    app.setOrganizationName(QStringLiteral("MagSense"));
    app.setApplicationVersion(QStringLiteral("0.2.0"));
    app.setWindowIcon(QIcon(QStringLiteral(":/qml/assets/magsense_logo.png")));
    QFont defaultFont = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    defaultFont.setPointSize(10);
    app.setFont(defaultFont);

    qmlRegisterType<magsense::visualization::MagneticCameraItem>("MagSense.Native", 1, 0, "MagneticCameraItem");
    qmlRegisterType<magsense::visualization::Field3DItem>("MagSense.Native", 1, 0, "Field3DItem");
    qmlRegisterType<magsense::visualization::CompassItem>("MagSense.Native", 1, 0, "CompassItem");

    magsense::app::StudioController controller;

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("studioController"), &controller);

    const QUrl url(QStringLiteral("qrc:/qml/Main.qml"));
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);
    engine.load(url);

    if (engine.rootObjects().isEmpty()) {
        return 1;
    }

    return app.exec();
}
