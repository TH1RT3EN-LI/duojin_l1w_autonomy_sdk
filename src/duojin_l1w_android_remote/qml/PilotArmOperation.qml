pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DuoJin.L1W.Remote

Item {
    id: root
    required property var handover
    required property var remote
    required property var session
    property string panel: ""
    property bool videoShown: true
    property bool restartConfirm: false
    property bool batteryBoxOpen: false
    property bool jointExpanded: true
    property bool modeDialogOpen: false
    property int modeSelection: -1
    property bool modeSubmitted: false
    readonly property var actualGravity: !handover.armActionsStale && !handover.armModePending ? handover.armActions.gravity_mode : undefined
    readonly property bool controllerFault: !handover.armActionsStale && handover.armActions.connected === true
                                             && (handover.armActions.control_state === "HARD_DISABLED"
                                                 || handover.armActions.control_state === "HARD_DISABLE_UNCONFIRMED")
    readonly property var recovery: !handover.armActionsStale ? (handover.armActions.recovery || ({})) : ({})
    readonly property bool current: handover.connected && !handover.stale
    readonly property var vision: current ? handover.status : ({})
    readonly property var gripper: !handover.gripperStale ? handover.gripper : ({})
    property bool jogSelected: false
    property bool jogCentered: false
    property bool jogStarted: false
    property bool jogAttitude: false
    readonly property var pad: session.platform
    readonly property bool jogContext: visible && session.appActive && handover.controlContext
            && !session.remoteControlLocked && !remote.estopped && !restartConfirm && !modeDialogOpen
            && !batteryBoxOpen && panel === "" && actualGravity === false
            && handover.armActions.cartesian_jog === true && handover.armActions.control_state === "RUNNING"
            && handover.armActions.ready === true && pad && pad.gamepadConnected
    function centered() {
        return [pad.leftStickX, pad.leftStickY, pad.rightStickX, pad.rightStickY].every(v => v === 0)
    }
    function leaveJog() {
        if (!jogSelected) return
        jogSelected = false
        jogStarted = false
        jogCentered = false
        jogAttitude = false
        pad.setJogShoulder(false, false)
        handover.endArmJog()
    }
    onJogContextChanged: if (!jogContext) leaveJog()
    Component.onDestruction: leaveJog()
    Connections {
        target: root.pad || null
        ignoreUnknownSignals: true
        function onGamepadInputInvalidated() { root.leaveJog() }
        function onGamepadSample() {
            if (root.jogSelected && root.centered()) root.jogCentered = true
        }
        function onArmChordRequested(stop) {
            if (!root.visible || !root.session.appActive || !root.handover.controlContext) return
            if (stop) {
                if (!PilotPreferences.fourShoulderStop) return
                root.leaveJog()
                if (root.handover.armCanStop) root.handover.stopArm()
                else root.session.notice = qsTr("机械臂停止不可用")
                return
            }
            if (!PilotPreferences.zeroShoulder || root.session.remoteControlLocked
                    || root.modeDialogOpen || root.restartConfirm) return
            if (!root.handover.armCanCommand || root.jogSelected) {
                root.session.notice = qsTr("机械臂当前无法归零")
                return
            }
            const options = root.handover.armActions.speed_options_rad_s ?? []
            root.handover.commandArmAction("zero", false, options.length ? PilotPreferences.armPresetSpeed : 0)
            root.session.notice = root.handover.armActionPending ? qsTr("正在发送机械臂归零指令")
                                  : qsTr("当前模式、速度或归零配置不可用")
        }
        function onJogShoulderChanged(down) {
            if (!root.jogSelected || down === root.jogAttitude) return
            root.jogAttitude = down
            root.jogCentered = root.jogCentered && root.centered()
            if (root.jogStarted) root.handover.jogArm(down, 0, 0, 0, 0)
        }
    }
    Timer {
        interval: 50
        running: root.jogSelected && root.jogContext
        repeat: true
        onTriggered: {
            if (!root.jogCentered) {
                if (root.jogStarted) root.handover.jogArm(root.jogAttitude, 0, 0, 0, 0)
                return
            }
            root.jogStarted = true
            const p = root.pad
            root.handover.jogArm(root.jogAttitude, Math.round(1000*p.leftStickX), Math.round(1000*p.leftStickY),
                                Math.round(1000*p.rightStickX), Math.round(1000*p.rightStickY))
        }
    }
    signal drawerOpened()
    signal backgroundTapped()
    onVisibleChanged: {
        if (!visible) {
            restartConfirm = false
            modeDialogOpen = false
            remote.setBatteryBuzzerHeld(false)
        }
    }
    Connections {
        target: root.handover
        ignoreUnknownSignals: true
        function onJogEnded(reason) {
            root.leaveJog()
            if (reason) root.session.notice = reason
        }
        function onControlChanged() { if (!root.handover.controlContext) { root.restartConfirm = false; root.modeDialogOpen = false } }
    }

    function closePanel() { panel = "" }
    function togglePanel(name) {
        panel = panel === name ? "" : name;
        if (panel !== "") drawerOpened();
    }
    function metric(key, suffix, digits) {
        const value = vision[key];
        return current && typeof value === "number" && isFinite(value) && value >= 0
                ? value.toFixed(digits) + suffix : "—";
    }
    function gripperText() {
        if (handover.gripperStale || gripper.connected === undefined) return qsTr("未知");
        if (!gripper.connected) return qsTr("未连接");
        if (typeof gripper.feedback_fresh !== "boolean") return qsTr("反馈不可用");
        if (!gripper.feedback_fresh) return qsTr("反馈过期");
        return gripper.ready ? qsTr("已就绪") : qsTr("未就绪");
    }
    function opening(value) {
        return typeof value === "number" && Number.isFinite(value) && value >= 0 && value <= 1
            ? qsTr("%1%").arg(Math.round(value * 100)) : qsTr("未知");
    }
    Item {
        id: canvas
        anchors.fill: parent
        clip: true
        VideoPanel {
            id: video
            anchors.fill: parent
            objectName: "handoverVideo"
            running: root.videoShown && root.visible && root.session.appActive && root.handover.running
            showErrorOverlay: false
            showLoadingIndicator: false
            source: root.videoShown ? root.handover.videoUrl : ""
            visible: root.videoShown
        }
        Rectangle {
            anchors.fill: parent
            color: RemoteTheme.videoBackground
            visible: !root.videoShown
            PilotText { anchors.centerIn: parent; color: RemoteTheme.textMuted; text: qsTr("画面已隐藏") }
        }
        MouseArea {
            objectName: "armBackgroundDismiss"
            anchors.fill: parent
            enabled: root.panel !== "" || root.batteryBoxOpen || root.restartConfirm
            onClicked: {
                root.closePanel();
                root.restartConfirm = false;
                root.backgroundTapped();
            }
        }
        Column {
            x: 14
            y: 16
            spacing: 12
            z: 3
            PilotTool { iconName: "home"; objectName: "armBackHome"; text: qsTr("首页"); onClicked: root.session.navigate("home") }
            PilotTool { iconName: "camera"; objectName: "armVideoButton"; text: qsTr("视频"); selected: root.panel === "video"; onClicked: root.togglePanel("video") }
            PilotTool { iconName: "actions"; objectName: "armActionsButton"; text: qsTr("动作"); selected: root.panel === "actions"; onClicked: root.togglePanel("actions") }
            PilotTool { iconName: "gripper"; objectName: "armGripperButton"; text: qsTr("夹爪"); selected: root.panel === "gripper"; onClicked: root.togglePanel("gripper") }
            PilotTool {
                iconName: root.actualGravity === true ? "gravity" : root.actualGravity === false ? "mode-position" : "mode-unknown"
                objectName: "armGravityMode"
                text: qsTr("模式")
                Accessible.name: root.actualGravity === true ? qsTr("模式：重力补偿") : root.actualGravity === false ? qsTr("模式：位置模式") : qsTr("模式：未知")
                enabled: root.handover.armCanCommand
                opacity: enabled ? 1 : 0.45
                onClicked: {
                    root.closePanel(); root.restartConfirm = false; root.backgroundTapped();
                    root.modeSelection = -1; root.modeSubmitted = false; root.modeDialogOpen = true;
                }
            }
            PilotTool {
                iconName: "restart"
                objectName: "armRestartAction"
                text: qsTr("重启")
                Accessible.name: qsTr("重启机械臂")
                enabled: root.handover.controlContext && !root.handover.armStartPending
                         && !root.handover.armStartupStale && root.handover.armStartup.service_state === "active"
                         && root.handover.armStartup.adapter_count === 1
                opacity: enabled ? 1 : 0.45
                onClicked: root.restartConfirm = true
            }
        }
        PilotButton {
            objectName: "armJogToggle"
            x: 166
            y: 16
            z: 5
            visible: root.handover.armActions.cartesian_jog === true && root.panel === "" && !root.modeDialogOpen
            enabled: root.jogSelected || (root.jogContext && root.handover.armCanCommand)
            text: root.jogSelected ? (!root.jogCentered ? qsTr("轻拨双杆再归中") :
                   root.handover.jogLimited ? qsTr("方向受限 · 退出") :
                   root.jogAttitude ? qsTr("姿态点动 · 退出") : qsTr("位置点动 · 退出")) : qsTr("双杆点动")
            onClicked: {
                if (root.jogSelected) { root.leaveJog(); return }
                root.jogSelected = true
                root.pad.invalidateGamepadSamples()
                root.jogCentered = false
                root.pad.setJogShoulder(true, PilotPreferences.gripperShortcut === "R1")
            }
        }
        Button {
            id: buzzerButton
            objectName: "armBuzzerButton"
            x: 106
            y: 16
            z: 3
            width: 48
            height: 48
            Accessible.name: qsTr("按住鸣响电池盒蜂鸣器")
            enabled: root.session.appActive && root.remote.connected
                     && root.remote.telemetryAgeMs >= 0 && root.remote.telemetryAgeMs <= 2000
                     && root.remote.batteryBox.buzzer_hold_ready === true
            onPressedChanged: root.remote.setBatteryBuzzerHeld(pressed && enabled)
            onCanceled: root.remote.setBatteryBuzzerHeld(false)
            onEnabledChanged: if (!enabled) root.remote.setBatteryBuzzerHeld(false)
            Component.onDestruction: if (root.remote) root.remote.setBatteryBuzzerHeld(false)
            background: Rectangle {
                radius: RemoteTheme.radiusS
                color: buzzerButton.down ? RemoteTheme.selectedFill : RemoteTheme.overlay
                border.width: buzzerButton.activeFocus ? 2 : 0
                border.color: RemoteTheme.primary
            }
            contentItem: Image {
                source: "assets/pilot/speaker" + (PilotPreferences.nightMode ? "" : "-day") + ".svg"
                sourceSize: Qt.size(24, 24)
                fillMode: Image.PreserveAspectFit
                opacity: buzzerButton.enabled ? 1 : 0.45
                Accessible.ignored: true
            }
        }
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 16
            z: 3
            width: 400
            height: 48
            radius: RemoteTheme.radiusS
            color: RemoteTheme.overlay
            visible: !root.current || root.vision.preview_stalled === true
            PilotText {
                anchors.centerIn: parent
                color: RemoteTheme.warning
                font.pixelSize: RemoteTheme.labelSize
                text: !root.current ? qsTr("交接服务未连接或状态已过期") : qsTr("预览画面已停滞")
            }
        }
        Rectangle {
            id: recoveryPrompt
            objectName: "armRecoveryPrompt"
            anchors.horizontalCenter: parent.horizontalCenter
            y: armStartupPrompt.visible ? armStartupPrompt.y + armStartupPrompt.height + 12 : 76
            z: 4
            width: Math.min(parent.width - 250, 430)
            height: recoveryText.implicitHeight + 24
            radius: RemoteTheme.radiusM
            color: RemoteTheme.overlay
            visible: root.recovery.state === "stop_countdown" || root.recovery.state === "inhibited"
                     || root.recovery.state === "returning" || root.recovery.low_voltage_latched === true
            PilotText {
                id: recoveryText
                objectName: "armRecoveryText"
                anchors.fill: parent
                anchors.margins: 12
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.Wrap
                color: RemoteTheme.warning
                text: root.recovery.low_voltage_latched === true ? qsTr("电池电压过低，机械臂运动已锁定")
                      : root.recovery.state === "stop_countdown" && typeof root.recovery.seconds_remaining === "number"
                        ? qsTr("已停止并保持 · %1 秒后尝试归零").arg(Math.max(0, Math.ceil(root.recovery.seconds_remaining)))
                      : root.recovery.state === "returning" ? qsTr("正在自动归零")
                      : qsTr("保持中：自动归零的安全条件未确认")
            }
        }
        PilotArmMetrics {
            anchors.left: parent.left
            anchors.leftMargin: 106
            anchors.right: parent.right
            anchors.rightMargin: 106
            anchors.bottom: parent.bottom
            anchors.bottomMargin: root.jointExpanded ? 164 : 76
            current: root.current
            vision: root.vision
            loopText: jointTelemetry.loopText
            feedbackText: jointTelemetry.worstAgeText
            z: 3
        }
        PilotArmJointTelemetry {
            id: jointTelemetry
            anchors.left: parent.left
            anchors.leftMargin: 106
            anchors.right: parent.right
            anchors.rightMargin: 106
            anchors.bottom: parent.bottom
            anchors.bottomMargin: root.jointExpanded ? 16 : -height - 8
            handover: root.handover
            z: 3
            Behavior on anchors.bottomMargin { NumberAnimation { duration: PilotPreferences.reduceMotion ? 0 : 180 } }
        }
        Button {
            id: jointToggle
            objectName: "armJointToggle"
            anchors.left: parent.left
            anchors.leftMargin: 28
            anchors.bottom: parent.bottom
            anchors.bottomMargin: root.jointExpanded ? 62 : 16
            width: 48
            height: 48
            z: 3
            Accessible.name: root.jointExpanded ? qsTr("收起关节数据") : qsTr("展开关节数据")
            onClicked: root.jointExpanded = !root.jointExpanded
            background: Rectangle { radius: RemoteTheme.radiusS; color: jointToggle.down ? RemoteTheme.selectedFill : RemoteTheme.overlay }
            contentItem: Image {
                source: "assets/pilot/triangle-down" + (PilotPreferences.nightMode ? "" : "-day") + ".svg"
                sourceSize: Qt.size(24, 24)
                fillMode: Image.PreserveAspectFit
                rotation: root.jointExpanded ? 0 : 180
            }
        }
        PilotArmCollisionStatus {
            visible: !root.modeDialogOpen
            anchors.right: parent.right
            anchors.rightMargin: root.panel === "" && !root.modeDialogOpen ? 16 : 368
            y: 16
            handover: root.handover
            z: 3
        }
        Rectangle {
            id: armStartupPrompt
            objectName: "armStartupPrompt"
            anchors.horizontalCenter: parent.horizontalCenter
            y: 76
            z: 4
            width: 420
            height: startContents.implicitHeight + 28
            radius: RemoteTheme.radiusM
            color: RemoteTheme.overlay
            visible: root.handover.armStartPending || (!root.handover.armStartupStale && root.handover.armStartup.adapter_count === 1
                     && (root.handover.armStartup.service_state !== "active" || root.controllerFault || root.restartConfirm))
            ColumnLayout {
                id: startContents
                anchors.fill: parent
                anchors.margins: 14
                spacing: 8
                PilotText {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: root.restartConfirm ? qsTr("重启会停止当前控制、使能机械臂并张开夹爪。请确认机械臂已支撑且夹爪周围无障碍。")
                          : root.controllerFault ? qsTr("机械臂控制器发生故障，请检查供电和急停后重启。")
                          : qsTr("检测到 USB-CAN。启动会使能机械臂并张开夹爪。")
                }
                PilotText {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    visible: root.handover.armStartup.service_state === "failed" || root.handover.armStartError.length > 0
                    text: root.handover.armStartup.service_state === "failed"
                          ? qsTr("机械臂启动失败，请检查供电和急停。几秒后可重新启动。")
                          : root.handover.armStartError
                    color: root.handover.armStartup.service_state === "failed" ? RemoteTheme.warning : RemoteTheme.textMuted
                }
                PilotButton {
                    objectName: "armStartButton"
                    Layout.fillWidth: true
                    visible: !root.restartConfirm
                    text: root.handover.armStartPending ? qsTr("启动或重启中…")
                          : root.handover.armStartup.service_state === "active" ? qsTr("重启机械臂") : qsTr("启动机械臂")
                    enabled: root.handover.controlContext && !root.handover.armStartPending
                             && (root.handover.armStartup.can_start === true || root.handover.armStartup.service_state === "active")
                    onClicked: {
                        if (root.handover.armStartup.service_state === "active") root.restartConfirm = true
                        else root.handover.startArm()
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    visible: root.restartConfirm
                    PilotButton { objectName: "armRestartCancel"; Layout.fillWidth: true; text: qsTr("取消"); onClicked: root.restartConfirm = false }
                    HoldActionButton {
                        objectName: "armRestartConfirm"
                        Layout.fillWidth: true
                        text: qsTr("长按确认重启")
                        holdDuration: 1200
                        enabled: root.handover.controlContext && !root.handover.armStartPending
                                 && !root.handover.armStartupStale && root.handover.armStartup.service_state === "active"
                                 && root.handover.armStartup.adapter_count === 1
                        onTriggered: { root.restartConfirm = false; root.handover.restartArm() }
                    }
                }
            }
        }
        Item {
            anchors.fill: parent
            z: 10
            visible: root.modeDialogOpen
            MouseArea { anchors.fill: parent; onClicked: root.modeDialogOpen = false }
            Rectangle {
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 16
                width: Math.min(340, parent.width - 32)
                height: Math.min(parent.height - 32, modeContents.implicitHeight + 32)
                radius: RemoteTheme.radiusM
                color: RemoteTheme.overlay
                MouseArea { anchors.fill: parent }
                ColumnLayout {
                    id: modeContents
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 14
                    RowLayout {
                        Layout.fillWidth: true; spacing: 14
                        PilotButton {
                            objectName: "armModePosition"; Layout.fillWidth: true; text: qsTr("P  位置模式")
                            foregroundColor: root.actualGravity === false ? RemoteTheme.success : RemoteTheme.textPrimary
                            Accessible.name: root.actualGravity === false ? qsTr("位置模式，当前模式") : qsTr("位置模式")
                            selected: root.modeSelection === 0; enabled: !root.handover.armModePending; onClicked: root.modeSelection = 0
                        }
                        PilotButton {
                            objectName: "armModeGravity"; Layout.fillWidth: true; text: qsTr("G  重力补偿")
                            foregroundColor: root.actualGravity === true ? RemoteTheme.success : RemoteTheme.textPrimary
                            Accessible.name: root.actualGravity === true ? qsTr("重力补偿，当前模式") : qsTr("重力补偿")
                            selected: root.modeSelection === 1; enabled: !root.handover.armModePending; onClicked: root.modeSelection = 1
                        }
                    }
                    PilotText {
                        Layout.fillWidth: true; wrapMode: Text.Wrap; color: RemoteTheme.textMuted
                        text: root.handover.armModePending ? qsTr("切换中，等待模式反馈…") : root.handover.armActionMessage
                        visible: root.handover.armModePending || (root.modeSubmitted && text.length > 0)
                    }
                    RowLayout {
                        Layout.fillWidth: true; spacing: 14
                        PilotButton {
                            objectName: "armModeConfirm"; Layout.fillWidth: true; primary: true; text: qsTr("确认切换")
                            enabled: root.handover.armCanCommand && !root.handover.armModePending && typeof root.actualGravity === "boolean" && root.modeSelection >= 0 && (root.modeSelection === 1) !== root.actualGravity
                            onClicked: { root.modeSubmitted = true; root.handover.commandArmAction("gravity", root.modeSelection === 1) }
                        }
                    }
                }
            }
        }
        Rectangle {
            id: sheet
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 16
            width: 340
            height: Math.min(parent.height - 32, content.implicitHeight + 32)
            radius: RemoteTheme.radiusM
            color: RemoteTheme.overlay
            visible: root.panel !== ""
            objectName: "armDrawer"
            z: 4
            MouseArea { anchors.fill: parent }
            ColumnLayout {
                id: content
                anchors.fill: parent
                anchors.margins: 16
                spacing: 10
                RowLayout {
                    Layout.fillWidth: true
                    Item { Layout.fillWidth: true }
                    PilotButton { objectName: "armDrawerClose"; Layout.preferredWidth: 48; quiet: true; text: "×"; Accessible.name: qsTr("关闭面板"); onClicked: root.closePanel() }
                }
                Flickable {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    implicitHeight: panelLoader.implicitHeight
                    contentWidth: width
                    contentHeight: panelLoader.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                    Loader {
                        id: panelLoader
                        width: parent.width
                        active: root.panel !== ""
                        sourceComponent: root.panel === "video" ? videoOptions : root.panel === "gripper" ? gripperOptions : actionOptions
                    }
                }
            }
        }
    }
    Component {
        id: videoOptions
        PilotArmVideoPanel { current: root.current; vision: root.vision; handover: root.handover; videoShown: root.videoShown; onVideoShownChanged: root.videoShown = videoShown }
    }
    Component {
        id: gripperOptions
        PilotArmGripperPanel { handover: root.handover; stateText: root.gripperText(); targetText: root.opening(root.gripper.target); measuredText: root.gripper.feedback_fresh === true ? root.opening(root.gripper.measured) : qsTr("未知") }
    }
    Component {
        id: actionOptions
        PilotArmActionPanel { handover: root.handover }
    }
}
