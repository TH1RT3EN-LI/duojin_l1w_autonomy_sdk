#include <QGuiApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QtQuick3D/qtquick3dglobal.h>
#include <QQuickStyle>
#include <QStandardPaths>

#include "robotcontroller.h"
#include "rtspvideoplayer.h"
#include "scenegeometry.h"
#include "slamcontroller.h"

int main(int argc, char *argv[])
{
    qml_register_types_QtQuick3D();
    qmlRegisterType<RtspVideoPlayer>("DuoJin.Video", 1, 0, "RtspVideoPlayer");
    QGuiApplication::setOrganizationName(QStringLiteral("DuoJin Robotics"));
    QGuiApplication::setOrganizationDomain(QStringLiteral("duojin.local"));
    QGuiApplication::setApplicationName(QStringLiteral("L1W Console"));

    QGuiApplication app(argc, argv);
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    QCommandLineParser commandLine;
    commandLine.setApplicationDescription(QStringLiteral("DuoJin L1W control console"));
    commandLine.addHelpOption();
    commandLine.addVersionOption();
    const QCommandLineOption configOption(
        {QStringLiteral("c"), QStringLiteral("config")},
        QStringLiteral("Load and save settings using this INI file."),
        QStringLiteral("file"));
    commandLine.addOption(configOption);
    commandLine.process(app);

    QString configFilePath = commandLine.value(configOption);
    if (configFilePath.isEmpty())
        configFilePath = qEnvironmentVariable("DUOJIN_L1W_CONFIG");
    if (configFilePath.isEmpty()) {
        QString configDirectory =
            QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        if (configDirectory.isEmpty())
            configDirectory = QDir::home().filePath(QStringLiteral(".config/duojin-l1w"));
        configFilePath = QDir(configDirectory).filePath(QStringLiteral("l1w-console.ini"));
    }
    configFilePath = QFileInfo(configFilePath).absoluteFilePath();

    RobotController robotController(configFilePath);
    SceneGeometry worldPointGeometry(SceneGeometry::Primitive::Points);
    SceneGeometry accumulatedPointGeometry(SceneGeometry::Primitive::Points);
    SceneGeometry alignedPointGeometry(SceneGeometry::Primitive::Points);
    SceneGeometry globalMapPointGeometry(SceneGeometry::Primitive::Points);
    SceneGeometry slamPathGeometry(SceneGeometry::Primitive::LineStrip);
    SlamController slamController(configFilePath);

    QObject::connect(&slamController,
                     &SlamController::worldCloudReady,
                     &worldPointGeometry,
                     &SceneGeometry::updateVertices);
    QObject::connect(&slamController,
                     &SlamController::accumulatedCloudReady,
                     &accumulatedPointGeometry,
                     &SceneGeometry::updateVertices);
    QObject::connect(&slamController,
                     &SlamController::alignedCloudReady,
                     &alignedPointGeometry,
                     &SceneGeometry::updateVertices);
    QObject::connect(&slamController,
                     &SlamController::globalMapCloudReady,
                     &globalMapPointGeometry,
                     &SceneGeometry::updateVertices);
    QObject::connect(&slamController,
                     &SlamController::pathReady,
                     &slamPathGeometry,
                     &SceneGeometry::updateVertices);

    QQmlApplicationEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/qml/imports"));
    engine.rootContext()->setContextProperty(QStringLiteral("robot"), &robotController);
    engine.rootContext()->setContextProperty(QStringLiteral("slam"), &slamController);
    engine.rootContext()->setContextProperty(QStringLiteral("worldPointGeometry"), &worldPointGeometry);
    engine.rootContext()->setContextProperty(QStringLiteral("accumulatedPointGeometry"),
                                             &accumulatedPointGeometry);
    engine.rootContext()->setContextProperty(QStringLiteral("alignedPointGeometry"),
                                             &alignedPointGeometry);
    engine.rootContext()->setContextProperty(QStringLiteral("globalMapPointGeometry"),
                                             &globalMapPointGeometry);
    engine.rootContext()->setContextProperty(QStringLiteral("slamPathGeometry"), &slamPathGeometry);

    const QUrl mainUrl(QStringLiteral("qrc:/qml/Main.qml"));
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreated,
        &app,
        [mainUrl](QObject *object, const QUrl &url) {
            if (!object && url == mainUrl) {
                QCoreApplication::exit(-1);
                return;
            }

        },
        Qt::QueuedConnection);

    engine.load(mainUrl);
    return app.exec();
}
