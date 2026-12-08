#include "remotecontroller.h"

#include <QSettings>
#include <QHostAddress>
#include <QRegularExpression>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonArray>
#include <QHash>
#include <QJsonObject>
#include <QtEndian>
#include <QtMath>

#include <algorithm>
#include <utility>

namespace {

QString friendlyReason(const QString &reason)
{
    if (reason.isEmpty())
        return {};
    const QHash<QString, QString> messages{
        {QStringLiteral("battery_control_unavailable"), QObject::tr("电池盒控制不可用")},
        {QStringLiteral("battery_control_busy"), QObject::tr("电池盒正在处理其他操作")},
        {QStringLiteral("battery_serial_write_failed"), QObject::tr("电池盒串口写入失败，状态未知")},
        {QStringLiteral("battery_control_unconfirmed"), QObject::tr("供电切换未确认，状态未知")},
        {QStringLiteral("authentication_failed"), QObject::tr("控制令牌错误")},
        {QStringLiteral("manual_control_unavailable"), QObject::tr("导航任务正在占用运动控制")},
        {QStringLiteral("stop_state_persistence_failed"), QObject::tr("停止状态保存失败，请检查设备")},
        {QStringLiteral("stop_pending"), QObject::tr("停止指令仍在执行，请稍后再解除")},
        {QStringLiteral("invalid_mode"), QObject::tr("遥控模式无效")},
        {QStringLiteral("unknown_action"), QObject::tr("狗端不支持该动作")},
        {QStringLiteral("action_busy"), QObject::tr("上一个动作仍在处理")},
        {QStringLiteral("lie_down_requires_stand"), QObject::tr("请先站立，再使用摇杆")},
        {QStringLiteral("unknown_program"), QObject::tr("狗端未配置该任务")},
        {QStringLiteral("program_already_running"), QObject::tr("任务已在运行")},
        {QStringLiteral("another_program_running"), QObject::tr("请先结束当前任务")},
        {QStringLiteral("program_not_running"), QObject::tr("任务尚未运行")},
        {QStringLiteral("workflow_bridge_unavailable"), QObject::tr("建图或导航服务尚未就绪")},
        {QStringLiteral("workflow_command_queue_full"), QObject::tr("操作繁忙，请重试")},
        {QStringLiteral("unsupported_workflow_operation"), QObject::tr("狗端不支持该操作")},
        {QStringLiteral("mapping_not_running"), QObject::tr("建图尚未运行")},
        {QStringLiteral("slam_service_not_ready"), QObject::tr("建图服务尚未就绪")},
        {QStringLiteral("slam_rejected"), QObject::tr("建图服务拒绝了操作")},
        {QStringLiteral("slam_service_failed"), QObject::tr("建图服务调用失败")},
        {QStringLiteral("mapping_save_in_progress"), QObject::tr("地图正在保存，请稍候")},
        {QStringLiteral("mapping_save_timeout"), QObject::tr("地图文件未能在规定时间内写完")},
        {QStringLiteral("navigation_not_running"), QObject::tr("导航尚未运行")},
        {QStringLiteral("safety_service_not_ready"), QObject::tr("导航安全服务尚未就绪")},
        {QStringLiteral("navigation_safety_locked"), QObject::tr("请先长按解锁导航")},
        {QStringLiteral("navigation_action_not_ready"), QObject::tr("导航服务尚未就绪")},
        {QStringLiteral("invalid_navigation_goal"), QObject::tr("导航目标无效")},
        {QStringLiteral("navigation_goal_rejected"), QObject::tr("导航目标被拒绝")},
        {QStringLiteral("navigation_goal_superseded"), QObject::tr("目标已由新目标替换")},
        {QStringLiteral("navigation_goal_failed"), QObject::tr("导航目标发送失败")},
        {QStringLiteral("cancel_rejected"), QObject::tr("导航任务无法取消")},
        {QStringLiteral("cancel_failed"), QObject::tr("取消导航失败")},
        {QStringLiteral("sdk_not_connected"), QObject::tr("运动 SDK 未连接")},
        {QStringLiteral("action_wait_for_stop"), QObject::tr("请等待机器狗停止后重新选择动作")},
        {QStringLiteral("sdk_initialization_failed"), QObject::tr("运动 SDK 初始化失败")},
        {QStringLiteral("sdk_telemetry_failed"), QObject::tr("狗端遥测读取失败")},
        {QStringLiteral("sdk_motion_failed"), QObject::tr("运动指令发送失败")},
        {QStringLiteral("sdk_action_failed"), QObject::tr("高层动作执行失败")},
        {QStringLiteral("sdk_mode_exit_failed"), QObject::tr("退出运动模式失败，正在重试")},
        {QStringLiteral("official_controller_command_failed"),
         QObject::tr("掌机动作协议发送失败")},
    };
    const auto found = messages.constFind(reason);
    if (found != messages.cend())
        return *found;
    if (reason == QStringLiteral("sdk_motion_error_12295"))
        return QObject::tr("运动状态切换失败，请先停止并确认机器狗已站立");
    if (reason == QStringLiteral("sdk_action_error_12295"))
        return QObject::tr("动作状态切换失败，请停止运动并检查机器狗当前状态");
    if (reason.startsWith(QStringLiteral("sdk_motion_error_")))
        return QObject::tr("运动 SDK 返回错误（%1）").arg(reason.mid(17));
    if (reason.startsWith(QStringLiteral("sdk_action_error_")))
        return QObject::tr("动作 SDK 返回错误（%1）").arg(reason.mid(17));
    return reason;
}

QString friendlyActionStatus(const QString &status)
{
    if (status == QStringLiteral("stand_up_sent_unverified"))
        return QObject::tr("站立指令已发送，尚未确认");
    if (status == QStringLiteral("stand_up_accepted"))
        return QObject::tr("站立指令已由 SDK 接收，请确认动作完成");
    if (status == QStringLiteral("crawl_accepted"))
        return QObject::tr("匍匐行走模式已由 SDK 接收");
    if (status == QStringLiteral("lie_down_accepted"))
        return QObject::tr("趴下指令已由 SDK 接收");
    if (status == QStringLiteral("crawl_sent_unverified"))
        return QObject::tr("匍匐指令已发送");
    if (status == QStringLiteral("lock_sent_unverified"))
        return QObject::tr("锁定指令已发送");
    if (status == QStringLiteral("stay_mode_sent_unverified"))
        return QObject::tr("原地模式指令已发送");
    if (status == QStringLiteral("soft_estop_accepted"))
        return QObject::tr("松弛急停已由 SDK 接收");
    if (status == QStringLiteral("estop_cleared"))
        return QObject::tr("停止已解除，请确认状态后选择动作");
    if (status == QStringLiteral("estop_cleared_motion_locked_until_new_target"))
        return QObject::tr("急停已解除，等待新的摇杆输入");
    if (status == QStringLiteral("sdk_initializing"))
        return QObject::tr("运动 SDK 正在连接");
    if (status == QStringLiteral("failed"))
        return {};
    return status;
}

QString workflowStatus(const QString &operation)
{
    if (operation == QStringLiteral("start_mapping"))
        return QObject::tr("正在启动建图…");
    if (operation == QStringLiteral("save_mapping"))
        return QObject::tr("正在保存地图…");
    if (operation == QStringLiteral("stop_mapping"))
        return QObject::tr("正在结束建图…");
    if (operation == QStringLiteral("start_navigation"))
        return QObject::tr("正在启动导航…");
    if (operation == QStringLiteral("stop_navigation"))
        return QObject::tr("正在结束导航…");
    if (operation == QStringLiteral("navigation_safety"))
        return QObject::tr("正在更新导航锁…");
    if (operation == QStringLiteral("navigation_goal"))
        return QObject::tr("正在发送目标…");
    if (operation == QStringLiteral("navigation_cancel"))
        return QObject::tr("正在取消导航…");
    return QObject::tr("正在执行操作…");
}

QString confirmedWorkflowStatus(const QString &operation)
{
    if (operation == QStringLiteral("start_mapping"))
        return QObject::tr("建图已启动");
    if (operation == QStringLiteral("save_mapping"))
        return QObject::tr("地图已完整保存到狗端");
    if (operation == QStringLiteral("stop_mapping"))
        return QObject::tr("建图已结束");
    if (operation == QStringLiteral("start_navigation"))
        return QObject::tr("导航已启动");
    if (operation == QStringLiteral("stop_navigation"))
        return QObject::tr("导航已结束");
    if (operation == QStringLiteral("navigation_goal"))
        return QObject::tr("导航目标已接收");
    if (operation == QStringLiteral("navigation_cancel"))
        return QObject::tr("导航任务已取消");
    return QObject::tr("操作已确认");
}

QString friendlyMappingState(const QString &state)
{
    const QHash<QString, QString> states{
        {QStringLiteral("stopped"), QObject::tr("建图未启动")},
        {QStringLiteral("starting"), QObject::tr("正在启动建图")},
        {QStringLiteral("active"), QObject::tr("正在建图")},
        {QStringLiteral("saving"), QObject::tr("正在写入地图文件")},
        {QStringLiteral("saved"), QObject::tr("地图已保存")},
        {QStringLiteral("save_failed"), QObject::tr("地图保存失败")},
    };
    const auto found = states.constFind(state);
    return found == states.cend() ? QObject::tr("建图状态更新中") : *found;
}

QString friendlyMappingInputStatus(int lidarAgeMs, int imuAgeMs, int cloudAgeMs)
{
    constexpr int staleAgeMs = 1500;
    if (lidarAgeMs < 0 || lidarAgeMs >= staleAgeMs)
        return QObject::tr("未收到原始雷达 /front_lidar");
    if (imuAgeMs < 0 || imuAgeMs >= staleAgeMs)
        return QObject::tr("未收到雷达 IMU /front_lidar/imu");
    if (cloudAgeMs < 0 || cloudAgeMs >= staleAgeMs)
        return QObject::tr("传感器在线，等待 SLAM 输出 /world_points");
    return QObject::tr("雷达与 SLAM 点云在线");
}

QString friendlyNavigationState(const QString &state)
{
    const QHash<QString, QString> states{
        {QStringLiteral("stopped"), QObject::tr("待命")},
        {QStringLiteral("submitting"), QObject::tr("正在发送目标")},
        {QStringLiteral("replacing"), QObject::tr("正在更新目标")},
        {QStringLiteral("navigating"), QObject::tr("导航中")},
        {QStringLiteral("arrived"), QObject::tr("已到达")},
        {QStringLiteral("canceling"), QObject::tr("正在取消")},
        {QStringLiteral("canceled"), QObject::tr("已取消")},
        {QStringLiteral("rejected"), QObject::tr("目标被拒绝")},
        {QStringLiteral("failed"), QObject::tr("导航失败")},
        {QStringLiteral("finished"), QObject::tr("已结束")},
    };
    const auto found = states.constFind(state);
    return found == states.cend() ? QObject::tr("状态更新中") : *found;
}

} // namespace

RemoteController::RemoteController(QObject *parent)
    : QObject(parent)
{
    m_requestClock.start();
    QSettings settings;
    m_gatewayHost = settings.value(QStringLiteral("gateway/host"), m_gatewayHost).toString();
    // Existing installations used the gateway host for video too.
    m_videoHost = settings.value(QStringLiteral("gateway/video_host"), m_gatewayHost).toString();
    const QString handoverOverride = settings.value(QStringLiteral("handover/host_override")).toString();
    if (validateHandoverHost(handoverOverride))
        m_handoverHostOverride = handoverOverride.trimmed();
    m_gatewayPort = settings.value(QStringLiteral("gateway/port"), m_gatewayPort).toInt();
    m_token = settings.value(QStringLiteral("gateway/token"), m_token).toString();
    updateSensorStreamHosts();
    m_mappingState = friendlyMappingState(QStringLiteral("stopped"));
    m_mappingInputStatus = friendlyMappingInputStatus(-1, -1, -1);
    m_highLevelActions = {
        QVariantMap{{QStringLiteral("id"), QStringLiteral("stand_up")},
                    {QStringLiteral("label"), tr("站立")},
                    {QStringLiteral("kind"), QStringLiteral("action")},
                    {QStringLiteral("icon"), QStringLiteral("stand.png")}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("lie_down")},
                    {QStringLiteral("label"), tr("趴下")},
                    {QStringLiteral("kind"), QStringLiteral("action")},
                    {QStringLiteral("icon"), QStringLiteral("crawl.png")}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("crawl")},
                    {QStringLiteral("label"), tr("匍匐")},
                    {QStringLiteral("kind"), QStringLiteral("action")},
                    {QStringLiteral("icon"), QStringLiteral("crawl.png")}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("lock")},
                    {QStringLiteral("label"), tr("锁定")},
                    {QStringLiteral("kind"), QStringLiteral("action")},
                    {QStringLiteral("icon"), QStringLiteral("lock.png")}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("stay_mode")},
                    {QStringLiteral("label"), tr("原地模式")},
                    {QStringLiteral("kind"), QStringLiteral("action")},
                    {QStringLiteral("icon"), QStringLiteral("stay.png")}}
    };

    connect(&m_socket, &QTcpSocket::connected, this, &RemoteController::onSocketConnected);
    connect(&m_socket, &QTcpSocket::disconnected, this, &RemoteController::onSocketDisconnected);
    connect(&m_socket, &QTcpSocket::readyRead, this, &RemoteController::onReadyRead);
    connect(&m_socket, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        if (m_socket.error() != QAbstractSocket::RemoteHostClosedError)
            m_lastError = m_socket.errorString();
        emit statusChanged();
    });

    m_motionTimer.setInterval(50);
    connect(&m_motionTimer, &QTimer::timeout, this, [this] { sendMotionFrame(); });
    m_motionTimer.start();

    m_heartbeatTimer.setInterval(500);
    connect(&m_heartbeatTimer, &QTimer::timeout, this, &RemoteController::sendHeartbeat);
    m_heartbeatTimer.start();

    m_reconnectTimer.setInterval(1500);
    connect(&m_reconnectTimer, &QTimer::timeout, this, &RemoteController::openSocket);
    m_reconnectTimer.start();

    m_telemetryAgeTimer.setInterval(100);
    connect(&m_telemetryAgeTimer, &QTimer::timeout, this, &RemoteController::updateTelemetryAge);
    m_telemetryAgeTimer.start();

    m_actionResultTimer.setSingleShot(true);
    m_actionResultTimer.setInterval(8000);
    connect(&m_actionResultTimer, &QTimer::timeout, this, [this] {
        if (!m_actionPendingSequence) return;
        // Expire this client's wait, not the SDK operation. The gateway keeps
        // rejecting competing commands while its action is queued/in flight.
        // Only a new user request may retry; never replay an uncertain action.
        m_actionResultTimedOut = true;
        m_lastError = tr("动作结果未确认，请确认机器狗状态后重试");
        emit actionPendingChanged();
        emit statusChanged();
    });

    m_estopClearTimer.setSingleShot(true);
    m_estopClearTimer.setInterval(4000);
    m_estopClearTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_estopClearTimer, &QTimer::timeout, this, [this] {
        m_lastError = tr("解除停止未确认，请检查设备状态");
        emit statusChanged();
        invalidateEstopClear(true);
    });

    m_batteryD7Timer.setSingleShot(true);
    m_batteryD7Timer.setInterval(10000);
    connect(&m_batteryD7Timer, &QTimer::timeout, this, [this] {
        m_batteryD7Sequence = 0;
        m_batteryD7Acknowledged = false;
        m_batteryD7Status = tr("供电切换未确认，状态未知");
        emit batteryD7Changed();
    });
    m_buzzerTimer.setSingleShot(true);
    m_buzzerTimer.setInterval(10000);
    connect(&m_buzzerTimer, &QTimer::timeout, this, [this] {
        m_buzzerSequence = 0;
        m_buzzerStatus = tr("蜂鸣器响应未确认");
        emit buzzerChanged();
    });
    m_buzzerHoldTimer.setInterval(200);
    m_buzzerHoldTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_buzzerHoldTimer, &QTimer::timeout, this, [this] {
        if (!m_buzzerHeld) return;
        if (!m_applicationActive || !m_authenticated || telemetryAgeMs() < 0 || telemetryAgeMs() > 2000
            || !m_batteryBox.value(QStringLiteral("buzzer_hold_ready")).toBool()
            || m_socket.state() != QAbstractSocket::ConnectedState || m_socket.bytesToWrite() > 4096) {
            setBatteryBuzzerHeld(false);
            return;
        }
        sendMessage({{QStringLiteral("type"), QStringLiteral("battery_buzzer_hold")},
                     {QStringLiteral("seq"), static_cast<qint64>(nextSequence())},
                     {QStringLiteral("held"), true}});
    });

    m_statusClearTimer.setSingleShot(true);
    m_statusClearTimer.setInterval(3000);
    connect(&m_statusClearTimer, &QTimer::timeout, this, [this] {
        if (m_actionStatus.isEmpty())
            return;
        m_actionStatus.clear();
        emit statusChanged();
    });
}

void RemoteController::setBatteryBuzzerHeld(bool held)
{
    if (!held) {
        m_buzzerHoldTimer.stop();
        if (!m_buzzerHeld) return;
        m_buzzerHeld = false;
        if (m_authenticated && m_socket.state() == QAbstractSocket::ConnectedState)
            sendMessage({{QStringLiteral("type"), QStringLiteral("battery_buzzer_hold")},
                         {QStringLiteral("seq"), static_cast<qint64>(nextSequence())},
                         {QStringLiteral("held"), false}});
        return;
    }
    if (m_buzzerHeld || !m_applicationActive || !m_authenticated || telemetryAgeMs() < 0
        || telemetryAgeMs() > 2000 || !m_batteryBox.value(QStringLiteral("buzzer_hold_ready")).toBool()
        || m_socket.state() != QAbstractSocket::ConnectedState || m_socket.bytesToWrite() > 4096)
        return;
    m_buzzerHeld = true;
    sendMessage({{QStringLiteral("type"), QStringLiteral("battery_buzzer_hold")},
                 {QStringLiteral("seq"), static_cast<qint64>(nextSequence())},
                 {QStringLiteral("held"), true}});
    m_buzzerHoldTimer.start();
}

void RemoteController::pulseBatteryBuzzer()
{
    if (!m_applicationActive || !m_authenticated || telemetryAgeMs() < 0 || telemetryAgeMs() > 2000
        || !m_batteryBox.value(QStringLiteral("buzzer_ready")).toBool() || m_buzzerSequence)
        return;
    m_buzzerSequence = nextSequence();
    m_buzzerStatus.clear();
    m_buzzerTimer.start();
    emit buzzerChanged();
    sendMessage({{QStringLiteral("type"), QStringLiteral("battery_buzzer")},
                 {QStringLiteral("seq"), static_cast<qint64>(m_buzzerSequence)}});
}

void RemoteController::setBatteryD7Level(bool high)
{
    if (!m_applicationActive || !m_authenticated || telemetryAgeMs() < 0 || telemetryAgeMs() > 2000
        || !m_batteryBox.value(QStringLiteral("valid")).toBool()
        || !m_batteryBox.value(QStringLiteral("d7_control_ready")).toBool()
        || !m_batteryBox.contains(QStringLiteral("d7_high")) || m_batteryD7Sequence)
        return;
    m_batteryD7Sequence = nextSequence();
    m_batteryD7DesiredHigh = high;
    m_batteryD7Acknowledged = false;
    m_batteryD7Status.clear();
    m_batteryD7Timer.start();
    emit batteryD7Changed();
    sendMessage({{QStringLiteral("type"), QStringLiteral("battery_d7")},
                 {QStringLiteral("seq"), static_cast<qint64>(m_batteryD7Sequence)},
                 {QStringLiteral("high"), high}});
}

RemoteController::~RemoteController()
{
    // The socket member outlives the containers declared after it. Its
    // destructor must not call slots that touch those already-destroyed fields.
    QObject::disconnect(&m_socket, nullptr, this, nullptr);
    m_connectionRequested = false;
    stopMotion();
    if (m_navigationRunning)
        setNavigationSafetyReleased(false);
    m_socket.flush();
    m_socket.disconnectFromHost();
}

bool RemoteController::healthy() const
{
    return actionChannelAvailable() && m_sdkConnected;
}

bool RemoteController::actionChannelAvailable() const
{
    return m_authenticated && telemetryAgeMs() >= 0 && telemetryAgeMs() <= 500;
}

QString RemoteController::connectionState() const
{
    if (healthy())
        return tr("正常");
    if (m_authenticated && telemetryAgeMs() >= 0 && telemetryAgeMs() <= 500)
        return tr("狗端任务运行中");
    if (m_authenticated)
        return tr("遥测中断");
    if (m_socket.state() == QAbstractSocket::ConnectingState
        || (m_connectionRequested && m_applicationActive)) {
        return tr("连接中");
    }
    return tr("未连接");
}

QString RemoteController::lastError() const
{
    if (!m_lastError.isEmpty())
        return m_lastError;
    if (!m_workflowError.isEmpty())
        return m_workflowError;
    return m_serverError;
}

void RemoteController::startProgram(const QString &id)
{
    if (!m_authenticated || id.isEmpty())
        return;
    stopMotion();
    sendMessage({
        {QStringLiteral("type"), QStringLiteral("program")},
        {QStringLiteral("seq"), static_cast<qint64>(nextSequence())},
        {QStringLiteral("operation"), QStringLiteral("start")},
        {QStringLiteral("id"), id}
    });
}

void RemoteController::stopProgram(const QString &id)
{
    if (!m_authenticated || id.isEmpty())
        return;
    sendMessage({
        {QStringLiteral("type"), QStringLiteral("program")},
        {QStringLiteral("seq"), static_cast<qint64>(nextSequence())},
        {QStringLiteral("operation"), QStringLiteral("stop")},
        {QStringLiteral("id"), id}
    });
}

int RemoteController::telemetryAgeMs() const
{
    return m_telemetryClock.isValid() ? static_cast<int>(m_telemetryClock.elapsed()) : -1;
}

void RemoteController::updateSensorStreamHosts()
{
    // Monocular capture and the control gateway live on the RK; the D435
    // streams are produced separately by the NX.
    m_monoRelayUrl.setHost(m_gatewayHost);
    for (QUrl *url : {&m_d435RgbUrl, &m_depthCameraUrl, &m_d435Infra1Url,
                      &m_d435Infra2Url, &m_d435PointCloudUrl})
        url->setHost(m_videoHost);
}

bool RemoteController::saveConnectionSettings(const QString &host, int port, const QString &token,
                                               const QString &videoHost)
{
    if (host.trimmed().isEmpty() || videoHost.trimmed().isEmpty()
        || port < 1 || port > 65535 || token.size() < 16) {
        m_lastError = tr("请输入网关和 D435 地址、有效端口及至少 16 位令牌");
        emit statusChanged();
        return false;
    }
    const QString normalizedHost = host.trimmed();
    const QString normalizedVideoHost = videoHost.trimmed();
    if (m_gatewayHost == normalizedHost && m_gatewayPort == port && m_token == token
        && m_videoHost == normalizedVideoHost)
        return true;
    disconnectGateway();
    m_gatewayHost = normalizedHost;
    m_videoHost = normalizedVideoHost;
    m_gatewayPort = port;
    m_token = token;
    updateSensorStreamHosts();
    QSettings settings;
    settings.setValue(QStringLiteral("gateway/host"), m_gatewayHost);
    settings.setValue(QStringLiteral("gateway/video_host"), m_videoHost);
    settings.setValue(QStringLiteral("gateway/port"), m_gatewayPort);
    settings.setValue(QStringLiteral("gateway/token"), m_token);
    emit connectionSettingsChanged();
    if (m_handoverHostOverride.isEmpty())
        emit handoverHostChanged();
    return true;
}

bool RemoteController::validateHandoverHost(const QString &host) const
{
    const QString value = host.trimmed();
    if (value.isEmpty())
        return true;
    QHostAddress address;
    if (address.setAddress(value))
        return true;
    // Hostnames only: paths, credentials, ports and whitespace are never accepted.
    const QByteArray ascii = QUrl::toAce(value);
    if (ascii.isEmpty() || ascii.size() > 253)
        return false;
    static const QRegularExpression label(QStringLiteral("^[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?$"));
    for (const QByteArray &part : ascii.split('.')) {
        if (!label.match(QString::fromLatin1(part)).hasMatch())
            return false;
    }
    return true;
}

bool RemoteController::saveHandoverHost(const QString &host)
{
    if (!validateHandoverHost(host))
        return false;
    const QString value = host.trimmed();
    if (value == m_handoverHostOverride)
        return true;
    QSettings settings;
    if (value.isEmpty())
        settings.remove(QStringLiteral("handover/host_override"));
    else
        settings.setValue(QStringLiteral("handover/host_override"), value);
    settings.sync();
    if (settings.status() != QSettings::NoError)
        return false;
    m_handoverHostOverride = value;
    emit handoverHostChanged();
    return true;
}

void RemoteController::connectGateway()
{
    m_connectionRequested = true;
    m_lastError.clear();
    m_workflowError.clear();
    m_serverError.clear();
    emit statusChanged();
    emit connectionStateChanged();
    openSocket();
}

void RemoteController::disconnectGateway()
{
    m_connectionRequested = false;
    stopMotion();
    if (m_navigationRunning)
        setNavigationSafetyReleased(false);
    m_socket.disconnectFromHost();
    resetTransportState(QString());
}

void RemoteController::setMotionTarget(double forward, double lateral, double yawRate)
{
    if (m_robotLockStateSupported && m_robotLockState != QStringLiteral("unlocked")) {
        m_targetForward = m_targetLateral = m_targetYaw = 0.0;
        return;
    }
    if (!healthy() || m_estopped) {
        m_targetForward = m_targetLateral = m_targetYaw = 0.0;
        return;
    }
    const double forwardLimit = m_expandedSpeedLimits ? 1.5 : 1.2;
    const double lateralLimit = m_expandedSpeedLimits ? 1.0 : 0.7;
    const double yawLimit = m_expandedSpeedLimits ? 1.8 : 1.5;
    const double previousForward = m_targetForward;
    const double previousLateral = m_targetLateral;
    const double previousYaw = m_targetYaw;
    const bool hadMotion = qAbs(previousForward) + qAbs(previousLateral)
                               + qAbs(previousYaw)
                           > 0.001;
    m_targetForward = std::clamp(forward, -forwardLimit, forwardLimit);
    m_targetLateral = std::clamp(lateral, -lateralLimit, lateralLimit);
    m_targetYaw = std::clamp(yawRate, -yawLimit, yawLimit);
    const bool hasMotion = qAbs(m_targetForward) + qAbs(m_targetLateral)
                               + qAbs(m_targetYaw)
                           > 0.001;
    const bool targetChanged = qAbs(m_targetForward - previousForward) > 0.001
        || qAbs(m_targetLateral - previousLateral) > 0.001
        || qAbs(m_targetYaw - previousYaw) > 0.001;
    // Input edges are delivered immediately. The 50 ms timer below only
    // refreshes an already-active latest target so an idle controller is silent.
    if (targetChanged && (hasMotion || hadMotion))
        sendMotionFrame(true);
}

void RemoteController::stopMotion()
{
    const bool hadMotion = qAbs(m_targetForward) + qAbs(m_targetLateral) + qAbs(m_targetYaw) > 0.001;
    m_targetForward = m_targetLateral = m_targetYaw = 0.0;
    if (hadMotion && m_authenticated) {
        // Dog Controller sends a five-frame neutral burst on release. One
        // best-effort frame is not enough for a safety-critical stop edge.
        for (int repeat = 0; repeat < 5; ++repeat)
            sendMotionFrame(true);
    }
}

void RemoteController::softEstop()
{
    cancelPendingAction();
    invalidateEstopClear();
    stopMotion();
    sendAction(QStringLiteral("soft_estop"));
}

void RemoteController::clearEstop()
{
    invalidateEstopClear();
    if (!m_currentEstopTelemetrySupported) {
        m_lastError = tr("网关不支持安全解除停止，请更新网关");
        emit statusChanged();
        emit estopClearFailed();
        return;
    }
    const quint64 sequence = sendAction(QStringLiteral("clear_estop"));
    if (!sequence) {
        emit estopClearFailed();
        return;
    }
    m_estopClearSequence = sequence;
    m_estopClearClock.start();
    m_estopClearTimer.start();
}

void RemoteController::cancelEstopClear()
{
    invalidateEstopClear();
}

void RemoteController::invalidateEstopClear(bool notify)
{
    const bool wasPending = m_estopClearSequence != 0;
    m_otherRequests.remove(m_estopClearSequence);
    m_estopClearSequence = 0;
    m_estopClearAcknowledged = false;
    m_estopClearTelemetryFence = 0;
    m_estopClearClock.invalidate();
    m_estopClearTimer.stop();
    if (notify && wasPending)
        emit estopClearFailed();
}

void RemoteController::runHighLevelAction(const QString &id)
{
    if (id == QStringLiteral("soft_estop")) {
        softEstop();
        return;
    }
    const bool lockedOnOfficialChannel = m_robotLockStateSupported
        && m_robotLockState == QStringLiteral("locked") && actionChannelAvailable();
    if ((!healthy() && !lockedOnOfficialChannel) || m_estopped || actionPending() || !m_actionResultsSupported)
        return;
    if (id == QStringLiteral("lock")) {
        if (!m_robotLockActionSupported || !m_robotLockStateSupported
            || m_robotLockState != QStringLiteral("unlocked"))
            return;
        stopMotion();
        m_robotLockState = QStringLiteral("unknown");
        m_robotLockTelemetrySequence = m_latestTelemetrySequence;
        m_robotLockAwaitingConfirmation = true;
        emit telemetryChanged();
    }
    if (id == QStringLiteral("stand_up") || id == QStringLiteral("lie_down") || id == QStringLiteral("crawl")
        || id == QStringLiteral("lock") || id == QStringLiteral("stay_mode")) {
        m_actionPendingSequence = sendAction(id);
        if (m_actionPendingSequence) {
            if (id == QStringLiteral("lock"))
                m_robotLockRequestSequence = m_actionPendingSequence;
            m_actionResultTimedOut = false;
            m_actionResultTimer.start();
            emit actionPendingChanged();
        }
    }
}

void RemoteController::startMapping()
{
    if (!m_authenticated || m_mappingRunning || m_mappingStartPending)
        return;
    stopMotion();
    m_mappingStartPending = true;
    emit programsChanged();
    sendWorkflow(QStringLiteral("start_mapping"));
}

void RemoteController::saveMapping()
{
    if (!m_authenticated || !m_mappingRunning || m_mappingSaving
        || m_mappingSavePending) {
        return;
    }
    m_mappingSavePending = true;
    m_pendingMapPreview = m_mapPoints;
    m_pendingMapStride = m_geometryPointStride;
    emit workflowChanged();
    sendWorkflow(QStringLiteral("save_mapping"));
}

void RemoteController::stopMapping()
{
    stopMotion();
    sendWorkflow(QStringLiteral("stop_mapping"));
}

void RemoteController::startNavigation()
{
    stopMotion();
    sendWorkflow(QStringLiteral("start_navigation"));
}

void RemoteController::stopNavigation()
{
    stopMotion();
    sendWorkflow(QStringLiteral("stop_navigation"));
}

void RemoteController::setNavigationSafetyReleased(bool released)
{
    sendWorkflow(QStringLiteral("navigation_safety"), {
        {QStringLiteral("release"), released}
    });
}

void RemoteController::sendNavigationGoal(double x, double y, double yaw)
{
    if (!qIsFinite(x) || !qIsFinite(y) || !qIsFinite(yaw))
        return;
    sendWorkflow(QStringLiteral("navigation_goal"), {
        {QStringLiteral("x"), x},
        {QStringLiteral("y"), y},
        {QStringLiteral("yaw"), yaw}
    });
}

void RemoteController::cancelNavigation()
{
    sendWorkflow(QStringLiteral("navigation_cancel"));
}

void RemoteController::setApplicationState(Qt::ApplicationState state)
{
    m_applicationActive = state == Qt::ApplicationActive;
    if (!m_applicationActive) {
        setBatteryBuzzerHeld(false);
        stopMotion();
        if (m_navigationRunning)
            setNavigationSafetyReleased(false);
        m_socket.disconnectFromHost();
        resetTransportState(tr("应用进入后台，控制连接已断开"));
    } else if (m_connectionRequested) {
        openSocket();
    }
}

void RemoteController::openSocket()
{
    if (!m_connectionRequested || !m_applicationActive
        || m_socket.state() != QAbstractSocket::UnconnectedState) {
        return;
    }
    if (m_gatewayHost.isEmpty() || m_token.size() < 16) {
        m_lastError = tr("请先设置网关地址和至少 16 位控制令牌");
        emit statusChanged();
        return;
    }
    m_connectionClock.restart();
    m_socket.connectToHost(m_gatewayHost, static_cast<quint16>(m_gatewayPort));
    emit connectionStateChanged();
}

void RemoteController::onSocketConnected()
{
    QJsonObject message{
        {QStringLiteral("type"), QStringLiteral("hello")},
        {QStringLiteral("protocol"), 1},
        {QStringLiteral("seq"), static_cast<qint64>(nextSequence())},
        {QStringLiteral("client"), QStringLiteral("retroid-pocket-4")},
        {QStringLiteral("token"), m_token}
    };
    sendMessage(message);
    emit connectionStateChanged();
}

void RemoteController::onSocketDisconnected()
{
    resetTransportState(m_connectionRequested ? tr("控制连接已断开，狗端将自动归零") : QString());
}

void RemoteController::onReadyRead()
{
    m_receiveBuffer += m_socket.readAll();
    if (m_receiveBuffer.size() > 8 * 1024 * 1024) {
        m_socket.abort();
        resetTransportState(tr("网关响应过大"));
        return;
    }
    while (true) {
        const qsizetype newline = m_receiveBuffer.indexOf('\n');
        if (newline < 0)
            break;
        const QByteArray line = m_receiveBuffer.left(newline);
        m_receiveBuffer.remove(0, newline + 1);
        QJsonParseError error;
        const QJsonDocument document = QJsonDocument::fromJson(line, &error);
        if (error.error == QJsonParseError::NoError && document.isObject())
            processMessage(document.object());
    }
}

void RemoteController::sendMotionFrame()
{
    sendMotionFrame(false);
}

void RemoteController::sendMotionFrame(bool allowNeutral)
{
    if (!healthy() || !m_applicationActive || m_estopped)
        return;
    if (m_robotLockStateSupported && m_robotLockState != QStringLiteral("unlocked")
        && qAbs(m_targetForward) + qAbs(m_targetLateral) + qAbs(m_targetYaw) > 0.001)
        return;
    if (!allowNeutral
        && qAbs(m_targetForward) + qAbs(m_targetLateral) + qAbs(m_targetYaw) <= 0.001) {
        return;
    }
    QJsonObject message{
        {QStringLiteral("type"), QStringLiteral("motion")},
        {QStringLiteral("seq"), static_cast<qint64>(nextSequence())},
        {QStringLiteral("lease_ms"), 250},
        {QStringLiteral("mode"), QStringLiteral("normal")},
        {QStringLiteral("forward"), m_targetForward},
        {QStringLiteral("lateral"), m_targetLateral},
        {QStringLiteral("yaw_rate"), m_targetYaw}
    };
    sendMessage(message);
}

void RemoteController::sendHeartbeat()
{
    if (!m_authenticated)
        return;
    sendMessage({
        {QStringLiteral("type"), QStringLiteral("heartbeat")},
        {QStringLiteral("seq"), static_cast<qint64>(nextSequence())}
    });
}

void RemoteController::updateTelemetryAge()
{
    const qint64 now = m_requestClock.elapsed();
    QList<quint64> expiredWorkflows;
    for (auto it = m_workflowRequests.cbegin(); it != m_workflowRequests.cend(); ++it) {
        if (it->deadlineMs <= now)
            expiredWorkflows.append(it.key());
    }
    for (quint64 sequence : expiredWorkflows)
        expireWorkflowRequest(sequence);
    for (auto it = m_otherRequests.begin(); it != m_otherRequests.end();) {
        if (it.value() <= now)
            it = m_otherRequests.erase(it);
        else
            ++it;
    }
    for (auto it = m_motionRequests.begin(); it != m_motionRequests.end();) {
        if (it.value() <= now)
            it = m_motionRequests.erase(it);
        else
            ++it;
    }
    if (m_authenticated && telemetryAgeMs() > 500)
        stopMotion();
    if (m_connectionRequested && m_connectionClock.isValid()
        && ((!m_authenticated && m_connectionClock.elapsed() > 5000)
            || (m_authenticated && ((telemetryAgeMs() > 3000)
                || (telemetryAgeMs() < 0 && m_connectionClock.elapsed() > 5000))))) {
        m_socket.abort();
        resetTransportState(tr("连接超时，正在重连"));
    }
    emit telemetryAgeChanged();
    emit connectionStateChanged();
}

void RemoteController::processMessage(const QJsonObject &message)
{
    const QString type = message.value(QStringLiteral("type")).toString();
    if (type == QStringLiteral("hello_ack")) {
        m_authenticated = message.value(QStringLiteral("accepted")).toBool();
        const QJsonArray extensions = message.value(QStringLiteral("capabilities")).toObject()
            .value(QStringLiteral("protocol_extensions")).toArray();
        m_expandedSpeedLimits = m_authenticated && extensions.contains(QStringLiteral("motion_limits_v2"));
        m_actionResultsSupported = extensions.contains(QStringLiteral("action_results"));
        m_robotLockStateSupported = m_authenticated && extensions.contains(QStringLiteral("robot_lock_state_v1"));
        m_robotLockState = QStringLiteral("unknown");
        m_robotLockTelemetrySequence = 0;
        m_robotLockRequestSequence = 0;
        m_robotLockAwaitingConfirmation = false;
        if (!m_authenticated)
            m_lastError = tr("网关拒绝控制会话");
        else
            m_lastError.clear();
        const QJsonArray actionArray = message.value(QStringLiteral("capabilities"))
                                           .toObject()
                                           .value(QStringLiteral("high_level_actions"))
                                           .toArray();
        m_robotLockActionSupported = false;
        for (const QJsonValue &action : actionArray)
            m_robotLockActionSupported |= action.toObject().value(QStringLiteral("id")).toString() == QStringLiteral("lock");
        m_robotLockActionSupported &= m_robotLockStateSupported;
        if (!actionArray.isEmpty()) {
            m_highLevelActions = actionArray.toVariantList();
            emit actionsChanged();
        }
        emit connectionStateChanged();
        emit statusChanged();
        return;
    }
    if (type == QStringLiteral("ack") || type == QStringLiteral("workflow_ack")) {
        const bool bridgeAck = type == QStringLiteral("workflow_ack");
        const quint64 sequence = message.value(QStringLiteral("seq")).toVariant().toULongLong();
        const bool accepted = message.value(QStringLiteral("accepted")).toBool();
        if (!bridgeAck && sequence != 0 && sequence == m_robotLockRequestSequence && !accepted) {
            m_robotLockAwaitingConfirmation = false;
            m_robotLockRequestSequence = 0;
            m_robotLockTelemetrySequence = m_latestTelemetrySequence;
        }
        const quint64 requestId = bridgeAck
            ? message.value(QStringLiteral("request_id")).toVariant().toULongLong() : sequence;
        if (!bridgeAck && sequence != 0 && sequence == m_buzzerSequence) {
            m_buzzerTimer.stop();
            m_buzzerSequence = 0;
            m_buzzerStatus = accepted ? tr("已触发短鸣") : tr("蜂鸣器未触发，请检查电池盒或报警状态");
            emit buzzerChanged();
            return;
        }
        if (!bridgeAck && sequence != 0 && sequence == m_batteryD7Sequence) {
            if (accepted) {
                m_batteryD7Acknowledged = true;
            } else {
                m_batteryD7Timer.stop();
                m_batteryD7Sequence = 0;
                m_batteryD7Status = friendlyReason(message.value(QStringLiteral("reason")).toString());
                if (m_batteryD7Status.isEmpty()) m_batteryD7Status = tr("供电切换失败");
                emit batteryD7Changed();
            }
            return;
        }
        const auto other = m_otherRequests.constFind(sequence);
        const auto motion = m_motionRequests.constFind(sequence);
        const bool otherRequest = !bridgeAck
            && ((other != m_otherRequests.cend() && *other > m_requestClock.elapsed())
                || (motion != m_motionRequests.cend() && *motion > m_requestClock.elapsed()));
        if (!bridgeAck) {
            m_otherRequests.remove(sequence);
            m_motionRequests.remove(sequence);
        }
        if (!bridgeAck && sequence != 0 && sequence == m_estopClearSequence) {
            if (!m_estopClearClock.isValid() || m_estopClearClock.elapsed() >= 4000 || !accepted) {
                m_lastError = accepted ? tr("解除停止未确认，请检查设备状态")
                    : friendlyReason(message.value(QStringLiteral("reason")).toString());
                invalidateEstopClear(true);
            } else {
                m_estopClearAcknowledged = true;
                m_estopClearTelemetryFence = m_latestTelemetrySequence;
            }
        }
        if (!bridgeAck && sequence != 0 && sequence == m_actionPendingSequence && !accepted)
            cancelPendingAction();

        const auto found = m_workflowRequests.constFind(requestId);
        if (found == m_workflowRequests.cend()) {
            // A bridge ACK without a live matching request is stale or duplicated.
            if (otherRequest && !accepted && sequence != m_estopClearSequence) {
                m_lastError = friendlyReason(message.value(QStringLiteral("reason")).toString());
                m_actionStatus.clear();
                emit statusChanged();
            }
            return;
        }
        if (found->deadlineMs <= m_requestClock.elapsed()) {
            expireWorkflowRequest(requestId);
            return;
        }
        const WorkflowRequest request = *found;
        if (bridgeAck && !request.needsBridgeAck)
            return;
        const bool save = request.operation == QStringLiteral("save_mapping");
        // Gateway acceptance is only the first phase for bridge operations.
        if (accepted && !bridgeAck && request.needsBridgeAck)
            return;
        m_workflowRequests.remove(requestId);
        // A change notification can synchronously start another save. Detach
        // this request's preview before exposing that it is no longer pending.
        const QVariantList savePreview = save
            ? std::exchange(m_pendingMapPreview, QVariantList{}) : QVariantList{};
        const int saveStride = m_pendingMapStride;
        if (save) {
            m_mappingSavePending = false;
            emit workflowChanged();
        }
        if (!accepted) {
            if (request.operation == QStringLiteral("start_mapping") && m_mappingStartPending) {
                m_mappingStartPending = false;
                emit programsChanged();
            }
            if (requestId == m_latestWorkflowRequest || save) {
                m_lastError = friendlyReason(message.value(QStringLiteral("reason")).toString());
                m_actionStatus.clear();
                emit statusChanged();
            }
            return;
        }
        if (save && bridgeAck) {
            const QString savePath = message.value(QStringLiteral("save_path")).toString();
            if (savePath.isEmpty()) {
                m_lastError = tr("保存确认缺少地图路径，请检查设备状态");
                m_actionStatus.clear();
                emit statusChanged();
                return;
            }
            m_mappingSavePath = savePath;
            emit mappingSaved({
                {QStringLiteral("path"), savePath},
                {QStringLiteral("host"), m_gatewayHost},
                {QStringLiteral("name"), tr("地图 %1").arg(QDateTime::currentDateTime().toString(QStringLiteral("MM-dd HH:mm")))},
                {QStringLiteral("date"), QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"))},
                {QStringLiteral("points"), savePreview},
                {QStringLiteral("stride"), saveStride}
            });
            emit workflowChanged();
        }
        if (request.operation == QStringLiteral("stop_mapping")) {
            bool cancelledSave = false;
            bool cancelledStart = false;
            for (auto it = m_workflowRequests.begin(); it != m_workflowRequests.end();) {
                if (it.key() < requestId && (it->operation == QStringLiteral("save_mapping")
                    || it->operation == QStringLiteral("start_mapping"))) {
                    cancelledSave |= it->operation == QStringLiteral("save_mapping");
                    cancelledStart |= it->operation == QStringLiteral("start_mapping");
                    it = m_workflowRequests.erase(it);
                } else {
                    ++it;
                }
            }
            if (cancelledSave) {
                m_pendingMapPreview.clear();
                m_mappingSavePending = false;
                emit workflowChanged();
            }
            if (cancelledStart) {
                m_mappingStartPending = false;
                emit programsChanged();
            }
        }
        if (requestId == m_latestWorkflowRequest) {
            m_lastError.clear();
            setTransientActionStatus(confirmedWorkflowStatus(request.operation));
        }
        return;
    }
    if (type == QStringLiteral("workflow_state")) {
        const QString mode = message.value(QStringLiteral("mode")).toString();
        if (!m_workflowMode.isEmpty() && mode != m_workflowMode)
            resetWorkflowPresentation();
        m_workflowMode = mode;
        const QString mappingState = message.value(
            QStringLiteral("mapping_state")).toString(QStringLiteral("stopped"));
        m_mappingState = friendlyMappingState(mappingState);
        m_mappingSaving = mappingState == QStringLiteral("saving");
        const QString savedMapPath = message.value(
            QStringLiteral("saved_map_path")).toString();
        if (!savedMapPath.isEmpty())
            m_mappingSavePath = savedMapPath;
        m_cloudAgeMs = message.value(QStringLiteral("cloud_age_ms")).toInt(-1);
        const int lidarInputAgeMs = message.value(
            QStringLiteral("lidar_input_age_ms")).toInt(-1);
        const int imuInputAgeMs = message.value(
            QStringLiteral("imu_input_age_ms")).toInt(-1);
        m_mappingInputStatus = friendlyMappingInputStatus(
            lidarInputAgeMs, imuInputAgeMs, m_cloudAgeMs);
        m_mapAgeMs = message.value(QStringLiteral("map_age_ms")).toInt(-1);
        m_mapPoseX = message.value(QStringLiteral("pose_x")).toDouble();
        m_mapPoseY = message.value(QStringLiteral("pose_y")).toDouble();
        m_mapPoseYaw = message.value(QStringLiteral("pose_yaw")).toDouble();
        m_navigationState = friendlyNavigationState(
            message.value(QStringLiteral("nav_state"))
                .toString(QStringLiteral("stopped")));
        m_navigationSafetyReleased = message.value(
            QStringLiteral("safety_released")).toBool(false);
        m_workflowError = friendlyReason(
            message.value(QStringLiteral("error")).toString());
        emit workflowChanged();
        emit statusChanged();
        return;
    }
    if (type == QStringLiteral("workflow_geometry")) {
        m_geometryPointStride = std::clamp(
            message.value(QStringLiteral("point_stride")).toInt(2), 2, 3);
        m_liveScan = message.value(QStringLiteral("live_scan")).toArray().toVariantList();
        m_mapPoints = message.value(QStringLiteral("map_points")).toArray().toVariantList();
        m_navigationPath = message.value(QStringLiteral("path")).toArray().toVariantList();
        emit geometryChanged();
        return;
    }
    if (type == QStringLiteral("workflow_map")) {
        const QByteArray encoded = message.value(QStringLiteral("data"))
                                       .toString().toLatin1();
        const QByteArray compressed = QByteArray::fromBase64(encoded);
        if (compressed.size() < 4)
            return;
        const quint32 advertisedSize = qFromBigEndian<quint32>(
            reinterpret_cast<const uchar *>(compressed.constData()));
        if (advertisedSize == 0 || advertisedSize > 1'500'000)
            return;
        const QByteArray decoded = qUncompress(compressed);
        const int width = message.value(QStringLiteral("width")).toInt();
        const int height = message.value(QStringLiteral("height")).toInt();
        const qint64 cells = static_cast<qint64>(width) * height;
        if (width > 0 && height > 0 && cells <= 1'500'000
            && advertisedSize == static_cast<quint32>(cells)
            && decoded.size() == cells) {
            m_mapGridData = decoded;
            m_mapGridWidth = width;
            m_mapGridHeight = height;
            m_mapResolution = message.value(QStringLiteral("resolution")).toDouble(0.05);
            m_mapOriginX = message.value(QStringLiteral("origin_x")).toDouble();
            m_mapOriginY = message.value(QStringLiteral("origin_y")).toDouble();
            m_mapOriginYaw = message.value(QStringLiteral("origin_yaw")).toDouble();
            emit mapChanged();
        }
        return;
    }
    if (type != QStringLiteral("telemetry"))
        return;

    const QJsonValue telemetrySeqValue = message.value(QStringLiteral("seq"));
    const quint64 telemetrySequence = telemetrySeqValue.toVariant().toULongLong();
    if (telemetrySequence > m_latestTelemetrySequence)
        m_latestTelemetrySequence = telemetrySequence;
    m_telemetryClock.restart();
    m_currentEstopTelemetrySupported = message.value(QStringLiteral("estop_state_current")).toBool(false);
    m_sdkConnected = message.value(QStringLiteral("sdk_connected")).toBool(false);
    m_battery = message.value(QStringLiteral("battery")).toInt(-1);
    m_batteryBox = message.value(QStringLiteral("battery_box")).toObject().toVariantMap();
    const QJsonObject batteryObject = message.value(QStringLiteral("battery_box")).toObject();
    if (m_batteryD7Sequence && m_batteryD7Acknowledged
        && batteryObject.value(QStringLiteral("valid")).toBool()
        && batteryObject.value(QStringLiteral("d7_control_ready")).toBool()
        && batteryObject.value(QStringLiteral("d7_high")).isBool()
        && batteryObject.value(QStringLiteral("d7_high")).toBool() == m_batteryD7DesiredHigh) {
        m_batteryD7Timer.stop();
        m_batteryD7Sequence = 0;
        m_batteryD7Acknowledged = false;
        m_batteryD7Status.clear();
        emit batteryD7Changed();
    }
    m_controlMode = message.value(QStringLiteral("control_mode")).toInt(-1);
    m_motionMode = message.value(QStringLiteral("motion_mode")).toString(QStringLiteral("normal"));
    m_crawlSessionActive = message.value(QStringLiteral("crawl_session_active")).toBool(false);
    m_lieDownActive = message.value(QStringLiteral("lie_down_active")).toBool(false);
    if (m_robotLockStateSupported && telemetrySequence == 0) {
        m_targetForward = m_targetLateral = m_targetYaw = 0.0;
        m_robotLockState = QStringLiteral("unknown");
    } else if (m_robotLockStateSupported && telemetrySequence > m_robotLockTelemetrySequence) {
        const QString reported = message.value(QStringLiteral("robot_lock_state")).toString();
        if (m_robotLockRequestSequence
            && message.value(QStringLiteral("action_result_seq")).toVariant().toULongLong() == m_robotLockRequestSequence
            && message.value(QStringLiteral("action_result_accepted")).isBool()
            && !message.value(QStringLiteral("action_result_accepted")).toBool()) {
            m_robotLockAwaitingConfirmation = false;
            m_robotLockRequestSequence = 0;
        }
        if (reported == QStringLiteral("locked")) {
            m_robotLockAwaitingConfirmation = false;
            m_robotLockRequestSequence = 0;
        }
        const QString next = (reported == QStringLiteral("locked") || reported == QStringLiteral("unlocked"))
                && !m_robotLockAwaitingConfirmation
            ? reported : QStringLiteral("unknown");
        if (next != QStringLiteral("unlocked"))
            m_targetForward = m_targetLateral = m_targetYaw = 0.0;
        m_robotLockState = next;
        m_robotLockTelemetrySequence = telemetrySequence;
    }
    if (m_actionPendingSequence
        && message.value(QStringLiteral("action_result_seq")).toVariant().toULongLong() == m_actionPendingSequence
        && message.value(QStringLiteral("action_result_accepted")).isBool()) {
        m_actionPendingSequence = 0;
        if (m_actionResultTimedOut) {
            m_actionResultTimedOut = false;
            if (m_lastError == tr("动作结果未确认，请确认机器狗状态后重试"))
                m_lastError.clear();
        }
        m_actionResultTimer.stop();
        emit actionPendingChanged();
    }
    m_roll = message.value(QStringLiteral("roll")).toDouble();
    m_pitch = message.value(QStringLiteral("pitch")).toDouble();
    m_yaw = message.value(QStringLiteral("yaw")).toDouble();
    m_velocityX = message.value(QStringLiteral("velocity_x")).toDouble();
    m_velocityY = message.value(QStringLiteral("velocity_y")).toDouble();
    m_velocityYaw = message.value(QStringLiteral("velocity_yaw")).toDouble();
    const QVariantList joints = message.value(QStringLiteral("joints"))
                                    .toArray().toVariantList();
    if (joints.size() == 16)
        m_joints = joints;
    m_estopped = message.value(QStringLiteral("estopped")).toBool(true);
    const QString actionStatus = friendlyActionStatus(
        message.value(QStringLiteral("action_status")).toString());
    if (!actionStatus.isEmpty() && actionStatus != m_actionStatus)
        setTransientActionStatus(actionStatus);
    const bool workflowConnected = message.value(
        QStringLiteral("workflow_connected")).toBool(false);
    if (m_workflowConnected && !workflowConnected)
        resetWorkflowPresentation();
    m_workflowConnected = workflowConnected;
    const QVariantList programs = message.value(QStringLiteral("programs"))
                                      .toArray().toVariantList();
    if (programs != m_programs) {
        const bool workflowWasRunning = m_mappingRunning || m_navigationRunning;
        m_programs = programs;
        bool mapping = false;
        bool mappingFailed = false;
        bool navigation = false;
        for (const QVariant &entry : m_programs) {
            const QVariantMap program = entry.toMap();
            const bool active = program.value(QStringLiteral("state")).toString()
                                != QStringLiteral("stopped")
                                && program.value(QStringLiteral("state")).toString()
                                   != QStringLiteral("failed");
            mapping = mapping || (active && program.value(QStringLiteral("id"))
                                               == QStringLiteral("mapping"));
            mappingFailed = mappingFailed
                            || (program.value(QStringLiteral("id"))
                                    == QStringLiteral("mapping")
                                && program.value(QStringLiteral("state")).toString()
                                    == QStringLiteral("failed"));
            navigation = navigation || (active && program.value(QStringLiteral("id"))
                                                     == QStringLiteral("navigation"));
        }
        m_mappingRunning = mapping;
        if (mapping || mappingFailed)
            m_mappingStartPending = false;
        m_navigationRunning = navigation;
        if (workflowWasRunning && !mapping && !navigation)
            resetWorkflowPresentation();
        emit programsChanged();
    }
    m_serverError = friendlyReason(
        message.value(QStringLiteral("error")).toString());
    emit telemetryChanged();
    emit workflowChanged();
    emit telemetryAgeChanged();
    emit statusChanged();
    emit connectionStateChanged();
    if (m_estopClearSequence && m_estopClearAcknowledged
        && m_estopClearClock.isValid() && m_estopClearClock.elapsed() < 4000
        && telemetrySeqValue.isDouble() && telemetrySequence > m_estopClearTelemetryFence
        && m_currentEstopTelemetrySupported
        && message.value(QStringLiteral("estopped")).isBool() && !m_estopped) {
        invalidateEstopClear();
        emit estopClearConfirmed();
    }
}

void RemoteController::sendMessage(QJsonObject message)
{
    if (m_socket.state() != QAbstractSocket::ConnectedState)
        return;
    const QString type = message.value(QStringLiteral("type")).toString();
    if (type == QStringLiteral("action") || type == QStringLiteral("program")
        || type == QStringLiteral("motion")) {
        const bool motion = type == QStringLiteral("motion");
        auto &requests = motion ? m_motionRequests : m_otherRequests;
        const int limit = motion ? 64 : 128;
        if (requests.size() >= limit) {
            auto oldest = requests.begin();
            for (auto it = requests.begin(); it != requests.end(); ++it) {
                if (it.key() < oldest.key())
                    oldest = it;
            }
            requests.erase(oldest);
            if (!motion) {
                m_lastError = tr("部分操作未收到确认，请检查设备状态");
                emit statusChanged();
            }
        }
        const quint64 sequence = message.value(QStringLiteral("seq")).toVariant().toULongLong();
        const int timeoutMs = motion ? 2000 : 15000;
        requests.insert(sequence, m_requestClock.elapsed() + timeoutMs);
    }
    QByteArray frame = QJsonDocument(message).toJson(QJsonDocument::Compact);
    frame.append('\n');
    m_socket.write(frame);
}

quint64 RemoteController::sendAction(const QString &name)
{
    if (!m_authenticated)
        return 0;
    stopMotion();
    m_lastError.clear();
    if (name == QStringLiteral("stand_up"))
        setTransientActionStatus(tr("正在发送站立指令…"));
    else if (name == QStringLiteral("soft_estop"))
        setTransientActionStatus(tr("正在发送急停…"));
    else if (name == QStringLiteral("clear_estop"))
        setTransientActionStatus(tr("正在解除 STOP…"));
    const quint64 sequence = nextSequence();
    sendMessage({
        {QStringLiteral("type"), QStringLiteral("action")},
        {QStringLiteral("seq"), static_cast<qint64>(sequence)},
        {QStringLiteral("name"), name}
    });
    return sequence;
}

void RemoteController::sendWorkflow(const QString &operation, QJsonObject fields)
{
    if (!m_authenticated || operation.isEmpty())
        return;
    const quint64 sequence = nextSequence();
    m_latestWorkflowRequest = sequence;
    const bool needsBridgeAck = operation == QStringLiteral("start_mapping")
                                     || operation == QStringLiteral("save_mapping")
                                     || operation == QStringLiteral("navigation_safety")
                                     || operation == QStringLiteral("navigation_goal")
                                     || operation == QStringLiteral("navigation_cancel");
    // A new start supersedes any earlier start whose program state already changed.
    if (operation == QStringLiteral("start_mapping")) {
        for (auto it = m_workflowRequests.begin(); it != m_workflowRequests.end();) {
            if (it->operation == operation)
                it = m_workflowRequests.erase(it);
            else
                ++it;
        }
    }
    // Preserve save/start context while discarding the oldest replaceable request.
    if (m_workflowRequests.size() >= 64) {
        auto oldest = m_workflowRequests.end();
        for (auto it = m_workflowRequests.begin(); it != m_workflowRequests.end(); ++it) {
            if (it->operation == QStringLiteral("save_mapping")
                || it->operation == QStringLiteral("start_mapping"))
                continue;
            if (oldest == m_workflowRequests.end() || it.key() < oldest.key())
                oldest = it;
        }
        if (oldest != m_workflowRequests.end())
            m_workflowRequests.erase(oldest);
    }
    // The bridge itself allows 45 seconds for saving; include transport and service time.
    const int timeoutMs = (operation == QStringLiteral("save_mapping")
                           || operation == QStringLiteral("start_mapping")) ? 60000 : 15000;
    m_workflowRequests.insert(sequence, {operation, needsBridgeAck,
                                         m_requestClock.elapsed() + timeoutMs});
    m_lastError.clear();
    setTransientActionStatus(workflowStatus(operation));
    QJsonObject message = std::move(fields);
    message.insert(QStringLiteral("type"), QStringLiteral("workflow"));
    message.insert(QStringLiteral("seq"), static_cast<qint64>(sequence));
    message.insert(QStringLiteral("operation"), operation);
    sendMessage(message);
}

void RemoteController::expireWorkflowRequest(quint64 sequence)
{
    const auto found = m_workflowRequests.constFind(sequence);
    if (found == m_workflowRequests.cend())
        return;
    const QString operation = found->operation;
    m_workflowRequests.remove(sequence);
    const bool save = operation == QStringLiteral("save_mapping");
    if (save) {
        m_mappingSavePending = false;
        m_pendingMapPreview.clear();
        emit workflowChanged();
    }
    if (operation == QStringLiteral("start_mapping") && m_mappingStartPending) {
        m_mappingStartPending = false;
        emit programsChanged();
    }
    if (sequence == m_latestWorkflowRequest || save) {
        m_lastError = tr("操作确认超时，请检查设备状态");
        m_actionStatus.clear();
        emit statusChanged();
    }
}

void RemoteController::setTransientActionStatus(const QString &status)
{
    m_actionStatus = status;
    if (status.isEmpty())
        m_statusClearTimer.stop();
    else
        m_statusClearTimer.start();
    emit statusChanged();
}

void RemoteController::resetWorkflowPresentation()
{
    const bool hadGeometry = !m_liveScan.isEmpty() || !m_mapPoints.isEmpty()
                             || !m_navigationPath.isEmpty();
    const bool hadMap = !m_mapGridData.isEmpty() || m_mapGridWidth > 0
                        || m_mapGridHeight > 0;
    m_workflowMode.clear();
    m_mappingState = friendlyMappingState(QStringLiteral("stopped"));
    m_mappingSaving = false;
    m_mappingSavePath.clear();
    m_mappingInputStatus = friendlyMappingInputStatus(-1, -1, -1);
    m_cloudAgeMs = -1;
    m_mapAgeMs = -1;
    m_mapPoseX = 0.0;
    m_mapPoseY = 0.0;
    m_mapPoseYaw = 0.0;
    m_navigationState = tr("待命");
    m_navigationSafetyReleased = false;
    m_workflowError.clear();
    m_liveScan.clear();
    m_mapPoints.clear();
    m_navigationPath.clear();
    m_geometryPointStride = 2;
    m_mapGridData.clear();
    m_mapGridWidth = 0;
    m_mapGridHeight = 0;
    emit workflowChanged();
    if (hadGeometry)
        emit geometryChanged();
    if (hadMap)
        emit mapChanged();
}

void RemoteController::resetTransportState(const QString &reason)
{
    setBatteryBuzzerHeld(false);
    cancelPendingAction();
    m_actionResultsSupported = false;
    m_expandedSpeedLimits = false;
    m_motionMode = QStringLiteral("normal");
    m_crawlSessionActive = false;
    m_lieDownActive = false;
    m_robotLockStateSupported = false;
    m_robotLockActionSupported = false;
    m_robotLockState = QStringLiteral("unknown");
    m_robotLockTelemetrySequence = 0;
    m_robotLockRequestSequence = 0;
    m_robotLockAwaitingConfirmation = false;
    invalidateEstopClear(true);
    if (m_buzzerSequence) {
        m_buzzerTimer.stop();
        m_buzzerSequence = 0;
        m_buzzerStatus = tr("连接中断，蜂鸣结果未知");
        emit buzzerChanged();
    }
    if (m_batteryD7Sequence) {
        m_batteryD7Timer.stop();
        m_batteryD7Sequence = 0;
        m_batteryD7Acknowledged = false;
        m_batteryD7Status = tr("连接中断，供电切换结果未知");
        emit batteryD7Changed();
    }
    m_latestTelemetrySequence = 0;
    m_currentEstopTelemetrySupported = false;
    m_authenticated = false;
    m_sdkConnected = false;
    m_workflowConnected = false;
    m_receiveBuffer.clear();
    m_telemetryClock.invalidate();
    m_connectionClock.invalidate();
    m_targetForward = m_targetLateral = m_targetYaw = 0.0;
    m_battery = -1;
    m_batteryBox.clear();
    m_controlMode = -1;
    m_roll = m_pitch = m_yaw = 0.0;
    m_velocityX = m_velocityY = m_velocityYaw = 0.0;
    m_joints.clear();
    m_estopped = true;
    m_actionStatus.clear();
    m_statusClearTimer.stop();
    const bool hadPrograms = !m_programs.isEmpty() || m_mappingRunning
                             || m_navigationRunning;
    m_programs.clear();
    m_mappingRunning = false;
    m_mappingStartPending = false;
    m_navigationRunning = false;
    m_latestWorkflowRequest = 0;
    m_workflowRequests.clear();
    m_otherRequests.clear();
    m_motionRequests.clear();
    m_mappingSavePending = false;
    m_pendingMapPreview.clear();
    m_serverError.clear();
    resetWorkflowPresentation();
    m_lastError = reason;
    emit connectionStateChanged();
    emit telemetryChanged();
    emit telemetryAgeChanged();
    emit statusChanged();
    emit workflowChanged();
    if (hadPrograms)
        emit programsChanged();
}

void RemoteController::cancelPendingAction()
{
    const bool wasPending = actionPending();
    m_actionPendingSequence = 0;
    m_actionResultTimedOut = false;
    m_actionResultTimer.stop();
    if (wasPending) emit actionPendingChanged();
}

quint64 RemoteController::nextSequence()
{
    return ++m_sequence;
}
