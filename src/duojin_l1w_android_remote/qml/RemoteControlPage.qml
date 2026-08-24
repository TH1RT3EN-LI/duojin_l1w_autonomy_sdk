pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic

Item {
    id: root

    required property var remote
    required property var platform
    property bool active: false
    required property string cameraMode
    signal cameraModeRequested(string mode)
    property real forwardSpeed: 0.54
    property real lateralSpeed: 0.315
    property real yawSpeed: 0.675
    property bool sticksArmed: false
    readonly property bool actionDrawerExpanded: actionDrawer.expanded
    readonly property real effectiveForwardSpeed: Math.min(forwardSpeed, 1.2)
    readonly property real effectiveLateralSpeed: Math.min(lateralSpeed, 0.7)
    readonly property real effectiveYawSpeed: Math.min(yawSpeed, 1.5)

    function closeActionDrawer() {
        actionDrawer.expanded = false
    }
    readonly property bool controlsEnabled: active && remote.healthy && !remote.estopped
                                             && platform.gamepadConnected
                                             && !actionDrawer.expanded
    readonly property bool sticksNeutral: Math.abs(platform.leftStickX) < 0.001
                                          && Math.abs(platform.leftStickY) < 0.001
                                          && Math.abs(platform.rightStickX) < 0.001
    readonly property real forwardInput: active && platform.gamepadConnected
                                          ? -platform.leftStickY : 0
    readonly property real lateralInput: active && platform.gamepadConnected
                                          ? -platform.leftStickX : 0
    readonly property real yawInput: active && platform.gamepadConnected
                                      ? -platform.rightStickX : 0
    readonly property real forwardThrottle: controlsEnabled && sticksArmed
                                             ? forwardInput : 0
    readonly property real lateralThrottle: controlsEnabled && sticksArmed
                                             ? lateralInput : 0
    readonly property real yawThrottle: controlsEnabled && sticksArmed
                                         ? yawInput : 0

    function updateMotion() {
        if (!controlsEnabled) {
            remote.stopMotion()
            return
        }
        if (!sticksArmed) {
            if (sticksNeutral)
                sticksArmed = true
            remote.stopMotion()
            return
        }
        remote.setMotionTarget(forwardThrottle * effectiveForwardSpeed,
                               lateralThrottle * effectiveLateralSpeed,
                               yawThrottle * effectiveYawSpeed)
    }

    onActiveChanged: {
        sticksArmed = false
        if (!active) {
            actionDrawer.expanded = false
            remote.stopMotion()
        } else {
            updateMotion()
        }
    }
    onControlsEnabledChanged: {
        if (!controlsEnabled) {
            sticksArmed = false
            remote.stopMotion()
        } else {
            updateMotion()
        }
    }

    Connections {
        target: root.platform
        function onGamepadChanged() { root.updateMotion() }
        function onValveToggleRequested() {
            if (root.active)
                root.remote.toggleValve()
        }
    }

    VideoPanel {
        id: videoPanel

        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: Math.min(parent.width, parent.height * 16 / 9)
        height: width * 9 / 16
        source: root.cameraMode === "mono" ? root.remote.cameraUrl
                : root.cameraMode === "d435Rgb" ? root.remote.d435RgbUrl
                : root.cameraMode === "d435Depth" ? root.remote.depthCameraUrl
                : root.cameraMode === "d435Infra1" ? root.remote.d435Infra1Url
                : root.cameraMode === "d435Infra2" ? root.remote.d435Infra2Url
                : root.cameraMode === "d435PointCloud" ? root.remote.d435PointCloudUrl
                : root.cameraMode === "thermal" ? root.remote.thermalCameraUrl
                : root.remote.d435RgbUrl
        // Keep exactly one selected stream alive, and only during an authenticated
        // control session on the visible remote page.
        running: root.active && root.remote.connected
    }

    CameraSelector {
        anchors.left: videoPanel.left
        anchors.top: videoPanel.top
        anchors.leftMargin: 18
        anchors.topMargin: 18
        z: 20
        visible: root.cameraMode.startsWith("d435")
        remote: root.remote
        mode: root.cameraMode
        onModeRequested: mode => root.cameraModeRequested(mode)
    }

    SpeedDashboard {
        id: speedDashboard
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.leftMargin: Math.max(0, (videoPanel.x - width) / 2)
        anchors.topMargin: Math.max(8, (parent.height - 76 - 12 - height) / 2)
        width: implicitWidth
        height: implicitHeight
        z: 10
        forwardThrottle: root.forwardInput
        lateralThrottle: root.lateralInput
        yawThrottle: root.yawInput
        forwardSpeed: root.effectiveForwardSpeed
        lateralSpeed: root.effectiveLateralSpeed
        yawSpeed: root.effectiveYawSpeed
    }

    ValveSwitch {
        anchors.horizontalCenter: speedDashboard.horizontalCenter
        anchors.top: speedDashboard.bottom
        anchors.topMargin: 16
        z: 10
        enabled: root.active && root.remote.connected
        valveOpen: root.remote.valveOpen
        commandPending: root.remote.valveCommandPending
        onToggleRequested: root.remote.toggleValve()
    }

    MouseArea {
        anchors.fill: parent
        visible: root.actionDrawerExpanded
        z: 9
        acceptedButtons: Qt.LeftButton
        onClicked: root.closeActionDrawer()
    }

    ActionDrawer {
        id: actionDrawer

        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.leftMargin: Math.max(0, (videoPanel.x - 76) / 2)
        anchors.bottomMargin: 8
        width: implicitWidth
        height: implicitHeight
        z: 10
        remote: root.remote
        alignLeft: true
        forwardSpeed: root.forwardSpeed
        lateralSpeed: root.lateralSpeed
        yawSpeed: root.yawSpeed
        onSpeedLimitsChanged: function(forward, lateral, yaw) {
            root.forwardSpeed = forward
            root.lateralSpeed = lateral
            root.yawSpeed = yaw
            root.updateMotion()
        }
    }

}
