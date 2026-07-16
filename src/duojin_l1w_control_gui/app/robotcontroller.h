#pragma once

#include <QObject>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVector3D>

class RobotWorker;

class RobotController final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(bool connecting READ connecting NOTIFY connectingChanged)
    Q_PROPERTY(int batteryLevel READ batteryLevel NOTIFY batteryLevelChanged)
    Q_PROPERTY(int signalStrength READ signalStrength NOTIFY signalStrengthChanged)
    Q_PROPERTY(QString signalInterface READ signalInterface NOTIFY signalInterfaceChanged)
    Q_PROPERTY(int controlMode READ controlMode NOTIFY controlModeChanged)
    Q_PROPERTY(QString controlModeName READ controlModeName NOTIFY controlModeChanged)
    Q_PROPERTY(double roll READ roll NOTIFY attitudeChanged)
    Q_PROPERTY(double pitch READ pitch NOTIFY attitudeChanged)
    Q_PROPERTY(double yaw READ yaw NOTIFY attitudeChanged)
    Q_PROPERTY(QVector3D bodyVelocity READ bodyVelocity NOTIFY bodyVelocityChanged)
    Q_PROPERTY(QVariantList joints READ joints NOTIFY jointsChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(QString localIp READ localIp WRITE setLocalIp NOTIFY localIpChanged)
    Q_PROPERTY(QString robotIp READ robotIp WRITE setRobotIp NOTIFY robotIpChanged)
    Q_PROPERTY(QUrl cameraStreamUrl READ cameraStreamUrl NOTIFY robotIpChanged)
    Q_PROPERTY(int localPort READ localPort WRITE setLocalPort NOTIFY localPortChanged)

public:
    explicit RobotController(QObject *parent = nullptr);
    ~RobotController() override;

    bool connected() const { return m_connected; }
    bool connecting() const { return m_connecting; }
    int batteryLevel() const { return m_batteryLevel; }
    int signalStrength() const { return m_signalStrength; }
    QString signalInterface() const { return m_signalInterface; }
    int controlMode() const { return m_controlMode; }
    QString controlModeName() const;
    double roll() const { return m_roll; }
    double pitch() const { return m_pitch; }
    double yaw() const { return m_yaw; }
    QVector3D bodyVelocity() const { return m_bodyVelocity; }
    QVariantList joints() const { return m_joints; }
    QString lastError() const { return m_lastError; }
    QString localIp() const { return m_localIp; }
    QString robotIp() const { return m_robotIp; }
    QUrl cameraStreamUrl() const;
    int localPort() const { return m_localPort; }

    void setLocalIp(const QString &ip);
    void setRobotIp(const QString &ip);
    void setLocalPort(int port);

    Q_INVOKABLE void connectRobot();
    Q_INVOKABLE void disconnectRobot();
    Q_INVOKABLE void setVelocity(double forward, double lateral, double yawRate);
    Q_INVOKABLE void stop();
    Q_INVOKABLE void standUp();
    Q_INVOKABLE void lieDown();
    Q_INVOKABLE void passive();

signals:
    void connectedChanged();
    void connectingChanged();
    void batteryLevelChanged();
    void signalStrengthChanged();
    void signalInterfaceChanged();
    void controlModeChanged();
    void attitudeChanged();
    void bodyVelocityChanged();
    void jointsChanged();
    void lastErrorChanged();
    void localIpChanged();
    void robotIpChanged();
    void localPortChanged();

    void connectRequested(const QString &localIp, int localPort, const QString &robotIp);
    void disconnectRequested();
    void velocityRequested(float forward, float lateral, float yawRate);
    void actionRequested(int action);
    void shutdownRequested();

private slots:
    void applyConnectionState(bool connected, bool connecting, const QString &error);
    void applyTelemetry(const QVariantMap &telemetry);
    void updateWirelessSignal();

private:
    void setError(const QString &error);
    void clearTelemetry();

    QThread m_workerThread;
    RobotWorker *m_worker = nullptr;
    QTimer m_wirelessTimer;

    bool m_connected = false;
    bool m_connecting = false;
    int m_batteryLevel = -1;
    int m_signalStrength = -1;
    QString m_signalInterface;
    int m_controlMode = -1;
    double m_roll = 0.0;
    double m_pitch = 0.0;
    double m_yaw = 0.0;
    QVector3D m_bodyVelocity;
    QVariantList m_joints;
    QString m_lastError;
    QString m_localIp;
    QString m_robotIp;
    int m_localPort = 43988;
};
