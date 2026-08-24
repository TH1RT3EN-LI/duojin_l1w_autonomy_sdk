#pragma once

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QJsonObject>
#include <QObject>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <QVariantList>

class RemoteController final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QUrl cameraUrl READ cameraUrl CONSTANT)
    Q_PROPERTY(QUrl d435RgbUrl READ d435RgbUrl CONSTANT)
    Q_PROPERTY(QUrl depthCameraUrl READ depthCameraUrl CONSTANT)
    Q_PROPERTY(QUrl d435Infra1Url READ d435Infra1Url CONSTANT)
    Q_PROPERTY(QUrl d435Infra2Url READ d435Infra2Url CONSTANT)
    Q_PROPERTY(QUrl d435PointCloudUrl READ d435PointCloudUrl CONSTANT)
    Q_PROPERTY(QUrl thermalCameraUrl READ thermalCameraUrl CONSTANT)
    Q_PROPERTY(bool connectionRequested READ connectionRequested NOTIFY connectionStateChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY connectionStateChanged)
    Q_PROPERTY(bool actionChannelAvailable READ actionChannelAvailable NOTIFY connectionStateChanged)
    Q_PROPERTY(bool healthy READ healthy NOTIFY connectionStateChanged)
    Q_PROPERTY(QString connectionState READ connectionState NOTIFY connectionStateChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY statusChanged)
    Q_PROPERTY(QString actionStatus READ actionStatus NOTIFY statusChanged)
    Q_PROPERTY(int battery READ battery NOTIFY telemetryChanged)
    Q_PROPERTY(int controlMode READ controlMode NOTIFY telemetryChanged)
    Q_PROPERTY(double roll READ roll NOTIFY telemetryChanged)
    Q_PROPERTY(double pitch READ pitch NOTIFY telemetryChanged)
    Q_PROPERTY(double yaw READ yaw NOTIFY telemetryChanged)
    Q_PROPERTY(double velocityX READ velocityX NOTIFY telemetryChanged)
    Q_PROPERTY(double velocityY READ velocityY NOTIFY telemetryChanged)
    Q_PROPERTY(double velocityYaw READ velocityYaw NOTIFY telemetryChanged)
    Q_PROPERTY(QVariantList joints READ joints NOTIFY telemetryChanged)
    Q_PROPERTY(int telemetryAgeMs READ telemetryAgeMs NOTIFY telemetryAgeChanged)
    Q_PROPERTY(bool estopped READ estopped NOTIFY telemetryChanged)
    Q_PROPERTY(bool valveOpen READ valveOpen NOTIFY valveChanged)
    Q_PROPERTY(bool valveCommandPending READ valveCommandPending NOTIFY valveChanged)
    Q_PROPERTY(QVariantList programs READ programs NOTIFY programsChanged)
    Q_PROPERTY(QVariantList highLevelActions READ highLevelActions NOTIFY actionsChanged)
    Q_PROPERTY(bool mappingRunning READ mappingRunning NOTIFY programsChanged)
    Q_PROPERTY(bool mappingSessionLocked READ mappingSessionLocked NOTIFY programsChanged)
    Q_PROPERTY(bool navigationRunning READ navigationRunning NOTIFY programsChanged)
    Q_PROPERTY(bool workflowConnected READ workflowConnected NOTIFY workflowChanged)
    Q_PROPERTY(QString workflowMode READ workflowMode NOTIFY workflowChanged)
    Q_PROPERTY(QString mappingState READ mappingState NOTIFY workflowChanged)
    Q_PROPERTY(bool mappingSaving READ mappingSaving NOTIFY workflowChanged)
    Q_PROPERTY(QString mappingSavePath READ mappingSavePath NOTIFY workflowChanged)
    Q_PROPERTY(QString mappingInputStatus READ mappingInputStatus NOTIFY workflowChanged)
    Q_PROPERTY(int cloudAgeMs READ cloudAgeMs NOTIFY workflowChanged)
    Q_PROPERTY(int mapAgeMs READ mapAgeMs NOTIFY workflowChanged)
    Q_PROPERTY(double mapPoseX READ mapPoseX NOTIFY workflowChanged)
    Q_PROPERTY(double mapPoseY READ mapPoseY NOTIFY workflowChanged)
    Q_PROPERTY(double mapPoseYaw READ mapPoseYaw NOTIFY workflowChanged)
    Q_PROPERTY(QString navigationState READ navigationState NOTIFY workflowChanged)
    Q_PROPERTY(bool navigationSafetyReleased READ navigationSafetyReleased NOTIFY workflowChanged)
    Q_PROPERTY(QVariantList liveScan READ liveScan NOTIFY geometryChanged)
    Q_PROPERTY(QVariantList mapPoints READ mapPoints NOTIFY geometryChanged)
    Q_PROPERTY(QVariantList navigationPath READ navigationPath NOTIFY geometryChanged)
    Q_PROPERTY(int geometryPointStride READ geometryPointStride NOTIFY geometryChanged)
    Q_PROPERTY(QByteArray mapGridData READ mapGridData NOTIFY mapChanged)
    Q_PROPERTY(int mapGridWidth READ mapGridWidth NOTIFY mapChanged)
    Q_PROPERTY(int mapGridHeight READ mapGridHeight NOTIFY mapChanged)
    Q_PROPERTY(double mapResolution READ mapResolution NOTIFY mapChanged)
    Q_PROPERTY(double mapOriginX READ mapOriginX NOTIFY mapChanged)
    Q_PROPERTY(double mapOriginY READ mapOriginY NOTIFY mapChanged)
    Q_PROPERTY(double mapOriginYaw READ mapOriginYaw NOTIFY mapChanged)

public:
    explicit RemoteController(QObject *parent = nullptr);

    QString gatewayHost() const { return m_gatewayHost; }
    int gatewayPort() const { return m_gatewayPort; }
    QString token() const { return m_token; }
    QUrl cameraUrl() const { return m_cameraUrl; }
    QUrl d435RgbUrl() const { return m_d435RgbUrl; }
    QUrl depthCameraUrl() const { return m_depthCameraUrl; }
    QUrl d435Infra1Url() const { return m_d435Infra1Url; }
    QUrl d435Infra2Url() const { return m_d435Infra2Url; }
    QUrl d435PointCloudUrl() const { return m_d435PointCloudUrl; }
    QUrl thermalCameraUrl() const { return m_thermalCameraUrl; }
    bool connectionRequested() const { return m_connectionRequested; }
    bool connected() const { return m_authenticated; }
    bool actionChannelAvailable() const;
    bool healthy() const;
    QString connectionState() const;
    QString lastError() const;
    QString actionStatus() const { return m_actionStatus; }
    int battery() const { return m_battery; }
    int controlMode() const { return m_controlMode; }
    double roll() const { return m_roll; }
    double pitch() const { return m_pitch; }
    double yaw() const { return m_yaw; }
    double velocityX() const { return m_velocityX; }
    double velocityY() const { return m_velocityY; }
    double velocityYaw() const { return m_velocityYaw; }
    QVariantList joints() const { return m_joints; }
    int telemetryAgeMs() const;
    bool estopped() const { return m_estopped; }
    bool valveOpen() const { return m_valveOpen; }
    bool valveCommandPending() const { return m_valveCommandPending; }
    QVariantList programs() const { return m_programs; }
    QVariantList highLevelActions() const { return m_highLevelActions; }
    bool mappingRunning() const { return m_mappingRunning; }
    bool mappingSessionLocked() const { return m_mappingRunning || m_mappingStartPending; }
    bool navigationRunning() const { return m_navigationRunning; }
    bool workflowConnected() const { return m_workflowConnected; }
    QString workflowMode() const { return m_workflowMode; }
    QString mappingState() const { return m_mappingState; }
    bool mappingSaving() const { return m_mappingSaving || m_mappingSavePending; }
    QString mappingSavePath() const { return m_mappingSavePath; }
    QString mappingInputStatus() const { return m_mappingInputStatus; }
    int cloudAgeMs() const { return m_cloudAgeMs; }
    int mapAgeMs() const { return m_mapAgeMs; }
    double mapPoseX() const { return m_mapPoseX; }
    double mapPoseY() const { return m_mapPoseY; }
    double mapPoseYaw() const { return m_mapPoseYaw; }
    QString navigationState() const { return m_navigationState; }
    bool navigationSafetyReleased() const { return m_navigationSafetyReleased; }
    QVariantList liveScan() const { return m_liveScan; }
    QVariantList mapPoints() const { return m_mapPoints; }
    QVariantList navigationPath() const { return m_navigationPath; }
    int geometryPointStride() const { return m_geometryPointStride; }
    QByteArray mapGridData() const { return m_mapGridData; }
    int mapGridWidth() const { return m_mapGridWidth; }
    int mapGridHeight() const { return m_mapGridHeight; }
    double mapResolution() const { return m_mapResolution; }
    double mapOriginX() const { return m_mapOriginX; }
    double mapOriginY() const { return m_mapOriginY; }
    double mapOriginYaw() const { return m_mapOriginYaw; }

    Q_INVOKABLE void connectGateway();
    Q_INVOKABLE void disconnectGateway();
    Q_INVOKABLE void setMotionTarget(double forward, double lateral, double yawRate);
    Q_INVOKABLE void stopMotion();
    Q_INVOKABLE void softEstop();
    Q_INVOKABLE void clearEstop();
    Q_INVOKABLE void toggleValve();
    Q_INVOKABLE void runHighLevelAction(const QString &id);
    Q_INVOKABLE void startProgram(const QString &id);
    Q_INVOKABLE void stopProgram(const QString &id);
    Q_INVOKABLE void startMapping();
    Q_INVOKABLE void saveMapping();
    Q_INVOKABLE void stopMapping();
    Q_INVOKABLE void startNavigation();
    Q_INVOKABLE void stopNavigation();
    Q_INVOKABLE void setNavigationSafetyReleased(bool released);
    Q_INVOKABLE void sendNavigationGoal(double x, double y, double yaw = 0.0);
    Q_INVOKABLE void cancelNavigation();

public slots:
    void setApplicationState(Qt::ApplicationState state);

signals:
    void connectionStateChanged();
    void statusChanged();
    void telemetryChanged();
    void telemetryAgeChanged();
    void valveChanged();
    void programsChanged();
    void actionsChanged();
    void workflowChanged();
    void geometryChanged();
    void mapChanged();

private slots:
    void openSocket();
    void onSocketConnected();
    void onSocketDisconnected();
    void onReadyRead();
    void sendMotionFrame();
    void sendMotionFrame(bool allowNeutral);
    void sendHeartbeat();
    void updateTelemetryAge();

private:
    void processMessage(const QJsonObject &message);
    void sendMessage(QJsonObject message);
    void sendAction(const QString &name);
    void sendValveCommand(bool open);
    void sendWorkflow(const QString &operation, QJsonObject fields = {});
    void setTransientActionStatus(const QString &status);
    void resetWorkflowPresentation();
    void resetTransportState(const QString &reason);
    quint64 nextSequence();

    QTcpSocket m_socket;
    QTimer m_motionTimer;
    QTimer m_heartbeatTimer;
    QTimer m_reconnectTimer;
    QTimer m_telemetryAgeTimer;
    QTimer m_statusClearTimer;
    QElapsedTimer m_telemetryClock;
    QByteArray m_receiveBuffer;

    const QString m_gatewayHost = QStringLiteral("192.168.234.234");
    const int m_gatewayPort = 46000;
    const QString m_token = QStringLiteral("l1w-retroid-pocket4-hotspot-v1");
    const QUrl m_cameraUrl = QUrl(QStringLiteral("rtsp://192.168.234.1:8554/test"));
    const QUrl m_d435RgbUrl = QUrl(QStringLiteral("rtsp://192.168.234.234:8555/d435-color"));
    const QUrl m_depthCameraUrl = QUrl(QStringLiteral("rtsp://192.168.234.234:8555/d435-depth"));
    const QUrl m_d435Infra1Url = QUrl(QStringLiteral("rtsp://192.168.234.234:8555/d435-ir1"));
    const QUrl m_d435Infra2Url = QUrl(QStringLiteral("rtsp://192.168.234.234:8555/d435-ir2"));
    const QUrl m_d435PointCloudUrl = QUrl(QStringLiteral("rtsp://192.168.234.234:8555/d435-pointcloud"));
    const QUrl m_thermalCameraUrl = QUrl(QStringLiteral("rtsp://192.168.234.234:8555/thermal"));
    bool m_connectionRequested = false;
    bool m_applicationActive = true;
    bool m_authenticated = false;
    bool m_sdkConnected = false;
    bool m_estopped = true;
    bool m_valveOpen = false;
    bool m_valveStateKnown = false;
    bool m_valveCommandPending = false;
    bool m_pendingValveOpen = false;
    quint64 m_pendingValveRequest = 0;
    quint64 m_sequence = 0;
    double m_targetForward = 0.0;
    double m_targetLateral = 0.0;
    double m_targetYaw = 0.0;
    int m_battery = -1;
    int m_controlMode = -1;
    double m_roll = 0.0;
    double m_pitch = 0.0;
    double m_yaw = 0.0;
    double m_velocityX = 0.0;
    double m_velocityY = 0.0;
    double m_velocityYaw = 0.0;
    QVariantList m_joints;
    QString m_lastError;
    QString m_workflowError;
    QString m_serverError;
    QString m_actionStatus;
    QVariantList m_programs;
    QVariantList m_highLevelActions;
    bool m_mappingRunning = false;
    bool m_mappingStartPending = false;
    bool m_navigationRunning = false;
    bool m_workflowConnected = false;
    QString m_workflowMode;
    QString m_mappingState;
    bool m_mappingSaving = false;
    bool m_mappingSavePending = false;
    QString m_mappingSavePath;
    QString m_mappingInputStatus;
    int m_cloudAgeMs = -1;
    int m_mapAgeMs = -1;
    double m_mapPoseX = 0.0;
    double m_mapPoseY = 0.0;
    double m_mapPoseYaw = 0.0;
    QString m_navigationState;
    bool m_navigationSafetyReleased = false;
    quint64 m_latestWorkflowRequest = 0;
    bool m_latestWorkflowNeedsBridgeAck = false;
    QString m_latestWorkflowOperation;
    QVariantList m_liveScan;
    QVariantList m_mapPoints;
    QVariantList m_navigationPath;
    int m_geometryPointStride = 2;
    QByteArray m_mapGridData;
    int m_mapGridWidth = 0;
    int m_mapGridHeight = 0;
    double m_mapResolution = 0.05;
    double m_mapOriginX = 0.0;
    double m_mapOriginY = 0.0;
    double m_mapOriginYaw = 0.0;
};
