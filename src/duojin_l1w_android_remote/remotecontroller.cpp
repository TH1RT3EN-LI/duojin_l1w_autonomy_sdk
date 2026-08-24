#include "remotecontroller.h"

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
        {QStringLiteral("authentication_failed"), QObject::tr("控制令牌错误")},
        {QStringLiteral("manual_control_unavailable"), QObject::tr("导航任务正在占用运动控制")},
        {QStringLiteral("invalid_mode"), QObject::tr("遥控模式无效")},
        {QStringLiteral("unknown_action"), QObject::tr("狗端不支持该动作")},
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
        {QStringLiteral("sdk_initialization_failed"), QObject::tr("运动 SDK 初始化失败")},
        {QStringLiteral("sdk_telemetry_failed"), QObject::tr("狗端遥测读取失败")},
        {QStringLiteral("sdk_motion_failed"), QObject::tr("运动指令发送失败")},
        {QStringLiteral("sdk_action_failed"), QObject::tr("高层动作执行失败")},
        {QStringLiteral("official_controller_command_failed"),
         QObject::tr("掌机动作协议发送失败")},
        {QStringLiteral("invalid_valve_command"), QObject::tr("阀门指令无效")},
        {QStringLiteral("valve_relay_unavailable"), QObject::tr("ESP32 阀门转发服务不可用")},
        {QStringLiteral("valve_serial_write_failed"), QObject::tr("ESP32 串口写入失败")},
    };
    const auto found = messages.constFind(reason);
    if (found != messages.cend())
        return *found;
    if (reason == QStringLiteral("sdk_motion_error_12295"))
        return QObject::tr("机器狗当前状态不允许运动，请先执行站立");
    if (reason.startsWith(QStringLiteral("sdk_motion_error_")))
        return QObject::tr("运动 SDK 返回错误（%1）").arg(reason.mid(17));
    if (reason.startsWith(QStringLiteral("sdk_action_error_")))
        return QObject::tr("动作 SDK 返回错误（%1）").arg(reason.mid(17));
    return reason;
}

QString friendlyActionStatus(const QString &status)
{
    if (status == QStringLiteral("stand_up_sent_unverified")
        || status == QStringLiteral("stand_up_accepted"))
        return QObject::tr("站立指令已发送");
    if (status == QStringLiteral("crawl_sent_unverified"))
        return QObject::tr("匍匐指令已发送");
    if (status == QStringLiteral("lock_sent_unverified"))
        return QObject::tr("锁定指令已发送");
    if (status == QStringLiteral("stay_mode_sent_unverified"))
        return QObject::tr("原地模式指令已发送");
    if (status == QStringLiteral("soft_estop_accepted"))
        return QObject::tr("松弛急停已由 SDK 接收");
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
    m_mappingState = friendlyMappingState(QStringLiteral("stopped"));
    m_mappingInputStatus = friendlyMappingInputStatus(-1, -1, -1);
    m_highLevelActions = {
        QVariantMap{{QStringLiteral("id"), QStringLiteral("stand_up")},
                    {QStringLiteral("label"), tr("站立")},
                    {QStringLiteral("kind"), QStringLiteral("action")},
                    {QStringLiteral("icon"), QStringLiteral("stand.png")}},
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

    m_statusClearTimer.setSingleShot(true);
    m_statusClearTimer.setInterval(3000);
    connect(&m_statusClearTimer, &QTimer::timeout, this, [this] {
        if (m_actionStatus.isEmpty())
            return;
        m_actionStatus.clear();
        emit statusChanged();
    });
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
    m_socket.disconnectFromHost();
    resetTransportState(QString());
}

void RemoteController::setMotionTarget(double forward, double lateral, double yawRate)
{
    if (!healthy() || m_estopped) {
        m_targetForward = m_targetLateral = m_targetYaw = 0.0;
        return;
    }
    constexpr double forwardLimit = 1.2;
    constexpr double lateralLimit = 0.7;
    constexpr double yawLimit = 1.5;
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
    stopMotion();
    sendAction(QStringLiteral("soft_estop"));
}

void RemoteController::clearEstop()
{
    sendAction(QStringLiteral("clear_estop"));
}

void RemoteController::toggleValve()
{
    if (m_valveCommandPending)
        return;
    sendValveCommand(!m_valveOpen);
}

void RemoteController::sendValveCommand(bool open)
{
    if (!m_authenticated || m_valveCommandPending)
        return;
    const quint64 sequence = nextSequence();
    m_pendingValveOpen = open;
    m_pendingValveRequest = sequence;
    m_valveCommandPending = true;
    m_lastError.clear();
    emit valveChanged();
    sendMessage({
        {QStringLiteral("type"), QStringLiteral("valve")},
        {QStringLiteral("seq"), static_cast<qint64>(sequence)},
        {QStringLiteral("command"), m_pendingValveOpen
                                        ? QStringLiteral("S")
                                        : QStringLiteral("W")}
    });
}

void RemoteController::runHighLevelAction(const QString &id)
{
    if (!actionChannelAvailable() || m_estopped)
        return;
    if (id == QStringLiteral("stand_up") || id == QStringLiteral("crawl")
        || id == QStringLiteral("lock") || id == QStringLiteral("stay_mode")
        || id == QStringLiteral("soft_estop")) {
        sendAction(id);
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
        stopMotion();
        m_socket.disconnectFromHost();
        resetTransportState(tr("应用进入后台，运动已停止"));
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
    if (m_authenticated && telemetryAgeMs() > 500)
        stopMotion();
    emit telemetryAgeChanged();
    emit connectionStateChanged();
}

void RemoteController::processMessage(const QJsonObject &message)
{
    const QString type = message.value(QStringLiteral("type")).toString();
    if (type == QStringLiteral("hello_ack")) {
        m_authenticated = message.value(QStringLiteral("accepted")).toBool();
        if (!m_authenticated)
            m_lastError = tr("网关拒绝控制会话");
        else
            m_lastError.clear();
        const QJsonArray actionArray = message.value(QStringLiteral("capabilities"))
                                           .toObject()
                                           .value(QStringLiteral("high_level_actions"))
                                           .toArray();
        if (!actionArray.isEmpty()) {
            m_highLevelActions = actionArray.toVariantList();
            emit actionsChanged();
        }
        if (m_authenticated && !m_valveStateKnown)
            sendValveCommand(false);
        emit connectionStateChanged();
        emit statusChanged();
        return;
    }
    if (type == QStringLiteral("ack") || type == QStringLiteral("workflow_ack")) {
        const quint64 sequence = message.value(QStringLiteral("seq"))
                                     .toVariant().toULongLong();
        if (type == QStringLiteral("ack") && m_valveCommandPending
            && sequence == m_pendingValveRequest) {
            const bool accepted = message.value(QStringLiteral("accepted")).toBool();
            m_valveCommandPending = false;
            m_pendingValveRequest = 0;
            if (accepted) {
                m_valveOpen = m_pendingValveOpen;
                m_valveStateKnown = true;
                m_lastError.clear();
            } else {
                m_lastError = friendlyReason(
                    message.value(QStringLiteral("reason")).toString());
                emit statusChanged();
            }
            emit valveChanged();
            return;
        }
        const quint64 workflowRequest = type == QStringLiteral("workflow_ack")
            ? message.value(QStringLiteral("request_id")).toVariant().toULongLong()
            : sequence;
        if (type == QStringLiteral("workflow_ack")) {
            if (workflowRequest != m_latestWorkflowRequest)
                return;
        }
        const bool accepted = message.value(QStringLiteral("accepted")).toBool();
        if (!accepted) {
            if (workflowRequest == m_latestWorkflowRequest
                && m_latestWorkflowOperation == QStringLiteral("save_mapping")
                && m_mappingSavePending) {
                m_mappingSavePending = false;
                emit workflowChanged();
            }
            if (workflowRequest == m_latestWorkflowRequest
                && m_latestWorkflowOperation == QStringLiteral("start_mapping")
                && m_mappingStartPending) {
                m_mappingStartPending = false;
                emit programsChanged();
            }
            m_lastError = friendlyReason(message.value(QStringLiteral("reason")).toString());
            m_actionStatus.clear();
            emit statusChanged();
        } else if (type == QStringLiteral("workflow_ack")) {
            if (workflowRequest == m_latestWorkflowRequest
                && m_latestWorkflowOperation == QStringLiteral("save_mapping")
                && m_mappingSavePending) {
                m_mappingSavePending = false;
                emit workflowChanged();
            }
            m_lastError.clear();
            const QString savePath = message.value(
                QStringLiteral("save_path")).toString();
            if (!savePath.isEmpty()) {
                m_mappingSavePath = savePath;
                emit workflowChanged();
            }
            setTransientActionStatus(
                confirmedWorkflowStatus(m_latestWorkflowOperation));
            m_latestWorkflowNeedsBridgeAck = false;
        } else {
            if (sequence == m_latestWorkflowRequest
                && !m_latestWorkflowNeedsBridgeAck) {
                m_lastError.clear();
                setTransientActionStatus(
                    confirmedWorkflowStatus(m_latestWorkflowOperation));
            }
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

    m_telemetryClock.restart();
    m_sdkConnected = message.value(QStringLiteral("sdk_connected")).toBool(false);
    m_battery = message.value(QStringLiteral("battery")).toInt(-1);
    m_controlMode = message.value(QStringLiteral("control_mode")).toInt(-1);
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
}

void RemoteController::sendMessage(QJsonObject message)
{
    if (m_socket.state() != QAbstractSocket::ConnectedState)
        return;
    QByteArray frame = QJsonDocument(message).toJson(QJsonDocument::Compact);
    frame.append('\n');
    m_socket.write(frame);
}

void RemoteController::sendAction(const QString &name)
{
    if (!m_authenticated)
        return;
    stopMotion();
    m_lastError.clear();
    if (name == QStringLiteral("stand_up"))
        setTransientActionStatus(tr("正在发送站立指令…"));
    else if (name == QStringLiteral("soft_estop"))
        setTransientActionStatus(tr("正在发送急停…"));
    else if (name == QStringLiteral("clear_estop"))
        setTransientActionStatus(tr("正在解除 STOP…"));
    sendMessage({
        {QStringLiteral("type"), QStringLiteral("action")},
        {QStringLiteral("seq"), static_cast<qint64>(nextSequence())},
        {QStringLiteral("name"), name}
    });
}

void RemoteController::sendWorkflow(const QString &operation, QJsonObject fields)
{
    if (!m_authenticated || operation.isEmpty())
        return;
    const quint64 sequence = nextSequence();
    m_latestWorkflowRequest = sequence;
    m_latestWorkflowOperation = operation;
    m_latestWorkflowNeedsBridgeAck = operation == QStringLiteral("start_mapping")
                                     || operation == QStringLiteral("save_mapping")
                                     || operation == QStringLiteral("navigation_safety")
                                     || operation == QStringLiteral("navigation_goal")
                                     || operation == QStringLiteral("navigation_cancel");
    m_lastError.clear();
    setTransientActionStatus(workflowStatus(operation));
    QJsonObject message = std::move(fields);
    message.insert(QStringLiteral("type"), QStringLiteral("workflow"));
    message.insert(QStringLiteral("seq"), static_cast<qint64>(sequence));
    message.insert(QStringLiteral("operation"), operation);
    sendMessage(message);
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
    m_mappingSavePending = false;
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
    m_authenticated = false;
    m_sdkConnected = false;
    m_workflowConnected = false;
    m_receiveBuffer.clear();
    m_telemetryClock.invalidate();
    m_targetForward = m_targetLateral = m_targetYaw = 0.0;
    m_battery = -1;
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
    m_latestWorkflowNeedsBridgeAck = false;
    m_latestWorkflowOperation.clear();
    if (m_valveCommandPending) {
        m_valveCommandPending = false;
        m_pendingValveRequest = 0;
        emit valveChanged();
    }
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

quint64 RemoteController::nextSequence()
{
    return ++m_sequence;
}
