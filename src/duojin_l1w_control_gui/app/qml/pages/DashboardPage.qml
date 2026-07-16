import QtQuick
import QtQuick.Layouts

import "../components"

Item {
    id: root

    property var theme

    ColumnLayout {
        anchors.fill: parent
        spacing: 14

        GlassCard {
            theme: root.theme
            padding: 9
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 390

            CameraView {
                anchors.fill: parent
                theme: root.theme
                running: root.visible && robot.connected
                streamUrl: robot.cameraStreamUrl

                FloatingAttitudePanel {
                    x: 14
                    y: 14
                    z: 20
                    theme: root.theme
                    telemetryAvailable: robot.connected
                    roll: robot.roll * 180 / Math.PI
                    pitch: robot.pitch * 180 / Math.PI
                    yaw: robot.yaw * 180 / Math.PI
                    velocityX: robot.bodyVelocity.x
                }

                Row {
                    anchors.top: parent.top
                    anchors.right: parent.right
                    anchors.margins: 14
                    spacing: 8
                    visible: robot.connected
                    z: 20

                    Rectangle {
                        width: 66
                        height: 30
                        radius: height / 2
                        color: "#99000000"

                        Row {
                            anchors.centerIn: parent
                            spacing: 7

                            Item {
                                width: 22
                                height: 13

                                Rectangle {
                                    id: batteryBody
                                    anchors.left: parent.left
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 19
                                    height: 11
                                    radius: 2.5
                                    color: "transparent"
                                    border.width: 1.4
                                    border.color: "white"

                                    Rectangle {
                                        anchors.left: parent.left
                                        anchors.top: parent.top
                                        anchors.margins: 2.5
                                        width: robot.batteryLevel >= 0
                                               ? Math.max(0, (parent.width - 5) * Math.min(robot.batteryLevel, 100) / 100)
                                               : 0
                                        height: parent.height - 5
                                        radius: 1
                                        color: robot.batteryLevel > 40 ? root.theme.green
                                              : robot.batteryLevel > 15 ? root.theme.orange
                                                                          : root.theme.red
                                    }
                                }

                                Rectangle {
                                    anchors.left: batteryBody.right
                                    anchors.leftMargin: 1
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 2
                                    height: 5
                                    radius: 1
                                    color: "white"
                                }
                            }

                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: robot.batteryLevel >= 0 ? Math.round(robot.batteryLevel) + "%" : "—"
                                color: "white"
                                font.family: root.theme.fontFamily
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                            }
                        }
                    }

                    Rectangle {
                        width: 38
                        height: 30
                        radius: height / 2
                        color: "#99000000"

                        Row {
                            anchors.centerIn: parent
                            height: 15
                            spacing: 2

                            Repeater {
                                model: 4

                                Rectangle {
                                    required property int index

                                    anchors.bottom: parent.bottom
                                    width: 3
                                    height: 5 + index * 3
                                    radius: 1.5
                                    color: robot.signalStrength >= (10 + index * 23)
                                           ? "white"
                                           : "#55ffffff"
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.margins: 14
                    width: modeText.implicitWidth + 24
                    height: 30
                    radius: 15
                    color: "#99000000"

                    Text {
                        id: modeText
                        anchors.centerIn: parent
                        text: robot.controlModeName
                        color: "white"
                        font.family: root.theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                }
            }
        }

    }
}
