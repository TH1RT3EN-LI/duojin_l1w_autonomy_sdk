#include "handoverclient.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QCryptographicHash>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <cmath>
#include <cstring>

namespace {
constexpr int PollIntervalMs = 1000;
constexpr int RequestTimeoutMs = 1500;
constexpr int StaleAfterMs = 3000;
constexpr qint64 MaxResponseBytes = 64 * 1024;

bool validOpening(const QJsonValue &value)
{
    return value.isDouble() && value.toDouble() >= 0.0 && value.toDouble() <= 1.0;
}

// A physical action must not be replayed by Qt after a lost HTTP response.
class ActionUpload final : public QIODevice
{
public:
    explicit ActionUpload(const QByteArray &data) : m_data(data) { open(ReadOnly | Unbuffered); }
    bool isSequential() const override { return true; }
    bool reset() override { return false; }
    qint64 bytesAvailable() const override { return m_data.size() - m_offset + QIODevice::bytesAvailable(); }
protected:
    qint64 readData(char *data, qint64 maxSize) override {
        const qint64 count = qMin(maxSize, m_data.size() - m_offset);
        if (count == 0) return -1;
        std::memcpy(data, m_data.constData() + m_offset, size_t(count));
        m_offset += count;
        return count;
    }
    qint64 writeData(const char *, qint64) override { return -1; }
private:
    QByteArray m_data;
    qint64 m_offset = 0;
};

QNetworkReply *postAction(QNetworkAccessManager &network, QNetworkRequest request, const QByteArray &body)
{
    request.setAttribute(QNetworkRequest::DoNotBufferUploadDataAttribute, true);
    request.setHeader(QNetworkRequest::ContentLengthHeader, body.size());
    auto *upload = new ActionUpload(body);
    auto *reply = network.post(request, upload);
    upload->setParent(reply);
    return reply;
}
}

HandoverClient::HandoverClient(QObject *parent) : QObject(parent)
{
    m_network.setProxy(QNetworkProxy::NoProxy);
    m_armControlTimer.setInterval(500);
    connect(&m_armControlTimer, &QTimer::timeout, this, &HandoverClient::updateArmControl);
    m_pollTimer.setInterval(PollIntervalMs);
    connect(&m_pollTimer, &QTimer::timeout, this, &HandoverClient::poll);
    m_ageTimer.setInterval(250);
    connect(&m_ageTimer, &QTimer::timeout, this, &HandoverClient::expire);
}

HandoverClient::~HandoverClient()
{
    // The SDK lease also handles abrupt process death; do not run callbacks
    // while QObject members are being destroyed.
    for (auto *reply : m_network.findChildren<QNetworkReply *>()) {
        disconnect(reply, nullptr, this, nullptr);
        reply->abort();
    }
}

void HandoverClient::retireArmControl()
{
    endArmJog();
    if (m_poseSaveReply) {
        cancel(m_poseSaveReply);
        m_poseSaveMessage = tr("保存结果未确认，请查看动作列表");
    }
    cancel(m_armControlReply);
    if (!m_armSession.isEmpty()) {
        QNetworkRequest request(endpoint(QStringLiteral("/api/arm-control")));
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        request.setRawHeader("Authorization", QByteArray("Bearer ") + m_controlToken.toUtf8());
        const QJsonObject body{{"op", "close"}, {"session", m_armSession}};
        auto *reply = postAction(m_network, request, QJsonDocument(body).toJson(QJsonDocument::Compact));
        connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
        QTimer::singleShot(1000, reply, [reply] { if (reply->isRunning()) reply->abort(); });
    }
    m_armSession.clear(); m_armNonce.clear(); m_armSequence = 0;
    m_armControlAge.invalidate();
    m_armStopping = false;
    if (m_armActionReply) {
        cancel(m_armActionReply);
        m_armActionMessage = tr("控制连接中断，等待服务端停止并保持");
    }
    emit dataChanged();
}

void HandoverClient::updateArmControl()
{
    if (!m_running || !m_controlContext || m_controlToken.isEmpty() || m_armControlReply) return;
    if (m_armSession.isEmpty() && (m_armActionsStale || m_armActions.value("handheld_protocol").toInt() != 1)) return;
    const QString session = m_armSession;
    QJsonObject body{{"op", session.isEmpty() ? "open" : "heartbeat"}};
    if (!session.isEmpty()) { body.insert("session", session); body.insert("nonce", m_armNonce); }
    QNetworkRequest request(endpoint(QStringLiteral("/api/arm-control")));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Authorization", QByteArray("Bearer ") + m_controlToken.toUtf8());
    auto *reply = postAction(m_network, request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    m_armControlReply = reply;
    reply->setReadBufferSize(MaxResponseBytes + 1);
    connect(reply, &QNetworkReply::readyRead, this, [reply] { if (reply->bytesAvailable() > MaxResponseBytes) reply->abort(); });
    QTimer::singleShot(1000, reply, [reply] { if (reply->isRunning()) reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply, session] {
        if (m_armControlReply != reply) { reply->deleteLater(); return; }
        m_armControlReply = nullptr;
        const auto bytes = reply->isOpen() ? reply->readAll() : QByteArray();
        const auto obj = QJsonDocument::fromJson(bytes).object();
        const QString returnedSession = obj.value("session").toString();
        const bool ok = reply->error() == QNetworkReply::NoError && bytes.size() <= MaxResponseBytes
            && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200
            && obj.value("ok") == QJsonValue(true) && !returnedSession.isEmpty()
            && !obj.value("nonce").toString().isEmpty() && obj.value("lease_ms").toInt() == 3000
            && (session.isEmpty() || returnedSession == session);
        reply->deleteLater();
        if (ok && m_running && m_controlContext) {
            m_armSession = returnedSession;
            m_armNonce = obj.value("nonce").toString();
            m_armControlAge.start();
        } else if (session.isEmpty() || obj.value("execution").toString() == QLatin1String("rejected")
                   || !m_armControlAge.isValid() || m_armControlAge.elapsed() >= 3000) {
            retireArmControl();
        }
        // A lost heartbeat reply can be retried with the same nonce. Do not
        // interrupt motion for one transient failure; the SDK owns the lease
        // deadline and a repeated nonce cannot keep it alive indefinitely.
        emit dataChanged();
    });
}

QUrl HandoverClient::endpoint(const QString &path) const
{
    if (m_host.isEmpty() || m_port < 1 || m_port > 65535)
        return {};
    QUrl url;
    url.setScheme(QStringLiteral("http"));
    url.setHost(m_host);
    url.setPort(m_port);
    url.setPath(path);
    return url.isValid() && !url.host().isEmpty() ? url : QUrl();
}

QUrl HandoverClient::videoUrl() const
{
    return m_running ? endpoint(QStringLiteral("/stream.mjpg")) : QUrl();
}

void HandoverClient::setHost(const QString &host)
{
    const QString value = host.trimmed();
    if (m_host == value)
        return;
    retireArmControl();
    m_host = value;
    reset();
    emit endpointChanged();
    if (m_running)
        poll();
}

void HandoverClient::setPort(int port)
{
    if (m_port == port)
        return;
    retireArmControl();
    m_port = port;
    reset();
    emit endpointChanged();
    if (m_running)
        poll();
}

void HandoverClient::setRunning(bool running)
{
    if (m_running == running)
        return;
    m_running = running;
    reset();
    if (running) {
        m_armControlTimer.start();
        m_pollTimer.start();
        m_ageTimer.start();
        poll();
    } else {
        m_armControlTimer.stop();
        m_pollTimer.stop();
        m_ageTimer.stop();
    }
    emit runningChanged();
    emit endpointChanged();
}

void HandoverClient::cancel(QPointer<QNetworkReply> &reply)
{
    if (!reply)
        return;
    disconnect(reply, nullptr, this, nullptr);
    reply->abort();
    reply->deleteLater();
    reply = nullptr;
}

void HandoverClient::reset()
{
    retireArmControl();
    m_armActionMessage = m_armActionReply ? tr("动作结果未知，请查看机械臂状态") : QString();
    cancel(m_armActionsReply);
    cancel(m_armActionReply);
    cancel(m_collisionReply);
    m_poseSaveMessage.clear();
    m_collisionMessage.clear();
    m_armActions.clear(); m_armActionsAge.invalidate(); m_armActionsStale = true;
    const bool interrupted = bool(m_commandReply);
    cancel(m_statusReply);
    cancel(m_gripperReply);
    cancel(m_viewReply);
    cancel(m_commandReply);
    cancel(m_armStartupReply);
    cancel(m_armStartReply);
    m_statusAge.invalidate();
    m_gripperAge.invalidate();
    m_armStartupAge.invalidate();
    m_armStartupStale = true;
    m_armStartup.clear();
    m_armStartError.clear();
    m_connected = false;
    m_stale = true;
    m_gripperStale = true;
    m_status.clear();
    m_gripper.clear();
    m_error.clear();
    m_viewError.clear();
    m_localUncertain = QSettings().value(gripperUncertaintyKey(), false).toBool();
    m_gripperCommandError = interrupted ? tr("夹爪命令结果未知，请检查后复核") : QString();
    emit dataChanged();
}

QString HandoverClient::gripperUncertaintyKey() const
{
    const QByteArray endpointId = m_host.toUtf8() + ':' + QByteArray::number(m_port);
    return QStringLiteral("gripper/uncertain/")
        + QString::fromLatin1(QCryptographicHash::hash(endpointId, QCryptographicHash::Sha256).toHex());
}

bool HandoverClient::setLocalUncertain(bool uncertain)
{
    QSettings settings;
    settings.setValue(gripperUncertaintyKey(), uncertain);
    settings.sync();
    if (settings.status() != QSettings::NoError)
        return false;
    m_localUncertain = uncertain;
    return true;
}

void HandoverClient::setControlToken(const QString &token)
{
    if (m_controlToken == token) return;
    retireArmControl();
    if (m_armActionReply) {
        cancel(m_armActionReply);
        m_armActionMessage = tr("动作结果未知，请查看机械臂状态");
    }
    if (m_commandReply) {
        cancel(m_commandReply);
        m_gripperCommandError = tr("夹爪命令结果未知，请检查后复核");
    }
    m_controlToken = token;
    emit controlChanged();
    emit dataChanged();
}

void HandoverClient::setControlContext(bool allowed)
{
    if (m_controlContext == allowed) return;
    if (!allowed) retireArmControl();
    m_controlContext = allowed;
    if (allowed) updateArmControl();
    emit controlChanged();
    emit dataChanged();
}

bool HandoverClient::gripperUncertain() const
{
    return m_localUncertain || m_gripper.value(QStringLiteral("control_uncertain")).toBool();
}

bool HandoverClient::gripperCanCommand() const
{
    return m_running && m_controlContext && !m_controlToken.isEmpty() && !m_gripperStale
        && !m_commandReply && !m_armModePending && !gripperUncertain()
        && m_gripper.value(QStringLiteral("control_available")).toBool()
        && m_gripper.value(QStringLiteral("connected")).toBool()
        && m_gripper.value(QStringLiteral("ready")).toBool()
        && m_gripper.value(QStringLiteral("feedback_fresh")).toBool();
}

QString HandoverClient::toggleGripper()
{
    if (gripperCommandPending())
        return tr("夹爪命令发送中");
    if (gripperUncertain())
        return tr("请在夹爪面板复核上次命令");
    const auto status = QJsonObject::fromVariantMap(m_gripper);
    const auto target = status.value(QStringLiteral("target"));
    if (!gripperCanCommand() || !validOpening(target) || !validOpening(status.value(QStringLiteral("measured"))))
        return tr("夹爪未就绪或开度反馈不可用");

    // A grasped object can keep the jaws apart even with a fully closed target.
    const bool open = target.toDouble() < 0.5;
    commandGripper(open ? QStringLiteral("open") : QStringLiteral("close"));
    return gripperCommandPending() ? (open ? tr("正在发送打开夹爪命令") : tr("正在发送关闭夹爪命令"))
                                   : m_gripperCommandError;
}

void HandoverClient::commandGripper(const QString &action)
{
    if (!gripperCanCommand() || (action != QLatin1String("open") && action != QLatin1String("close")))
        return;
    if (!setLocalUncertain(true)) {
        m_gripperCommandError = tr("无法记录夹爪命令状态");
        emit dataChanged();
        return;
    }
    sendGripperRequest(false, action);
}

void HandoverClient::recheckGripper()
{
    if (!m_running || !m_controlContext || m_controlToken.isEmpty() || m_gripperStale || m_commandReply
        || !gripperUncertain() || !m_gripper.value(QStringLiteral("control_available")).toBool())
        return;
    sendGripperRequest(true);
}

void HandoverClient::sendGripperRequest(bool recheck, const QString &action)
{
    QNetworkRequest request(endpoint(recheck ? QStringLiteral("/api/gripper/recheck") : QStringLiteral("/api/gripper")));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Authorization", QByteArray("Bearer ") + m_controlToken.toUtf8());
    request.setTransferTimeout(7500);
    const QJsonObject body = recheck ? QJsonObject{{QStringLiteral("confirm"), true}}
                                     : QJsonObject{{QStringLiteral("action"), action}};
    auto *reply = postAction(m_network, request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    m_commandReply = reply;
    m_gripperCommandError.clear();
    emit dataChanged();
    reply->setReadBufferSize(MaxResponseBytes + 1);
    connect(reply, &QNetworkReply::readyRead, this, [reply] { if (reply->bytesAvailable() > MaxResponseBytes) reply->abort(); });
    QTimer::singleShot(7500, reply, [reply] { if (reply->isRunning()) reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply, recheck, action] {
        if (m_commandReply != reply) { reply->deleteLater(); return; }
        m_commandReply = nullptr;
        const QByteArray bytes = reply->isOpen() ? reply->readAll() : QByteArray();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        QJsonParseError parse;
        const auto doc = QJsonDocument::fromJson(bytes, &parse);
        const auto result = doc.object();
        const auto snapshot = result.value(QStringLiteral("status")).toObject();
        const bool checked = recheck && result.value(QStringLiteral("checked")).toBool()
            && snapshot.value(QStringLiteral("connected")).toBool() && snapshot.value(QStringLiteral("ready")).toBool()
            && snapshot.value(QStringLiteral("feedback_fresh")).toBool()
            && validOpening(snapshot.value(QStringLiteral("target"))) && validOpening(snapshot.value(QStringLiteral("measured")));
        const bool accepted = !recheck && result.value(QStringLiteral("accepted")).toBool()
            && result.value(QStringLiteral("target")).isDouble()
            && result.value(QStringLiteral("target")).toDouble() == (action == QLatin1String("open") ? 1.0 : 0.0);
        const bool ok = reply->error() == QNetworkReply::NoError && code == 200 && bytes.size() <= MaxResponseBytes
            && parse.error == QJsonParseError::NoError && doc.isObject()
            && result.value(QStringLiteral("ok")).toBool() && (accepted || checked);
        const bool rejected = !recheck && parse.error == QJsonParseError::NoError
            && result.value(QStringLiteral("execution")).toString() == QLatin1String("rejected");
        reply->deleteLater();
        if ((ok || rejected) && !setLocalUncertain(false)) {
            m_gripperCommandError = tr("无法保存夹爪状态，请复核");
        } else if (ok) {
            m_gripperCommandError.clear();
        } else if (rejected) {
            m_gripperCommandError = tr("夹爪命令未执行");
        } else {
            m_gripperCommandError = recheck ? tr("复核失败，请检查连接和反馈") : tr("夹爪命令结果未知，请检查后复核");
        }
        cancel(m_gripperReply);
        m_gripper.clear(); m_gripperStale = true; m_gripperAge.invalidate();
        if (m_running) this->request(true);
        emit dataChanged();
    });
}

void HandoverClient::selectView(const QString &view)
{
    if (view != QLatin1String("overview") && view != QLatin1String("stitch")
            && view != QLatin1String("left") && view != QLatin1String("right"))
        return;
    selectVisionSetting(QStringLiteral("view"), view);
}

void HandoverClient::selectModel(const QString &model)
{
    if (model != QLatin1String("efficienttam") && model != QLatin1String("mobile-sam")
        && model != QLatin1String("sam-vit-b"))
        return;
    selectVisionSetting(QStringLiteral("segmenter"), model);
}

void HandoverClient::setDetectWhenOpen(bool enabled)
{
    if (m_status.value(QStringLiteral("detect_when_open")).metaType().id() != QMetaType::Bool)
        return;
    selectVisionSetting(QStringLiteral("detect_when_open"), enabled);
}

void HandoverClient::setAutoReleaseEnabled(bool enabled)
{
    if (m_status.value(QStringLiteral("auto_release_enabled")).metaType().id() != QMetaType::Bool)
        return;
    selectVisionSetting(QStringLiteral("auto_release_enabled"), enabled);
}

void HandoverClient::setVisionOverlay(const QString &key, bool enabled)
{
    if (m_status.value(QStringLiteral("overlay_display_version")).toInt() != 1
        || (key != QLatin1String("show_edges") && key != QLatin1String("show_hands")
            && key != QLatin1String("show_masks"))
        || m_status.value(key).metaType().id() != QMetaType::Bool)
        return;
    selectVisionSetting(key, enabled);
}

void HandoverClient::setCameraSettings(const QVariantMap &settings)
{
    const auto groups = m_status.value(QStringLiteral("camera_settings")).toMap().value(QStringLiteral("groups")).toMap();
    if (m_status.value(QStringLiteral("state")).toString() == QStringLiteral("running")
        && groups.contains(settings.value(QStringLiteral("group")).toString()))
        selectVisionSetting(QStringLiteral("camera"), settings);
}

void HandoverClient::setPreviewFrameRate(int fps)
{
    if (fps != 2 && fps != 5 && fps != 10) return;
    bool supported = false;
    for (const auto &entry : m_status.value(QStringLiteral("preview_fps_options")).toList())
        supported = supported || entry.toInt() == fps;
    if (!supported) return;
    selectVisionSetting(QStringLiteral("preview_fps"), fps);
}

void HandoverClient::selectVisionSetting(const QString &key, const QVariant &value)
{
    if (!m_running || !m_connected || m_stale || m_viewReply)
        return;
    QNetworkRequest request(endpoint(QStringLiteral("/api/vision")));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    const bool releaseSetting = key == QStringLiteral("auto_release_enabled");
    if (releaseSetting)
        request.setRawHeader("Authorization", QByteArray("Bearer ") + m_controlToken.toUtf8());
    const bool camera = key == QStringLiteral("camera");
    const int timeout = (camera || releaseSetting) ? 5500 : RequestTimeoutMs;
    request.setTransferTimeout(timeout);
    auto *reply = m_network.post(request, QJsonDocument(QJsonObject{{key, QJsonValue::fromVariant(value)}}).toJson(QJsonDocument::Compact));
    m_viewReply = reply;
    m_viewError.clear();
    emit dataChanged();
    QTimer::singleShot(timeout, reply, [reply] { if (reply->isRunning()) reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply, camera, releaseSetting] {
        if (m_viewReply != reply) { reply->deleteLater(); return; }
        m_viewReply = nullptr;
        const bool ok = reply->error() == QNetworkReply::NoError
            && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200;
        const auto response = QJsonDocument::fromJson(reply->isOpen() ? reply->read(4096) : QByteArray()).object();
        m_viewError = ok ? QString() : camera
            ? response.value(QStringLiteral("error")).toString(tr("相机设置未确认，请查看双机回读"))
            : releaseSetting ? tr("自动松爪设置未确认，请查看狗端开关状态") : tr("切换失败");
        reply->deleteLater();
        if (ok || releaseSetting) { cancel(m_statusReply); poll(); }
        emit dataChanged();
    });
}

void HandoverClient::poll()
{
    if (!m_running)
        return;
    const QUrl statusUrl = endpoint(QStringLiteral("/api/status"));
    if (statusUrl.isEmpty() || !statusUrl.isValid()) {
        m_error = tr("未配置交接服务地址");
        emit dataChanged();
        return;
    }
    if (!m_statusReply)
        request(false);
    if (!m_gripperReply)
        request(true);
    if (!m_armStartupReply)
        requestArmStartup();
    if (!m_armActionsReply)
        requestArmActions();
}

bool HandoverClient::collisionCanToggle() const
{
    const auto checks = m_armActions.value(QStringLiteral("motion_checks")).toMap();
    return m_running && m_controlContext && !m_controlToken.isEmpty() && !m_armActionsStale
        && !m_collisionReply && m_armActions.value(QStringLiteral("connected")).toBool()
        && m_armActions.value(QStringLiteral("control_available")).toBool()
        && checks.value(QStringLiteral("enabled")).metaType().id() == QMetaType::Bool;
}

void HandoverClient::setCollisionEnabled(bool enabled)
{
    if (!collisionCanToggle()) return;
    QNetworkRequest request(endpoint(QStringLiteral("/api/arm-collision")));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Authorization", QByteArray("Bearer ") + m_controlToken.toUtf8());
    request.setTransferTimeout(RequestTimeoutMs);
    auto *reply = postAction(m_network, request, QJsonDocument(QJsonObject{{QStringLiteral("enabled"), enabled}}).toJson(QJsonDocument::Compact));
    m_collisionReply = reply;
    m_collisionMessage.clear();
    reply->setReadBufferSize(MaxResponseBytes + 1);
    connect(reply, &QNetworkReply::readyRead, this, [reply] { if (reply->bytesAvailable() > MaxResponseBytes) reply->abort(); });
    QTimer::singleShot(RequestTimeoutMs, reply, [reply] { if (reply->isRunning()) reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply, enabled] {
        if (m_collisionReply != reply) { reply->deleteLater(); return; }
        m_collisionReply = nullptr;
        const auto bytes = reply->isOpen() ? reply->readAll() : QByteArray();
        QJsonParseError error;
        const auto obj = QJsonDocument::fromJson(bytes, &error).object();
        const bool ok = reply->error() == QNetworkReply::NoError
            && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200
            && bytes.size() <= MaxResponseBytes && error.error == QJsonParseError::NoError
            && obj.value(QStringLiteral("ok")) == QJsonValue(true)
            && obj.value(QStringLiteral("accepted")) == QJsonValue(true)
            && obj.value(QStringLiteral("enabled")) == QJsonValue(enabled);
        m_collisionMessage = ok ? (enabled ? tr("碰撞观察已开启") : tr("碰撞观察已关闭"))
                                : tr("切换未确认，请查看碰撞状态");
        reply->deleteLater();
        cancel(m_armActionsReply);
        m_armActionsStale = true;
        if (m_running) requestArmActions();
        emit dataChanged();
    });
    emit dataChanged();
}

void HandoverClient::endArmJog()
{
    if (!m_jogActive) return;
    m_jogActive = false;
    m_jogLimited = false;
    m_jogTicket.clear();
    cancel(m_jogReply);
    if (!m_armSession.isEmpty()) {
        QNetworkRequest req(endpoint(QStringLiteral("/api/arm-control")));
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        req.setRawHeader("Authorization", QByteArray("Bearer ") + m_controlToken.toUtf8());
        QJsonObject body{{"op","jog_end"},{"session",m_armSession},{"sequence",++m_armSequence}};
        auto *reply = postAction(m_network, req, QJsonDocument(body).toJson(QJsonDocument::Compact));
        connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
        QTimer::singleShot(300, reply, [reply] { if (reply->isRunning()) reply->abort(); });
    }
    emit jogEnded(QString());
    emit dataChanged();
}

void HandoverClient::jogArm(bool attitude, int lx, int ly, int rx, int ry)
{
    if (m_jogReply) return;
    if (!armCanStop() || m_armActionsStale || !m_armActions.value("cartesian_jog").toBool()
            || m_armActions.value("gravity_mode") != QVariant(false)
            || m_armActions.value("control_state").toString() != QLatin1String("RUNNING")
            || (!m_jogActive && !armCanCommand())) {
        endArmJog();
        emit jogEnded(tr("摇杆需要已就绪的位置模式"));
        return;
    }
    const bool neutral = m_jogTicket.isEmpty() || m_jogAttitude != attitude;
    m_jogActive = true;
    const QString session = m_armSession;
    const qint64 sequence = ++m_armSequence;
    QJsonArray axes = neutral ? QJsonArray{0,0,0,0} : QJsonArray{lx,ly,rx,ry};
    QJsonObject body{{"op","jog"},{"session",session},{"sequence",sequence},{"ticket",m_jogTicket},
                     {"attitude",attitude},{"axes",axes}};
    QNetworkRequest req(endpoint(QStringLiteral("/api/arm-control")));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setRawHeader("Authorization", QByteArray("Bearer ") + m_controlToken.toUtf8());
    auto *reply = postAction(m_network, req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    m_jogReply = reply;
    reply->setReadBufferSize(2049);
    connect(reply, &QNetworkReply::readyRead, reply, [reply] { if (reply->bytesAvailable() > 2048) reply->abort(); });
    QTimer::singleShot(210, reply, [reply] { if (reply->isRunning()) reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply, session, sequence, attitude] {
        if (m_jogReply != reply) { reply->deleteLater(); return; }
        m_jogReply = nullptr;
        const auto obj = QJsonDocument::fromJson(reply->isOpen() ? reply->readAll() : QByteArray()).object();
        const bool ok = reply->error() == QNetworkReply::NoError
            && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200
            && obj.value("ok") == QJsonValue(true) && session == m_armSession
            && obj.value("session").toString() == session && obj.value("sequence").toInteger() == sequence
            && obj.value("ticket").toString().size() == 32;
        reply->deleteLater();
        if (ok) {
            m_jogTicket = obj.value("ticket").toString();
            m_jogAttitude = attitude;
            const bool limited = obj.value("limited") == QJsonValue(true);
            if (m_jogLimited != limited) {
                m_jogLimited = limited;
                emit dataChanged();
            }
        } else {
            endArmJog();
            emit jogEnded(obj.value("error").toString(tr("摇杆链路中断，已退出点动")));
        }
    });
}

bool HandoverClient::armCanStop() const
{
    return m_running && m_controlContext && !m_armSession.isEmpty() && !m_armStopping;
}

bool HandoverClient::armCanCommand() const
{
    return m_running && m_controlContext && !m_controlToken.isEmpty() && !m_armSession.isEmpty() && !m_armActionsStale
        && !m_armActionReply && !m_jogActive && m_armActions.value(QStringLiteral("control_available")).toBool()
        && m_armActions.value(QStringLiteral("connected")).toBool()
        && m_armActions.value(QStringLiteral("ready")).toBool()
        && !m_armActions.value(QStringLiteral("busy")).toBool();
}

void HandoverClient::requestArmActions()
{
    QElapsedTimer requestAge;
    requestAge.start();
    QNetworkRequest request(endpoint(QStringLiteral("/api/arm-actions")));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(RequestTimeoutMs);
    auto *reply = m_network.get(request);
    m_armActionsReply = reply;
    reply->setReadBufferSize(MaxResponseBytes + 1);
    connect(reply, &QNetworkReply::readyRead, this, [reply] { if (reply->bytesAvailable() > MaxResponseBytes) reply->abort(); });
    QTimer::singleShot(RequestTimeoutMs, reply, [reply] { if (reply->isRunning()) reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply, requestAge] {
        if (m_armActionsReply != reply) { reply->deleteLater(); return; }
        m_armActionsReply = nullptr;
        const auto bytes = reply->isOpen() ? reply->readAll() : QByteArray();
        QJsonParseError error;
        const auto doc = QJsonDocument::fromJson(bytes, &error);
        const auto obj = doc.object();
        bool schema = obj.value(QStringLiteral("connected")).isBool()
            && obj.value(QStringLiteral("ready")).isBool() && obj.value(QStringLiteral("busy")).isBool()
            && obj.value(QStringLiteral("actions")).isArray();
        if (obj.value(QStringLiteral("connected")).toBool()) {
            const auto cap = obj.value(QStringLiteral("max_move_speed_rad_s"));
            schema = schema && obj.value(QStringLiteral("gravity_mode")).isBool()
                && cap.isDouble() && std::isfinite(cap.toDouble()) && cap.toDouble() > 0;
            for (const auto &entry : obj.value(QStringLiteral("actions")).toArray()) {
                const auto action = entry.toObject();
                schema = schema && action.value(QStringLiteral("name")).isString()
                    && action.value(QStringLiteral("label")).isString()
                    && action.value(QStringLiteral("joints_deg")).toArray().size() == 6;
            }
        }
        const bool ok = reply->error() == QNetworkReply::NoError
            && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200
            && bytes.size() <= MaxResponseBytes && error.error == QJsonParseError::NoError
            && doc.isObject() && schema;
        reply->deleteLater();
        m_armActions = ok ? obj.toVariantMap() : QVariantMap();
        m_armActionsStale = !ok;
        if (ok) {
            m_armActionsRequestMs = requestAge.elapsed(); m_armActionsAge.start();
            if (!m_armActionReply && obj.value(QStringLiteral("connected")) == QJsonValue(true)
                && obj.value(QStringLiteral("gravity_mode")).isBool()) m_armModePending = false;
        }
        else m_armActionsAge.invalidate();
        updateArmControl();
        emit dataChanged();
    });
}

void HandoverClient::saveCurrentPose(const QString &input)
{
    const QString label = input.trimmed();
    if (label.isEmpty() || label.size() > 24 || !armCanCommand() || m_poseSaveReply || m_jogActive
        || !m_armActions.value("can_save_pose").toBool() || !m_armActions.value("feedback_fresh").toBool())
        return;
    const QString session = m_armSession;
    const QJsonObject body{{"op", "save_pose"}, {"session", session}, {"label", label}};
    QNetworkRequest request(endpoint(QStringLiteral("/api/arm-control")));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Authorization", QByteArray("Bearer ") + m_controlToken.toUtf8());
    request.setTransferTimeout(3500);
    auto *reply = postAction(m_network, request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    m_poseSaveReply = reply;
    m_poseSaveMessage.clear();
    reply->setReadBufferSize(MaxResponseBytes + 1);
    connect(reply, &QNetworkReply::readyRead, this, [reply] { if (reply->bytesAvailable() > MaxResponseBytes) reply->abort(); });
    QTimer::singleShot(3500, reply, [reply] { if (reply->isRunning()) reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply, label, session] {
        if (m_poseSaveReply != reply) { reply->deleteLater(); return; }
        m_poseSaveReply = nullptr;
        const auto bytes = reply->isOpen() ? reply->readAll() : QByteArray();
        const auto result = QJsonDocument::fromJson(bytes).object();
        const auto action = result.value("action").toObject();
        const bool ok = reply->error() == QNetworkReply::NoError && bytes.size() <= MaxResponseBytes
            && result.value("ok") == QJsonValue(true) && result.value("session").toString() == session
            && action.value("label").toString() == label && !action.value("name").toString().isEmpty()
            && action.value("joints_deg").toArray().size() == 6;
        if (ok) {
            m_poseSaveMessage = tr("已保存“%1”").arg(label);
            emit poseSaved(label);
        } else {
            m_poseSaveMessage = result.value("execution").toString() == QStringLiteral("rejected")
                ? tr("保存失败：%1").arg(result.value("error").toString())
                : tr("保存结果未确认，请查看动作列表");
        }
        reply->deleteLater();
        cancel(m_armActionsReply);
        if (m_running) requestArmActions();
        emit dataChanged();
    });
    emit dataChanged();
}

void HandoverClient::commandArmAction(const QString &name, bool enabled, double speed)
{
    const bool stopping = name == QLatin1String("stop");
    if (stopping ? !armCanStop() : !armCanCommand()) return;
    if (stopping) { endArmJog(); cancel(m_armActionReply); }
    bool known = stopping || name == QLatin1String("gravity");
    for (const auto &entry : m_armActions.value(QStringLiteral("actions")).toList()) {
        const auto pose = entry.toMap();
        if (pose.value(QStringLiteral("name")).toString() != name) continue;
        if (name == QLatin1String("zero")) {
            const auto joints = QJsonArray::fromVariantList(pose.value(QStringLiteral("joints_deg")).toList());
            if (joints.size() != 6) return;
            for (const auto joint : joints)
                if (!joint.isDouble() || joint.toDouble() != 0.0) return;
        }
        known = true;
    }
    if (!known) return;
    // Named poses must not implicitly exit gravity mode.
    if (!stopping && name != QLatin1String("gravity")
        && m_armActions.value(QStringLiteral("gravity_mode")) != QVariant(false)) return;
    const bool namedPose = !stopping && name != QLatin1String("gravity");
    if (namedPose && speed != 0.0) {
        if (!std::isfinite(speed) || speed <= 0.0 || speed > m_armActions.value(QStringLiteral("max_move_speed_rad_s")).toDouble()) return;
        bool supported = false;
        for (const auto &entry : m_armActions.value(QStringLiteral("speed_options_rad_s")).toList())
            supported |= entry.toDouble() == speed;
        if (!supported) return;
    }
    const QString session = m_armSession;
    const qint64 sequence = ++m_armSequence;
    QJsonObject body{{QStringLiteral("name"), name}, {"session", session}, {"sequence", sequence}};
    if (name == QLatin1String("gravity")) body.insert(QStringLiteral("enabled"), enabled);
    if (namedPose && speed != 0.0) body.insert(QStringLiteral("speed"), speed);
    QNetworkRequest request(endpoint(QStringLiteral("/api/arm-actions")));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Authorization", QByteArray("Bearer ") + m_controlToken.toUtf8());
    const int timeoutMs = stopping ? 3500 : 310000;
    request.setTransferTimeout(timeoutMs);
    auto *reply = postAction(m_network, request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    m_armActionReply = reply;
    if (name == QLatin1String("gravity")) m_armModePending = true;
    m_armStopping = stopping;
    m_armActionMessage.clear();
    emit dataChanged();
    reply->setReadBufferSize(MaxResponseBytes + 1);
    connect(reply, &QNetworkReply::readyRead, this, [reply] { if (reply->bytesAvailable() > MaxResponseBytes) reply->abort(); });
    QTimer::singleShot(timeoutMs, reply, [reply] { if (reply->isRunning()) reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply, name, enabled, stopping, session, sequence] {
        if (m_armActionReply != reply) { reply->deleteLater(); return; }
        m_armActionReply = nullptr;
        m_armStopping = false;
        const auto bytes = reply->isOpen() ? reply->readAll() : QByteArray();
        QJsonParseError error;
        const auto result = QJsonDocument::fromJson(bytes, &error).object();
        const bool detail = stopping ? result.value("holding") == QJsonValue(true)
            : name == QLatin1String("gravity")
            ? result.value(QStringLiteral("gravity_mode")) == QJsonValue(enabled)
            : result.value(QStringLiteral("command_submission_complete")) == QJsonValue(true);
        const bool ok = reply->error() == QNetworkReply::NoError
            && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200
            && bytes.size() <= MaxResponseBytes && error.error == QJsonParseError::NoError
            && result.value(QStringLiteral("ok")) == QJsonValue(true)
            && result.value(QStringLiteral("accepted")) == QJsonValue(true)
            && result.value(QStringLiteral("name")).toString() == name && detail
            && result.value("session").toString() == session && result.value("sequence").toInteger() == sequence;
        const bool rejected = bytes.size() <= MaxResponseBytes && error.error == QJsonParseError::NoError
            && result.value(QStringLiteral("execution")).toString() == QLatin1String("rejected");
        m_armActionMessage = ok ? (stopping ? tr("已进入位置保持") : name == QLatin1String("gravity") ? tr("模式已切换") : tr("轨迹指令已提交"))
            : rejected ? tr("动作未执行：%1").arg(result.value(QStringLiteral("error")).toString())
                       : tr("动作结果未确认，请查看机械臂状态");
        if (stopping)
            emit armStopResult(m_armActionMessage);
        reply->deleteLater();
        if (!ok && !rejected) retireArmControl();
        cancel(m_armActionsReply);
        m_armActionsStale = true;
        if (m_running) requestArmActions();
        emit dataChanged();
    });
}

void HandoverClient::requestArmStartup()
{
    QNetworkRequest request(endpoint(QStringLiteral("/api/arm-startup")));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(RequestTimeoutMs);
    auto *reply = m_network.get(request);
    m_armStartupReply = reply;
    reply->setReadBufferSize(MaxResponseBytes + 1);
    connect(reply, &QNetworkReply::readyRead, this, [reply] { if (reply->bytesAvailable() > MaxResponseBytes) reply->abort(); });
    QTimer::singleShot(RequestTimeoutMs, reply, [reply] { if (reply->isRunning()) reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (m_armStartupReply != reply) { reply->deleteLater(); return; }
        m_armStartupReply = nullptr;
        const auto data = reply->readAll();
        QJsonParseError error;
        const auto doc = QJsonDocument::fromJson(data, &error);
        const auto obj = doc.object();
        const auto state = obj.value(QStringLiteral("service_state")).toString();
        const bool validState = state == QLatin1String("inactive") || state == QLatin1String("activating")
            || state == QLatin1String("active") || state == QLatin1String("deactivating") || state == QLatin1String("failed");
        const bool ok = reply->error() == QNetworkReply::NoError && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200
            && data.size() <= MaxResponseBytes && error.error == QJsonParseError::NoError && doc.isObject()
            && obj.value(QStringLiteral("ok")) == QJsonValue(true) && obj.value(QStringLiteral("adapter_count")).isDouble()
            && obj.value(QStringLiteral("can_start")).isBool() && validState;
        reply->deleteLater();
        if (ok && state == QLatin1String("inactive")
            && m_armStartup.value(QStringLiteral("service_state")).toString() == QLatin1String("failed"))
            m_armStartError.clear();
        m_armStartup = ok ? obj.toVariantMap() : QVariantMap();
        m_armStartupStale = !ok;
        if (ok) m_armStartupAge.start(); else m_armStartupAge.invalidate();
        emit dataChanged();
    });
}

void HandoverClient::startArm()
{
    sendArmStart(false);
}

void HandoverClient::restartArm()
{
    sendArmStart(true);
}

void HandoverClient::sendArmStart(bool restart)
{
    if (!m_running || !m_controlContext || m_controlToken.isEmpty() || m_armStartupStale || m_armStartReply
        || m_armStartup.value(QStringLiteral("adapter_count")).toInt() != 1
        || (restart ? m_armStartup.value(QStringLiteral("service_state")).toString() != QLatin1String("active")
                    : (!m_armStartup.value(QStringLiteral("can_start")).toBool()
                       || m_armStartup.value(QStringLiteral("service_state")).toString() != QLatin1String("inactive")))) return;
    m_armStartupStale = true;
    cancel(m_armStartupReply);
    QNetworkRequest request(endpoint(restart ? QStringLiteral("/api/arm-restart") : QStringLiteral("/api/arm-startup")));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Authorization", QByteArray("Bearer ") + m_controlToken.toUtf8());
    const int timeoutMs = restart ? 40000 : 7500;
    request.setTransferTimeout(timeoutMs);
    auto *reply = postAction(m_network, request, QByteArrayLiteral("{\"confirm\":true}"));
    m_armStartReply = reply;
    m_armStartError.clear();
    reply->setReadBufferSize(MaxResponseBytes + 1);
    connect(reply, &QNetworkReply::readyRead, this, [reply] { if (reply->bytesAvailable() > MaxResponseBytes) reply->abort(); });
    QTimer::singleShot(timeoutMs, reply, [reply] { if (reply->isRunning()) reply->abort(); });
    emit dataChanged();
    connect(reply, &QNetworkReply::finished, this, [this, reply, restart] {
        if (m_armStartReply != reply) { reply->deleteLater(); return; }
        m_armStartReply = nullptr;
        const auto data = reply->readAll();
        QJsonParseError error;
        const auto obj = QJsonDocument::fromJson(data, &error).object();
        const bool accepted = reply->error() == QNetworkReply::NoError && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200
            && error.error == QJsonParseError::NoError && obj.value(QStringLiteral("accepted")) == QJsonValue(true);
        const QString detail = obj.value(QStringLiteral("error")).toString();
        m_armStartError = accepted ? tr("启动请求已发送，等待机械臂就绪")
            : !detail.isEmpty() ? detail
            : restart ? tr("重启未确认，请检查机械臂服务状态") : tr("启动未确认，请检查机械臂服务状态");
        reply->deleteLater();
        cancel(m_armStartupReply);
        m_armStartupStale = true;
        if (m_running) requestArmStartup();
        emit dataChanged();
    });
}

void HandoverClient::request(bool gripper)
{
    QNetworkRequest request(endpoint(gripper ? QStringLiteral("/api/gripper") : QStringLiteral("/api/status")));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setHeader(QNetworkRequest::KnownHeaders::ContentTypeHeader, QStringLiteral("application/json"));
    request.setTransferTimeout(RequestTimeoutMs);
    auto *reply = m_network.get(request);
    reply->setReadBufferSize(MaxResponseBytes + 1);
    (gripper ? m_gripperReply : m_statusReply) = reply;
    connect(reply, &QNetworkReply::readyRead, this, [reply] {
        if (reply->bytesAvailable() > MaxResponseBytes)
            reply->abort();
    });
    // An absolute deadline also bounds a server that trickles bytes indefinitely.
    QTimer::singleShot(RequestTimeoutMs, reply, [reply] { if (reply->isRunning()) reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply, gripper] { finish(reply, gripper); });
}

void HandoverClient::finish(QNetworkReply *reply, bool gripper)
{
    auto &current = gripper ? m_gripperReply : m_statusReply;
    if (current != reply) {
        reply->deleteLater();
        return;
    }
    current = nullptr;
    const QByteArray bytes = reply->isOpen() ? reply->readAll() : QByteArray();
    const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    QJsonParseError parseError;
    const auto document = QJsonDocument::fromJson(bytes, &parseError);
    const auto obj = document.object();
    const bool schemaOk = gripper
        ? obj.value(QStringLiteral("connected")).isBool() && obj.value(QStringLiteral("ready")).isBool()
            && (!obj.contains(QStringLiteral("feedback_fresh"))
                || obj.value(QStringLiteral("feedback_fresh")).isBool())
            && (!obj.contains(QStringLiteral("control_available")) || obj.value(QStringLiteral("control_available")).isBool())
            && (!obj.contains(QStringLiteral("control_uncertain")) || obj.value(QStringLiteral("control_uncertain")).isBool())
        : obj.value(QStringLiteral("state")).isString()
            && obj.value(QStringLiteral("frames")).isDouble()
            && obj.value(QStringLiteral("fps")).isDouble()
            && obj.value(QStringLiteral("pair_ready")).isBool()
            && obj.value(QStringLiteral("hand_state")).isString();
    const bool ok = reply->error() == QNetworkReply::NoError && code == 200
        && bytes.size() <= MaxResponseBytes && parseError.error == QJsonParseError::NoError
        && document.isObject() && schemaOk;
    reply->deleteLater();
    if (gripper) {
        m_gripper = ok ? obj.toVariantMap() : QVariantMap();
        m_gripperStale = !ok;
        if (ok) m_gripperAge.start(); else m_gripperAge.invalidate();
    } else {
        m_status = ok ? obj.toVariantMap() : QVariantMap();
        m_connected = ok;
        m_stale = !ok;
        m_error = ok ? QString() : tr("交接状态不可用");
        if (ok) m_statusAge.start(); else m_statusAge.invalidate();
    }
    emit dataChanged();
}

void HandoverClient::expire()
{
    bool changed = false;
    if (!m_armActionsStale && m_armActionsAge.isValid() && m_armActionsAge.elapsed() > StaleAfterMs) {
        m_armActions.clear(); m_armActionsStale = true; changed = true;
    }
    if (!m_stale && m_statusAge.isValid() && m_statusAge.elapsed() > StaleAfterMs) {
        m_status.clear(); m_connected = false; m_stale = true;
        m_error = tr("交接状态已过期"); changed = true;
    }
    if (!m_gripperStale && m_gripperAge.isValid() && m_gripperAge.elapsed() > StaleAfterMs) {
        m_gripper.clear(); m_gripperStale = true; changed = true;
    }
    if (!m_armStartupStale && m_armStartupAge.isValid() && m_armStartupAge.elapsed() > StaleAfterMs) {
        m_armStartup.clear(); m_armStartupStale = true; changed = true;
    }
    if (changed)
        emit dataChanged();
}
