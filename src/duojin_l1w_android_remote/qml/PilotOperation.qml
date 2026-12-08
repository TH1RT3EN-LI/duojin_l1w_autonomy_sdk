pragma ComponentBehavior: Bound
import QtQuick
import DuoJin.L1W.Remote

Item {
    id: root

    property bool goalSelected: false
    property real goalX: 0
    property real goalY: 0
    required property var library
    readonly property bool mapMain: session.mode === "mapping" || session.mode === "navigation" ? !swapped : swapped
    readonly property bool navigationReady: session.navigationContext && remote.navigationRunning && remote.workflowConnected && remote.mapGridWidth > 0 && remote.mapGridHeight > 0 && remote.cloudAgeMs >= 0 && remote.cloudAgeMs < 1500
    property bool perspective: true
    required property var platform
    required property var remote
    required property var session
    property bool swapped: false
    readonly property bool videoHealthy: video.hasVideo && video.visibleError.length === 0

    onNavigationReadyChanged: {
        if (!navigationReady)
            goalSelected = false;
    }

    Connections {
        function onModeChanged() {
            root.swapped = false;
            root.goalSelected = false;
            map.resetView();
        }

        target: root.session
    }
    Item {
        id: canvas

        anchors.bottomMargin: RemoteTheme.footerHeight
        anchors.fill: parent

        PilotMap {
            id: map

            active: root.visible && root.session.appActive
            goalVisible: root.goalSelected
            goalX: root.goalX
            goalY: root.goalY
            height: root.mapMain ? canvas.height : 180
            interactionActive: orbit.active || pinch.active
            objectName: "operationMap"
            perspective: root.session.mode === "mapping" && root.perspective
            remote: root.remote
            width: root.mapMain ? canvas.width : 272
            x: root.mapMain ? 0 : 106
            y: root.mapMain ? 0 : canvas.height - 194
            z: root.mapMain ? 0 : 2

            TapHandler {
                enabled: root.mapMain && root.session.mode === "navigation" && root.navigationReady && root.session.panel === ""

                onTapped: eventPoint => {
                    const point = map.worldAt(eventPoint.position.x, eventPoint.position.y);
                    root.goalX = point.x;
                    root.goalY = point.y;
                    root.goalSelected = true;
                }
            }
            DragHandler {
                id: orbit

                property real pitchStart: 0
                property real yawStart: 0

                enabled: root.session.mode === "mapping" && root.perspective && root.mapMain && root.session.panel === ""
                target: null

                onActiveChanged: {
                    if (active) {
                        yawStart = map.viewYaw;
                        pitchStart = map.viewPitch;
                    }
                }
                onTranslationChanged: {
                    map.orbitYaw = yawStart + translation.x * 0.25;
                    map.orbitPitch = Math.max(0, Math.min(72, pitchStart - translation.y * 0.2));
                }
            }
            PinchHandler {
                id: pinch

                property real zoomStart: 1

                enabled: root.mapMain && root.session.panel === ""
                target: null

                onActiveChanged: {
                    if (active)
                        zoomStart = map.zoom;
                }
                onActiveScaleChanged: map.zoom = zoomStart * activeScale
            }
        }
        VideoPanel {
            id: video

            hardwareSource: root.session.hardwareSource
            height: root.mapMain ? 180 - RemoteTheme.radiusS : canvas.height
            objectName: "operationVideo"
            running: root.visible && root.session.appActive && root.remote.connected
            source: root.session.cameraSource
            width: root.mapMain ? 272 : canvas.width
            x: root.mapMain ? 106 : 0
            y: root.mapMain ? canvas.height - 194 + RemoteTheme.radiusS : 0
            z: root.mapMain ? 2 : 0
        }
        Rectangle {
            color: RemoteTheme.overlay
            height: 48
            topLeftRadius: RemoteTheme.radiusS
            topRightRadius: RemoteTheme.radiusS
            width: 272
            x: 106
            y: canvas.height - 194
            z: 3

            PilotText {
                anchors.left: parent.left
                anchors.leftMargin: 12
                anchors.right: expandButton.left
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                color: RemoteTheme.textPrimary
                font.pixelSize: 16
                text: root.mapMain ? root.session.cameraLabel : qsTr("局部地图")
            }
            PilotButton {
                id: expandButton

                Accessible.name: root.mapMain ? qsTr("放大相机画面") : qsTr("放大地图")
                anchors.right: parent.right
                height: 48
                objectName: "swapViews"
                quiet: true
                width: 48

                background: Rectangle {
                    border.color: expandButton.activeFocus ? RemoteTheme.primary : "transparent"
                    border.width: 2
                    color: expandButton.down ? RemoteTheme.surfaceRaised : "transparent"
                    radius: RemoteTheme.radiusS
                }
                contentItem: Image {
                    Accessible.ignored: true
                    fillMode: Image.PreserveAspectFit
                    source: "assets/pilot/expand" + (PilotPreferences.nightMode ? "" : "-day") + ".svg"
                    sourceSize: Qt.size(48, 48)
                }

                onClicked: root.swapped = !root.swapped
            }
        }
        Rectangle {
            color: RemoteTheme.overlay
            height: 42
            radius: RemoteTheme.radiusS
            visible: root.mapMain
            width: caption.implicitWidth + 28
            x: 16
            y: 12
            z: 3

            PilotText {
                id: caption

                anchors.centerIn: parent
                color: RemoteTheme.textPrimary
                font.pixelSize: RemoteTheme.labelSize
                text: !root.mapMain ? root.session.cameraLabel + (root.videoHealthy ? "  |  " + qsTr("实时画面") : "") : root.session.mode === "remote" ? qsTr("局部地图") : root.session.mode === "mapping" ? (root.remote.mappingRunning ? qsTr("● 正在建图  |  ") + root.remote.mappingInputStatus : qsTr("建图未启动")) : qsTr("导航")
            }
        }
        Column {
            spacing: 12
            x: 14
            y: 68
            z: 4

            PilotTool {
                iconName: "home"
                objectName: "backHome"
                text: qsTr("首页")

                onClicked: root.session.navigate("home")
            }
            Repeater {
                model: [
                    {
                        key: "camera",
                        label: qsTr("相机"),
                        icon: "camera"
                    },
                    {
                        key: "actions",
                        label: qsTr("动作"),
                        icon: "actions"
                    },
                    {
                        key: "speed",
                        label: qsTr("速度"),
                        icon: "speed"
                    }
                ]

                delegate: PilotTool {
                    required property var modelData

                    iconName: modelData.icon
                    objectName: "tool_" + modelData.key
                    selected: root.session.panel === modelData.key
                    text: modelData.label

                    onClicked: root.session.openPanel(modelData.key)
                }
            }
        }
        Row {
            anchors.margins: 16
            anchors.right: parent.right
            anchors.top: parent.top
            spacing: 12
            visible: root.mapMain
            z: 3

            PilotButton {
                enabled: root.session.mode === "mapping"
                text: root.session.mode === "mapping" && root.perspective ? "3D" : "2D"
                width: 64

                onClicked: root.perspective = !root.perspective
            }
            PilotButton {
                Accessible.name: qsTr("重置视图")
                text: "◎"
                width: 52

                onClicked: map.resetView()
            }
            PilotButton {
                Accessible.name: qsTr("放大地图")
                text: "+"
                width: 52

                onClicked: map.zoom *= 1.25
            }
            PilotButton {
                Accessible.name: qsTr("缩小地图")
                text: "−"
                width: 52

                onClicked: map.zoom /= 1.25
            }
        }
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            color: RemoteTheme.overlay
            height: 48
            radius: RemoteTheme.radiusS
            visible: root.session.mode === "remote" && !root.session.canDrive && root.session.panel === ""
            width: 480
            y: 56
            z: 3

            PilotText {
                anchors.centerIn: parent
                color: RemoteTheme.warning
                font.pixelSize: RemoteTheme.labelSize
                objectName: "motionLockReason"
                text: root.session.unlockPending ? qsTr("正在等待解除停止确认…")
                    : !root.session.appActive ? qsTr("遥控不可用，应用未激活")
                    : !root.remote.connected ? qsTr("遥控不可用，控制未连接")
                    : !root.remote.healthy ? qsTr("遥控不可用，控制状态异常")
                    : !root.platform.gamepadConnected ? qsTr("遥控不可用，手柄未连接")
                    : root.remote.mappingSessionLocked ? qsTr("遥控不可用，建图作业进行中")
                    : root.remote.navigationRunning ? qsTr("遥控不可用，导航作业进行中")
                    : root.session.remoteControlLocked ? qsTr("遥控已锁定，摇杆与动作无效")
                    : (root.session.stopLatched || root.remote.estopped) ? qsTr("设备已停止")
                    : root.remote.actionPending ? (root.remote.lastError || qsTr("动作处理中，请等待"))
                    : root.session.robotLocked ? qsTr("机器狗已锁定，请选择其他动作")
                    : root.remote.robotLockStateSupported && root.remote.robotLockState === "unknown" ? qsTr("锁定状态未确认，暂无法移动")
                    : !root.session.robotMotionReady
                        ? (root.session.robotState === "passive" || root.session.robotLyingDown ? qsTr("请先选择站立，站稳后再移动") : qsTr("机器狗状态未知，暂无法移动"))
                    : !root.session.neutralSampleReady ? (root.session.sticksNeutral
                        ? qsTr("请轻推运动摇杆后回中，即可开始遥控") : qsTr("请将运动摇杆回中后继续"))
                    : qsTr("遥控暂不可用")
            }
        }
        PilotTaskCard {
            anchors.bottom: parent.bottom
            anchors.margins: 16
            anchors.right: parent.right
            goalSelected: root.goalSelected
            goalX: root.goalX
            goalY: root.goalY
            navigationReady: root.navigationReady
            remote: root.remote
            session: root.session
            visible: root.session.mode !== "remote"
            width: 294

            onGoalCleared: root.goalSelected = false
        }
        PilotDrawer {
            anchors.fill: parent
            library: root.library
            remote: root.remote
            session: root.session
            videoError: video.visibleError
            videoHealthy: root.videoHealthy
            z: 20
        }
    }
    PilotFooter {
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        height: RemoteTheme.footerHeight
        remote: root.remote
        session: root.session
    }
}
