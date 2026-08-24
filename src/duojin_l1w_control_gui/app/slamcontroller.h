#pragma once

#include <QByteArray>
#include <QObject>
#include <QProcess>
#include <QSettings>
#include <QString>
#include <QTimer>
#include <QVariant>
#include <QVector3D>

#include <cstdint>
#include <memory>

class SlamController final : public QObject
{
    Q_OBJECT

    Q_PROPERTY(bool rosReady READ rosReady NOTIFY telemetryChanged)
    Q_PROPERTY(bool dataConnected READ dataConnected NOTIFY telemetryChanged)
    Q_PROPERTY(bool slamDataActive READ slamDataActive NOTIFY telemetryChanged)
    Q_PROPERTY(bool localizationDataActive READ localizationDataActive NOTIFY telemetryChanged)
    Q_PROPERTY(int cloudAgeMs READ cloudAgeMs NOTIFY telemetryChanged)
    Q_PROPERTY(int currentPoints READ currentPoints NOTIFY telemetryChanged)
    Q_PROPERTY(int accumulatedPoints READ accumulatedPoints NOTIFY telemetryChanged)
    Q_PROPERTY(int pathPoints READ pathPoints NOTIFY telemetryChanged)
    Q_PROPERTY(double cloudRate READ cloudRate NOTIFY telemetryChanged)
    Q_PROPERTY(double positionX READ positionX NOTIFY telemetryChanged)
    Q_PROPERTY(double positionY READ positionY NOTIFY telemetryChanged)
    Q_PROPERTY(double positionZ READ positionZ NOTIFY telemetryChanged)
    Q_PROPERTY(double yaw READ yaw NOTIFY telemetryChanged)
    Q_PROPERTY(bool mapSaturated READ mapSaturated NOTIFY telemetryChanged)

    Q_PROPERTY(bool commandRunning READ commandRunning NOTIFY commandChanged)
    Q_PROPERTY(bool lastCommandSucceeded READ lastCommandSucceeded NOTIFY commandChanged)
    Q_PROPERTY(QString commandTitle READ commandTitle NOTIFY commandChanged)
    Q_PROPERTY(QString commandLog READ commandLog NOTIFY commandChanged)

    Q_PROPERTY(QString remoteHost READ remoteHost WRITE setRemoteHost NOTIFY configurationChanged)
    Q_PROPERTY(QString remoteUser READ remoteUser WRITE setRemoteUser NOTIFY configurationChanged)
    Q_PROPERTY(QString remoteWorkspace READ remoteWorkspace WRITE setRemoteWorkspace NOTIFY configurationChanged)
    Q_PROPERTY(QString remoteRosSetup READ remoteRosSetup WRITE setRemoteRosSetup NOTIFY configurationChanged)
    Q_PROPERTY(QString mapPcdPath READ mapPcdPath WRITE setMapPcdPath NOTIFY configurationChanged)
    Q_PROPERTY(QString mapBundleRoot READ mapBundleRoot WRITE setMapBundleRoot NOTIFY configurationChanged)
    Q_PROPERTY(QString mapSite READ mapSite WRITE setMapSite NOTIFY configurationChanged)
    Q_PROPERTY(QString mapCalibrationPath READ mapCalibrationPath WRITE setMapCalibrationPath
                   NOTIFY configurationChanged)
    Q_PROPERTY(QString activeMapBundlePath READ activeMapBundlePath NOTIFY configurationChanged)
    Q_PROPERTY(QString zenohEndpoint READ zenohEndpoint WRITE setZenohEndpoint NOTIFY configurationChanged)
    Q_PROPERTY(int sshPort READ sshPort WRITE setSshPort NOTIFY configurationChanged)
    Q_PROPERTY(int rosDomainId READ rosDomainId WRITE setRosDomainId NOTIFY configurationChanged)

public:
    explicit SlamController(const QString &configFilePath, QObject *parent = nullptr);
    ~SlamController() override;

    bool rosReady() const { return m_rosReady; }
    bool dataConnected() const { return m_dataConnected; }
    bool slamDataActive() const { return m_slamDataActive; }
    bool localizationDataActive() const { return m_localizationDataActive; }
    int cloudAgeMs() const { return m_cloudAgeMs; }
    int currentPoints() const { return m_currentPoints; }
    int accumulatedPoints() const { return m_accumulatedPoints; }
    int pathPoints() const { return m_pathPoints; }
    double cloudRate() const { return m_cloudRate; }
    double positionX() const { return m_positionX; }
    double positionY() const { return m_positionY; }
    double positionZ() const { return m_positionZ; }
    double yaw() const { return m_yaw; }
    bool mapSaturated() const { return m_mapSaturated; }

    bool commandRunning() const { return m_commandRunning; }
    bool lastCommandSucceeded() const { return m_lastCommandSucceeded; }
    QString commandTitle() const { return m_commandTitle; }
    QString commandLog() const { return m_commandLog; }

    QString remoteHost() const { return m_remoteHost; }
    QString remoteUser() const { return m_remoteUser; }
    QString remoteWorkspace() const { return m_remoteWorkspace; }
    QString remoteRosSetup() const { return m_remoteRosSetup; }
    QString mapPcdPath() const { return m_mapPcdPath; }
    QString mapBundleRoot() const { return m_mapBundleRoot; }
    QString mapSite() const { return m_mapSite; }
    QString mapCalibrationPath() const { return m_mapCalibrationPath; }
    QString activeMapBundlePath() const;
    QString zenohEndpoint() const { return m_zenohEndpoint; }
    int sshPort() const { return m_sshPort; }
    int rosDomainId() const { return m_rosDomainId; }

    void setRemoteHost(const QString &value);
    void setRemoteUser(const QString &value);
    void setRemoteWorkspace(const QString &value);
    void setRemoteRosSetup(const QString &value);
    void setMapPcdPath(const QString &value);
    void setMapBundleRoot(const QString &value);
    void setMapSite(const QString &value);
    void setMapCalibrationPath(const QString &value);
    void setZenohEndpoint(const QString &value);
    void setSshPort(int value);
    void setRosDomainId(int value);

    Q_INVOKABLE void restartRos();
    Q_INVOKABLE void clearAccumulatedMap();
    Q_INVOKABLE void clearCommandLog();
    Q_INVOKABLE void cancelCommand();

    Q_INVOKABLE void prepareSdkStack();
    Q_INVOKABLE void startMappingWorkflow();
    Q_INVOKABLE void saveMappingWorkflow();
    Q_INVOKABLE void startLocalizationWorkflow();
    Q_INVOKABLE void startNavigationWorkflow();
    Q_INVOKABLE void stopActiveWorkflow();

    Q_INVOKABLE void startZenohRouter();
    Q_INVOKABLE void stopZenohRouter();
    Q_INVOKABLE void startRobotForward();
    Q_INVOKABLE void stopRobotForward();
    Q_INVOKABLE void startSlamProcess();
    Q_INVOKABLE void stopSlamProcess();
    Q_INVOKABLE void startNavigationProcess();
    Q_INVOKABLE void stopNavigationProcess();
    Q_INVOKABLE void startLocalizationProcess();
    Q_INVOKABLE void stopLocalizationProcess();

    Q_INVOKABLE void startMapping();
    Q_INVOKABLE void setMappingReady();
    Q_INVOKABLE void saveMap();
    Q_INVOKABLE void loadMap();
    Q_INVOKABLE void startLocalization();
    Q_INVOKABLE void stopLocalization();

signals:
    void telemetryChanged();
    void commandChanged();
    void configurationChanged();

    void worldCloudReady(const QByteArray &vertices, const QVector3D &minimum, const QVector3D &maximum);
    void accumulatedCloudReady(const QByteArray &vertices, const QVector3D &minimum, const QVector3D &maximum);
    void alignedCloudReady(const QByteArray &vertices, const QVector3D &minimum, const QVector3D &maximum);
    void globalMapCloudReady(const QByteArray &vertices, const QVector3D &minimum, const QVector3D &maximum);
    void pathReady(const QByteArray &vertices, const QVector3D &minimum, const QVector3D &maximum);

private:
    struct RosState;

    void loadConfiguration();
    void persistConfiguration(const QString &key, const QVariant &value);
    void applyRosEnvironment();
    void startRos();
    void stopRos();
    void refreshAges();

    void runRemoteCommand(const QString &title, const QString &body);
    QString remoteEnvironment() const;
    QString commonSdkStackCommand(bool waitForSensors,
                                  bool requireRobotState = false) const;
    QString validateActiveMapBundleCommand() const;
    QString waitForServiceCommand(const QString &serviceName, int timeoutSeconds) const;
    QStringList sshArguments(const QString &body) const;
    bool validateRemoteConfiguration(QString *error) const;
    void appendCommandLog(const QString &line);
    void beginCommand(const QString &title);
    void finishCommand(bool succeeded, const QString &summary);

    void callMapStateService(quint8 state, const QString &title);
    void callLocalizationStateService(quint8 state, const QString &title);

    std::unique_ptr<QSettings> m_settings;
    std::unique_ptr<RosState> m_ros;
    QProcess m_commandProcess;
    QTimer m_ageTimer;

    bool m_rosReady = false;
    bool m_dataConnected = false;
    bool m_slamDataActive = false;
    bool m_localizationDataActive = false;
    int m_cloudAgeMs = -1;
    int m_currentPoints = 0;
    int m_accumulatedPoints = 0;
    int m_pathPoints = 0;
    double m_cloudRate = 0.0;
    double m_positionX = 0.0;
    double m_positionY = 0.0;
    double m_positionZ = 0.0;
    double m_yaw = 0.0;
    bool m_mapSaturated = false;
    qint64 m_lastWorldCloudMs = 0;
    qint64 m_lastSlamPoseMs = 0;
    qint64 m_lastLocalizationPoseMs = 0;

    bool m_commandRunning = false;
    bool m_lastCommandSucceeded = true;
    QString m_commandTitle;
    QString m_commandLog;

    QString m_remoteHost;
    QString m_remoteUser;
    QString m_remoteWorkspace;
    QString m_remoteRosSetup;
    QString m_mapPcdPath;
    QString m_mapBundleRoot;
    QString m_mapSite;
    QString m_mapCalibrationPath;
    QString m_zenohEndpoint;
    QString m_rmwImplementation;
    int m_sshPort = 22;
    int m_rosDomainId = 24;
};
