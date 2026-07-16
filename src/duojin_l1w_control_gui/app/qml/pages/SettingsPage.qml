import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import "../components"

Item {
    id: root

    property var theme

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
                spacing: 18

                RowLayout {
                    Layout.fillWidth: true

                    Column {
                        spacing: 3

                        Text {
                            text: "连接"
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 18
                            font.weight: Font.DemiBold
                        }

                        Text {
                            text: "UDP"
                            color: root.theme.tertiaryText
                            font.family: root.theme.fontFamily
                            font.pixelSize: 10
                            font.weight: Font.Bold
                            font.letterSpacing: 1.0
                        }
                    }

                    Item { Layout.fillWidth: true }
                }

                Rectangle {
                    Layout.fillWidth: true
                    height: 1
                    color: root.theme.border
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 15
                    enabled: !robot.connected && !robot.connecting
                    opacity: enabled ? 1.0 : 0.45

                    FieldLabel { text: "本机 IP" }
                    StyledField {
                        id: localIpField
                        Layout.fillWidth: true
                        text: robot.localIp
                        placeholderText: "192.168.234.15"
                        onEditingFinished: robot.localIp = text
                    }

                    FieldLabel { text: "机器人 IP" }
                    StyledField {
                        id: robotIpField
                        Layout.fillWidth: true
                        text: robot.robotIp
                        placeholderText: "192.168.234.1"
                        onEditingFinished: robot.robotIp = text
                    }

                    FieldLabel { text: "UDP 端口" }
                    StyledField {
                        id: portField
                        Layout.fillWidth: true
                        text: robot.localPort.toString()
                        inputMethodHints: Qt.ImhDigitsOnly
                        validator: IntValidator { bottom: 1; top: 65535 }
                        onEditingFinished: robot.localPort = Number(text)
                    }
                }

                Item { Layout.fillHeight: true }

                Text {
                    Layout.fillWidth: true
                    visible: robot.lastError.length > 0
                    text: robot.lastError
                    color: root.theme.red
                    elide: Text.ElideRight
                    font.family: root.theme.fontFamily
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }

                ActionButton {
                    theme: root.theme
                    Layout.fillWidth: true
                    text: robot.connected ? "断开" : robot.connecting ? "连接中" : "连接"
                    fillColor: robot.connected ? root.theme.secondaryAction : root.theme.accent
                    textColor: robot.connected ? root.theme.text : "white"
                    enabled: !robot.connecting
                    onClicked: robot.connected ? robot.disconnectRobot() : robot.connectRobot()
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
                Layout.preferredHeight: 180

                Text {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    text: "网络"
                    color: root.theme.secondaryText
                    font.family: root.theme.fontFamily
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }

                SignalGauge {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    theme: root.theme
                    value: robot.signalStrength
                }

                Text {
                    anchors.right: parent.right
                    anchors.top: parent.top
                    text: robot.signalInterface.length > 0 ? robot.signalInterface : "—"
                    color: root.theme.tertiaryText
                    font.family: root.theme.fontFamily
                    font.pixelSize: 11
                }
            }

            GlassCard {
                theme: root.theme
                Layout.fillWidth: true
                Layout.preferredHeight: 180

                Text {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    text: "机器人"
                    color: root.theme.secondaryText
                    font.family: root.theme.fontFamily
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }

                Column {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    spacing: 12

                    StatusRow { label: "通信"; value: robot.connected ? "正常" : "离线"; active: robot.connected }
                    StatusRow { label: "模式"; value: robot.controlModeName; active: robot.connected }
                    StatusRow {
                        label: "电量"
                        value: robot.connected && robot.batteryLevel >= 0 ? robot.batteryLevel + "%" : "—"
                        active: robot.connected && robot.batteryLevel > 20
                    }
                }
            }

            Item { Layout.fillHeight: true }
        }
    }

    component FieldLabel: Text {
        color: root.theme.secondaryText
        font.family: root.theme.fontFamily
        font.pixelSize: 12
        font.weight: Font.Medium
        Layout.bottomMargin: -9
    }

    component StyledField: TextField {
        color: root.theme.text
        selectionColor: root.theme.accent
        selectedTextColor: "white"
        font.family: root.theme.fontFamily
        font.pixelSize: 14
        leftPadding: 13
        rightPadding: 13
        implicitHeight: 42

        background: Rectangle {
            radius: 10
            color: root.theme.tile
            border.color: parent.activeFocus ? root.theme.accent : root.theme.border
            border.width: parent.activeFocus ? 2 : 1
        }
    }

    component StatusRow: RowLayout {
        required property string label
        required property string value
        property bool active: false
        width: parent ? parent.width : 0

        Text {
            text: label
            color: root.theme.secondaryText
            font.family: root.theme.fontFamily
            font.pixelSize: 12
        }

        Item { Layout.fillWidth: true }

        Rectangle {
            width: 6
            height: 6
            radius: width / 2
            color: active ? root.theme.green : root.theme.tertiaryText
        }

        Text {
            text: value
            color: root.theme.text
            font.family: root.theme.fontFamily
            font.pixelSize: 12
            font.weight: Font.DemiBold
        }
    }
}
