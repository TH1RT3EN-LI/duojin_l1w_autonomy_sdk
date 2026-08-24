import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import "../components"

FocusScope {
    id: root

    property var theme
    property real linearSpeed: 0.45
    property real lateralSpeed: 0.30
    property real angularSpeed: 0.65
    property real attitudePitchSpeed: 0.30
    property real attitudeRollSpeed: 0.30
    property real attitudeYawSpeed: 0.30
    property bool attitudeMode: false
    property bool extremeMode: false
    readonly property real normalLinearSpeedLimit: 1.20
    readonly property real normalLateralSpeedLimit: 0.70
    readonly property real normalAngularSpeedLimit: 1.50
    readonly property real linearSpeedLimit: extremeMode ? 3.70 : normalLinearSpeedLimit
    readonly property real lateralSpeedLimit: extremeMode ? 1.00 : normalLateralSpeedLimit
    readonly property real angularSpeedLimit: extremeMode ? 3.00 : normalAngularSpeedLimit
    readonly property real activeLinearSpeed: attitudeMode ? attitudePitchSpeed : linearSpeed
    readonly property real activeLateralSpeed: attitudeMode ? attitudeRollSpeed : lateralSpeed
    readonly property real activeAngularSpeed: attitudeMode ? attitudeYawSpeed : angularSpeed

    function releaseMotion() {
        robot.stop()
    }

    function sendCommand(forward, lateral, yawRate) {
        if (root.attitudeMode)
            robot.attitudeControl(lateral, forward, yawRate, 0)
        else
            robot.setVelocity(forward, lateral, yawRate)
    }

    function disableExtremeMode() {
        robot.stop()
        root.extremeMode = false
        root.linearSpeed = Math.min(root.linearSpeed, root.normalLinearSpeedLimit)
        root.lateralSpeed = Math.min(root.lateralSpeed, root.normalLateralSpeedLimit)
        root.angularSpeed = Math.min(root.angularSpeed, root.normalAngularSpeedLimit)
        root.forceActiveFocus()
    }

    function toggleExtremeMode() {
        if (root.extremeMode)
            root.disableExtremeMode()
        else
            extremeModeDialog.open()
    }

    onVisibleChanged: {
        if (visible)
            forceActiveFocus()
        else {
            root.attitudeMode = false
            releaseMotion()
        }
    }

    Keys.onPressed: function(event) {
        if (!robot.connected || event.isAutoRepeat)
            return

        if (event.key === Qt.Key_W || event.key === Qt.Key_Up) {
            root.sendCommand(root.activeLinearSpeed, 0, 0)
        } else if (event.key === Qt.Key_S || event.key === Qt.Key_Down) {
            root.sendCommand(-root.activeLinearSpeed, 0, 0)
        } else if (event.key === Qt.Key_A || event.key === Qt.Key_Left) {
            root.sendCommand(0, root.activeLateralSpeed, 0)
        } else if (event.key === Qt.Key_D || event.key === Qt.Key_Right) {
            root.sendCommand(0, -root.activeLateralSpeed, 0)
        } else if (event.key === Qt.Key_Q) {
            root.sendCommand(0, 0, root.activeAngularSpeed)
        } else if (event.key === Qt.Key_E) {
            root.sendCommand(0, 0, -root.activeAngularSpeed)
        } else if (event.key === Qt.Key_Space) {
            robot.stop()
        } else {
            return
        }
        event.accepted = true
    }

    Keys.onReleased: function(event) {
        if (event.isAutoRepeat)
            return
        if (event.key === Qt.Key_W || event.key === Qt.Key_Up
                || event.key === Qt.Key_S || event.key === Qt.Key_Down
                || event.key === Qt.Key_A || event.key === Qt.Key_Left
                || event.key === Qt.Key_D || event.key === Qt.Key_Right
                || event.key === Qt.Key_Q || event.key === Qt.Key_E) {
            robot.stop()
            event.accepted = true
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 14

        GlassCard {
            theme: root.theme
            Layout.fillHeight: true
            Layout.fillWidth: true
            Layout.minimumWidth: 470
            Layout.preferredWidth: 620

            ColumnLayout {
                anchors.fill: parent
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true

                    Text {
                        text: "移动控制"
                        color: root.theme.text
                        font.family: root.theme.fontFamily
                        font.pixelSize: 18
                        font.weight: Font.DemiBold
                    }

                    Item { Layout.fillWidth: true }

                    Rectangle {
                        width: modeRow.implicitWidth + 22
                        height: 32
                        radius: 16
                        color: robot.connected ? root.theme.greenSoft : root.theme.muted
                        border.color: robot.connected ? root.theme.green : root.theme.border
                        border.width: 1

                        Row {
                            id: modeRow
                            anchors.centerIn: parent
                            spacing: 7

                            Rectangle {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 7
                                height: 7
                                radius: width / 2
                                color: robot.connected ? root.theme.green : root.theme.tertiaryText
                            }

                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: robot.controlModeName
                                color: robot.connected ? root.theme.green : root.theme.secondaryText
                                font.family: root.theme.fontFamily
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                            }
                        }
                    }
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    ControlPad {
                        anchors.centerIn: parent
                        width: Math.min(430, parent.width)
                        height: Math.min(450, parent.height)
                        theme: root.theme
                        enabled: robot.connected
                        linearSpeed: root.activeLinearSpeed
                        lateralSpeed: root.activeLateralSpeed
                        angularSpeed: root.activeAngularSpeed
                        onCommand: function(forward, lateral, yawRate) {
                            root.sendCommand(forward, lateral, yawRate)
                        }
                        onReleased: robot.stop()
                    }
                }

            }
        }

        ColumnLayout {
            Layout.fillHeight: true
            Layout.preferredWidth: 350
            Layout.minimumWidth: 310
            spacing: 14

            GlassCard {
                theme: root.theme
                Layout.fillWidth: true
                Layout.preferredHeight: 330

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 10

                    Text {
                        text: "速度限制"
                        color: root.theme.text
                        font.family: root.theme.fontFamily
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }

                    SpeedSetting {
                        Layout.fillWidth: true
                        title: root.attitudeMode ? "俯仰" : "前后"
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
                        title: root.attitudeMode ? "横滚" : "横移"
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
                        title: root.attitudeMode ? "偏航" : "转向"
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

                    ActionButton {
                        theme: root.theme
                        Layout.fillWidth: true
                        Layout.preferredHeight: 48
                        text: root.attitudeMode ? "退出姿态控制" : "姿态控制（定身）"
                        glyph: "control"
                        fillColor: root.attitudeMode ? root.theme.selectionStrong
                                                       : root.theme.secondaryAction
                        textColor: root.theme.text
                        enabled: robot.connected
                        onClicked: {
                            robot.stop()
                            root.attitudeMode = !root.attitudeMode
                            root.forceActiveFocus()
                        }
                    }

                    ActionButton {
                        theme: root.theme
                        Layout.fillWidth: true
                        Layout.preferredHeight: 46
                        text: root.extremeMode ? "关闭极限模式" : "开启极限模式"
                        subtitle: root.extremeMode ? "恢复常规速度上限" : "需要确认；最高 3.70 m/s"
                        glyph: "stop"
                        fillColor: root.extremeMode ? root.theme.orangeSoft : root.theme.orange
                        textColor: root.extremeMode ? root.theme.orange : "white"
                        onClicked: root.toggleExtremeMode()
                    }
                }
            }

            GlassCard {
                theme: root.theme
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 245

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 11

                    Column {
                        spacing: 3

                        Text {
                            text: "姿态与安全"
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                        }

                        Text {
                            text: "执行前请确认机器人周围空间安全"
                            color: root.theme.tertiaryText
                            font.family: root.theme.fontFamily
                            font.pixelSize: 10
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        ActionButton {
                            theme: root.theme
                            Layout.fillWidth: true
                            Layout.preferredHeight: 54
                            text: "站起"
                            glyph: "arrow-up"
                            enabled: robot.connected
                            onClicked: robot.standUp()
                        }

                        ActionButton {
                            theme: root.theme
                            Layout.fillWidth: true
                            Layout.preferredHeight: 54
                            text: "趴下"
                            glyph: "arrow-down"
                            fillColor: root.theme.secondaryAction
                            textColor: root.theme.text
                            enabled: robot.connected
                            onClicked: robot.lieDown()
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumHeight: 150
                        radius: 15
                        color: root.theme.redSoft
                        border.color: root.theme.dark ? "#52FF453A" : "#38FF3B30"
                        border.width: 1

                        Column {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: 12

                            ActionButton {
                                width: parent.width
                                height: 58
                                theme: root.theme
                                text: "进入阻尼模式"
                                glyph: "stop"
                                fillColor: root.theme.red
                                enabled: robot.connected
                                onClicked: robot.passive()
                            }

                            ActionButton {
                                width: parent.width
                                height: 50
                                theme: root.theme
                                text: "停止"
                                glyph: "stop"
                                fillColor: root.theme.secondaryAction
                                textColor: root.theme.text
                                enabled: robot.connected
                                onClicked: robot.stop()
                            }
                        }
                    }
                }
            }
        }
    }

    component SpeedSetting: ColumnLayout {
        property string title
        property string unit
        property real from
        property real to
        property real value
        property real stepSize: 0.01
        signal moved(real newValue)

        spacing: 3

        RowLayout {
            Layout.fillWidth: true

            Text {
                text: parent.parent.title
                color: root.theme.secondaryText
                font.family: root.theme.fontFamily
                font.pixelSize: 11
                font.weight: Font.Medium
            }

            Item { Layout.fillWidth: true }

            Rectangle {
                width: speedValue.implicitWidth + 16
                height: 23
                radius: 7
                color: root.theme.selection

                Text {
                    id: speedValue
                    anchors.centerIn: parent
                    text: parent.parent.parent.value.toFixed(2) + " " + parent.parent.parent.unit
                    color: root.theme.accent
                    font.family: root.theme.fontFamily
                    font.pixelSize: 10
                    font.weight: Font.DemiBold
                }
            }
        }

        MacSlider {
            theme: root.theme
            Layout.fillWidth: true
            from: parent.from
            to: parent.to
            stepSize: parent.stepSize
            snapMode: Slider.SnapAlways
            value: parent.value
            onMoved: parent.moved(value)
        }
    }

    Dialog {
        id: extremeModeDialog
        parent: root
        modal: true
        title: "解锁极限模式？"
        width: 380
        standardButtons: Dialog.Ok | Dialog.Cancel

        onAccepted: {
            robot.stop()
            root.extremeMode = true
            root.forceActiveFocus()
        }

        contentItem: Text {
            width: 330
            text: "这会将前后、横移与转向速度上限解锁为 SDK 最大值：3.70 m/s、1.00 m/s、3.00 rad/s。请仅在空旷环境、确认机器人稳定且人员远离时启用。"
            wrapMode: Text.WordWrap
            color: root.theme.text
            font.family: root.theme.fontFamily
            font.pixelSize: 13
        }
    }
}
