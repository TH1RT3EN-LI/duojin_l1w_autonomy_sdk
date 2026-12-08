#include "remotecontroller.h"
#include "platformbridge.h"
#include "maplibrary.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>

class ControllerTest : public QObject {
    Q_OBJECT
    QTcpServer server;
    QTcpSocket *peer = nullptr;
    RemoteController *controller = nullptr;
    QByteArray incoming;
    void send(const QJsonObject &message) {
        peer->write(QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n');
        peer->flush();
    }
    QJsonObject request(const QString &operation, const QString &field = QStringLiteral("operation")) {
        QElapsedTimer elapsed;
        elapsed.start();
        while (elapsed.elapsed() < 1500) {
            incoming += peer->readAll();
            int end = -1;
            while ((end = incoming.indexOf('\n')) >= 0) {
                const QJsonObject message = QJsonDocument::fromJson(incoming.left(end)).object();
                incoming.remove(0, end + 1);
                if (message.value(field).toString() == operation) return message;
            }
            QTest::qWait(5);
        }
        return {};
    }
    void telemetry(const QString &program) {
        send({{"type", "telemetry"}, {"estop_state_current", true}, {"sdk_connected", true}, {"estopped", true},
              {"workflow_connected", true}, {"programs", QJsonArray{
                  QJsonObject{{"id", program}, {"state", "running"}}}}});
    }
private slots:
    void fullStickUsesNegotiatedLimits_data() {
        QTest::addColumn<bool>("expanded");
        QTest::newRow("previous gateway") << false;
        QTest::newRow("updated gateway") << true;
    }
    void fullStickUsesNegotiatedLimits() {
        QFETCH(bool, expanded);
        QJsonArray extensions;
        if (expanded)
            extensions.append("motion_limits_v2");
        send({{"type", "hello_ack"}, {"accepted", true}, {"capabilities",
              QJsonObject{{"protocol_extensions", extensions}}}});
        send({{"type", "telemetry"}, {"seq", 1}, {"sdk_connected", true}, {"estopped", false}});
        QTRY_VERIFY(controller->healthy() && !controller->estopped());
        QCOMPARE(controller->expandedSpeedLimits(), expanded);
        controller->setMotionTarget(2.0, -2.0, 2.0);
        const auto frame = request("motion", "type");
        QCOMPARE(frame.value("forward").toDouble(), expanded ? 1.5 : 1.2);
        QCOMPARE(frame.value("lateral").toDouble(), expanded ? -1.0 : -0.7);
        QCOMPARE(frame.value("yaw_rate").toDouble(), expanded ? 1.8 : 1.5);
        controller->disconnectGateway();
        QVERIFY(!controller->expandedSpeedLimits());
    }
    void lockFeedbackDoesNotSendMotionOrReplayOldTarget() {
        send({{"type", "hello_ack"}, {"accepted", true}, {"capabilities", QJsonObject{
            {"protocol_extensions", QJsonArray{"action_results", "robot_lock_state_v1"}},
            {"high_level_actions", QJsonArray{QJsonObject{{"id", "lock"}}}}}}});
        send({{"type", "telemetry"}, {"seq", 1}, {"sdk_connected", true}, {"estopped", false},
              {"control_mode", 1}, {"robot_lock_state", "unlocked"}});
        QTRY_COMPARE(controller->robotLockState(), QStringLiteral("unlocked"));
        controller->setMotionTarget(0.5, 0.0, 0.0);
        QVERIFY(!request("motion", "type").isEmpty());
        peer->readAll();
        send({{"type", "telemetry"}, {"seq", 2}, {"sdk_connected", true}, {"estopped", false},
              {"robot_lock_state", "locked"}});
        QTRY_COMPARE(controller->robotLockState(), QStringLiteral("locked"));
        peer->readAll(); // Discard frames already in flight before feedback was processed.
        QTest::qWait(120);
        QVERIFY(!peer->readAll().contains("\"type\":\"motion\""));
        send({{"type", "telemetry"}, {"seq", 3}, {"sdk_connected", true}, {"estopped", false},
              {"robot_lock_state", "unlocked"}});
        QTRY_COMPARE(controller->robotLockState(), QStringLiteral("unlocked"));
        QTest::qWait(120);
        QVERIFY(!peer->readAll().contains("\"type\":\"motion\""));
    }
    void lockRequiresCapabilityAndFreshConfirmation() {
        send({{"type", "telemetry"}, {"seq", 1}, {"sdk_connected", true}, {"estopped", false}, {"control_mode", 1}});
        QTRY_VERIFY(controller->healthy());
        controller->runHighLevelAction("lock");
        QVERIFY(!controller->actionPending());
        send({{"type", "hello_ack"}, {"accepted", true}, {"capabilities", QJsonObject{
            {"protocol_extensions", QJsonArray{"action_results", "robot_lock_state_v1"}},
            {"high_level_actions", QJsonArray{QJsonObject{{"id", "lock"}}, QJsonObject{{"id", "stand_up"}}}}}}});
        QTRY_VERIFY(controller->robotLockStateSupported());
        QCOMPARE(controller->robotLockState(), QStringLiteral("unknown"));
        send({{"type", "telemetry"}, {"seq", 2}, {"sdk_connected", true}, {"estopped", false},
              {"control_mode", 1}, {"robot_lock_state", "unlocked"}});
        QTRY_COMPARE(controller->robotLockState(), QStringLiteral("unlocked"));
        controller->runHighLevelAction("lock");
        QVERIFY(controller->actionPending());
        QCOMPARE(controller->robotLockState(), QStringLiteral("unknown"));
        const QJsonObject command = request("lock", "name");
        QVERIFY(!command.isEmpty());
        send({{"type", "telemetry"}, {"seq", 3}, {"sdk_connected", true}, {"estopped", false},
              {"control_mode", 1}, {"robot_lock_state", "unlocked"},
              {"action_result_seq", command.value("seq")}, {"action_result_accepted", true}});
        QTRY_VERIFY(!controller->actionPending());
        QCOMPARE(controller->robotLockState(), QStringLiteral("unknown"));
        // The raw mode is synthetic; only robot_lock_state conveys the test state.
        send({{"type", "telemetry"}, {"seq", 4}, {"sdk_connected", true}, {"estopped", false},
              {"control_mode", 24}, {"robot_lock_state", "locked"}});
        QTRY_COMPARE(controller->robotLockState(), QStringLiteral("locked"));
        peer->readAll();
        controller->setMotionTarget(0.5, 0.0, 0.0);
        QTest::qWait(120);
        QVERIFY(!peer->readAll().contains("\"type\":\"motion\""));
        controller->runHighLevelAction("stand_up");
        QVERIFY(controller->actionPending());
        send({{"type", "telemetry"}, {"seq", 3}, {"sdk_connected", true}, {"estopped", false},
              {"robot_lock_state", "unlocked"}});
        QTest::qWait(30);
        QCOMPARE(controller->robotLockState(), QStringLiteral("locked"));
        send({{"type", "telemetry"}, {"seq", 5}, {"sdk_connected", true}, {"estopped", false},
              {"robot_lock_state", "unlocked"}});
        QTRY_COMPARE(controller->robotLockState(), QStringLiteral("unlocked"));
        send({{"type", "telemetry"}, {"seq", 6}, {"sdk_connected", true}, {"estopped", false}});
        QTRY_COMPARE(controller->robotLockState(), QStringLiteral("unknown"));
        controller->disconnectGateway();
        QVERIFY(!controller->robotLockStateSupported());
        QCOMPARE(controller->robotLockState(), QStringLiteral("unknown"));
    }
    void lockedActionsRemainAvailableWhenSdkReleased() {
        send({{"type", "hello_ack"}, {"accepted", true}, {"capabilities", QJsonObject{
            {"protocol_extensions", QJsonArray{"action_results", "robot_lock_state_v1"}},
            {"high_level_actions", QJsonArray{QJsonObject{{"id", "lock"}}, QJsonObject{{"id", "stand_up"}}}}}}});
        send({{"type", "telemetry"}, {"seq", 1}, {"sdk_connected", false}, {"estopped", false},
              {"robot_lock_state", "locked"}});
        QTRY_COMPARE(controller->robotLockState(), QStringLiteral("locked"));
        QVERIFY(!controller->healthy());
        controller->runHighLevelAction("stand_up");
        QVERIFY(controller->actionPending());
        QVERIFY(!request("stand_up", "name").isEmpty());
    }
    void unknownLockWithSdkReleasedBlocksActions() {
        send({{"type", "hello_ack"}, {"accepted", true}, {"capabilities", QJsonObject{
            {"protocol_extensions", QJsonArray{"action_results", "robot_lock_state_v1"}},
            {"high_level_actions", QJsonArray{QJsonObject{{"id", "lock"}}, QJsonObject{{"id", "stand_up"}}}}}}});
        send({{"type", "telemetry"}, {"seq", 1}, {"sdk_connected", false}, {"estopped", false},
              {"robot_lock_state", "unknown"}});
        QTRY_VERIFY(controller->robotLockStateSupported());
        QVERIFY(!controller->healthy());
        controller->runHighLevelAction("stand_up");
        QVERIFY(!controller->actionPending());
    }
    void handoverAddressIsIndependentAndPersists() {
        QVERIFY(controller->saveHandoverHost(QString()));
        QCOMPARE(controller->handoverHost(), controller->videoHost());
        QVERIFY(controller->validateHandoverHost(QString()));
        QVERIFY(controller->validateHandoverHost(QStringLiteral("camera.local")));
        QVERIFY(controller->validateHandoverHost(QStringLiteral("::1")));
        for (const QString &bad : {QStringLiteral("http://camera.local"), QStringLiteral("camera.local:8765"),
                                   QStringLiteral("camera.local/path"), QStringLiteral("bad host")}) {
            QVERIFY(!controller->validateHandoverHost(bad));
            QVERIFY(!controller->saveHandoverHost(bad));
        }
        QVERIFY(controller->connected());
        QVERIFY(controller->saveHandoverHost(QStringLiteral("  camera.local  ")));
        QVERIFY(controller->connected());
        QCOMPARE(controller->handoverHost(), QStringLiteral("camera.local"));
        QCOMPARE(controller->handoverHostOverride(), QStringLiteral("camera.local"));
        RemoteController restored;
        QCOMPARE(restored.handoverHost(), QStringLiteral("camera.local"));
        QVERIFY(controller->saveHandoverHost(QString()));
        QVERIFY(controller->connected());
        QCOMPARE(controller->handoverHost(), controller->videoHost());
        RemoteController fallback;
        QVERIFY(fallback.handoverHostOverride().isEmpty());
        QCOMPARE(fallback.handoverHost(), fallback.videoHost());
    }
    void batteryBoxTelemetryClearsOnDisconnectAndOldGateways() {
        send({{"type", "telemetry"}, {"battery_box", QJsonObject{{"valid", true}, {"voltage_v", 24.5}, {"current_a", -1.0}, {"d7_high", false}}}});
        QTRY_VERIFY(controller->batteryBox().value("valid").toBool());
        QCOMPARE(controller->batteryBox().value("voltage_v").toDouble(), 24.5);
        send({{"type", "telemetry"}});
        QTRY_VERIFY(controller->batteryBox().isEmpty());
        send({{"type", "telemetry"}, {"battery_box", QJsonObject{{"valid", true}, {"voltage_v", 25.0}}}});
        QTRY_VERIFY(!controller->batteryBox().isEmpty());
        controller->disconnectGateway();
        QTRY_VERIFY(controller->batteryBox().isEmpty());
    }
    void buzzerRequiresCapabilityAndMatchingAck() {
        send({{"type", "telemetry"}, {"battery_box", QJsonObject{{"buzzer_ready", true}}}});
        QTRY_VERIFY(controller->batteryBox().value("buzzer_ready").toBool());
        controller->pulseBatteryBuzzer();
        QVERIFY(controller->buzzerPending());
        const auto cmd = request("battery_buzzer", "type");
        QVERIFY(!cmd.isEmpty());
        controller->pulseBatteryBuzzer();
        send({{"type", "ack"}, {"seq", cmd.value("seq").toInt() + 1}, {"accepted", true}});
        QTest::qWait(30);
        QVERIFY(controller->buzzerPending());
        send({{"type", "ack"}, {"seq", cmd.value("seq")}, {"accepted", true}});
        QTRY_VERIFY(!controller->buzzerPending());
        QCOMPARE(controller->buzzerStatus(), QStringLiteral("已触发短鸣"));
        send({{"type", "telemetry"}, {"battery_box", QJsonObject{{"buzzer_ready", false}}}});
        QTRY_VERIFY(!controller->batteryBox().value("buzzer_ready").toBool());
        controller->pulseBatteryBuzzer();
        QVERIFY(!controller->buzzerPending());
    }
    void buzzerHoldRefreshReleaseAndDisconnect() {
        send({{"type", "telemetry"}, {"battery_box", QJsonObject{{"buzzer_hold_ready", true}}}});
        QTRY_VERIFY(controller->batteryBox().value("buzzer_hold_ready").toBool());
        controller->setBatteryBuzzerHeld(true);
        auto cmd = request("battery_buzzer_hold", "type");
        QVERIFY(!cmd.isEmpty());
        QVERIFY(cmd.value("held").toBool());
        cmd = request("battery_buzzer_hold", "type");
        QVERIFY(!cmd.isEmpty() && cmd.value("held").toBool());
        controller->setBatteryBuzzerHeld(false);
        cmd = request("battery_buzzer_hold", "type");
        QVERIFY(!cmd.isEmpty() && !cmd.value("held").toBool());
        QTest::qWait(250);
        QVERIFY(!peer->readAll().contains("battery_buzzer_hold"));
        controller->setBatteryBuzzerHeld(true);
        cmd = request("battery_buzzer_hold", "type");
        QVERIFY(!cmd.isEmpty() && cmd.value("held").toBool());
        controller->disconnectGateway();
        QTest::qWait(250);
        QVERIFY(!controller->connected());
    }
    void batterySwitchRequiresAckAndFreshTelemetry() {
        send({{"type", "telemetry"}, {"battery_box", QJsonObject{{"valid", true}, {"d7_high", false}, {"d7_control_ready", true}}}});
        QTRY_VERIFY(controller->batteryBox().value("d7_control_ready").toBool());
        controller->setBatteryD7Level(true);
        QVERIFY(controller->batteryD7Pending());
        auto cmd = request("battery_d7", "type");
        QVERIFY(cmd.value("high").toBool());
        auto seq = cmd.value("seq");
        controller->setBatteryD7Level(false);
        send({{"type", "ack"}, {"seq", seq}, {"accepted", true}});
        QTest::qWait(50);
        QVERIFY(controller->batteryD7Pending());
        send({{"type", "telemetry"}, {"battery_box", QJsonObject{{"valid", true}, {"d7_high", false}, {"d7_control_ready", true}}}});
        QTest::qWait(50);
        QVERIFY(controller->batteryD7Pending());
        send({{"type", "telemetry"}, {"battery_box", QJsonObject{{"valid", true}, {"d7_high", true}, {"d7_control_ready", true}}}});
        QTRY_VERIFY(!controller->batteryD7Pending());
        controller->setBatteryD7Level(false);
        cmd = request("battery_d7", "type");
        send({{"type", "ack"}, {"seq", cmd.value("seq")}, {"accepted", false}, {"reason", "battery_control_unavailable"}});
        QTRY_VERIFY(!controller->batteryD7Pending());
        QVERIFY(!controller->batteryD7Status().isEmpty());
    }
    void unreadableMapRecordsAreNeverOverwritten() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("map-records.json");
        const QByteArray damaged("[{\"name\":\"unfinished\"");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(damaged), damaged.size());
        file.close();

        MapLibrary library(path);
        QVERIFY(!library.error().isEmpty());
        QVERIFY(!library.record({{"host", "host"}, {"path", "/map.pcd"}}));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), damaged);
    }
    void oversizedMapRecordsAreNeverOverwritten() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("map-records.json");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(file.resize(16 * 1024 * 1024 + 1));
        file.close();
        MapLibrary library(path);
        QVERIFY(!library.error().isEmpty());
        QVERIFY(!library.record({{"host", "host"}, {"path", "/map.pcd"}}));
        QCOMPARE(QFile(path).size(), qint64(16 * 1024 * 1024 + 1));
    }
    void mapRecordsCreateDirectoryAndSurviveReload() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("new/map-records.json");
        MapLibrary library(path);
        QVERIFY(library.error().isEmpty());
        QVERIFY(library.record({{"host", "host"}, {"path", "/map.pcd"}, {"name", "map"}}));
        MapLibrary reloaded(path);
        QCOMPARE(reloaded.entries().size(), 1);
        QCOMPARE(reloaded.selected().value("name").toString(), QStringLiteral("map"));
    }
    void oversizedMapWritePreservesExistingRecords() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("map-records.json");
        MapLibrary library(path);
        QVERIFY(library.record({{"host", "host"}, {"path", "/first.pcd"}, {"name", "first"}}));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray original = file.readAll();
        file.close();
        QVERIFY(!library.record({{"host", "host"}, {"path", "/second.pcd"},
                                 {"name", QString(16 * 1024 * 1024, QLatin1Char('x'))}}));
        QVERIFY(!library.error().isEmpty());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), original);
        QCOMPARE(library.entries().size(), 1);
    }
    void init() {
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        controller = new RemoteController(this);
        QVERIFY(controller->saveConnectionSettings("127.0.0.1", server.serverPort(),
                                                    "offline-controller-test-token", "127.0.0.1"));
        controller->connectGateway();
        QTRY_VERIFY(server.hasPendingConnections());
        peer = server.nextPendingConnection();
        send({{"type", "hello_ack"}, {"accepted", true}, {"capabilities", QJsonObject{
            {"protocol_extensions", QJsonArray{"action_results"}}}}});
        QTRY_VERIFY(controller->connected());
        telemetry("mapping");
        QTRY_VERIFY(controller->mappingRunning());
    }
    void cleanup() {
        delete controller;
        controller = nullptr;
        delete peer;
        peer = nullptr;
        server.close();
        incoming.clear();
    }
    void invalidatedQueuedGamepadSampleCannotRearm() {
        PlatformBridge bridge;
        QSignalSpy samples(&bridge, &PlatformBridge::gamepadSample);
        QSignalSpy invalidations(&bridge, &PlatformBridge::gamepadInputInvalidated);
        QSignalSpy steps(&bridge, &PlatformBridge::navigationStepRequested);
        QSignalSpy drawers(&bridge, &PlatformBridge::navigationDrawerStepRequested);
        PlatformBridge::deliverGamepadState(0, 0, 0, 0, true, true);
        PlatformBridge::deliverNavigationStep(1);
        PlatformBridge::deliverNavigationDrawerStep(1);
        bridge.invalidateGamepadSamples();
        QCoreApplication::processEvents();
        QCOMPARE(samples.count(), 0);
        QCOMPARE(invalidations.count(), 1); // Dropped input invalidates prior neutral evidence.
        QCOMPARE(steps.count(), 0);
        QCOMPARE(drawers.count(), 0);
        PlatformBridge::deliverNavigationStep(-1);
        PlatformBridge::deliverNavigationDrawerStep(-1);
        QTRY_COMPARE(steps.count(), 1);
        QTRY_COMPARE(drawers.count(), 1);
        PlatformBridge::deliverGamepadState(0, 0, 0, 0, true, true);
        QTRY_COMPARE(samples.count(), 1);
        PlatformBridge::deliverGamepadState(0, 0, 0, 0, true, false);
        QTest::qWait(10);
        QCOMPARE(samples.count(), 1);
    }
    void heldGamepadValueSurvivesEventSilenceAndReleasesImmediately() {
        PlatformBridge bridge;
        QSignalSpy samples(&bridge, &PlatformBridge::gamepadSample);
        QSignalSpy invalidations(&bridge, &PlatformBridge::gamepadInputInvalidated);
        PlatformBridge::deliverGamepadState(0, -0.7, 0, 0, true, true);
        QTRY_COMPARE(bridge.leftStickY(), -0.7);
        QTest::qWait(800); // An unchanged Android axis may emit no new MotionEvent.
        QCOMPARE(bridge.leftStickY(), -0.7);
        QVERIFY(bridge.gamepadConnected());
        QCOMPARE(samples.count(), 1);
        QCOMPARE(invalidations.count(), 0);
        PlatformBridge::deliverGamepadState(0, 0, 0, 0, true, true);
        QTRY_COMPARE(bridge.leftStickY(), 0.0);
        QCOMPARE(samples.count(), 2);
    }
    void inputInvalidationClearsAxesWithoutClaimingPhysicalNeutral() {
        PlatformBridge bridge;
        QSignalSpy samples(&bridge, &PlatformBridge::gamepadSample);
        QSignalSpy invalidations(&bridge, &PlatformBridge::gamepadInputInvalidated);
        PlatformBridge::deliverGamepadState(0, -0.7, 0, 0, true, true);
        QTRY_COMPARE(bridge.leftStickY(), -0.7);
        PlatformBridge::deliverGamepadState(0, -0.7, 0, 0, true, false);
        QTRY_COMPARE(invalidations.count(), 1);
        QCOMPARE(bridge.leftStickY(), 0.0);
        QCOMPARE(samples.count(), 1);
        PlatformBridge::deliverGamepadState(0, -0.5, 0, 0, true, true);
        QTRY_COMPARE(bridge.leftStickY(), -0.5);
        PlatformBridge::deliverGamepadState(0, -0.5, 0, 0, false, false);
        QTRY_VERIFY(!bridge.gamepadConnected());
        QCOMPARE(bridge.leftStickY(), 0.0);
        QCOMPARE(samples.count(), 2);
    }
    void saveRequiresMatchingBridgeConfirmation() {
        QSignalSpy saved(controller, &RemoteController::mappingSaved);
        send({{"type", "workflow_geometry"}, {"point_stride", 3},
              {"map_points", QJsonArray{0, 0, 0, 1, 2, 3}}});
        QTRY_COMPARE(controller->mapPoints().size(), 6);
        controller->saveMapping();
        const auto message = request("save_mapping");
        QVERIFY(!message.isEmpty());
        const qint64 seq = message.value("seq").toInteger();
        send({{"type", "ack"}, {"seq", seq}, {"accepted", true}});
        send({{"type", "workflow_ack"}, {"request_id", seq + 20}, {"accepted", true}, {"save_path", "/wrong.pcd"}});
        QTest::qWait(30);
        QCOMPARE(saved.count(), 0);
        // A workflow switch may clear live geometry before the save ACK arrives.
        send({{"type", "workflow_state"}, {"mode", "mapping"}});
        send({{"type", "workflow_state"}, {"mode", "idle"}});
        QTRY_VERIFY(controller->mapPoints().isEmpty());
        send({{"type", "workflow_ack"}, {"request_id", seq}, {"accepted", true}, {"save_path", "/saved.pcd"}});
        QTRY_COMPARE(saved.count(), 1);
        const auto record = saved.at(0).at(0).toMap();
        QCOMPARE(record.value("path").toString(), QString("/saved.pcd"));
        QCOMPARE(record.value("host").toString(), QString("127.0.0.1"));
        QCOMPARE(record.value("points").toList().size(), 6);
        send({{"type", "workflow_ack"}, {"request_id", seq}, {"accepted", true}, {"save_path", "/saved.pcd"}});
        QTest::qWait(30);
        QCOMPARE(saved.count(), 1);
    }
    void rejectedOrSupersededSaveCreatesNoRecord() {
        QSignalSpy saved(controller, &RemoteController::mappingSaved);
        controller->saveMapping();
        const auto message = request("save_mapping");
        QVERIFY(!message.isEmpty());
        const qint64 seq = message.value("seq").toInteger();
        send({{"type", "workflow_ack"}, {"request_id", seq}, {"accepted", false}, {"reason", "save_failed"}});
        QTRY_VERIFY_WITH_TIMEOUT(!controller->mappingSaving(), 1000);
        send({{"type", "workflow_ack"}, {"request_id", seq}, {"accepted", true}, {"save_path", "/rejected.pcd"}});
        QTest::qWait(30);
        QCOMPARE(saved.count(), 0);
        controller->stopMapping();
        QVERIFY(!request("stop_mapping").isEmpty());
        send({{"type", "workflow_ack"}, {"request_id", seq}, {"accepted", true}, {"save_path", "/stale.pcd"}});
        QTest::qWait(30);
        QCOMPARE(saved.count(), 0);
    }
    void saveSurvivesUnrelatedWorkflowRequest() {
        QSignalSpy saved(controller, &RemoteController::mappingSaved);
        controller->saveMapping();
        const qint64 save = request("save_mapping").value("seq").toInteger();
        QVERIFY(save > 0);
        controller->sendNavigationGoal(1, 2, 0);
        const qint64 goal = request("navigation_goal").value("seq").toInteger();
        QVERIFY(goal > save);
        send({{"type", "ack"}, {"seq", save}, {"accepted", true}});
        send({{"type", "workflow_ack"}, {"request_id", save}, {"accepted", true}, {"save_path", "/interleaved.pcd"}});
        QTRY_COMPARE(saved.count(), 1);
        QVERIFY(!controller->mappingSaving());
        QVERIFY(controller->actionStatus().contains(QStringLiteral("发送目标")));
        send({{"type", "workflow_ack"}, {"request_id", goal}, {"accepted", true}});
        QTRY_VERIFY(controller->actionStatus().contains(QStringLiteral("目标已接收")));
    }
    void staleGoalCannotOverrideNewerGoal() {
        controller->sendNavigationGoal(1, 2, 0);
        const qint64 first = request("navigation_goal").value("seq").toInteger();
        controller->sendNavigationGoal(3, 4, 0);
        const qint64 second = request("navigation_goal").value("seq").toInteger();
        QVERIFY(second > first);
        send({{"type", "workflow_ack"}, {"request_id", first}, {"accepted", true}});
        QTest::qWait(30);
        QVERIFY(controller->actionStatus().contains(QStringLiteral("发送目标")));
        send({{"type", "workflow_ack"}, {"request_id", second}, {"accepted", true}});
        QTRY_VERIFY(controller->actionStatus().contains(QStringLiteral("目标已接收")));
    }
    void saveRejectionSurvivesUnrelatedRequest() {
        QSignalSpy saved(controller, &RemoteController::mappingSaved);
        controller->saveMapping();
        const qint64 save = request("save_mapping").value("seq").toInteger();
        controller->sendNavigationGoal(1, 2, 0);
        QVERIFY(!request("navigation_goal").isEmpty());
        send({{"type", "workflow_ack"}, {"request_id", save}, {"accepted", false}, {"reason", "save_failed"}});
        QTRY_VERIFY_WITH_TIMEOUT(!controller->mappingSaving(), 1000);
        QVERIFY(controller->connected());
        send({{"type", "workflow_ack"}, {"request_id", save}, {"accepted", true}, {"save_path", "/late.pcd"}});
        QTest::qWait(30);
        QCOMPARE(saved.count(), 0);
    }
    void manyGoalsDoNotDiscardSaveOrAcceptOldGoal() {
        QSignalSpy saved(controller, &RemoteController::mappingSaved);
        controller->saveMapping();
        const qint64 save = request("save_mapping").value("seq").toInteger();
        QVERIFY(save > 0);
        for (int i = 0; i < 256; ++i)
            controller->sendNavigationGoal(i, 1, 0);
        qint64 first = 0;
        qint64 latest = 0;
        for (int i = 0; i < 256; ++i) {
            const qint64 sequence = request("navigation_goal").value("seq").toInteger();
            QVERIFY(sequence > 0);
            if (!first) first = sequence;
            latest = sequence;
        }
        QVERIFY(latest > first);
        send({{"type", "workflow_ack"}, {"request_id", first}, {"accepted", true}});
        send({{"type", "ack"}, {"seq", first}, {"accepted", false}, {"reason", "old_goal_error"}});
        QTest::qWait(30);
        QVERIFY(controller->actionStatus().contains(QStringLiteral("发送目标")));
        QVERIFY(controller->lastError().isEmpty());
        send({{"type", "workflow_ack"}, {"request_id", save}, {"accepted", true}, {"save_path", "/stress.pcd"}});
        QTRY_COMPARE(saved.count(), 1);
        send({{"type", "workflow_ack"}, {"request_id", latest}, {"accepted", true}});
        QTRY_VERIFY(controller->actionStatus().contains(QStringLiteral("目标已接收")));
    }
    void motionFloodDoesNotHideActionFailure() {
        send({{"type", "telemetry"}, {"seq", 20}, {"sdk_connected", true},
              {"estopped", false}, {"estop_state_current", true}});
        QTRY_VERIFY(controller->healthy() && !controller->estopped());
        controller->runHighLevelAction("stand_up");
        const qint64 action = request("stand_up", "name").value("seq").toInteger();
        QVERIFY(action > 0);
        for (int i = 0; i < 160; ++i)
            controller->setMotionTarget(i % 2 ? 0.2 : -0.2, 0, 0);
        send({{"type", "ack"}, {"seq", action}, {"accepted", false}, {"reason", "unknown_action"}});
        QTRY_VERIFY_WITH_TIMEOUT(controller->lastError().contains(QStringLiteral("不支持")), 1000);
    }
    void repeatedActionsAreSilentlyIgnoredUntilMatchingResult() {
        send({{"type", "telemetry"}, {"seq", 20}, {"sdk_connected", true},
              {"control_mode", 1}, {"estopped", false}, {"estop_state_current", true}});
        QTRY_VERIFY(controller->healthy() && !controller->estopped());
        controller->runHighLevelAction("stand_up");
        const qint64 seq = request("stand_up", "name").value("seq").toInteger();
        QVERIFY(seq > 0);
        QVERIFY(controller->actionPending());
        controller->runHighLevelAction("lie_down");
        QTest::qWait(30);
        incoming += peer->readAll();
        QVERIFY(!incoming.contains("lie_down"));
        QVERIFY(controller->lastError().isEmpty());
        send({{"type", "ack"}, {"seq", seq}, {"accepted", true}});
        send({{"type", "telemetry"}, {"seq", 21}, {"sdk_connected", true},
              {"control_mode", 1}, {"estopped", false}, {"action_result_seq", seq + 1},
              {"action_result_accepted", true}});
        QTest::qWait(50);
        QVERIFY(controller->actionPending());
        send({{"type", "telemetry"}, {"seq", 22}, {"sdk_connected", true},
              {"control_mode", 1}, {"estopped", false}, {"action_result_seq", seq},
              {"action_result_accepted", true}});
        QTRY_VERIFY_WITH_TIMEOUT(!controller->actionPending(), 400);
        send({{"type", "telemetry"}, {"seq", 23}, {"sdk_connected", true},
              {"control_mode", 1}, {"estopped", false}});
        QTRY_VERIFY(controller->healthy());
        controller->runHighLevelAction("lie_down");
        QVERIFY(!request("lie_down", "name").isEmpty());
    }
    void actionTimeoutAllowsRetryAndLateResultsStayCorrelated() {
        QTimer telemetryTimer;
        qint64 telemetrySequence = 20;
        connect(&telemetryTimer, &QTimer::timeout, this, [&] {
            send({{"type", "telemetry"}, {"seq", ++telemetrySequence}, {"sdk_connected", true},
                  {"control_mode", 1}, {"estopped", false}});
        });
        telemetryTimer.start(100);
        QTRY_VERIFY(controller->healthy() && !controller->estopped());
        controller->runHighLevelAction("stand_up");
        const qint64 seq = request("stand_up", "name").value("seq").toInteger();
        QVERIFY(seq > 0);
        QTRY_VERIFY_WITH_TIMEOUT(controller->lastError().contains(QStringLiteral("动作结果未确认")), 9500);
        QVERIFY(!controller->actionPending());
        incoming += peer->readAll();
        QVERIFY(!incoming.contains("stand_up")); // Timeout never automatically retries.
        send({{"type", "telemetry"}, {"seq", ++telemetrySequence}, {"sdk_connected", true},
              {"control_mode", 1}, {"estopped", false}, {"action_result_seq", seq},
              {"action_result_accepted", true}});
        QTRY_VERIFY(controller->lastError().isEmpty());
        controller->runHighLevelAction("lie_down");
        const qint64 retry = request("lie_down", "name").value("seq").toInteger();
        QVERIFY(retry > seq);
        QVERIFY(controller->actionPending());
        send({{"type", "telemetry"}, {"seq", ++telemetrySequence}, {"sdk_connected", true},
              {"control_mode", 1}, {"estopped", false}, {"action_result_seq", seq},
              {"action_result_accepted", true}});
        QTest::qWait(40);
        QVERIFY(controller->actionPending()); // An old result cannot finish the new request.
        send({{"type", "ack"}, {"seq", retry}, {"accepted", false}, {"reason", "action_busy"}});
        QTRY_VERIFY(!controller->actionPending());
        QVERIFY(controller->lastError().contains(QStringLiteral("仍在处理")));
        controller->runHighLevelAction("stand_up");
        QVERIFY(!request("stand_up", "name").isEmpty());
        QVERIFY(controller->actionPending());
        controller->softEstop();
        QVERIFY(!controller->actionPending());
        QVERIFY(!request("soft_estop", "name").isEmpty());
    }
    void sdkStateErrorIsActionable() {
        send({{"type", "telemetry"}, {"seq", 20}, {"sdk_connected", true},
              {"estopped", false}, {"control_mode", 0},
              {"error", "sdk_action_error_12295"}});
        QTRY_COMPARE(controller->controlMode(), 0);
        QTRY_VERIFY(controller->lastError().contains(QStringLiteral("状态切换失败")));
        QVERIFY(controller->lastError().contains(QStringLiteral("当前状态")));
    }
    void timedOutSaveIgnoresLateConfirmation() {
        QSignalSpy saved(controller, &RemoteController::mappingSaved);
        controller->saveMapping();
        const quint64 save = request("save_mapping").value("seq").toInteger();
        QVERIFY(save > 0);
        QVERIFY(QMetaObject::invokeMethod(controller, "expireWorkflowRequest", Qt::DirectConnection,
                                          Q_ARG(quint64, save)));
        QVERIFY(!controller->mappingSaving());
        QVERIFY(!controller->lastError().isEmpty());
        send({{"type", "workflow_ack"}, {"request_id", qint64(save)}, {"accepted", true}, {"save_path", "/late.pcd"}});
        QTest::qWait(30);
        QCOMPARE(saved.count(), 0);
    }
    void saveConfirmationWithoutPathIsFailure() {
        QSignalSpy saved(controller, &RemoteController::mappingSaved);
        controller->saveMapping();
        const qint64 save = request("save_mapping").value("seq").toInteger();
        send({{"type", "workflow_ack"}, {"request_id", save}, {"accepted", true}});
        QTRY_VERIFY_WITH_TIMEOUT(!controller->mappingSaving(), 1000);
        QVERIFY(!controller->lastError().isEmpty());
        QCOMPARE(saved.count(), 0);
    }
    void saveNotificationCanStartAnotherSave() {
        QSignalSpy saved(controller, &RemoteController::mappingSaved);
        send({{"type", "workflow_geometry"}, {"point_stride", 2}, {"map_points", QJsonArray{1, 2}}});
        QTRY_COMPARE(controller->mapPoints().size(), 2);
        controller->saveMapping();
        const qint64 first = request("save_mapping").value("seq").toInteger();
        send({{"type", "workflow_geometry"}, {"point_stride", 2}, {"map_points", QJsonArray{3, 4}}});
        QTRY_COMPARE(controller->mapPoints().first().toDouble(), 3.0);
        bool startedSecond = false;
        const auto connection = connect(controller, &RemoteController::workflowChanged, this, [&] {
            if (!startedSecond && !controller->mappingSaving()) {
                startedSecond = true;
                controller->saveMapping();
            }
        });
        send({{"type", "workflow_ack"}, {"request_id", first}, {"accepted", true}, {"save_path", "/first.pcd"}});
        QTRY_COMPARE(saved.count(), 1);
        const qint64 second = request("save_mapping").value("seq").toInteger();
        QVERIFY(second > first);
        send({{"type", "workflow_ack"}, {"request_id", second}, {"accepted", true}, {"save_path", "/second.pcd"}});
        QTRY_COMPARE(saved.count(), 2);
        QCOMPARE(saved.at(0).at(0).toMap().value("points").toList().first().toDouble(), 1.0);
        QCOMPARE(saved.at(1).at(0).toMap().value("points").toList().first().toDouble(), 3.0);
        disconnect(connection);
    }
    void disconnectInvalidatesPendingSave() {
        QSignalSpy saved(controller, &RemoteController::mappingSaved);
        controller->saveMapping();
        QVERIFY(!request("save_mapping").isEmpty());
        QVERIFY(controller->mappingSaving());
        controller->disconnectGateway();
        QVERIFY(!controller->mappingSaving());
        QCOMPARE(saved.count(), 0);
    }
    void successfulStopCancelsPendingSave() {
        QSignalSpy saved(controller, &RemoteController::mappingSaved);
        controller->saveMapping();
        const qint64 save = request("save_mapping").value("seq").toInteger();
        controller->stopMapping();
        const qint64 stop = request("stop_mapping").value("seq").toInteger();
        send({{"type", "ack"}, {"seq", stop}, {"accepted", true}});
        QTRY_VERIFY_WITH_TIMEOUT(!controller->mappingSaving(), 1000);
        send({{"type", "workflow_ack"}, {"request_id", save}, {"accepted", true}, {"save_path", "/late.pcd"}});
        QTest::qWait(30);
        QCOMPARE(saved.count(), 0);
    }
    void estopClearRequiresMatchingAckAndNewTelemetry() {
        QSignalSpy confirmed(controller, &RemoteController::estopClearConfirmed);
        QSignalSpy failed(controller, &RemoteController::estopClearFailed);
        send({{"type", "telemetry"}, {"seq", 100}, {"sdk_connected", true}, {"estopped", true}, {"estop_state_current", true}});
        QTRY_VERIFY(controller->estopped());
        controller->clearEstop();
        const auto message = request("clear_estop", "name");
        QVERIFY(!message.isEmpty());
        const qint64 seq = message.value("seq").toInteger();
        send({{"type", "telemetry"}, {"seq", 101}, {"sdk_connected", true}, {"estopped", false}, {"estop_state_current", true}});
        QTRY_VERIFY(!controller->estopped());
        QCOMPARE(confirmed.count(), 0);
        send({{"type", "ack"}, {"seq", seq + 1}, {"accepted", true}});
        send({{"type", "telemetry"}, {"seq", 102}, {"sdk_connected", true}, {"estopped", false}, {"estop_state_current", true}});
        QTest::qWait(40);
        QCOMPARE(confirmed.count(), 0);
        send({{"type", "ack"}, {"seq", seq}, {"accepted", true}});
        send({{"type", "telemetry"}, {"seq", 102}, {"sdk_connected", true}, {"estopped", false}, {"estop_state_current", true}});
        QTest::qWait(40);
        QCOMPARE(confirmed.count(), 0);
        send({{"type", "telemetry"}, {"seq", 103}, {"sdk_connected", true}, {"estopped", false}});
        QTest::qWait(40);
        QCOMPARE(confirmed.count(), 0);
        send({{"type", "telemetry"}, {"seq", 104}, {"sdk_connected", true}, {"estopped", false}, {"estop_state_current", true}});
        QTRY_COMPARE(confirmed.count(), 1);
        QCOMPARE(failed.count(), 0);
    }
    void estopClearInvalidatesOldRequests() {
        QSignalSpy confirmed(controller, &RemoteController::estopClearConfirmed);
        QSignalSpy failed(controller, &RemoteController::estopClearFailed);
        controller->clearEstop();
        const qint64 oldSeq = request("clear_estop", "name").value("seq").toInteger();
        QVERIFY(oldSeq > 0);
        controller->softEstop();
        send({{"type", "ack"}, {"seq", oldSeq}, {"accepted", true}});
        send({{"type", "telemetry"}, {"seq", 100}, {"sdk_connected", true}, {"estopped", false}, {"estop_state_current", true}});
        QTest::qWait(40);
        QCOMPARE(confirmed.count(), 0);
        controller->clearEstop();
        const qint64 newSeq = request("clear_estop", "name").value("seq").toInteger();
        QVERIFY(newSeq > oldSeq);
        send({{"type", "ack"}, {"seq", oldSeq}, {"accepted", true}});
        send({{"type", "telemetry"}, {"seq", 101}, {"sdk_connected", true}, {"estopped", false}, {"estop_state_current", true}});
        QTest::qWait(40);
        QCOMPARE(confirmed.count(), 0);
        send({{"type", "ack"}, {"seq", newSeq}, {"accepted", false}, {"reason", "rejected"}});
        QTRY_COMPARE(failed.count(), 1);
        send({{"type", "ack"}, {"seq", newSeq}, {"accepted", true}});
        send({{"type", "telemetry"}, {"seq", 102}, {"sdk_connected", true}, {"estopped", false}, {"estop_state_current", true}});
        QTest::qWait(40);
        QCOMPARE(confirmed.count(), 0);
        controller->clearEstop();
        QVERIFY(!request("clear_estop", "name").isEmpty());
        controller->disconnectGateway();
        QTRY_COMPARE(failed.count(), 2);
    }
    void oldGatewayCannotRequestEstopClear() {
        QSignalSpy failed(controller, &RemoteController::estopClearFailed);
        QSignalSpy updates(controller, &RemoteController::telemetryChanged);
        send({{"type", "telemetry"}, {"seq", 123}, {"sdk_connected", true}, {"estopped", true}});
        QTRY_VERIFY(updates.count() > 0);
        controller->clearEstop();
        QCOMPARE(failed.count(), 1);
        QVERIFY(controller->lastError().contains(QStringLiteral("更新网关")));
        QVERIFY(request("clear_estop", "name").isEmpty());
    }
    void estopClearExpiresBeforeLateAck() {
        QSignalSpy confirmed(controller, &RemoteController::estopClearConfirmed);
        QSignalSpy failed(controller, &RemoteController::estopClearFailed);
        qint64 telemetrySequence = 200;
        QTimer keepAlive;
        connect(&keepAlive, &QTimer::timeout, this, [&] {
            send({{"type", "telemetry"}, {"seq", telemetrySequence++},
                  {"sdk_connected", true}, {"estopped", true}, {"estop_state_current", true}});
        });
        keepAlive.start(150);
        controller->clearEstop();
        const qint64 seq = request("clear_estop", "name").value("seq").toInteger();
        QVERIFY(seq > 0);
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 5000);
        keepAlive.stop();
        send({{"type", "ack"}, {"seq", seq}, {"accepted", true}});
        send({{"type", "telemetry"}, {"seq", telemetrySequence},
              {"sdk_connected", true}, {"estopped", false}, {"estop_state_current", true}});
        QTest::qWait(50);
        QCOMPARE(confirmed.count(), 0);
    }
    void backgroundLocksNavigationBeforeDisconnect() {
        telemetry("navigation");
        QTRY_VERIFY(controller->navigationRunning());
        controller->setApplicationState(Qt::ApplicationInactive);
        const auto message = request("navigation_safety");
        QVERIFY(!message.isEmpty());
        QCOMPARE(message.value("release").toBool(true), false);
        QVERIFY(!controller->connected());
    }
    void disconnectLocksNavigation() {
        telemetry("navigation");
        QTRY_VERIFY(controller->navigationRunning());
        controller->disconnectGateway();
        const auto message = request("navigation_safety");
        QVERIFY(!message.isEmpty());
        QCOMPARE(message.value("release").toBool(true), false);
        QVERIFY(!controller->connected());
    }
};

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName("PawPilot Tests");
    app.setApplicationName("ControllerTest");
    QTemporaryDir settings;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    ControllerTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_controller.moc"
