#include "robotcontroller.h"

#include <QElapsedTimer>
#include <QFile>
#include <QMetaObject>
#include <QRegularExpression>
#include <QSettings>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <memory>
#include <vector>

#include <zsl-1w/highlevel.h>

namespace {

enum RobotAction {
    Stand = 0,
    Lie = 1,
    Passive = 2
};

float vectorValue(const std::vector<float> &values, int index)
{
    return index >= 0 && index < static_cast<int>(values.size()) ? values[index] : 0.0F;
}

QVariantList jointRows(const std::vector<float> &abad,
                       const std::vector<float> &hip,
                       const std::vector<float> &knee,
                       const std::vector<float> &foot)
{
    static const std::array<QString, 4> names = {
        QStringLiteral("FR"), QStringLiteral("FL"),
        QStringLiteral("RR"), QStringLiteral("RL")
    };

    QVariantList rows;
    rows.reserve(4);
    for (int index = 0; index < 4; ++index) {
        QVariantMap row;
        row.insert(QStringLiteral("name"), names[index]);
        row.insert(QStringLiteral("abad"), vectorValue(abad, index));
        row.insert(QStringLiteral("hip"), vectorValue(hip, index));
        row.insert(QStringLiteral("knee"), vectorValue(knee, index));
        row.insert(QStringLiteral("foot"), vectorValue(foot, index));
        rows.push_back(row);
    }
    return rows;
}

} // namespace

class RobotWorker final : public QObject
{
    Q_OBJECT

public:
    explicit RobotWorker(QObject *parent = nullptr)
        : QObject(parent)
    {
    }

public slots:
    void start()
    {
        m_telemetryTimer = new QTimer(this);
        m_telemetryTimer->setInterval(100);
        connect(m_telemetryTimer, &QTimer::timeout, this, &RobotWorker::pollTelemetry);
        m_telemetryTimer->start();

        m_motionTimer = new QTimer(this);
        m_motionTimer->setInterval(50);
        connect(m_motionTimer, &QTimer::timeout, this, &RobotWorker::sendMotion);
        m_motionTimer->start();

    }

    void connectRobot(const QString &localIp, int localPort, const QString &robotIp)
    {
        stopAndReleaseRobot();
        emit connectionState(false, true, QString());

        try {
            m_robot = std::make_unique<mc_sdk::zsl_1w::HighLevel>();
            m_robot->initRobot(localIp.toStdString(), localPort, robotIp.toStdString());
            m_connectClock.restart();
            m_waitingForConnection = true;
        } catch (const std::exception &exception) {
            stopAndReleaseRobot();
            emit connectionState(false, false, QString::fromUtf8(exception.what()));
        } catch (...) {
            stopAndReleaseRobot();
            emit connectionState(false, false, QStringLiteral("初始化 SDK 失败"));
        }
    }

    void disconnectRobot()
    {
        stopAndReleaseRobot();
        emit connectionState(false, false, QString());
    }

    void setVelocity(float forward, float lateral, float yawRate)
    {
        m_forward = std::clamp(forward, -3.7F, 3.7F);
        m_lateral = std::clamp(lateral, -1.0F, 1.0F);
        m_yawRate = std::clamp(yawRate, -3.0F, 3.0F);
        m_motionActive = std::abs(m_forward) + std::abs(m_lateral)
                         + std::abs(m_yawRate) > 0.01F;
        if (!m_motionActive)
            m_stopBursts = 3;

    }

    void invokeAction(int action)
    {
        if (!m_connected || !m_robot)
            return;

        try {
            uint32_t result = 0;
            if (action == Stand) {
                result = m_robot->standUp();
            } else if (action == Lie) {
                m_forward = m_lateral = m_yawRate = 0.0F;
                m_motionActive = false;
                m_stopBursts = 0;
                m_robot->move(0.0F, 0.0F, 0.0F);
                result = m_robot->lieDown();
            } else if (action == Passive) {
                m_forward = m_lateral = m_yawRate = 0.0F;
                m_motionActive = false;
                m_stopBursts = 0;
                m_robot->move(0.0F, 0.0F, 0.0F);
                result = m_robot->passive();
            }

            if (result != 0)
                emit commandError(QStringLiteral("操作未执行，错误码 %1").arg(result));
        } catch (const std::exception &exception) {
            emit commandError(QString::fromUtf8(exception.what()));
        } catch (...) {
            emit commandError(QStringLiteral("操作执行失败"));
        }
    }

    void shutdown()
    {
        if (m_telemetryTimer)
            m_telemetryTimer->stop();
        if (m_motionTimer)
            m_motionTimer->stop();
        stopAndReleaseRobot();
    }

signals:
    void connectionState(bool connected, bool connecting, const QString &error);
    void telemetryReady(const QVariantMap &telemetry);
    void commandError(const QString &error);

private slots:
    void pollTelemetry()
    {
        if (!m_robot)
            return;

        try {
            const bool nowConnected = m_robot->checkConnect();
            if (nowConnected != m_connected) {
                m_connected = nowConnected;
                m_waitingForConnection = false;
                emit connectionState(m_connected, false,
                                     m_connected ? QString() : QStringLiteral("机器人已断开"));
            }

            if (!nowConnected) {
                if (m_waitingForConnection && m_connectClock.elapsed() > 3500) {
                    m_waitingForConnection = false;
                    emit connectionState(false, false, QStringLiteral("连接超时"));
                }
                return;
            }

            const auto rpy = m_robot->getRPY();
            const auto velocity = m_robot->getBodyVelocity();

            QVariantMap telemetry;
            telemetry.insert(QStringLiteral("battery"),
                             std::clamp(static_cast<int>(m_robot->getBatteryPower()), 0, 100));
            telemetry.insert(QStringLiteral("mode"),
                             static_cast<int>(m_robot->getCurrentCtrlmode()));
            telemetry.insert(QStringLiteral("roll"), vectorValue(rpy, 0));
            telemetry.insert(QStringLiteral("pitch"), vectorValue(rpy, 1));
            telemetry.insert(QStringLiteral("yaw"), vectorValue(rpy, 2));
            telemetry.insert(QStringLiteral("velocity"), QVector3D(
                                 vectorValue(velocity, 0),
                                 vectorValue(velocity, 1),
                                 vectorValue(velocity, 2)));
            telemetry.insert(QStringLiteral("joints"), jointRows(
                                 m_robot->getLegAbadJoint(),
                                 m_robot->getLegHipJoint(),
                                 m_robot->getLegKneeJoint(),
                                 m_robot->getLegFootJoint()));
            emit telemetryReady(telemetry);
        } catch (const std::exception &exception) {
            emit commandError(QString::fromUtf8(exception.what()));
        } catch (...) {
            emit commandError(QStringLiteral("状态读取失败"));
        }
    }

    void sendMotion()
    {
        if (!m_connected || !m_robot)
            return;
        if (!m_motionActive && m_stopBursts <= 0)
            return;

        try {
            const uint32_t result = m_robot->move(m_forward, m_lateral, m_yawRate);
            if (!m_motionActive)
                --m_stopBursts;
            if (result != 0 && result != m_lastMotionError) {
                m_lastMotionError = result;
                emit commandError(QStringLiteral("移动指令错误 %1").arg(result));
            }
        } catch (...) {
            emit commandError(QStringLiteral("移动指令发送失败"));
        }
    }

private:
    void stopAndReleaseRobot()
    {
        m_forward = m_lateral = m_yawRate = 0.0F;
        m_motionActive = false;
        m_stopBursts = 0;
        if (m_robot && m_connected) {
            try {
                m_robot->move(0.0F, 0.0F, 0.0F);
            } catch (...) {
            }
        }
        m_connected = false;
        m_waitingForConnection = false;
        m_robot.reset();
    }

    QTimer *m_telemetryTimer = nullptr;
    QTimer *m_motionTimer = nullptr;
    std::unique_ptr<mc_sdk::zsl_1w::HighLevel> m_robot;
    QElapsedTimer m_connectClock;
    bool m_connected = false;
    bool m_waitingForConnection = false;
    float m_forward = 0.0F;
    float m_lateral = 0.0F;
    float m_yawRate = 0.0F;
    bool m_motionActive = false;
    int m_stopBursts = 0;
    uint32_t m_lastMotionError = 0;
};

RobotController::RobotController(QObject *parent)
    : QObject(parent)
{
    QSettings settings;
    m_localIp = settings.value(QStringLiteral("network/localIp"),
                               QStringLiteral("192.168.234.15")).toString();
    m_robotIp = settings.value(QStringLiteral("network/robotIp"),
                               QStringLiteral("192.168.234.1")).toString();
    m_localPort = settings.value(QStringLiteral("network/localPort"), 43988).toInt();
    m_worker = new RobotWorker;
    m_worker->moveToThread(&m_workerThread);
    connect(&m_workerThread, &QThread::started, m_worker, &RobotWorker::start);
    connect(&m_workerThread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(this, &RobotController::connectRequested, m_worker, &RobotWorker::connectRobot);
    connect(this, &RobotController::disconnectRequested, m_worker, &RobotWorker::disconnectRobot);
    connect(this, &RobotController::velocityRequested, m_worker, &RobotWorker::setVelocity);
    connect(this, &RobotController::actionRequested, m_worker, &RobotWorker::invokeAction);
    connect(this, &RobotController::shutdownRequested, m_worker, &RobotWorker::shutdown);
    connect(m_worker, &RobotWorker::connectionState,
            this, &RobotController::applyConnectionState);
    connect(m_worker, &RobotWorker::telemetryReady,
            this, &RobotController::applyTelemetry);
    connect(m_worker, &RobotWorker::commandError,
            this, &RobotController::setError);
    m_workerThread.start();

    connect(&m_wirelessTimer, &QTimer::timeout,
            this, &RobotController::updateWirelessSignal);
    m_wirelessTimer.start(1500);
    updateWirelessSignal();
}

RobotController::~RobotController()
{
    if (m_workerThread.isRunning()) {
        QMetaObject::invokeMethod(m_worker, "shutdown", Qt::BlockingQueuedConnection);
        m_workerThread.quit();
        m_workerThread.wait();
    }
}

QString RobotController::controlModeName() const
{
    if (!m_connected || m_controlMode < 0)
        return QStringLiteral("—");

    switch (m_controlMode) {
    case 0:
        return QStringLiteral("阻尼");
    case 1:
        return QStringLiteral("站立");
    case 3:
        return QStringLiteral("移动");
    default:
        return QStringLiteral("模式 %1").arg(m_controlMode);
    }
}

QUrl RobotController::cameraStreamUrl() const
{
    QUrl url;
    url.setScheme(QStringLiteral("rtsp"));
    url.setHost(m_robotIp);
    url.setPort(8554);
    url.setPath(QStringLiteral("/test"));
    return url;
}

void RobotController::setLocalIp(const QString &ip)
{
    const QString value = ip.trimmed();
    if (m_localIp == value)
        return;
    m_localIp = value;
    QSettings().setValue(QStringLiteral("network/localIp"), value);
    emit localIpChanged();
}

void RobotController::setRobotIp(const QString &ip)
{
    const QString value = ip.trimmed();
    if (m_robotIp == value)
        return;
    m_robotIp = value;
    QSettings().setValue(QStringLiteral("network/robotIp"), value);
    emit robotIpChanged();
}

void RobotController::setLocalPort(int port)
{
    const int value = std::clamp(port, 1, 65535);
    if (m_localPort == value)
        return;
    m_localPort = value;
    QSettings().setValue(QStringLiteral("network/localPort"), value);
    emit localPortChanged();
}

void RobotController::connectRobot()
{
    if (!m_connecting) {
        m_connecting = true;
        emit connectingChanged();
    }
    setError(QString());
    emit connectRequested(m_localIp, m_localPort, m_robotIp);
}

void RobotController::disconnectRobot()
{
    stop();
    emit disconnectRequested();
}

void RobotController::setVelocity(double forward, double lateral, double yawRate)
{
    if (!m_connected)
        return;
    emit velocityRequested(static_cast<float>(forward),
                           static_cast<float>(lateral),
                           static_cast<float>(yawRate));
}

void RobotController::stop()
{
    emit velocityRequested(0.0F, 0.0F, 0.0F);
}

void RobotController::standUp()
{
    if (m_connected)
        emit actionRequested(Stand);
}

void RobotController::lieDown()
{
    if (m_connected)
        emit actionRequested(Lie);
}

void RobotController::passive()
{
    if (m_connected)
        emit actionRequested(Passive);
}

void RobotController::applyConnectionState(bool connected, bool connecting,
                                           const QString &error)
{
    if (m_connected != connected) {
        m_connected = connected;
        emit connectedChanged();
    }
    if (m_connecting != connecting) {
        m_connecting = connecting;
        emit connectingChanged();
    }
    if (connected)
        updateWirelessSignal();
    else
        clearTelemetry();
    setError(error);
}

void RobotController::applyTelemetry(const QVariantMap &telemetry)
{
    if (!m_connected)
        return;

    const int battery = telemetry.value(QStringLiteral("battery"), m_batteryLevel).toInt();
    if (m_batteryLevel != battery) {
        m_batteryLevel = battery;
        emit batteryLevelChanged();
    }

    const int mode = telemetry.value(QStringLiteral("mode"), m_controlMode).toInt();
    if (m_controlMode != mode) {
        m_controlMode = mode;
        emit controlModeChanged();
    }

    const double nextRoll = telemetry.value(QStringLiteral("roll"), m_roll).toDouble();
    const double nextPitch = telemetry.value(QStringLiteral("pitch"), m_pitch).toDouble();
    const double nextYaw = telemetry.value(QStringLiteral("yaw"), m_yaw).toDouble();
    if (!qFuzzyCompare(m_roll + 1.0, nextRoll + 1.0)
        || !qFuzzyCompare(m_pitch + 1.0, nextPitch + 1.0)
        || !qFuzzyCompare(m_yaw + 1.0, nextYaw + 1.0)) {
        m_roll = nextRoll;
        m_pitch = nextPitch;
        m_yaw = nextYaw;
        emit attitudeChanged();
    }

    const QVector3D velocity = telemetry.value(QStringLiteral("velocity")).value<QVector3D>();
    if (m_bodyVelocity != velocity) {
        m_bodyVelocity = velocity;
        emit bodyVelocityChanged();
    }

    const QVariantList nextJoints = telemetry.value(QStringLiteral("joints")).toList();
    if (m_joints != nextJoints) {
        m_joints = nextJoints;
        emit jointsChanged();
    }
}

void RobotController::updateWirelessSignal()
{
    int strength = -1;
    QString interfaceName;

    QFile wireless(QStringLiteral("/proc/net/wireless"));
    if (m_connected && wireless.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString contents = QString::fromUtf8(wireless.readAll());
        const QRegularExpression expression(
            QStringLiteral("^\\s*([^:]+):\\s+\\S+\\s+(\\d+(?:\\.\\d+)?)"),
            QRegularExpression::MultilineOption);
        const QRegularExpressionMatch match = expression.match(contents);
        if (match.hasMatch()) {
            interfaceName = match.captured(1).trimmed();
            const double quality = match.captured(2).toDouble();
            strength = std::clamp(qRound((quality / 70.0) * 100.0), 0, 100);
        }
    }

    if (m_signalStrength != strength) {
        m_signalStrength = strength;
        emit signalStrengthChanged();
    }
    if (m_signalInterface != interfaceName) {
        m_signalInterface = interfaceName;
        emit signalInterfaceChanged();
    }
}

void RobotController::clearTelemetry()
{
    if (m_batteryLevel != -1) {
        m_batteryLevel = -1;
        emit batteryLevelChanged();
    }
    if (m_controlMode != -1) {
        m_controlMode = -1;
        emit controlModeChanged();
    }
    if (m_roll != 0.0 || m_pitch != 0.0 || m_yaw != 0.0) {
        m_roll = m_pitch = m_yaw = 0.0;
        emit attitudeChanged();
    }
    if (!m_bodyVelocity.isNull()) {
        m_bodyVelocity = QVector3D();
        emit bodyVelocityChanged();
    }
    if (!m_joints.isEmpty()) {
        m_joints.clear();
        emit jointsChanged();
    }
    updateWirelessSignal();
}

void RobotController::setError(const QString &error)
{
    if (m_lastError == error)
        return;
    m_lastError = error;
    emit lastErrorChanged();
}

#include "robotcontroller.moc"
