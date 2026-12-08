#include "mapviewport.h"
#include "platformbridge.h"
#include "remotecontroller.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QSettings>
#include <QtGlobal>

#ifdef PILOT_UI_TESTS
#include <QtQuickTest>
int main(int argc, char *argv[])
{
    QGuiApplication::setOrganizationName(QStringLiteral("PawPilot Tests"));
    QGuiApplication::setOrganizationDomain(QStringLiteral("pilot.test"));
    QGuiApplication::setApplicationVersion(QStringLiteral(DUOJIN_L1W_REMOTE_VERSION));
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    return quick_test_main(argc, argv, "pilot", QUICK_TEST_SOURCE_DIR);
}
#else
int main(int argc, char *argv[])
{
    QGuiApplication::setOrganizationName(QStringLiteral("DuoJin Robotics"));
    QGuiApplication::setOrganizationDomain(QStringLiteral("duojin.local"));
    QGuiApplication::setApplicationName(QStringLiteral("L1W Remote"));
    QGuiApplication::setApplicationVersion(QStringLiteral(DUOJIN_L1W_REMOTE_VERSION));

    QGuiApplication app(argc, argv);
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    QSettings().remove(QStringLiteral("pilot-interface/largeText"));

    RemoteController controller;
    PlatformBridge platform;
    QObject::connect(&app, &QGuiApplication::applicationStateChanged,
                     &controller, &RemoteController::setApplicationState);
    QQmlApplicationEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/"));
    engine.setInitialProperties({
        {QStringLiteral("remoteController"), QVariant::fromValue(static_cast<QObject *>(&controller))},
        {QStringLiteral("platformController"), QVariant::fromValue(static_cast<QObject *>(&platform))}
    });
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    engine.loadFromModule(QStringLiteral("DuoJin.L1W.Remote"), QStringLiteral("Main"));
#else
    engine.load(QUrl(QStringLiteral("qrc:/DuoJin/L1W/Remote/qml/Main.qml")));
#endif
    if (engine.rootObjects().isEmpty())
        return -1;

    controller.setApplicationState(app.applicationState());
    controller.connectGateway();
    return app.exec();
}
#endif
