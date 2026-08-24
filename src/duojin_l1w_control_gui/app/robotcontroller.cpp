#include "robotcontroller.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QNetworkInterface>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTcpSocket>
#include <QUdpSocket>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <memory>
#include <vector>

#ifdef Q_OS_LINUX
#include <arpa/inet.h>
#include <cerrno>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <zsl-1w/highlevel.h>

namespace {

enum RobotAction {
    Stand = 0,
    Lie = 1,
    Passive = 2
};

enum class CommandMode {
    Motion,
    Crawl,
    Attitude
};

constexpr int commandLeaseTimeoutMs = 250;
constexpr int staleTelemetryStopMs = 500;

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
        if (m_robot && m_connected)
            emergencyStopAndReleaseRobot();
        else
            stopAndReleaseRobot();
        emit connectionState(false, true, QStringLiteral("正在检查本机网络与机器人…"));

        m_connectLocalIp = localIp;
        m_connectLocalPort = localPort;
        m_connectRobotIp = robotIp;

        const QString preflightError = connectionPreflight(localIp, localPort, robotIp);
        if (!preflightError.isEmpty()) {
            qWarning().noquote() << preflightError;
            emit connectionState(false, false, preflightError);
            return;
        }

        emit connectionState(false, true, QStringLiteral("网络预检通过，等待 SDK 状态回包…"));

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
        const QString warning = emergencyStopAndReleaseRobot();
        emit connectionState(false, false, warning);
    }

    void setVelocity(float forward, float lateral, float yawRate)
    {
        if (m_commandMode == CommandMode::Crawl) {
            try {
                leaveCrawlMode();
            } catch (const std::exception &exception) {
                const QString message = QString::fromUtf8(exception.what());
                emit commandError(message);
                emit crawlModeState(true, false, message);
                return;
            } catch (...) {
                const QString message = QStringLiteral("退出匍匐模式失败");
                emit commandError(message);
                emit crawlModeState(true, false, message);
                return;
            }
        }
        m_commandMode = CommandMode::Motion;
        m_forward = std::clamp(forward, -3.7F, 3.7F);
        m_lateral = std::clamp(lateral, -1.0F, 1.0F);
        m_yawRate = std::clamp(yawRate, -3.0F, 3.0F);
        m_motionActive = std::abs(m_forward) + std::abs(m_lateral)
                         + std::abs(m_yawRate) > 0.01F;
        if (m_motionActive)
            m_commandLeaseClock.restart();
        else
            m_stopBursts = 3;

    }

    void setCrawlVelocity(float forward, float lateral, float yawRate)
    {
        if (m_commandMode != CommandMode::Crawl)
            return;
        m_forward = std::clamp(forward, -3.0F, 3.0F);
        m_lateral = std::clamp(lateral, -0.5F, 0.5F);
        m_yawRate = std::clamp(yawRate, -1.0F, 1.0F);
        m_motionActive = std::abs(m_forward) + std::abs(m_lateral)
                         + std::abs(m_yawRate) > 0.01F;
        if (m_motionActive)
            m_commandLeaseClock.restart();
        else
            m_stopBursts = 3;
    }

    void setCrawlMode(bool enabled)
    {
        if (!m_connected || !m_robot)
            return;

        const bool currentlyEnabled = m_commandMode == CommandMode::Crawl;
        if (enabled == currentlyEnabled) {
            emit crawlModeState(enabled, true,
                                enabled ? QStringLiteral("已处于匍匐模式")
                                        : QStringLiteral("已退出匍匐模式"));
            return;
        }

        try {
            sendZeroCommand();
            clearCommandState(0);
            if (enabled) {
                const uint32_t result = m_robot->crawl(0.0F, 0.0F, 0.0F);
                if (result != 0) {
                    const QString message = QStringLiteral("进入匍匐模式失败，错误码 %1").arg(result);
                    emit commandError(message);
                    emit crawlModeState(false, false, message);
                    return;
                }
                m_commandMode = CommandMode::Crawl;
                emit crawlModeState(true, true, QStringLiteral("已进入匍匐模式"));
            } else {
                leaveCrawlMode();
                emit crawlModeState(false, true, QStringLiteral("已退出匍匐模式"));
            }
        } catch (const std::exception &exception) {
            const QString message = QString::fromUtf8(exception.what());
            emit commandError(message);
            emit crawlModeState(m_commandMode == CommandMode::Crawl, false, message);
        } catch (...) {
            const QString message = QStringLiteral("匍匐模式切换失败");
            emit commandError(message);
            emit crawlModeState(m_commandMode == CommandMode::Crawl, false, message);
        }
    }

    void setAttitude(float rollVelocity, float pitchVelocity,
                     float yawVelocity, float heightVelocity)
    {
        if (m_commandMode == CommandMode::Crawl) {
            try {
                leaveCrawlMode();
            } catch (const std::exception &exception) {
                const QString message = QString::fromUtf8(exception.what());
                emit commandError(message);
                emit crawlModeState(true, false, message);
                return;
            } catch (...) {
                const QString message = QStringLiteral("退出匍匐模式失败");
                emit commandError(message);
                emit crawlModeState(true, false, message);
                return;
            }
        }
        m_commandMode = CommandMode::Attitude;
        m_rollVelocity = std::clamp(rollVelocity, -0.5F, 0.5F);
        m_pitchVelocity = std::clamp(pitchVelocity, -0.5F, 0.5F);
        m_attitudeYawVelocity = std::clamp(yawVelocity, -0.5F, 0.5F);
        m_heightVelocity = std::clamp(heightVelocity, -0.5F, 0.5F);
        m_motionActive = std::abs(m_rollVelocity) + std::abs(m_pitchVelocity)
                         + std::abs(m_attitudeYawVelocity) + std::abs(m_heightVelocity)
                         > 0.01F;
        if (m_motionActive)
            m_commandLeaseClock.restart();
        else
            m_stopBursts = 3;
    }

    void stopAll()
    {
        clearCommandState(3);
    }

    void invokeAction(int action)
    {
        if (!m_connected || !m_robot)
            return;

        try {
            sendZeroCommand();
            if (m_commandMode == CommandMode::Crawl)
                leaveCrawlMode();
            m_commandMode = CommandMode::Motion;
            clearCommandState(0);

            uint32_t result = 0;
            if (action == Stand) {
                result = m_robot->standUp();
            } else if (action == Lie) {
                result = m_robot->lieDown();
            } else if (action == Passive) {
                result = m_robot->passive();
            }

            if (result != 0) {
                const QString message = QStringLiteral("操作未执行，错误码 %1").arg(result);
                emit commandError(message);
                emit actionFinished(false, message);
                return;
            }

            QString message;
            if (action == Stand)
                message = QStringLiteral("站起指令已发送");
            else if (action == Lie)
                message = QStringLiteral("趴下指令已发送");
            else
                message = QStringLiteral("软急停指令已发送，请确认机器人状态");
            emit actionFinished(true, message);
        } catch (const std::exception &exception) {
            const QString message = QString::fromUtf8(exception.what());
            emit commandError(message);
            emit actionFinished(false, message);
        } catch (...) {
            const QString message = QStringLiteral("操作执行失败");
            emit commandError(message);
            emit actionFinished(false, message);
        }
    }

    void shutdown()
    {
        if (m_telemetryTimer)
            m_telemetryTimer->stop();
        if (m_motionTimer)
            m_motionTimer->stop();
        emergencyStopAndReleaseRobot();
    }

signals:
    void connectionState(bool connected, bool connecting, const QString &error);
    void telemetryReady(const QVariantMap &telemetry);
    void commandError(const QString &error);
    void actionFinished(bool success, const QString &message);
    void crawlModeState(bool enabled, bool success, const QString &message);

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
                if (!m_connected) {
                    clearCommandState(0);
                    m_commandMode = CommandMode::Motion;
                    emit crawlModeState(false, true, QString());
                }
                emit connectionState(m_connected, false,
                                     m_connected ? QString() : sdkTimeoutDiagnosis());
                if (m_connected) {
                    emit crawlModeState(m_commandMode == CommandMode::Crawl,
                                        true, QString());
                }
            }

            if (!nowConnected) {
                if (m_waitingForConnection && m_connectClock.elapsed() > 3500) {
                    m_waitingForConnection = false;
                    emit connectionState(false, false, sdkTimeoutDiagnosis());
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
        if (m_motionActive
            && (!m_commandLeaseClock.isValid()
                || m_commandLeaseClock.elapsed() > commandLeaseTimeoutMs)) {
            clearCommandState(3);
        }
        if (!m_motionActive && m_stopBursts <= 0)
            return;

        try {
            uint32_t result = 0;
            if (m_commandMode == CommandMode::Attitude) {
                result = m_robot->attitudeControl(m_rollVelocity, m_pitchVelocity,
                                                  m_attitudeYawVelocity, m_heightVelocity);
            } else if (m_commandMode == CommandMode::Crawl) {
                result = m_robot->crawl(m_forward, m_lateral, m_yawRate);
            } else {
                result = m_robot->move(m_forward, m_lateral, m_yawRate);
            }
            if (!m_motionActive)
                --m_stopBursts;
            if (result == 0) {
                m_lastMotionError = 0;
            } else if (result != m_lastMotionError) {
                m_lastMotionError = result;
                emit commandError(QStringLiteral("控制指令错误 %1").arg(result));
            }
        } catch (...) {
            emit commandError(QStringLiteral("控制指令发送失败"));
        }
    }

private:
    static bool robotServiceReachable(const QHostAddress &robotAddress)
    {
        for (const quint16 port : {quint16(22), quint16(8554)}) {
            QTcpSocket socket;
            socket.connectToHost(robotAddress, port);
            if (socket.waitForConnected(450)) {
                socket.disconnectFromHost();
                return true;
            }
        }
        return false;
    }

    static bool robotControlPortRefused(const QHostAddress &robotAddress)
    {
#ifdef Q_OS_LINUX
        bool addressOk = false;
        const quint32 ipv4Address = robotAddress.toIPv4Address(&addressOk);
        if (!addressOk)
            return false;

        const int socketFd = ::socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
        if (socketFd < 0)
            return false;

        sockaddr_in destination{};
        destination.sin_family = AF_INET;
        destination.sin_port = htons(43997);
        destination.sin_addr.s_addr = htonl(ipv4Address);

        bool refused = false;
        if (::connect(socketFd, reinterpret_cast<const sockaddr *>(&destination),
                      sizeof(destination)) == 0) {
            const char probe = 0;
            if (::send(socketFd, &probe, sizeof(probe), 0) >= 0) {
                pollfd descriptor{socketFd, POLLIN | POLLERR, 0};
                if (::poll(&descriptor, 1, 350) > 0 && (descriptor.revents & POLLERR)) {
                    int socketError = 0;
                    socklen_t errorLength = sizeof(socketError);
                    if (::getsockopt(socketFd, SOL_SOCKET, SO_ERROR,
                                     &socketError, &errorLength) == 0) {
                        refused = socketError == ECONNREFUSED;
                    }
                }
            }
        }

        ::close(socketFd);
        return refused;
#else
        Q_UNUSED(robotAddress)
        return false;
#endif
    }

    static QString connectionPreflight(const QString &localIp, int localPort,
                                       const QString &robotIp)
    {
        QHostAddress localAddress;
        if (!localAddress.setAddress(localIp)) {
            return QStringLiteral("诊断：本机 IP“%1”格式无效，请在设置中修正。")
                .arg(localIp);
        }

        if (!QNetworkInterface::allAddresses().contains(localAddress)) {
            return QStringLiteral("诊断：本机没有绑定 %1，请检查有线网卡或在设置中选择当前 IP。")
                .arg(localIp);
        }

        QHostAddress robotAddress;
        if (!robotAddress.setAddress(robotIp)) {
            return QStringLiteral("诊断：机器人 IP“%1”格式无效，请在设置中修正。")
                .arg(robotIp);
        }

        QUdpSocket portProbe;
        if (!portProbe.bind(localAddress, static_cast<quint16>(localPort),
                            QUdpSocket::DontShareAddress)) {
            return QStringLiteral("诊断：UDP %1:%2 无法绑定，端口可能被其他 SDK 程序占用。")
                .arg(localIp)
                .arg(localPort);
        }
        portProbe.close();

        if (!robotServiceReachable(robotAddress)) {
            return QStringLiteral("诊断：机器人 %1 网络不可达，请检查网线、供电和机器人 IP。")
                .arg(robotIp);
        }

        if (robotControlPortRefused(robotAddress)) {
            return QStringLiteral(
                       "诊断：机器人 %1 可达，但 UDP 43997 未监听。mc_ctrl 运控服务未启动或 "
                       "SDK_CLIENT_IP/网卡绑定失败；请检查机器人服务后重启设备。")
                .arg(robotIp);
        }

        return QString();
    }

    QString sdkTimeoutDiagnosis() const
    {
        QHostAddress robotAddress(m_connectRobotIp);
        if (!robotServiceReachable(robotAddress)) {
            return QStringLiteral("诊断：连接期间机器人 %1 失去网络响应，请检查网线和供电。")
                .arg(m_connectRobotIp);
        }

        if (robotControlPortRefused(robotAddress)) {
            return QStringLiteral(
                       "诊断：机器人 %1 可达，但 UDP 43997 已拒绝连接，mc_ctrl 运控端口未绑定。"
                       "请检查 robot-launch、SDK_CLIENT_IP 和机器人网卡初始化状态。")
                .arg(m_connectRobotIp);
        }

        return QStringLiteral(
                   "诊断：机器人网络可达，但 SDK 没有向 %1:%2 回传状态。请检查机器人端 "
                   "sdk_config.yaml 的 target_ip/target_port、SDK_CLIENT_IP 和 mc_ctrl:43997，"
                   "并确认没有同时运行其他 Highlevel/Lowlevel 客户端；修改后需重启机器人。")
            .arg(m_connectLocalIp)
            .arg(m_connectLocalPort);
    }

    void clearCommandState(int stopBursts)
    {
        m_forward = m_lateral = m_yawRate = 0.0F;
        m_rollVelocity = m_pitchVelocity = m_attitudeYawVelocity = m_heightVelocity = 0.0F;
        m_motionActive = false;
        m_stopBursts = stopBursts;
        m_commandLeaseClock.invalidate();
    }

    void sendZeroCommand()
    {
        if (m_commandMode == CommandMode::Attitude)
            m_robot->attitudeControl(0.0F, 0.0F, 0.0F, 0.0F);
        else if (m_commandMode == CommandMode::Crawl)
            m_robot->crawl(0.0F, 0.0F, 0.0F);
        else
            m_robot->move(0.0F, 0.0F, 0.0F);
    }

    void leaveCrawlMode()
    {
        if (m_commandMode != CommandMode::Crawl)
            return;
        m_robot->crawl(0.0F, 0.0F, 0.0F);
        m_robot->cancelCrawl();
        m_commandMode = CommandMode::Motion;
        clearCommandState(0);
        emit crawlModeState(false, true, QString());
    }

    void stopAndReleaseRobot(bool sendStopCommand = true)
    {
        if (sendStopCommand && m_robot && m_connected) {
            try {
                sendZeroCommand();
            } catch (...) {
            }
        }
        clearCommandState(0);
        m_commandMode = CommandMode::Motion;
        m_lastMotionError = 0;
        m_connected = false;
        m_waitingForConnection = false;
        m_robot.reset();
    }

    QString emergencyStopAndReleaseRobot()
    {
        QString warning;
        if (m_robot && m_connected) {
            try {
                // Cancel any active velocity command before entering the SDK's
                // passive mode (soft emergency stop). Keep passive() as the
                // final robot command before releasing the SDK connection.
                sendZeroCommand();
                if (m_commandMode == CommandMode::Crawl) {
                    try {
                        leaveCrawlMode();
                    } catch (...) {
                        m_commandMode = CommandMode::Motion;
                        clearCommandState(0);
                    }
                }
                const uint32_t result = m_robot->passive();
                if (result != 0) {
                    warning = QStringLiteral(
                        "急停命令返回错误码 %1；连接已断开，请现场确认机器人状态。")
                                  .arg(result);
                }
            } catch (const std::exception &exception) {
                warning = QStringLiteral("急停命令发送失败（%1）；连接已断开，请现场确认机器人状态。")
                              .arg(QString::fromUtf8(exception.what()));
            } catch (...) {
                warning = QStringLiteral(
                    "急停命令发送失败；连接已断开，请现场确认机器人状态。");
            }
        }

        stopAndReleaseRobot(false);
        return warning;
    }

    QTimer *m_telemetryTimer = nullptr;
    QTimer *m_motionTimer = nullptr;
    std::unique_ptr<mc_sdk::zsl_1w::HighLevel> m_robot;
    CommandMode m_commandMode = CommandMode::Motion;
    QElapsedTimer m_connectClock;
    QElapsedTimer m_commandLeaseClock;
    QString m_connectLocalIp;
    QString m_connectRobotIp;
    int m_connectLocalPort = 0;
    bool m_connected = false;
    bool m_waitingForConnection = false;
    float m_forward = 0.0F;
    float m_lateral = 0.0F;
    float m_yawRate = 0.0F;
    float m_rollVelocity = 0.0F;
    float m_pitchVelocity = 0.0F;
    float m_attitudeYawVelocity = 0.0F;
    float m_heightVelocity = 0.0F;
    bool m_motionActive = false;
    int m_stopBursts = 0;
    uint32_t m_lastMotionError = 0;
};

RobotController::RobotController(const QString &configFilePath, QObject *parent)
    : QObject(parent),
      m_configFilePath(QFileInfo(configFilePath).absoluteFilePath())
{
    QDir().mkpath(QFileInfo(m_configFilePath).absolutePath());
    m_settings = std::make_unique<QSettings>(m_configFilePath, QSettings::IniFormat);

    const auto configuredValue = [this](const QString &key, const QVariant &defaultValue) {
        if (!m_settings->contains(key))
            m_settings->setValue(key, defaultValue);
        return m_settings->value(key, defaultValue);
    };

    m_localIp = configuredValue(QStringLiteral("network/localIp"),
                                QStringLiteral("192.168.234.15")).toString();
    m_robotIp = configuredValue(QStringLiteral("network/robotIp"),
                                QStringLiteral("192.168.234.1")).toString();
    m_localPort = configuredValue(QStringLiteral("network/localPort"), 43988).toInt();
    QString defaultScreenshotDirectory =
        qEnvironmentVariable("DUOJIN_L1W_SCREENSHOT_DIR");
    if (defaultScreenshotDirectory.isEmpty()) {
        defaultScreenshotDirectory =
            QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    }
    if (defaultScreenshotDirectory.isEmpty())
        defaultScreenshotDirectory = QDir::homePath();
    if (!qEnvironmentVariableIsSet("DUOJIN_L1W_SCREENSHOT_DIR")) {
        defaultScreenshotDirectory =
            QDir(defaultScreenshotDirectory).filePath(QStringLiteral("L1W Screenshots"));
    }
    m_screenshotDirectory =
        configuredValue(QStringLiteral("camera/screenshotDirectory"),
                        defaultScreenshotDirectory).toString();
    m_settings->sync();
    m_worker = new RobotWorker;
    m_worker->moveToThread(&m_workerThread);
    connect(&m_workerThread, &QThread::started, m_worker, &RobotWorker::start);
    connect(&m_workerThread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(this, &RobotController::connectRequested, m_worker, &RobotWorker::connectRobot);
    connect(this, &RobotController::disconnectRequested, m_worker, &RobotWorker::disconnectRobot);
    connect(this, &RobotController::velocityRequested, m_worker, &RobotWorker::setVelocity);
    connect(this, &RobotController::crawlVelocityRequested,
            m_worker, &RobotWorker::setCrawlVelocity);
    connect(this, &RobotController::crawlModeRequested, m_worker, &RobotWorker::setCrawlMode);
    connect(this, &RobotController::attitudeRequested, m_worker, &RobotWorker::setAttitude);
    connect(this, &RobotController::stopRequested, m_worker, &RobotWorker::stopAll);
    connect(this, &RobotController::actionRequested, m_worker, &RobotWorker::invokeAction);
    connect(this, &RobotController::shutdownRequested, m_worker, &RobotWorker::shutdown);
    connect(m_worker, &RobotWorker::connectionState,
            this, &RobotController::applyConnectionState);
    connect(m_worker, &RobotWorker::telemetryReady,
            this, &RobotController::applyTelemetry);
    connect(m_worker, &RobotWorker::commandError,
            this, &RobotController::setError);
    connect(m_worker, &RobotWorker::actionFinished,
            this, &RobotController::applyActionResult);
    connect(m_worker, &RobotWorker::crawlModeState,
            this, &RobotController::applyCrawlModeState);
    m_workerThread.start();

    connect(&m_wirelessTimer, &QTimer::timeout,
            this, &RobotController::updateWirelessSignal);
    m_wirelessTimer.start(1500);
    updateWirelessSignal();

    connect(&m_telemetryAgeTimer, &QTimer::timeout,
            this, &RobotController::updateTelemetryAge);
    m_telemetryAgeTimer.start(100);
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
    if (m_crawlMode)
        return QStringLiteral("匍匐");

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
    m_settings->setValue(QStringLiteral("network/localIp"), value);
    m_settings->sync();
    emit localIpChanged();
}

void RobotController::setRobotIp(const QString &ip)
{
    const QString value = ip.trimmed();
    if (m_robotIp == value)
        return;
    m_robotIp = value;
    m_settings->setValue(QStringLiteral("network/robotIp"), value);
    m_settings->sync();
    emit robotIpChanged();
}

void RobotController::setLocalPort(int port)
{
    const int value = std::clamp(port, 1, 65535);
    if (m_localPort == value)
        return;
    m_localPort = value;
    m_settings->setValue(QStringLiteral("network/localPort"), value);
    m_settings->sync();
    emit localPortChanged();
}

void RobotController::setScreenshotDirectory(const QString &directory)
{
    QString value = directory.trimmed();
    if (value == QStringLiteral("~")) {
        value = QDir::homePath();
    } else if (value.startsWith(QStringLiteral("~/"))) {
        value = QDir::home().filePath(value.sliced(2));
    }
    if (!value.isEmpty())
        value = QDir::cleanPath(value);
    if (m_screenshotDirectory == value)
        return;
    m_screenshotDirectory = value;
    m_settings->setValue(QStringLiteral("camera/screenshotDirectory"), value);
    m_settings->sync();
    emit screenshotDirectoryChanged();
}

QString RobotController::nextScreenshotPath()
{
    if (m_screenshotDirectory.isEmpty()) {
        setError(QStringLiteral("请先在设置中配置截图保存位置"));
        return QString();
    }

    QDir directory(m_screenshotDirectory);
    if (!directory.exists() && !QDir().mkpath(m_screenshotDirectory)) {
        setError(QStringLiteral("无法创建截图目录：%1").arg(m_screenshotDirectory));
        return QString();
    }

    const QFileInfo directoryInfo(m_screenshotDirectory);
    if (!directoryInfo.isDir() || !directoryInfo.isWritable()) {
        setError(QStringLiteral("截图目录不可写：%1").arg(m_screenshotDirectory));
        return QString();
    }

    const QString fileName =
        QStringLiteral("L1W_%1.png")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz")));
    return directory.filePath(fileName);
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
    if (m_connected)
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

void RobotController::setCrawlVelocity(double forward, double lateral, double yawRate)
{
    if (!m_connected || !m_crawlMode)
        return;
    emit crawlVelocityRequested(static_cast<float>(forward),
                                static_cast<float>(lateral),
                                static_cast<float>(yawRate));
}

void RobotController::setCrawlMode(bool enabled)
{
    if (!m_connected || enabled == m_crawlMode)
        return;
    setError(QString());
    setActionStatus(enabled ? QStringLiteral("正在进入匍匐模式…")
                            : QStringLiteral("正在退出匍匐模式…"),
                    true, false);
    emit crawlModeRequested(enabled);
}

void RobotController::attitudeControl(double rollVelocity, double pitchVelocity,
                                      double yawVelocity, double heightVelocity)
{
    if (!m_connected)
        return;
    emit attitudeRequested(static_cast<float>(rollVelocity),
                           static_cast<float>(pitchVelocity),
                           static_cast<float>(yawVelocity),
                           static_cast<float>(heightVelocity));
}

void RobotController::stop()
{
    emit stopRequested();
}

void RobotController::standUp()
{
    if (m_connected) {
        setError(QString());
        setActionStatus(QStringLiteral("正在发送站起指令…"), true, false);
        emit actionRequested(Stand);
    }
}

void RobotController::lieDown()
{
    if (m_connected) {
        setError(QString());
        setActionStatus(QStringLiteral("正在发送趴下指令…"), true, false);
        emit actionRequested(Lie);
    }
}

void RobotController::passive()
{
    if (m_connected) {
        setError(QString());
        setActionStatus(QStringLiteral("正在发送软急停指令…"), true, false);
        emit actionRequested(Passive);
    }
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
    else {
        clearTelemetry();
        setActionStatus(QString(), false, false);
    }
    setError(error);
}

void RobotController::applyTelemetry(const QVariantMap &telemetry)
{
    if (!m_connected)
        return;

    m_telemetryClock.restart();
    m_staleMotionStopped = false;
    if (m_telemetryAgeMs < 0) {
        m_telemetryAgeMs = 0;
        emit telemetryAgeMsChanged();
    }

    const int battery = telemetry.value(QStringLiteral("battery"), m_batteryLevel).toInt();
    if (m_batteryLevel != battery) {
        m_batteryLevel = battery;
        emit batteryLevelChanged();
    }

    const int mode = telemetry.value(QStringLiteral("mode"), m_controlMode).toInt();
    if (m_controlMode != mode) {
        m_controlMode = mode;
        emit controlModeChanged();
        emit controlModeNameChanged();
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

void RobotController::applyActionResult(bool success, const QString &message)
{
    setActionStatus(message, false, success);
}

void RobotController::applyCrawlModeState(bool enabled, bool success, const QString &message)
{
    if (m_crawlMode != enabled) {
        m_crawlMode = enabled;
        emit crawlModeChanged();
        emit controlModeNameChanged();
    }
    if (!message.isEmpty())
        setActionStatus(message, false, success);
}

void RobotController::updateTelemetryAge()
{
    const int age = m_connected && m_telemetryClock.isValid()
        ? static_cast<int>(std::min<qint64>(m_telemetryClock.elapsed(), 60000))
        : -1;
    if (m_telemetryAgeMs != age) {
        m_telemetryAgeMs = age;
        emit telemetryAgeMsChanged();
    }

    if (age > staleTelemetryStopMs && !m_staleMotionStopped) {
        m_staleMotionStopped = true;
        emit stopRequested();
    } else if (age >= 0 && age <= staleTelemetryStopMs) {
        m_staleMotionStopped = false;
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
    m_telemetryClock.invalidate();
    m_staleMotionStopped = false;
    if (m_telemetryAgeMs != -1) {
        m_telemetryAgeMs = -1;
        emit telemetryAgeMsChanged();
    }
    if (m_batteryLevel != -1) {
        m_batteryLevel = -1;
        emit batteryLevelChanged();
    }
    if (m_controlMode != -1) {
        m_controlMode = -1;
        emit controlModeChanged();
        emit controlModeNameChanged();
    }
    if (m_crawlMode) {
        m_crawlMode = false;
        emit crawlModeChanged();
        emit controlModeNameChanged();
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

void RobotController::setActionStatus(const QString &status, bool pending, bool succeeded)
{
    if (m_actionStatus == status && m_actionPending == pending
        && m_actionSucceeded == succeeded) {
        return;
    }
    m_actionStatus = status;
    m_actionPending = pending;
    m_actionSucceeded = succeeded;
    emit actionStatusChanged();
}

void RobotController::setError(const QString &error)
{
    if (m_lastError == error)
        return;
    m_lastError = error;
    emit lastErrorChanged();
}

#include "robotcontroller.moc"
