#include "handoverclient.h"

#include <QHostAddress>
#include <QSettings>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QJSEngine>
#include <QQmlEngine>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>

class HttpFixture : public QTcpServer
{
public:
    QByteArray status = R"({"state":"running","frames":3,"fps":15,"pair_ready":true,"hand_state":"running"})";
    QByteArray gripper = R"({"connected":true,"ready":true,"feedback_fresh":true,"measured":0.5,"target":0.5,"control_available":true,"control_uncertain":false})";
    QByteArray startup = R"({"ok":true,"adapter_count":1,"service_state":"inactive","can_start":true})";
    QByteArray arm = R"({"connected":true,"ready":true,"busy":false,"control_available":true,"handheld_protocol":1,"gravity_mode":false,"max_move_speed_rad_s":0.3,"actions":[{"name":"home","label":"Home","joints_deg":[0,60,-60,0,0,0]}]})";
    bool dropArmCommand = false;
    QJsonObject savedPoseRequest;
    QList<QJsonObject> jogPackets;
    bool stallJog = false;
    bool dropArmControl = false;
    int dropHeartbeats = 0;
    int droppedHeartbeats = 0;
    bool stallArmCommand = false;
    QString armSession;
    int sessionCount = 0;
    int nonce = 0;
    QList<QJsonObject> armCommands;
    bool stallArmStatus = false;
    bool stallGripper = false;
    bool dropCommand = false;
    QByteArray lastCommand;
    QJsonObject lastVision;
    bool autoReleaseAuthenticated = false;
    QList<QByteArray> requests;

    HttpFixture() {
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (auto *socket = nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                    if (socket->property("handled").toBool()) return;
                    QByteArray data = socket->property("buffer").toByteArray() + socket->readAll();
                    const qsizetype end = data.indexOf("\r\n\r\n");
                    if (end < 0) { socket->setProperty("buffer", data); return; }
                    int length = 0;
                    for (const auto &line : data.left(end).split('\n'))
                        if (line.toLower().startsWith("content-length:")) length = line.mid(15).trimmed().toInt();
                    if (data.size() < end + 4 + length) { socket->setProperty("buffer", data); return; }
                    socket->setProperty("handled", true);
                    requests.append(data.left(data.indexOf("\r\n")));
                    const bool grip = data.startsWith("GET /api/gripper ");
                    if (grip && stallGripper) return;
                    const bool command = data.startsWith("POST /api/gripper ");
                    const bool recheck = data.startsWith("POST /api/gripper/recheck ");
                    const bool start = data.startsWith("POST /api/arm-startup ");
                    const bool restart = data.startsWith("POST /api/arm-restart ");
                    const bool getStart = data.startsWith("GET /api/arm-startup ");
                    if (data.startsWith("POST /api/vision ")) {
                        lastVision = QJsonDocument::fromJson(data.mid(end + 4)).object();
                        if (lastVision.value("auto_release_enabled").isBool()) {
                            autoReleaseAuthenticated = data.left(end).toLower().contains("authorization: bearer test-release-token");
                            auto updated = QJsonDocument::fromJson(status).object();
                            updated.insert("auto_release_enabled", lastVision.value("auto_release_enabled"));
                            status = QJsonDocument(updated).toJson(QJsonDocument::Compact);
                        }
                        if (lastVision.value("detect_when_open").isBool()) {
                            auto updated = QJsonDocument::fromJson(status).object();
                            updated.insert("detect_when_open", lastVision.value("detect_when_open"));
                            status = QJsonDocument(updated).toJson(QJsonDocument::Compact);
                        }
                    }
                    if (data.startsWith("POST /api/arm-control ")) {
                        const auto args = QJsonDocument::fromJson(data.mid(end + 4)).object();
                        const auto op = args.value("op").toString();
                        QJsonObject result;
                        if (op == "jog" || op == "jog_end") {
                            jogPackets.append(args);
                            if (stallJog && op == "jog") return;
                            result = {{"ok", true}, {"session", armSession}, {"sequence", args.value("sequence")},
                                      {"ticket", QString(32, 'a')}};
                        } else if (op == "save_pose") {
                            savedPoseRequest = args;
                            const QJsonObject action{{"label", args.value("label")}, {"name", "pose_test"},
                                                     {"joints_deg", QJsonArray{0,87,-148,51.6,-2,-92}}};
                            result = {{"ok", true}, {"session", armSession}, {"action", action}};
                        } else if (op == "close") {
                            if (args.value("session").toString() == armSession) armSession.clear();
                            result = {{"ok", true}, {"closed", true}};
                        } else {
                            if (op == "open") armSession = QString("test-session-%1").arg(++sessionCount);
                            result = {{"ok", true}, {"session", armSession}, {"nonce", QString::number(++nonce)}, {"lease_ms", 3000}};
                        }
                        if (op == "heartbeat" && dropHeartbeats > 0) {
                            --dropHeartbeats; ++droppedHeartbeats;
                            socket->abort(); return;
                        }
                        if (dropArmControl) { socket->abort(); return; }
                        const auto body = QJsonDocument(result).toJson(QJsonDocument::Compact);
                        socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: "
                            + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
                        socket->disconnectFromHost(); return;
                    }
                    const bool armCommand = data.startsWith("POST /api/arm-actions ");
                    const bool armStatus = data.startsWith("GET /api/arm-actions ");
                    if (armStatus && stallArmStatus) return;
                    if (armCommand) {
                        lastCommand = data;
                        const auto args = QJsonDocument::fromJson(data.mid(end + 4)).object();
                        armCommands.append(args);
                        if (dropArmCommand) { socket->abort(); return; }
                        if (stallArmCommand && args.value("name").toString() != "stop") return;
                        QJsonObject result{{"ok", true}, {"accepted", true}, {"name", args.value("name")},
                            {"session", args.value("session")}, {"sequence", args.value("sequence")},
                            {"holding", true}, {"command_submission_complete", true}};
                        if (args.value("name").toString() == "gravity") result.insert("gravity_mode", args.value("enabled"));
                        const auto response = QJsonDocument(result).toJson(QJsonDocument::Compact);
                        socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: "
                            + QByteArray::number(response.size()) + "\r\nConnection: close\r\n\r\n" + response);
                        socket->disconnectFromHost();
                        return;
                    }
                    if (command || recheck) lastCommand = data;
                    if (start || restart) lastCommand = data;
                    if (command && dropCommand) { socket->abort(); return; }
                    const QByteArray body = command
                        ? (data.mid(end + 4).contains("open") ? R"({"ok":true,"accepted":true,"target":1.0})" : R"({"ok":true,"accepted":true,"target":0.0})")
                        : recheck ? R"({"ok":true,"checked":true,"status":{"connected":true,"ready":true,"feedback_fresh":true,"target":0.5,"measured":0.5}})"
                        : (start || restart) ? R"({"ok":true,"accepted":true})" : getStart ? startup : armStatus ? arm : grip ? gripper : status;
                    socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: "
                                  + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
                    socket->disconnectFromHost();
                });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }
};

class HandoverClientTest : public QObject
{
    Q_OBJECT
    QTemporaryDir m_settings;
private slots:
    void saveCurrentPoseUsesSessionAndOnlySendsName() {
        HttpFixture server;
        auto status = QJsonDocument::fromJson(server.arm).object();
        status.insert("can_save_pose", true);
        status.insert("gravity_mode", true);
        status.insert("feedback_fresh", true);
        server.arm = QJsonDocument(status).toJson();
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        HandoverClient client;
        client.setHost("127.0.0.1"); client.setPort(server.serverPort());
        client.setControlToken("offline-test-token"); client.setControlContext(true); client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(client.armCanCommand(), 2000);
        QSignalSpy saved(&client, &HandoverClient::poseSaved);
        client.saveCurrentPose(" 放置 ");
        QTRY_COMPARE(saved.count(), 1);
        const QJsonObject expected{{"op", "save_pose"}, {"session", server.armSession}, {"label", "放置"}};
        QCOMPARE(server.savedPoseRequest, expected);
        QVERIFY(server.armCommands.isEmpty());
    }
    void jogUsesNeutralHandshakeOneInFlightAndSharedStopSequence() {
        HttpFixture server;
        auto status = QJsonDocument::fromJson(server.arm).object();
        status.insert("cartesian_jog", true);
        status.insert("control_state", "RUNNING");
        server.arm = QJsonDocument(status).toJson(QJsonDocument::Compact);
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        HandoverClient client;
        client.setHost("127.0.0.1"); client.setPort(server.serverPort());
        client.setControlToken("offline-test-token"); client.setControlContext(true); client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(client.armCanCommand(), 2000);
        client.jogArm(false, 0, 0, 0, 0);
        QTRY_COMPARE(server.jogPackets.size(), 1);
        QCOMPARE(server.jogPackets[0].value("axes").toArray(), (QJsonArray{0,0,0,0}));
        QVERIFY(!client.armCanCommand());
        server.stallJog = true;
        QTRY_VERIFY_WITH_TIMEOUT(([&]() { client.jogArm(false, 0, 0, -700, 50);
            return server.jogPackets.size() == 2; })(), 150);
        QCOMPARE(server.jogPackets[1].value("ticket").toString(), QString(32,'a'));
        QCOMPARE(server.jogPackets[1].value("axes").toArray(), (QJsonArray{0,0,-700,50}));
        for (int i=0; i<5; ++i) client.jogArm(false, 1000, 0, 0, 0);
        client.stopArm();
        QTRY_COMPARE(server.jogPackets.size(), 3);
        QTRY_COMPARE(server.armCommands.size(), 1);
        QCOMPARE(server.jogPackets.last().value("op").toString(), QString("jog_end"));
        QVERIFY(server.armCommands.last().value("sequence").toInteger() >
                server.jogPackets.last().value("sequence").toInteger());
    }
    void jointTelemetryArrivesThroughRealClient() {
        HttpFixture server;
        server.arm = R"({"connected":true,"ready":true,"busy":false,"gravity_mode":false,"max_move_speed_rad_s":0.3,"actions":[],"joint_telemetry":{"pos_deg":[1,2,3,4,5,6],"vel_rad_s":[0,0,0,0,0,0],"torque_nm":[1,2,3,4,5,6],"error_codes":[0,0,0,9,1,1],"fresh":[true,true,true,true,true,false],"age_s":[0.01,0.01,0.01,0.01,0.01,null],"loop_hz":249.0,"loop_age_s":0.2}})";
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        HandoverClient client;
        client.setHost("127.0.0.1"); client.setPort(server.serverPort()); client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(!client.armActionsStale(), 2000);
        QVERIFY(client.armActionsAgeMs() >= 0);
        QJSEngine engine;
        QQmlEngine::setObjectOwnership(&client, QQmlEngine::CppOwnership);
        engine.globalObject().setProperty("handover", engine.newQObject(&client));
        const auto result = engine.evaluate("handover.armActions.joint_telemetry.error_codes[3] === 9 && handover.armActions.joint_telemetry.fresh[5] === false && handover.armActions.joint_telemetry.age_s[5] == null && handover.armActions.joint_telemetry.loop_hz === 249");
        QVERIFY2(result.toBool(), qPrintable(result.toString()));
    }
    void collisionStatusArraysSurviveQVariantToQmlConversion() {
        const auto payload = QJsonDocument::fromJson(R"({"motion_checks":{"coverage":{"link_boxes":["arm_link1_0"],"forbidden_boxes":["body_upper"]},"results":{"current":{"issues":[],"unknown":[]}}}})").object().toVariantMap();
        QJSEngine engine;
        engine.globalObject().setProperty("payload", engine.toScriptValue(payload));
        const auto result = engine.evaluate("Array.from(payload.motion_checks.coverage.link_boxes).some(x => x === 'arm_link1_0') && Array.from(payload.motion_checks.results.current.issues).length === 0");
        QVERIFY2(result.toBool(), qPrintable(result.toString()));
    }
    void collisionStatusArrivesThroughTheRealClient() {
        HttpFixture server;
        server.arm = R"({"connected":true,"ready":true,"busy":false,"control_available":true,"handheld_protocol":1,"gravity_mode":false,"max_move_speed_rad_s":0.3,"actions":[],"feedback_fresh":true,"motion_checks":{"coverage":{"link_boxes":["arm_link4_0"],"forbidden_boxes":["body_upper"]},"results":{"current":{"issues":[{"code":"box_overlap","link":"arm_link4_0","zone":"body_upper"}],"unknown":[]}}}})";
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        HandoverClient client;
        client.setHost("127.0.0.1"); client.setPort(server.serverPort());
        client.setControlToken("offline-test-token"); client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(!client.armActionsStale(), 2000);
        QJSEngine engine;
        QQmlEngine::setObjectOwnership(&client, QQmlEngine::CppOwnership);
        engine.globalObject().setProperty("handover", engine.newQObject(&client));
        const auto result = engine.evaluate("Array.from(handover.armActions.motion_checks.results.current.issues)[0].code === 'box_overlap' && Array.from(handover.armActions.motion_checks.coverage.forbidden_boxes)[0] === 'body_upper'");
        QVERIFY2(result.toBool(), qPrintable(result.toString()));
    }
    void namedArmActionsUseServerCatalogAndDoNotQueueClicks() {
        HttpFixture server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        HandoverClient client;
        client.setHost("127.0.0.1"); client.setPort(server.serverPort());
        client.setControlToken("offline-test-token"); client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(!client.armActionsStale(), 2000);
        QVERIFY(!client.armCanCommand());
        client.setControlContext(true);
        QTRY_VERIFY_WITH_TIMEOUT(client.armCanCommand(), 2000);
        client.commandArmAction("ready");
        QVERIFY(server.lastCommand.isEmpty());
        client.commandArmAction("home");
        QVERIFY(client.armActionPending());
        client.commandArmAction("home");
        QTRY_VERIFY_WITH_TIMEOUT(!client.armActionPending() && client.armCanCommand(), 2000);
        QCOMPARE(server.requests.count("POST /api/arm-actions HTTP/1.1"), 1);
        QVERIFY(server.lastCommand.contains("\"name\":\"home\""));
        QVERIFY(!server.lastCommand.contains("\"speed\""));
        QVERIFY(server.lastCommand.toLower().contains("authorization: bearer offline-test-token"));
        client.commandArmAction("gravity", true);
        QTRY_VERIFY_WITH_TIMEOUT(!client.armActionPending(), 2000);
        QVERIFY(server.lastCommand.contains("\"enabled\":true"));
    }
    void zeroShortcutRequiresSixReportedZeroJoints() {
        HttpFixture server;
        server.arm.replace(R"("name":"home")", R"("name":"zero")");
        QVERIFY(server.listen(QHostAddress::LocalHost));
        HandoverClient client;
        client.setHost("127.0.0.1"); client.setPort(server.serverPort());
        client.setControlToken("offline-test-token"); client.setControlContext(true); client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(client.armCanCommand(), 3000);
        client.commandArmAction("zero");
        QVERIFY(!client.armActionPending());
        server.arm.replace("[0,60,-60,0,0,0]", "[0,0,0,0,0,0]");
        QTRY_COMPARE_WITH_TIMEOUT(client.armActions().value("actions").toList().first().toMap()
            .value("joints_deg").toList().at(1).toInt(), 0, 3000);
        client.commandArmAction("zero");
        QTRY_COMPARE_WITH_TIMEOUT(server.armCommands.size(), 1, 3000);
        QCOMPARE(server.armCommands.first().value("name").toString(), QString("zero"));
    }
    void namedPoseSpeedRequiresServerCapability() {
        HttpFixture server;
        server.arm.replace("\"max_move_speed_rad_s\":0.3", "\"max_move_speed_rad_s\":0.6,\"speed_options_rad_s\":[0.3,0.45,0.6]");
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        HandoverClient client;
        client.setHost("127.0.0.1"); client.setPort(server.serverPort());
        client.setControlToken("offline-test-token"); client.setControlContext(true); client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(client.armCanCommand(), 2000);
        client.commandArmAction("home", false, 0.7);
        QCOMPARE(server.requests.count("POST /api/arm-actions HTTP/1.1"), 0);
        client.commandArmAction("home", false, 0.6);
        QTRY_COMPARE_WITH_TIMEOUT(server.armCommands.size(), 1, 2000);
        QCOMPARE(server.armCommands.last().value("speed").toDouble(), 0.6);
        QTRY_VERIFY_WITH_TIMEOUT(!client.armActionPending(), 2000);
    }
    void gravityModeRejectsNamedPosesAtTheClientBoundary() {
        HttpFixture server;
        server.arm.replace("\"gravity_mode\":false", "\"gravity_mode\":true");
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        HandoverClient client;
        client.setHost("127.0.0.1"); client.setPort(server.serverPort());
        client.setControlToken("offline-test-token"); client.setControlContext(true); client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(client.armCanCommand(), 2000);
        QVERIFY(client.armActions().value("gravity_mode").toBool());
        client.commandArmAction("home");
        QCOMPARE(server.requests.count("POST /api/arm-actions HTTP/1.1"), 0);
        client.commandArmAction("gravity", false);
        QVERIFY(client.armModePending());
        QTRY_VERIFY_WITH_TIMEOUT(!client.armModePending(), 2000);
        QCOMPARE(server.requests.count("POST /api/arm-actions HTTP/1.1"), 1);
    }
    void lostArmReplyIsNotReplayedOrPermanentlyLatched() {
        HttpFixture server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        HandoverClient client;
        client.setHost("127.0.0.1"); client.setPort(server.serverPort());
        client.setControlToken("offline-test-token"); client.setControlContext(true); client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(client.armCanCommand(), 2000);
        server.dropArmCommand = true;
        client.commandArmAction("home");
        QTRY_VERIFY_WITH_TIMEOUT(!client.armActionPending() && client.armCanCommand(), 2000);
        QVERIFY(!client.armActionMessage().isEmpty());
        QCOMPARE(server.requests.count("POST /api/arm-actions HTTP/1.1"), 1);
        server.arm.replace("\"busy\":false", "\"busy\":true");
        QTRY_VERIFY_WITH_TIMEOUT(!client.armCanCommand(), 2000);
        client.commandArmAction("home");
        QCOMPARE(server.requests.count("POST /api/arm-actions HTTP/1.1"), 1);
        server.stallArmStatus = true;
        QTRY_VERIFY_WITH_TIMEOUT(client.armActionsStale(), 5000);
        QVERIFY(!client.armCanCommand());
    }
    void armStopPreemptsPendingMoveAndUsesOneNewSequence() {
        HttpFixture server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        HandoverClient client;
        client.setHost("127.0.0.1"); client.setPort(server.serverPort());
        client.setControlToken("offline-test-token"); client.setControlContext(true); client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(client.armCanCommand(), 2000);
        server.stallArmCommand = true;
        client.commandArmAction("home");
        QTRY_COMPARE_WITH_TIMEOUT(server.armCommands.size(), 1, 1000);
        QVERIFY(client.armActionPending());
        QVERIFY(client.armCanStop());
        client.stopArm(); client.stopArm();
        QTRY_VERIFY_WITH_TIMEOUT(!client.armActionPending(), 1500);
        QCOMPARE(server.armCommands.size(), 2);
        QCOMPARE(server.armCommands[1].value("name").toString(), QString("stop"));
        QVERIFY(server.armCommands[1].value("sequence").toInteger() > server.armCommands[0].value("sequence").toInteger());
        QCOMPARE(server.armCommands[1].value("session"), server.armCommands[0].value("session"));
    }
    void leavingArmContextClosesSessionWithoutReplayingAndReconnectUsesNewSession() {
        HttpFixture server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        HandoverClient client;
        client.setHost("127.0.0.1"); client.setPort(server.serverPort());
        client.setControlToken("offline-test-token"); client.setControlContext(true); client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(client.armCanCommand(), 2000);
        server.stallArmCommand = true;
        client.commandArmAction("home");
        QTRY_COMPARE_WITH_TIMEOUT(server.armCommands.size(), 1, 1000);
        const auto oldSession = server.armSession;
        client.setControlContext(false);
        QVERIFY(!client.armCanStop() && !client.armCanCommand() && !client.armActionPending());
        QTRY_VERIFY_WITH_TIMEOUT(server.armSession.isEmpty(), 1500);
        client.setControlContext(true);
        QTRY_VERIFY_WITH_TIMEOUT(client.armCanCommand(), 2000);
        QVERIFY(server.armSession != oldSession);
        QCOMPARE(server.armCommands.size(), 1);
    }
    void lostHeartbeatRetiresSessionAndNeverReplaysMotion() {
        HttpFixture server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        HandoverClient client;
        client.setHost("127.0.0.1"); client.setPort(server.serverPort());
        client.setControlToken("offline-test-token"); client.setControlContext(true); client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(client.armCanCommand(), 2000);
        server.stallArmCommand = true;
        client.commandArmAction("home");
        QTRY_COMPARE_WITH_TIMEOUT(server.armCommands.size(), 1, 1000);
        server.dropArmControl = true;
        QTRY_VERIFY_WITH_TIMEOUT(!client.armActionPending() && !client.armCanCommand(), 4500);
        server.dropArmControl = false;
        QTRY_VERIFY_WITH_TIMEOUT(client.armCanCommand(), 2500);
        QCOMPARE(server.armCommands.size(), 1);
    }
    void oneLostHeartbeatReplyDoesNotInterruptMotionOrReplaceSession() {
        HttpFixture server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        HandoverClient client;
        client.setHost("127.0.0.1"); client.setPort(server.serverPort());
        client.setControlToken("offline-test-token"); client.setControlContext(true); client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(client.armCanCommand(), 2000);
        const auto originalSession = server.armSession;
        server.stallArmCommand = true;
        client.commandArmAction("home");
        QTRY_COMPARE_WITH_TIMEOUT(server.armCommands.size(), 1, 1000);
        server.dropHeartbeats = 1;
        QTRY_COMPARE_WITH_TIMEOUT(server.droppedHeartbeats, 1, 1500);
        const int lastNonce = server.nonce;
        QTRY_VERIFY_WITH_TIMEOUT(server.nonce > lastNonce, 1500);
        QVERIFY(client.armActionPending());
        QVERIFY(client.armCanStop());
        QCOMPARE(server.armSession, originalSession);
        QCOMPARE(server.sessionCount, 1);
        QCOMPARE(server.armCommands.size(), 1);
    }
    void initTestCase() {
        QVERIFY(m_settings.isValid());
        QCoreApplication::setOrganizationName("DPilot Tests");
        QCoreApplication::setApplicationName("HandoverClientTest");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settings.path());
    }
    void startRequiresFreshDetectionAndExplicitClick() {
        HttpFixture server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        HandoverClient client;
        client.setHost("127.0.0.1"); client.setPort(server.serverPort());
        client.setControlToken("offline-test-token"); client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(!client.armStartupStale(), 2000);
        client.startArm();
        QVERIFY(server.lastCommand.isEmpty());
        client.setControlContext(true);
        client.startArm();
        QTRY_VERIFY_WITH_TIMEOUT(!client.armStartPending(), 2000);
        QVERIFY(server.lastCommand.startsWith("POST /api/arm-startup "));
        QVERIFY(server.lastCommand.toLower().contains("authorization: bearer offline-test-token"));
    }
    void restartRequiresActiveServiceAndExplicitClick() {
        HttpFixture server;
        server.startup = R"({"ok":true,"adapter_count":1,"service_state":"active","can_start":false})";
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        HandoverClient client;
        client.setHost("127.0.0.1"); client.setPort(server.serverPort());
        client.setControlToken("offline-test-token"); client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(!client.armStartupStale(), 2000);
        client.restartArm();
        QVERIFY(server.lastCommand.isEmpty());
        client.setControlContext(true);
        client.restartArm();
        QTRY_VERIFY_WITH_TIMEOUT(!client.armStartPending(), 2000);
        QVERIFY(server.lastCommand.startsWith("POST /api/arm-restart "));
        QVERIFY(server.lastCommand.toLower().contains("authorization: bearer offline-test-token"));
    }
    void gripperRequiresReadyContextAndAuthenticatedCommand() {
        HttpFixture server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        HandoverClient client;
        client.setHost("127.0.0.1"); client.setPort(server.serverPort());
        client.setControlToken("offline-test-token"); client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(!client.gripperStale(), 2000);
        QVERIFY(!client.gripperCanCommand());
        client.commandGripper("open");
        QVERIFY(server.lastCommand.isEmpty());
        client.setControlContext(true);
        QVERIFY(client.gripperCanCommand());
        client.commandGripper("invalid");
        QVERIFY(server.lastCommand.isEmpty());
        client.commandGripper("open");
        QVERIFY(client.gripperCommandPending());
        QVERIFY(!client.gripperCanCommand());
        QTRY_VERIFY_WITH_TIMEOUT(!client.gripperCommandPending() && !client.gripperStale(), 2000);
        QVERIFY(!client.gripperUncertain());
        QVERIFY(client.gripperCanCommand());
        QVERIFY(server.lastCommand.toLower().contains("authorization: bearer offline-test-token"));
        QVERIFY(server.lastCommand.contains("\"action\":\"open\""));
    }

    void toggleGripperUsesControllerTargetAndFreshReadback() {
        HttpFixture server;
        auto state = QJsonDocument::fromJson(server.gripper).object();
        state["target"] = 1.0;
        state["measured"] = 0.8;
        server.gripper = QJsonDocument(state).toJson();
        QVERIFY(server.listen(QHostAddress::LocalHost));
        HandoverClient client;
        client.setHost("127.0.0.1"); client.setPort(server.serverPort());
        client.setControlToken("offline-test-token"); client.setControlContext(true); client.setRunning(true);
        client.toggleGripper();
        QVERIFY(!client.gripperCommandPending());
        QTRY_VERIFY_WITH_TIMEOUT(client.gripperCanCommand(), 2000);
        client.toggleGripper();
        QVERIFY(client.gripperCommandPending());
        client.toggleGripper();
        // Simulate a close on a wide object. Measured opening stays above half.
        state["target"] = 0.0;
        server.gripper = QJsonDocument(state).toJson();
        QTRY_VERIFY_WITH_TIMEOUT(client.gripperCanCommand(), 2000);
        QCOMPARE(server.requests.count("POST /api/gripper HTTP/1.1"), 1);
        QVERIFY(server.lastCommand.contains("\"action\":\"close\""));
        client.toggleGripper();
        state["target"] = QJsonValue::Null;
        server.gripper = QJsonDocument(state).toJson();
        QTRY_VERIFY_WITH_TIMEOUT(client.gripperCanCommand(), 2000);
        QVERIFY(server.lastCommand.contains("\"action\":\"open\""));
        client.toggleGripper();
        QVERIFY(!client.gripperCommandPending());
        QCOMPARE(server.requests.count("POST /api/gripper HTTP/1.1"), 2);
    }

    void lostGripperReplyRequiresExplicitFreshRecheckAcrossRestart() {
        HttpFixture server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        server.dropCommand = true;
        {
            HandoverClient client;
            client.setHost("127.0.0.1"); client.setPort(server.serverPort());
            client.setControlToken("offline-test-token"); client.setControlContext(true); client.setRunning(true);
            QTRY_VERIFY_WITH_TIMEOUT(client.gripperCanCommand(), 2000);
            client.commandGripper("close");
            QTRY_VERIFY_WITH_TIMEOUT(!client.gripperCommandPending() && !client.gripperStale(), 2000);
            QCOMPARE(server.requests.count("POST /api/gripper HTTP/1.1"), 1);
            QVERIFY(client.gripperUncertain());
            QVERIFY(!client.gripperCanCommand());
        }
        HandoverClient client;
        client.setHost("127.0.0.1"); client.setPort(server.serverPort());
        client.setControlToken("offline-test-token"); client.setControlContext(true); client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(!client.gripperStale(), 2000);
        QVERIFY(client.gripperUncertain());
        QVERIFY(!client.gripperCanCommand());
        client.recheckGripper();
        QTRY_VERIFY_WITH_TIMEOUT(!client.gripperCommandPending() && !client.gripperStale(), 2000);
        QVERIFY(!client.gripperUncertain());
        QVERIFY(client.gripperCanCommand());
    }
    void autoReleaseUsesAuthorizedSettingsRouteAndServerReadback() {
        HttpFixture server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        HandoverClient client;
        client.setHost("127.0.0.1");
        client.setPort(server.serverPort());
        client.setControlToken("test-release-token");
        client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(client.connected(), 2000);
        client.setAutoReleaseEnabled(true);
        QVERIFY(!client.viewPending());
        auto status = QJsonDocument::fromJson(server.status).object();
        status.insert("auto_release_enabled", false);
        server.status = QJsonDocument(status).toJson(QJsonDocument::Compact);
        QTRY_VERIFY_WITH_TIMEOUT(client.status().contains("auto_release_enabled"), 2500);
        for (bool enabled : {true, false}) {
            client.setAutoReleaseEnabled(enabled);
            QTRY_COMPARE_WITH_TIMEOUT(client.status().value("auto_release_enabled").toBool(), enabled, 2500);
            QCOMPARE(server.lastVision, QJsonObject({{"auto_release_enabled", enabled}}));
            QVERIFY(server.autoReleaseAuthenticated);
        }
    }

    void detectionOverrideUsesBooleanAndServerReadback() {
        HttpFixture server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        HandoverClient client;
        client.setHost("127.0.0.1"); client.setPort(server.serverPort()); client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(client.connected(), 2000);
        client.setDetectWhenOpen(true);
        QVERIFY(!client.viewPending()); // Old servers do not expose this capability.
        auto updated = QJsonDocument::fromJson(server.status).object();
        updated.insert("detect_when_open", false);
        server.status = QJsonDocument(updated).toJson(QJsonDocument::Compact);
        QTRY_VERIFY_WITH_TIMEOUT(client.status().contains("detect_when_open"), 2000);
        for (bool enabled : {true, false}) {
            client.setDetectWhenOpen(enabled);
            QTRY_VERIFY_WITH_TIMEOUT(!client.viewPending(), 2000);
            QTRY_COMPARE_WITH_TIMEOUT(client.status().value("detect_when_open").toBool(), enabled, 2000);
            QCOMPARE(server.lastVision.size(), 1);
            QVERIFY(server.lastVision.value("detect_when_open").isBool());
            QCOMPARE(server.lastVision.value("detect_when_open").toBool(), enabled);
        }
        QVERIFY(server.lastCommand.isEmpty());
    }

    void previewRateRequiresReportedCapability() {
        HttpFixture server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        HandoverClient client;
        client.setHost("127.0.0.1"); client.setPort(server.serverPort()); client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(client.connected(), 2000);
        client.setPreviewFrameRate(5);
        QVERIFY(!client.viewPending());
        auto status = QJsonDocument::fromJson(server.status).object();
        status.insert("preview_fps_options", QJsonArray{2, 5, 10});
        status.insert("preview_fps", 2);
        server.status = QJsonDocument(status).toJson(QJsonDocument::Compact);
        QTRY_VERIFY_WITH_TIMEOUT(client.status().contains("preview_fps_options"), 2000);
        client.setPreviewFrameRate(30);
        QVERIFY(!client.viewPending());
        client.setPreviewFrameRate(5);
        QTRY_VERIFY_WITH_TIMEOUT(server.requests.contains("POST /api/vision HTTP/1.1"), 2000);
        QTRY_VERIFY_WITH_TIMEOUT(!client.viewPending(), 2000);
        QCOMPARE(server.lastVision.value("preview_fps").toInt(), 5);
        QVERIFY(server.lastCommand.isEmpty());
    }

    void viewSelectionUsesOnlyVisionEndpoint() {
        HttpFixture server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        HandoverClient client;
        client.setHost("127.0.0.1");
        client.setPort(server.serverPort());
        client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(client.connected(), 2000);
        server.requests.clear();
        client.selectView("invalid");
        QVERIFY(!client.viewPending());
        client.selectView("left");
        QTRY_VERIFY_WITH_TIMEOUT(server.requests.contains("POST /api/vision HTTP/1.1"), 2000);
        QTRY_VERIFY_WITH_TIMEOUT(!client.viewPending(), 2000);
        QVERIFY(client.viewError().isEmpty());
        server.requests.clear();
        client.selectModel("edgetam");
        QVERIFY(!client.viewPending());
        client.selectModel("mobile-sam");
        QTRY_VERIFY_WITH_TIMEOUT(server.requests.contains("POST /api/vision HTTP/1.1"), 2000);
        QTRY_VERIFY_WITH_TIMEOUT(!client.viewPending(), 2000);
        QVERIFY(client.viewError().isEmpty());
        for (const auto &request : server.requests)
            QVERIFY(request.startsWith("GET /api/") || request == "POST /api/vision HTTP/1.1");
    }
    void updatesAndClearsWithoutCommands() {
        HttpFixture server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        HandoverClient client;
        client.setHost("127.0.0.1");
        client.setPort(server.serverPort());
        QVERIFY(client.videoUrl().isEmpty());
        client.setRunning(true);
        QCOMPARE(client.videoUrl().path(), QString("/stream.mjpg"));
        QTRY_VERIFY_WITH_TIMEOUT(client.connected() && !client.gripperStale(), 2000);
        QVERIFY(!client.stale());
        QCOMPARE(client.status().value("frames").toInt(), 3);
        QCOMPARE(client.gripper().value("measured").toDouble(), 0.5);
        for (const auto &request : server.requests)
            QVERIFY(request.startsWith("GET /api/status ") || request.startsWith("GET /api/gripper ") || request.startsWith("GET /api/arm-startup ") || request.startsWith("GET /api/arm-actions "));
        client.setRunning(false);
        QVERIFY(client.videoUrl().isEmpty());
        QVERIFY(!client.connected() && client.stale() && client.gripperStale());
        QVERIFY(client.status().isEmpty() && client.gripper().isEmpty());
    }

    void independentTimeoutAndReconnect() {
        HttpFixture server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        HandoverClient client;
        client.setHost("127.0.0.1");
        client.setPort(server.serverPort());
        client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(client.connected() && !client.gripperStale(), 2000);
        server.stallGripper = true;
        QTRY_VERIFY_WITH_TIMEOUT(client.gripperStale(), 4000);
        QVERIFY(client.gripper().isEmpty());
        QVERIFY(client.connected() && !client.stale());
        server.stallGripper = false;
        QTRY_VERIFY_WITH_TIMEOUT(!client.gripperStale(), 4000);
    }

    void rejectsMalformedOversizedAndOldSchemaThenRecovers() {
        HttpFixture server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        HandoverClient client;
        client.setHost("127.0.0.1");
        client.setPort(server.serverPort());
        client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(client.connected(), 2000);
        server.status = "not json";
        QTRY_VERIFY_WITH_TIMEOUT(client.stale(), 2500);
        QVERIFY(!client.connected() && client.status().isEmpty());
        server.status = R"({"state":"running"})";
        QTest::qWait(1200);
        QVERIFY(client.stale());
        server.status = QByteArray(70 * 1024, 'x');
        QTest::qWait(1200);
        QVERIFY(client.stale());
        server.status = R"({"state":"running","frames":8,"fps":12,"pair_ready":false,"hand_state":"waiting"})";
        QTRY_VERIFY_WITH_TIMEOUT(client.connected(), 2500);
        QCOMPARE(client.status().value("frames").toInt(), 8);
    }

    void legacyGripperReportsIncompatibleWithoutAssumingFreshFeedback() {
        HttpFixture server;
        server.gripper = R"({"connected":true,"ready":false,"error":"incompatible service"})";
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        HandoverClient client;
        client.setHost("127.0.0.1");
        client.setPort(server.serverPort());
        client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(!client.gripperStale(), 2000);
        QVERIFY(client.gripper().value("connected").toBool());
        QVERIFY(!client.gripper().value("ready").toBool());
        QCOMPARE(client.gripper().value("error").toString(), QString("incompatible service"));
        QVERIFY(!client.gripper().contains("feedback_fresh"));
    }

    void endpointChangeInvalidatesOldData() {
        HttpFixture server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        HandoverClient client;
        client.setHost("127.0.0.1");
        client.setPort(server.serverPort());
        client.setRunning(true);
        QTRY_VERIFY_WITH_TIMEOUT(client.connected(), 2000);
        client.setPort(0);
        QVERIFY(client.stale() && !client.connected() && client.status().isEmpty());
        QVERIFY(client.videoUrl().isEmpty());
        client.setPort(server.serverPort());
        QTRY_VERIFY_WITH_TIMEOUT(client.connected(), 2000);
    }
};

QTEST_MAIN(HandoverClientTest)
#include "tst_handoverclient.moc"
