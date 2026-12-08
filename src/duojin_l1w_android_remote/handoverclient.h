#pragma once

#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class QNetworkReply;

// Preview and view selection, independent of the robot-control connection.
class HandoverClient : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString host READ host WRITE setHost NOTIFY endpointChanged)
    Q_PROPERTY(int port READ port WRITE setPort NOTIFY endpointChanged)
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY dataChanged)
    Q_PROPERTY(bool stale READ stale NOTIFY dataChanged)
    Q_PROPERTY(bool gripperStale READ gripperStale NOTIFY dataChanged)
    Q_PROPERTY(QVariantMap status READ status NOTIFY dataChanged)
    Q_PROPERTY(QVariantMap gripper READ gripper NOTIFY dataChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY dataChanged)
    Q_PROPERTY(QUrl videoUrl READ videoUrl NOTIFY endpointChanged)
    Q_PROPERTY(QString viewError READ viewError NOTIFY dataChanged)
    Q_PROPERTY(bool viewPending READ viewPending NOTIFY dataChanged)
    Q_PROPERTY(QString controlToken READ controlToken WRITE setControlToken NOTIFY controlChanged)
    Q_PROPERTY(bool controlContext READ controlContext WRITE setControlContext NOTIFY controlChanged)
    Q_PROPERTY(bool gripperCanCommand READ gripperCanCommand NOTIFY dataChanged)
    Q_PROPERTY(bool gripperCommandPending READ gripperCommandPending NOTIFY dataChanged)
    Q_PROPERTY(bool gripperUncertain READ gripperUncertain NOTIFY dataChanged)
    Q_PROPERTY(QString gripperCommandError READ gripperCommandError NOTIFY dataChanged)
    Q_PROPERTY(QVariantMap armStartup READ armStartup NOTIFY dataChanged)
    Q_PROPERTY(bool armStartupStale READ armStartupStale NOTIFY dataChanged)
    Q_PROPERTY(bool armStartPending READ armStartPending NOTIFY dataChanged)
    Q_PROPERTY(QString armStartError READ armStartError NOTIFY dataChanged)
    Q_PROPERTY(QVariantMap armActions READ armActions NOTIFY dataChanged)
    Q_PROPERTY(bool armActionsStale READ armActionsStale NOTIFY dataChanged)
    Q_PROPERTY(qint64 armActionsAgeMs READ armActionsAgeMs NOTIFY dataChanged)
    Q_PROPERTY(bool armCanCommand READ armCanCommand NOTIFY dataChanged)
    Q_PROPERTY(bool armActionPending READ armActionPending NOTIFY dataChanged)
    Q_PROPERTY(bool poseSavePending READ poseSavePending NOTIFY dataChanged)
    Q_PROPERTY(QString poseSaveMessage READ poseSaveMessage NOTIFY dataChanged)
    Q_PROPERTY(bool armModePending READ armModePending NOTIFY dataChanged)
    Q_PROPERTY(QString armActionMessage READ armActionMessage NOTIFY dataChanged)
    Q_PROPERTY(bool jogLimited READ jogLimited NOTIFY dataChanged)
    Q_PROPERTY(bool armCanStop READ armCanStop NOTIFY dataChanged)
    Q_PROPERTY(bool collisionCanToggle READ collisionCanToggle NOTIFY dataChanged)
    Q_PROPERTY(bool collisionPending READ collisionPending NOTIFY dataChanged)
    Q_PROPERTY(QString collisionMessage READ collisionMessage NOTIFY dataChanged)

public:
    explicit HandoverClient(QObject *parent = nullptr);
    ~HandoverClient() override;
    QString host() const { return m_host; }
    int port() const { return m_port; }
    bool running() const { return m_running; }
    bool connected() const { return m_connected; }
    bool stale() const { return m_stale; }
    bool gripperStale() const { return m_gripperStale; }
    QVariantMap status() const { return m_status; }
    QVariantMap gripper() const { return m_gripper; }
    QString errorString() const { return m_error; }
    QUrl videoUrl() const;
    QString viewError() const { return m_viewError; }
    bool viewPending() const { return !m_viewReply.isNull(); }
    Q_INVOKABLE void selectView(const QString &view);
    Q_INVOKABLE void selectModel(const QString &model);
    Q_INVOKABLE void setDetectWhenOpen(bool enabled);
    Q_INVOKABLE void setAutoReleaseEnabled(bool enabled);
    Q_INVOKABLE void setVisionOverlay(const QString &key, bool enabled);
    Q_INVOKABLE void setCameraSettings(const QVariantMap &settings);
    Q_INVOKABLE void setPreviewFrameRate(int fps);
    QString controlToken() const { return m_controlToken; }
    bool controlContext() const { return m_controlContext; }
    void setControlToken(const QString &token);
    void setControlContext(bool allowed);
    bool gripperCanCommand() const;
    bool gripperCommandPending() const { return !m_commandReply.isNull(); }
    bool gripperUncertain() const;
    QString gripperCommandError() const { return m_gripperCommandError; }
    Q_INVOKABLE void commandGripper(const QString &action);
    Q_INVOKABLE QString toggleGripper();
    Q_INVOKABLE void recheckGripper();
    QVariantMap armStartup() const { return m_armStartup; }
    bool armStartupStale() const { return m_armStartupStale; }
    bool armStartPending() const { return !m_armStartReply.isNull(); }
    QString armStartError() const { return m_armStartError; }
    Q_INVOKABLE void startArm();
    Q_INVOKABLE void restartArm();
    QVariantMap armActions() const { return m_armActions; }
    bool armActionsStale() const { return m_armActionsStale; }
    qint64 armActionsAgeMs() const { return m_armActionsAge.isValid() ? m_armActionsAge.elapsed() + m_armActionsRequestMs : -1; }
    bool armCanCommand() const;
    bool armActionPending() const { return !m_armActionReply.isNull(); }
    bool poseSavePending() const { return !m_poseSaveReply.isNull(); }
    QString poseSaveMessage() const { return m_poseSaveMessage; }
    Q_INVOKABLE void saveCurrentPose(const QString &label);
    bool armModePending() const { return m_armModePending; }
    QString armActionMessage() const { return m_armActionMessage; }
    Q_INVOKABLE void commandArmAction(const QString &name, bool enabled = false, double speed = 0.0);
    Q_INVOKABLE void jogArm(bool attitude, int lx, int ly, int rx, int ry);
    Q_INVOKABLE void endArmJog();
    bool jogLimited() const { return m_jogLimited; }
    bool armCanStop() const;
    bool collisionCanToggle() const;
    bool collisionPending() const { return !m_collisionReply.isNull(); }
    QString collisionMessage() const { return m_collisionMessage; }
    Q_INVOKABLE void setCollisionEnabled(bool enabled);
    Q_INVOKABLE void stopArm() { commandArmAction(QStringLiteral("stop")); }
    void setHost(const QString &host);
    void setPort(int port);
    void setRunning(bool running);

signals:
    void poseSaved(const QString &label);
    void jogEnded(const QString &reason);
    void armStopResult(const QString &message);
    void endpointChanged();
    void runningChanged();
    void dataChanged();
    void controlChanged();

private:
    QUrl endpoint(const QString &path) const;
    void selectVisionSetting(const QString &key, const QVariant &value);
    void sendGripperRequest(bool recheck, const QString &action = {});
    QString gripperUncertaintyKey() const;
    bool setLocalUncertain(bool uncertain);
    void reset();
    void poll();
    void requestArmStartup();
    void sendArmStart(bool restart);
    void requestArmActions();
    void updateArmControl();
    void retireArmControl();
    void request(bool gripper);
    void finish(QNetworkReply *reply, bool gripper);
    void expire();
    void cancel(QPointer<QNetworkReply> &reply);

    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_statusReply;
    QPointer<QNetworkReply> m_gripperReply;
    QPointer<QNetworkReply> m_viewReply;
    QPointer<QNetworkReply> m_commandReply;
    QPointer<QNetworkReply> m_armStartupReply;
    QPointer<QNetworkReply> m_armStartReply;
    QPointer<QNetworkReply> m_armActionsReply;
    QPointer<QNetworkReply> m_armActionReply;
    QPointer<QNetworkReply> m_poseSaveReply;
    QString m_poseSaveMessage;
    QPointer<QNetworkReply> m_collisionReply;
    QPointer<QNetworkReply> m_armControlReply;
    QTimer m_armControlTimer;
    QElapsedTimer m_armControlAge;
    QString m_armSession;
    QString m_armNonce;
    QString m_jogTicket;
    QPointer<QNetworkReply> m_jogReply;
    bool m_jogActive = false;
    bool m_jogLimited = false;
    bool m_jogAttitude = false;
    qint64 m_armSequence = 0;
    bool m_armStopping = false;
    bool m_armModePending = false;
    QTimer m_pollTimer;
    QTimer m_ageTimer;
    QElapsedTimer m_statusAge;
    QElapsedTimer m_gripperAge;
    QElapsedTimer m_armStartupAge;
    QElapsedTimer m_armActionsAge;
    qint64 m_armActionsRequestMs = 0;
    QString m_host;
    int m_port = 8765;
    bool m_running = false;
    bool m_connected = false;
    bool m_stale = true;
    bool m_gripperStale = true;
    QVariantMap m_status;
    QVariantMap m_gripper;
    QVariantMap m_armStartup;
    QVariantMap m_armActions;
    QString m_error;
    QString m_viewError;
    QString m_controlToken;
    QString m_gripperCommandError;
    QString m_armStartError;
    QString m_armActionMessage;
    QString m_collisionMessage;
    bool m_controlContext = false;
    bool m_localUncertain = false;
    bool m_armStartupStale = true;
    bool m_armActionsStale = true;
};
