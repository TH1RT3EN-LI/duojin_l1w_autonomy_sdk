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

    function releaseMotion() {
        robot.stop()
    }

    onVisibleChanged: {
        if (visible)
            forceActiveFocus()
        else
            releaseMotion()
    }

    Keys.onPressed: function(event) {
        if (!robot.connected || event.isAutoRepeat)
            return

        if (event.key === Qt.Key_W || event.key === Qt.Key_Up) {
            robot.setVelocity(root.linearSpeed, 0, 0)
        } else if (event.key === Qt.Key_S || event.key === Qt.Key_Down) {
            robot.setVelocity(-root.linearSpeed, 0, 0)
        } else if (event.key === Qt.Key_A || event.key === Qt.Key_Left) {
            robot.setVelocity(0, root.lateralSpeed, 0)
        } else if (event.key === Qt.Key_D || event.key === Qt.Key_Right) {
            robot.setVelocity(0, -root.lateralSpeed, 0)
        } else if (event.key === Qt.Key_Q) {
            robot.setVelocity(0, 0, root.angularSpeed)
        } else if (event.key === Qt.Key_E) {
            robot.setVelocity(0, 0, -root.angularSpeed)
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
            Layout.preferredWidth: 580

            ColumnLayout {
                anchors.fill: parent
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true

                    Column {
                        spacing: 3

                        Text {
                            text: "方向控制"
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 17
                            font.weight: Font.DemiBold
                        }

                        Text {
                            text: "W A S D  ·  Q E"
                            color: root.theme.tertiaryText
                            font.family: root.theme.fontFamily
                            font.pixelSize: 11
                            font.weight: Font.Medium
                        }
                    }

                    Item { Layout.fillWidth: true }

                    Rectangle {
                        width: modeLabel.implicitWidth + 22
                        height: 30
                        radius: 15
                        color: root.theme.selection

                        Text {
                            id: modeLabel
                            anchors.centerIn: parent
                            text: robot.controlModeName
                            color: root.theme.accent
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }
                    }
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    ControlPad {
                        anchors.centerIn: parent
                        width: Math.min(360, parent.width, parent.height)
                        height: width
                        theme: root.theme
                        enabled: robot.connected
                        linearSpeed: root.linearSpeed
                        lateralSpeed: root.lateralSpeed
                        angularSpeed: root.angularSpeed
                        onCommand: function(forward, lateral, yawRate) {
                            robot.setVelocity(forward, lateral, yawRate)
                        }
                        onReleased: robot.stop()
                        onEmergencyStop: robot.stop()
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillHeight: true
            Layout.preferredWidth: 340
            Layout.minimumWidth: 300
            spacing: 14

            GlassCard {
                theme: root.theme
                Layout.fillWidth: true
                Layout.preferredHeight: 244

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 6

                    Text {
                        text: "速度"
                        color: root.theme.text
                        font.family: root.theme.fontFamily
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                        Layout.bottomMargin: 4
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            text: "前后"
                            color: root.theme.secondaryText
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                            Layout.preferredWidth: 38
                        }
                        MacSlider {
                            theme: root.theme
                            Layout.fillWidth: true
                            from: 0.10
                            to: 1.20
                            value: root.linearSpeed
                            onMoved: root.linearSpeed = value
                        }
                        Text {
                            text: root.linearSpeed.toFixed(2)
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            horizontalAlignment: Text.AlignRight
                            Layout.preferredWidth: 34
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            text: "横移"
                            color: root.theme.secondaryText
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                            Layout.preferredWidth: 38
                        }
                        MacSlider {
                            theme: root.theme
                            Layout.fillWidth: true
                            from: 0.10
                            to: 0.70
                            value: root.lateralSpeed
                            onMoved: root.lateralSpeed = value
                        }
                        Text {
                            text: root.lateralSpeed.toFixed(2)
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            horizontalAlignment: Text.AlignRight
                            Layout.preferredWidth: 34
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            text: "转向"
                            color: root.theme.secondaryText
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                            Layout.preferredWidth: 38
                        }
                        MacSlider {
                            theme: root.theme
                            Layout.fillWidth: true
                            from: 0.10
                            to: 1.50
                            value: root.angularSpeed
                            onMoved: root.angularSpeed = value
                        }
                        Text {
                            text: root.angularSpeed.toFixed(2)
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            horizontalAlignment: Text.AlignRight
                            Layout.preferredWidth: 34
                        }
                    }
                }
            }

            GlassCard {
                theme: root.theme
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 260

                Column {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    spacing: 12

                    Text {
                        text: "动作"
                        color: root.theme.text
                        font.family: root.theme.fontFamily
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }

                    ActionButton {
                        theme: root.theme
                        width: parent.width
                        text: "站起"
                        enabled: robot.connected
                        onClicked: robot.standUp()
                    }
                    ActionButton {
                        theme: root.theme
                        width: parent.width
                        text: "趴下"
                        fillColor: root.theme.secondaryAction
                        textColor: root.theme.text
                        enabled: robot.connected
                        onClicked: robot.lieDown()
                    }
                }

                ActionButton {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    theme: root.theme
                    text: "阻尼"
                    fillColor: root.theme.red
                    enabled: robot.connected
                    onClicked: robot.passive()
                }
            }
        }
    }
}

