pragma ComponentBehavior: Bound
import QtQuick
import DuoJin.L1W.Remote

Item {
    id: root

    property bool appActive: true
    property bool armed: false
    // Evidence from the latest real, uninterrupted gamepad sample, including
    // samples received outside the remote page. Synthetic zeroes never count.
    property bool physicalNeutralKnown: false
    readonly property string cameraLabel: (cameraOptions.find(camera => camera.key === root.cameraMode) || cameraOptions[0]).label
    property string cameraMode: "mono"
    readonly property var cameraOptions: [
        {
            key: "mono",
            label: qsTr("单目相机")
        },
        {
            key: "d435Rgb",
            label: qsTr("彩色相机")
        },
        {
            key: "d435Depth",
            label: qsTr("深度相机")
        },
        {
            key: "d435Infra1",
            label: qsTr("红外相机（左）")
        },
        {
            key: "d435Infra2",
            label: qsTr("红外相机（右）")
        },
        {
            key: "d435PointCloud",
            label: qsTr("相机点云")
        }
    ]
    readonly property url cameraSource: cameraMode === "mono" ? remote.cameraUrl : cameraMode === "d435Rgb" ? remote.d435RgbUrl : cameraMode === "d435Depth" ? remote.depthCameraUrl : cameraMode === "d435Infra1" ? remote.d435Infra1Url : cameraMode === "d435Infra2" ? remote.d435Infra2Url : remote.d435PointCloudUrl
    // Feedback modes verified against the deployed ARM64 L1W SDK. Both move()
    // and crawl() use mode 18; crawl command ID 17 is not a feedback mode.
    // See docs/DPilot站立状态排查-20261121.md for the binary audit and probe.
    readonly property string robotState: {
        switch (remote.controlMode) {
        case 0: return "passive";
        case 1: return "stand";
        case 18: return "locomotion";
        case 51: return "lie_down";
        default: return "unknown";
        }
    }
    readonly property bool robotLyingDown: robotState === "lie_down" || remote.lieDownActive
    readonly property bool confirmedCrawl: remote.crawlSessionActive && remote.motionMode === "crawl" && robotState === "locomotion" && !robotLyingDown
    readonly property bool robotLocked: remote.robotLockStateSupported && remote.robotLockState === "locked"
    readonly property bool robotMotionReady: (!remote.robotLockStateSupported || remote.robotLockState === "unlocked")
        && !robotLyingDown && (robotState === "stand" || robotState === "locomotion")
    readonly property bool canDrive: motionContext && robotMotionReady && !remote.actionPending && armed && !remoteControlLocked && !stopLatched && !remote.estopped && !unlockPending
    readonly property bool canUnlock: appActive && operational && mode === "remote" && remote.actionChannelAvailable && !remote.mappingSessionLocked && !remote.navigationRunning
    readonly property real commandForward: canDrive ? forwardTarget() : 0
    readonly property real commandLateral: canDrive ? lateralTarget() : 0
    readonly property real commandYaw: canDrive ? yawTarget() : 0
    readonly property url hardwareSource: cameraMode === "mono" ? remote.monoRelayUrl : cameraSource
    property int mappingSeconds: 0
    property string mode: "remote"
    readonly property bool controlContext: appActive && operational && mode === "remote" && remote.connected && remote.healthy && platform.gamepadConnected && !remote.mappingSessionLocked && !remote.navigationRunning
    readonly property bool motionContext: controlContext && panel !== "actions"
    readonly property bool navigationAvailable: remote.programs.some(p => p.id === "navigation")
    readonly property bool navigationContext: appActive && operational && mode === "navigation" && panel === "" && remote.healthy && remote.workflowConnected
    property bool navigationLockPending: false
    property bool neutralSampleReady: false
    property string notice: ""
    readonly property bool operational: page === "operation"
    property string page: "home"
    property string panel: ""
    required property var platform
    required property var remote
    property bool remoteControlLocked: false
    property var savedRecord: ({})
    property string settingsTab: "connection"
    property bool stopLatched: false
    readonly property bool sticksNeutral: Math.abs(platform.leftStickX) < 0.001 && Math.abs(platform.leftStickY) < 0.001 && Math.abs(platform.rightStickX) < 0.001
    property bool unlockPending: false

    Component.onCompleted: platform.setGamepadInputLocked(remoteControlLocked)
    onRemoteControlLockedChanged: platform.setGamepadInputLocked(remoteControlLocked)

    readonly property bool canRequestStand: appActive && operational && mode === "remote" && remote.connected
        && remote.actionChannelAvailable && (remote.healthy || robotLocked) && remote.actionResultsSupported
        && !remote.actionPending && !remote.estopped && !stopLatched && !unlockPending && !remoteControlLocked
        && !remote.mappingSessionLocked && !remote.navigationRunning && (robotLocked || remote.controlMode >= 0)
        && remote.highLevelActions.some(action => action.id === "stand_up")

    function requestStand() {
        if (canRequestStand)
            remote.runHighLevelAction("stand_up")
    }

    readonly property real maxForwardSpeed: 1.5
    readonly property real maxLateralSpeed: 1.0
    readonly property real maxYawSpeed: 1.8

    function forwardTarget() {
        const value = -platform.leftStickY * Math.min(remote.expandedSpeedLimits ? maxForwardSpeed : 1.2, Math.max(0.1, PilotPreferences.forwardLimit));
        return Math.abs(value) < (remote.motionMode === "crawl" ? 0.1 : 0.05) ? 0 : value;
    }
    function lateralTarget() {
        const limit = remote.motionMode === "crawl" ? 0.5 : (remote.expandedSpeedLimits ? maxLateralSpeed : 0.7);
        const value = -platform.leftStickX * Math.min(limit, Math.max(0.1, PilotPreferences.lateralLimit));
        return Math.abs(value) < 0.1 ? 0 : value;
    }
    function yawTarget() {
        const limit = remote.motionMode === "crawl" ? 1.0 : (remote.expandedSpeedLimits ? maxYawSpeed : 1.5);
        const value = -platform.rightStickX * Math.min(limit, Math.max(0.1, PilotPreferences.yawLimit));
        return Math.abs(value) < 0.1 ? 0 : value;
    }
    signal unavailableRequested()
    function unavailableMode(value) {
        if (value === "mapping" || value === "navigation") {
            unavailableRequested();
            return true;
        }
        return false;
    }
    function enter(value) {
        if (unavailableMode(value)) return;
        if (!remote.connected) {
            notice = qsTr("请先连接设备，再进入作业");
            return;
        }
        suspendMotion();
        panel = "";
        mode = value;
        page = "operation";
        restoreKnownNeutral();
        armWhenNeutral();
    }
    function restoreKnownNeutral() {
        if (appActive && remote.connected && platform.gamepadConnected && physicalNeutralKnown && sticksNeutral)
            neutralSampleReady = true;
    }
    function lockMotion() {
        platform.invalidateGamepadSamples();
        neutralSampleReady = false;
        armed = false;
        remote.stopMotion();
    }
    function pauseMotion() {
        // UI pauses preserve a known centered stick. A stick moved while
        // paused must return to center before a later input can drive.
        neutralSampleReady = neutralSampleReady && sticksNeutral;
        armed = false;
        remote.stopMotion();
    }
    function cancelUnlock() {
        if (unlockPending)
            remote.cancelEstopClear();
        unlockPending = false;
        unlockTimer.stop();
    }
    function lockNavigation() {
        if (!remote.navigationRunning || !remote.connected || navigationLockPending)
            return;
        navigationLockPending = true;
        remote.setNavigationSafetyReleased(false);
    }
    function navigate(destination) {
        if (destination === "operation" && !remote.connected) {
            notice = qsTr("请先连接设备，再进入作业");
            return;
        }
        suspendMotion();
        panel = "";
        page = destination;
    }
    function openPanel(value) {
        panel = panel === value ? "" : value;
        armWhenNeutral();
    }
    function selectMode(value) {
        if (unavailableMode(value)) return;
        if (mode === value)
            return;
        suspendMotion();
        panel = "";
        mode = value;
        restoreKnownNeutral();
        armWhenNeutral();
    }
    function stop() {
        cancelUnlock();
        stopLatched = true;
        platform.invalidateGamepadSamples();
        pauseMotion();
        remote.softEstop();
        if (remote.navigationRunning)
            remote.setNavigationSafetyReleased(false);
    }
    function suspendMotion() {
        lockMotion();
        lockNavigation();
    }
    function toggleRemoteControlLock() {
        platform.invalidateGamepadSamples();
        remoteControlLocked = !remoteControlLocked;
        if (remoteControlLocked) {
            pauseMotion();
        } else {
            armWhenNeutral();
        }
    }
    function armWhenNeutral() {
        if (motionContext && robotMotionReady && !remote.actionPending && !remoteControlLocked && !stopLatched
                && !remote.estopped && !unlockPending && neutralSampleReady && sticksNeutral)
            armed = true;
    }
    function unlock() {
        if (!canUnlock || unlockPending || (!stopLatched && !remote.estopped))
            return;
        platform.invalidateGamepadSamples();
        pauseMotion();
        stopLatched = true;
        unlockPending = true;
        unlockTimer.restart();
        remote.clearEstop();
    }
    function updateMotion() {
        if (!motionContext || !robotMotionReady || remote.actionPending || remoteControlLocked
                || stopLatched || remote.estopped || unlockPending) {
            pauseMotion();
            return;
        }
        if (!armed)
            armWhenNeutral();
        if (!canDrive) {
            remote.stopMotion();
            return;
        }
        // Read the complete platform snapshot directly. The three display
        // bindings can update separately for one gamepadChanged signal.
        remote.setMotionTarget(forwardTarget(), lateralTarget(), yawTarget());
    }

    onAppActiveChanged: {
        if (!appActive) {
            physicalNeutralKnown = false;
            suspendMotion();
        }
    }
    onControlContextChanged: {
        if (!controlContext)
            lockMotion();
        else {
            armWhenNeutral();
        }
    }
    onMotionContextChanged: {
        if (!motionContext)
            pauseMotion();
        else
            armWhenNeutral();
    }
    onCanUnlockChanged: {
        if (!canUnlock)
            cancelUnlock();
    }
    onRobotMotionReadyChanged: {
        if (!robotMotionReady) {
            platform.invalidateGamepadSamples();
            pauseMotion();
        } else {
            armWhenNeutral();
        }
    }
    onNavigationContextChanged: {
        if (!navigationContext)
            lockNavigation();
    }

    Timer {
        id: unlockTimer

        interval: 4000

        onTriggered: {
            root.cancelUnlock();
            root.notice = qsTr("解除停止未确认，请检查设备状态");
        }
    }
    Timer {
        interval: 1000
        repeat: true
        running: root.remote.mappingRunning

        onTriggered: root.mappingSeconds++
    }
    Connections {
        function onForwardLimitChanged() { root.updateMotion(); }
        function onLateralLimitChanged() { root.updateMotion(); }
        function onYawLimitChanged() { root.updateMotion(); }

        target: PilotPreferences
    }
    Connections {
        function onGamepadChanged() {
            if (root.page === "home")
                return;
            root.updateMotion();
        }
        function onGamepadInputInvalidated() {
            root.physicalNeutralKnown = false;
            root.lockMotion();
        }
        function onGamepadSample() {
            if (!root.appActive || !root.platform.gamepadConnected) {
                root.physicalNeutralKnown = false;
                return;
            }
            root.physicalNeutralKnown = root.sticksNeutral;
            if (!root.controlContext)
                return;
            if (root.sticksNeutral) {
                root.neutralSampleReady = true;
                root.armWhenNeutral();
            }
        }
        function onNavigationDrawerStepRequested(direction) {
            if (root.remoteControlLocked)
                return;
            if (direction < 0)
                root.openPanel("");
            else if (root.operational)
                root.openPanel("actions");
        }
        function onNavigationStepRequested(direction) {
            if (!root.operational || root.remoteControlLocked)
                return;
            const modes = ["remote", "arm"];
            const index = modes.indexOf(root.mode);
            root.selectMode(modes[(index + (direction < 0 ? modes.length - 1 : 1)) % modes.length]);
        }

        target: root.platform
    }
    Connections {
        function onActionPendingChanged() {
            if (root.remote.actionPending) {
                root.platform.invalidateGamepadSamples();
                root.pauseMotion();
            } else {
                root.armWhenNeutral();
            }
        }
        function onConnectionStateChanged() {
            if (!root.remote.connected) {
                root.navigationLockPending = false;
                root.neutralSampleReady = false;
            }
        }
        function onTelemetryChanged() {
            if (root.remote.estopped && root.remote.healthy && !root.unlockPending && !root.stopLatched) {
                root.stopLatched = true;
                root.platform.invalidateGamepadSamples();
                root.pauseMotion();
            }
        }
        function onEstopClearConfirmed() {
            if (root.unlockPending && !root.remote.estopped) {
                root.unlockPending = false;
                unlockTimer.stop();
                root.stopLatched = false;
                root.armWhenNeutral();
            }
        }
        function onEstopClearFailed() {
            if (root.unlockPending) {
                root.cancelUnlock();
                root.notice = root.remote.lastError || qsTr("解除停止未确认，请检查设备状态");
            }
        }
        function onWorkflowChanged() {
            if (!root.remote.navigationSafetyReleased)
                root.navigationLockPending = false;
            else if (!root.navigationContext)
                root.lockNavigation();
        }

        target: root.remote
    }
}
