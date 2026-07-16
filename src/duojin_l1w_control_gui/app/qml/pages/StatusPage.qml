import QtQuick
import QtQuick.Layouts

import "../components"

Item {
    id: root

    property var theme

    Flickable {
        anchors.fill: parent
        contentWidth: width
        contentHeight: content.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: content
            width: parent.width
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 100
                spacing: 10

                MetricTile {
                    theme: root.theme
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    label: "ROLL"
                    value: robot.connected ? (robot.roll * 180 / Math.PI).toFixed(2) : "—"
                    unit: "°"
                    accent: root.theme.cyan
                }
                MetricTile {
                    theme: root.theme
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    label: "PITCH"
                    value: robot.connected ? (robot.pitch * 180 / Math.PI).toFixed(2) : "—"
                    unit: "°"
                    accent: root.theme.purple
                }
                MetricTile {
                    theme: root.theme
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    label: "YAW"
                    value: robot.connected ? (robot.yaw * 180 / Math.PI).toFixed(2) : "—"
                    unit: "°"
                    accent: root.theme.orange
                }
                MetricTile {
                    theme: root.theme
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    label: "VX"
                    value: robot.connected ? robot.bodyVelocity.x.toFixed(2) : "—"
                    unit: "m/s"
                    accent: root.theme.green
                }
                MetricTile {
                    theme: root.theme
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    label: "VY"
                    value: robot.connected ? robot.bodyVelocity.y.toFixed(2) : "—"
                    unit: "m/s"
                    accent: root.theme.accent
                }
            }

            GlassCard {
                theme: root.theme
                Layout.fillWidth: true
                Layout.preferredHeight: 390

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 14

                    RowLayout {
                        Layout.fillWidth: true

                        Text {
                            text: "关节角度"
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 17
                            font.weight: Font.DemiBold
                        }

                        Item { Layout.fillWidth: true }

                        Text {
                            text: "度"
                            color: root.theme.tertiaryText
                            font.family: root.theme.fontFamily
                            font.pixelSize: 11
                        }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        columns: 2
                        rowSpacing: 10
                        columnSpacing: 10

                        Repeater {
                            model: robot.joints

                            Rectangle {
                                required property var modelData
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                radius: 14
                                color: root.theme.tile
                                border.color: root.theme.border
                                border.width: 1

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 15
                                    spacing: 8

                                    Text {
                                        text: modelData.name
                                        color: root.theme.text
                                        font.family: root.theme.fontFamily
                                        font.pixelSize: 14
                                        font.weight: Font.Bold
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        height: 1
                                        color: root.theme.border
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 12

                                        JointValue { name: "ABAD"; value: modelData.abad }
                                        JointValue { name: "HIP"; value: modelData.hip }
                                        JointValue { name: "KNEE"; value: modelData.knee }
                                        JointValue { name: "FOOT"; value: modelData.foot }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    component JointValue: Column {
        required property string name
        required property real value
        Layout.fillWidth: true
        spacing: 3

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: name
            color: root.theme.tertiaryText
            font.family: root.theme.fontFamily
            font.pixelSize: 9
            font.weight: Font.Bold
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: (value * 180 / Math.PI).toFixed(1) + "°"
            color: root.theme.text
            font.family: root.theme.fontFamily
            font.pixelSize: 15
            font.weight: Font.DemiBold
        }
    }
}
