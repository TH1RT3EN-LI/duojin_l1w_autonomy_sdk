import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQml

FocusScope {
    id: root

    required property var theme
    required property Item dialogParent

    property real linearSpeed: 0.45
    property real lateralSpeed: 0.30
    property real angularSpeed: 0.65
    property real attitudePitchSpeed: 0.30
    property real attitudeRollSpeed: 0.30
    property real attitudeYawSpeed: 0.30
    property bool attitudeMode: false
    property bool extremeMode: false
    property bool motionInputActive: false
    property real commandForward: 0
    property real commandLateral: 0
    property real commandYawRate: 0
    property bool forwardKeyPressed: false
    property bool backwardKeyPressed: false
    property bool leftKeyPressed: false
    property bool rightKeyPressed: false
    property bool turnLeftKeyPressed: false
    property bool turnRightKeyPressed: false
    property string pendingPostureAction: ""

    readonly property real normalLinearSpeedLimit: 1.20
    readonly property real normalLateralSpeedLimit: 0.70
    readonly property real normalAngularSpeedLimit: 1.50
    readonly property real linearSpeedLimit: robot.crawlMode ? 3.00
                                                            : extremeMode ? 3.70
                                                                          : normalLinearSpeedLimit
    readonly property real lateralSpeedLimit: robot.crawlMode ? 0.50
                                                             : extremeMode ? 1.00
                                                                           : normalLateralSpeedLimit
    readonly property real angularSpeedLimit: robot.crawlMode ? 1.00
                                                             : extremeMode ? 3.00
                                                                           : normalAngularSpeedLimit
    readonly property real activeLinearSpeed: attitudeMode ? attitudePitchSpeed : linearSpeed
    readonly property real activeLateralSpeed: attitudeMode ? attitudeRollSpeed : lateralSpeed
    readonly property real activeAngularSpeed: attitudeMode ? attitudeYawSpeed : angularSpeed
    readonly property bool controlsAvailable: robot.connected
                                              && robot.telemetryAgeMs >= 0
                                              && robot.telemetryAgeMs <= 400
                                              && !robot.actionPending

    function sendCommand(forward, lateral, yawRate) {
        if (root.attitudeMode)
            robot.attitudeControl(lateral, forward, yawRate, 0)
        else if (robot.crawlMode)
            robot.setCrawlVelocity(forward, lateral, yawRate)
        else
            robot.setVelocity(forward, lateral, yawRate)
    }

    function beginMotionCommand(forward, lateral, yawRate) {
        if (!root.controlsAvailable) {
            root.cancelMotionInput()
            return
        }
        root.commandForward = forward
        root.commandLateral = lateral
        root.commandYawRate = yawRate
        root.motionInputActive = Math.abs(forward) + Math.abs(lateral)
                                 + Math.abs(yawRate) > 0.001
        if (root.motionInputActive)
            root.sendCommand(forward, lateral, yawRate)
    }

    function cancelMotionInput() {
        root.motionInputActive = false
        root.commandForward = 0
        root.commandLateral = 0
        root.commandYawRate = 0
        root.forwardKeyPressed = false
        root.backwardKeyPressed = false
        root.leftKeyPressed = false
        root.rightKeyPressed = false
        root.turnLeftKeyPressed = false
        root.turnRightKeyPressed = false
        robot.stop()
    }

    function updateKeyboardCommand() {
        if (!root.controlsAvailable) {
            root.cancelMotionInput()
            return
        }

        const forward = (root.forwardKeyPressed ? root.activeLinearSpeed : 0)
                        - (root.backwardKeyPressed ? root.activeLinearSpeed : 0)
        const lateral = (root.leftKeyPressed ? root.activeLateralSpeed : 0)
                        - (root.rightKeyPressed ? root.activeLateralSpeed : 0)
        const yawRate = (root.turnLeftKeyPressed ? root.activeAngularSpeed : 0)
                        - (root.turnRightKeyPressed ? root.activeAngularSpeed : 0)
        if (Math.abs(forward) + Math.abs(lateral) + Math.abs(yawRate) > 0.001)
            root.beginMotionCommand(forward, lateral, yawRate)
        else
            root.cancelMotionInput()
    }

    function handleKeyPressed(event) {
        if (!root.controlsAvailable || event.isAutoRepeat)
            return

        if (event.key === Qt.Key_W || event.key === Qt.Key_Up)
            root.forwardKeyPressed = true
        else if (event.key === Qt.Key_S || event.key === Qt.Key_Down)
            root.backwardKeyPressed = true
        else if (event.key === Qt.Key_A || event.key === Qt.Key_Left)
            root.leftKeyPressed = true
        else if (event.key === Qt.Key_D || event.key === Qt.Key_Right)
            root.rightKeyPressed = true
        else if (event.key === Qt.Key_Q)
            root.turnLeftKeyPressed = true
        else if (event.key === Qt.Key_E)
            root.turnRightKeyPressed = true
        else if (event.key === Qt.Key_Space) {
            root.cancelMotionInput()
            event.accepted = true
            return
        } else {
            return
        }

        root.updateKeyboardCommand()
        event.accepted = true
    }

    function handleKeyReleased(event) {
        if (event.isAutoRepeat)
            return
        if (event.key === Qt.Key_W || event.key === Qt.Key_Up)
            root.forwardKeyPressed = false
        else if (event.key === Qt.Key_S || event.key === Qt.Key_Down)
            root.backwardKeyPressed = false
        else if (event.key === Qt.Key_A || event.key === Qt.Key_Left)
            root.leftKeyPressed = false
        else if (event.key === Qt.Key_D || event.key === Qt.Key_Right)
            root.rightKeyPressed = false
        else if (event.key === Qt.Key_Q)
            root.turnLeftKeyPressed = false
        else if (event.key === Qt.Key_E)
            root.turnRightKeyPressed = false
        else
            return

        root.updateKeyboardCommand()
        event.accepted = true
    }

    function disableExtremeMode() {
        root.cancelMotionInput()
        root.extremeMode = false
        root.linearSpeed = Math.min(root.linearSpeed, root.normalLinearSpeedLimit)
        root.lateralSpeed = Math.min(root.lateralSpeed, root.normalLateralSpeedLimit)
        root.angularSpeed = Math.min(root.angularSpeed, root.normalAngularSpeedLimit)
        root.forceActiveFocus()
    }

    function requestPostureAction(action) {
        if (!root.controlsAvailable)
            return
        root.cancelMotionInput()
        root.pendingPostureAction = action
        postureDialogLoader.active = true
    }

    function toggleExtremeMode() {
        if (!root.controlsAvailable)
            return
        if (root.extremeMode)
            root.disableExtremeMode()
        else {
            root.cancelMotionInput()
            extremeModeDialog.open()
        }
    }

    function toggleCrawlMode() {
        if (!root.controlsAvailable || robot.actionPending)
            return
        root.cancelMotionInput()
        if (!robot.crawlMode) {
            root.attitudeMode = false
            root.extremeMode = false
        }
        robot.setCrawlMode(!robot.crawlMode)
        root.forceActiveFocus()
    }

    focus: true

    Timer {
        interval: 100
        repeat: true
        running: root.motionInputActive && root.controlsAvailable && root.visible
        onTriggered: root.sendCommand(root.commandForward, root.commandLateral,
                                      root.commandYawRate)
    }

    Connections {
        target: robot

        function onConnectedChanged() {
            if (robot.connected)
                return
            root.cancelMotionInput()
            root.attitudeMode = false
            root.extremeMode = false
            root.linearSpeed = Math.min(root.linearSpeed, root.normalLinearSpeedLimit)
            root.lateralSpeed = Math.min(root.lateralSpeed, root.normalLateralSpeedLimit)
            root.angularSpeed = Math.min(root.angularSpeed, root.normalAngularSpeedLimit)
        }

        function onTelemetryAgeMsChanged() {
            if (robot.telemetryAgeMs <= 500)
                return
            if (root.motionInputActive)
                root.cancelMotionInput()
            root.attitudeMode = false
            root.extremeMode = false
            root.linearSpeed = Math.min(root.linearSpeed, root.normalLinearSpeedLimit)
            root.lateralSpeed = Math.min(root.lateralSpeed, root.normalLateralSpeedLimit)
            root.angularSpeed = Math.min(root.angularSpeed, root.normalAngularSpeedLimit)
        }


        function onCrawlModeChanged() {
            root.linearSpeed = Math.min(root.linearSpeed, root.linearSpeedLimit)
            root.lateralSpeed = Math.min(root.lateralSpeed, root.lateralSpeedLimit)
            root.angularSpeed = Math.min(root.angularSpeed, root.angularSpeedLimit)
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: root.theme.radiusCard
        color: root.theme.sidebar
        border.color: root.theme.border
        border.width: 1

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: root.theme.spacingL
            spacing: root.theme.spacingM

            Text {
                Layout.fillWidth: true
                text: qsTr("运动控制")
                color: root.theme.text
                font.family: root.theme.fontFamily
                font.pixelSize: root.theme.typeTitle
                font.weight: Font.DemiBold
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.minimumHeight: 124
                Layout.preferredHeight: 124
                Layout.maximumHeight: 124
                spacing: root.theme.spacingS

                EmergencyStopButton {
                    theme: root.theme
                    compact: true
                    Layout.preferredWidth: 116
                    Layout.fillHeight: true
                    enabled: robot.connected
                    onClicked: {
                        root.cancelMotionInput()
                        robot.passive()
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 5

                    ActionButton {
                        theme: root.theme
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        text: qsTr("站起")
                        glyph: "arrow-up"
                        enabled: root.controlsAvailable
                        onClicked: root.requestPostureAction("stand")
                    }

                    ActionButton {
                        theme: root.theme
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        text: qsTr("趴下")
                        glyph: "arrow-down"
                        fillColor: root.theme.secondaryAction
                        textColor: root.theme.text
                        enabled: root.controlsAvailable
                        onClicked: root.requestPostureAction("lie")
                    }

                    ActionButton {
                        theme: root.theme
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        text: qsTr("运动停止")
                        glyph: "stop"
                        fillColor: root.theme.secondaryAction
                        textColor: root.theme.text
                        enabled: robot.connected
                        onClicked: root.cancelMotionInput()
                    }
                }
            }

            ControlPad {
                Layout.fillWidth: true
                Layout.minimumHeight: 142
                Layout.preferredHeight: 142
                Layout.maximumHeight: 142
                theme: root.theme
                enabled: root.controlsAvailable
                linearSpeed: root.activeLinearSpeed
                lateralSpeed: root.activeLateralSpeed
                angularSpeed: root.activeAngularSpeed
                onCommand: function(forward, lateral, yawRate) {
                    root.beginMotionCommand(forward, lateral, yawRate)
                }
                onReleased: root.cancelMotionInput()
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3

                SpeedSetting {
                    Layout.fillWidth: true
                    title: root.attitudeMode ? qsTr("俯仰") : qsTr("前后")
                    unit: root.attitudeMode ? "rad/s" : "m/s"
                    from: 0.10
                    to: root.attitudeMode ? 0.50 : root.linearSpeedLimit
                    value: root.attitudeMode ? root.attitudePitchSpeed : root.linearSpeed
                    onMoved: function(newValue) {
                        if (root.attitudeMode)
                            root.attitudePitchSpeed = newValue
                        else
                            root.linearSpeed = newValue
                    }
                }

                SpeedSetting {
                    Layout.fillWidth: true
                    title: root.attitudeMode ? qsTr("横滚") : qsTr("横移")
                    unit: root.attitudeMode ? "rad/s" : "m/s"
                    from: 0.10
                    to: root.attitudeMode ? 0.50 : root.lateralSpeedLimit
                    value: root.attitudeMode ? root.attitudeRollSpeed : root.lateralSpeed
                    onMoved: function(newValue) {
                        if (root.attitudeMode)
                            root.attitudeRollSpeed = newValue
                        else
                            root.lateralSpeed = newValue
                    }
                }

                SpeedSetting {
                    Layout.fillWidth: true
                    title: root.attitudeMode ? qsTr("偏航") : qsTr("转向")
                    unit: "rad/s"
                    from: 0.10
                    to: root.attitudeMode ? 0.50 : root.angularSpeedLimit
                    value: root.attitudeMode ? root.attitudeYawSpeed : root.angularSpeed
                    onMoved: function(newValue) {
                        if (root.attitudeMode)
                            root.attitudeYawSpeed = newValue
                        else
                            root.angularSpeed = newValue
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 7

                ActionButton {
                    theme: root.theme
                    Layout.fillWidth: true
                    Layout.preferredHeight: 44
                    text: root.attitudeMode ? qsTr("退出姿态") : qsTr("姿态控制")
                    glyph: "control"
                    fillColor: root.attitudeMode ? root.theme.selectionStrong
                                                   : root.theme.secondaryAction
                    textColor: root.theme.text
                    enabled: root.controlsAvailable && !robot.crawlMode
                    onClicked: {
                        root.cancelMotionInput()
                        root.attitudeMode = !root.attitudeMode
                        root.forceActiveFocus()
                    }
                }

                ActionButton {
                    theme: root.theme
                    Layout.fillWidth: true
                    Layout.preferredHeight: 44
                    text: robot.crawlMode ? qsTr("退出匍匐") : qsTr("匍匐模式")
                    glyph: "control"
                    fillColor: robot.crawlMode ? root.theme.selectionStrong
                                               : root.theme.secondaryAction
                    textColor: root.theme.text
                    enabled: root.controlsAvailable && !robot.actionPending
                    onClicked: root.toggleCrawlMode()
                }

                ActionButton {
                    theme: root.theme
                    Layout.fillWidth: true
                    Layout.preferredHeight: 44
                    text: root.extremeMode ? qsTr("关闭极限") : qsTr("极限模式")
                    glyph: "stop"
                    fillColor: root.extremeMode ? root.theme.orangeSoft
                                                : root.theme.secondaryAction
                    textColor: root.extremeMode ? root.theme.orange : root.theme.text
                    enabled: root.controlsAvailable && !robot.crawlMode
                    onClicked: root.toggleExtremeMode()
                }
            }
        }
    }

    component SpeedSetting: ColumnLayout {
        id: speedSetting

        property string title
        property string unit
        property real from
        property real to
        property real value
        signal moved(real newValue)

        spacing: 0

        RowLayout {
            Layout.fillWidth: true

            Text {
                text: speedSetting.title
                color: root.theme.secondaryText
                font.family: root.theme.fontFamily
                font.pixelSize: root.theme.typeLabel
                font.weight: Font.Medium
            }

            Item { Layout.fillWidth: true }

            Text {
                text: qsTr("%1 %2").arg(speedSetting.value.toFixed(2))
                                     .arg(speedSetting.unit)
                color: root.theme.accent
                font.family: root.theme.fontFamily
                font.pixelSize: root.theme.typeLabel
                font.weight: Font.DemiBold
            }
        }

        MacSlider {
            theme: root.theme
            Layout.fillWidth: true
            from: speedSetting.from
            to: speedSetting.to
            stepSize: 0.01
            snapMode: Slider.SnapAlways
            value: speedSetting.value
            onMoved: speedSetting.moved(value)
            onPressedChanged: {
                if (pressed)
                    root.cancelMotionInput()
            }
        }
    }

    Loader {
        id: postureDialogLoader

        active: false
        onLoaded: {
            if (status === Loader.Ready)
                item.open()
        }

        sourceComponent: Component {
            Dialog {
                id: postureDialog

                parent: root.dialogParent
                anchors.centerIn: parent
                modal: true
                focus: true
                width: 400
                title: root.pendingPostureAction === "stand"
                       ? qsTr("确认让机器人站起？") : qsTr("确认让机器人趴下？")

                onAccepted: {
                    if (!root.controlsAvailable)
                        return
                    root.cancelMotionInput()
                    if (root.pendingPostureAction === "stand")
                        robot.standUp()
                    else
                        robot.lieDown()
                    root.forceActiveFocus()
                }
                onRejected: root.forceActiveFocus()
                onClosed: {
                    root.pendingPostureAction = ""
                    postureDialogLoader.active = false
                }

                contentItem: Text {
                    width: 352
                    text: qsTr("动作会直接驱动机器人关节。请确认机器人周围无人员和障碍物，并保持软急停可用。")
                    wrapMode: Text.WordWrap
                    color: root.theme.text
                    font.family: root.theme.fontFamily
                    font.pixelSize: root.theme.typeBody
                    lineHeight: 1.4
                }

                footer: DialogButtonBox {
                    ActionButton {
                        theme: root.theme
                        text: qsTr("取消")
                        fillColor: root.theme.secondaryAction
                        textColor: root.theme.text
                        DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
                    }

                    ActionButton {
                        theme: root.theme
                        text: root.pendingPostureAction === "stand"
                              ? qsTr("确认站起") : qsTr("确认趴下")
                        DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
                    }
                }
            }
        }
    }

    Dialog {
        id: extremeModeDialog

        parent: root.dialogParent
        anchors.centerIn: parent
        modal: true
        title: qsTr("解锁极限模式？")
        width: 380

        onAboutToShow: root.cancelMotionInput()

        onAccepted: {
            if (!root.controlsAvailable)
                return
            root.cancelMotionInput()
            root.extremeMode = true
            root.forceActiveFocus()
        }

        onRejected: root.forceActiveFocus()

        contentItem: Text {
            width: 330
            text: qsTr("这会将前后、横移与转向速度上限解锁为 SDK 最大值：3.70 m/s、1.00 m/s、3.00 rad/s。请仅在空旷环境、确认机器人稳定且人员远离时启用。")
            wrapMode: Text.WordWrap
            color: root.theme.text
            font.family: root.theme.fontFamily
            font.pixelSize: root.theme.typeBody
        }

        footer: DialogButtonBox {
            ActionButton {
                theme: root.theme
                text: qsTr("取消")
                fillColor: root.theme.secondaryAction
                textColor: root.theme.text
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }

            ActionButton {
                theme: root.theme
                text: qsTr("解锁")
                fillColor: root.theme.orange
                textColor: root.theme.dark ? root.theme.window : "white"
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
        }
    }
}
