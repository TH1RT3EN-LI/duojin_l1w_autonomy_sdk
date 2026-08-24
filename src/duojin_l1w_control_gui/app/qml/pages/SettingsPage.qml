import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "../components"

Item {
    id: root

    property var theme

    RowLayout {
        anchors.fill: parent
        spacing: root.theme.spacingM

        GlassCard {
            theme: root.theme
            Layout.fillHeight: true
            Layout.fillWidth: true
            Layout.preferredWidth: 580

            ColumnLayout {
                anchors.fill: parent
                spacing: root.theme.spacingL

                RowLayout {
                    Layout.fillWidth: true

                    Column {
                        spacing: 3

                        Text {
                            text: qsTr("连接")
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: root.theme.typeTitle
                            font.weight: Font.DemiBold
                        }

                        Text {
                            text: qsTr("UDP")
                            color: root.theme.tertiaryText
                            font.family: root.theme.fontFamily
                            font.pixelSize: root.theme.typeCaption
                            font.weight: Font.Bold
                            font.letterSpacing: 1.0
                        }
                    }

                    Item { Layout.fillWidth: true }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: root.theme.border
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: root.theme.spacingM
                    enabled: !robot.connected && !robot.connecting
                    opacity: enabled ? 1.0 : 0.45

                    FieldLabel { text: qsTr("本机 IP") }
                    StyledField {
                        id: localIpField
                        Layout.fillWidth: true
                        text: robot.localIp
                        placeholderText: qsTr("192.168.234.15")
                        onEditingFinished: robot.localIp = text
                    }

                    FieldLabel { text: qsTr("机器人 IP") }
                    StyledField {
                        id: robotIpField
                        Layout.fillWidth: true
                        text: robot.robotIp
                        placeholderText: qsTr("192.168.234.1")
                        onEditingFinished: robot.robotIp = text
                    }

                    FieldLabel { text: qsTr("UDP 端口") }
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
            }
        }

        ColumnLayout {
            Layout.fillHeight: true
            Layout.preferredWidth: 340
            Layout.minimumWidth: 300
            spacing: root.theme.spacingM

            GlassCard {
                theme: root.theme
                Layout.fillWidth: true
                Layout.preferredHeight: 180

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 10

                    Text {
                        text: qsTr("截图保存位置")
                        color: root.theme.secondaryText
                        font.family: root.theme.fontFamily
                        font.pixelSize: root.theme.typeLabel
                        font.weight: Font.DemiBold
                    }

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("支持绝对路径和 ~/ 开头的路径")
                        color: root.theme.tertiaryText
                        font.family: root.theme.fontFamily
                        font.pixelSize: root.theme.typeCaption
                    }

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("配置文件：%1").arg(robot.configFilePath)
                        elide: Text.ElideMiddle
                        color: root.theme.tertiaryText
                        font.family: root.theme.fontFamily
                        font.pixelSize: root.theme.typeCaption
                    }

                    StyledField {
                        Layout.fillWidth: true
                        text: robot.screenshotDirectory
                        placeholderText: qsTr("~/Pictures/L1W Screenshots")
                        onEditingFinished: robot.screenshotDirectory = text
                    }

                    Item { Layout.fillHeight: true }
                }
            }

            GlassCard {
                theme: root.theme
                Layout.fillWidth: true
                Layout.fillHeight: true

                ColumnLayout {
                    anchors.fill: parent
                    spacing: root.theme.spacingS

                    Text {
                        text: qsTr("建图与定位")
                        color: root.theme.text
                        font.family: root.theme.fontFamily
                        font.pixelSize: root.theme.typeTitle
                        font.weight: Font.DemiBold
                    }

                    Text {
                        text: qsTr("NX 与 ROS 2")
                        color: root.theme.tertiaryText
                        font.family: root.theme.fontFamily
                        font.pixelSize: root.theme.typeCaption
                        font.weight: Font.Bold
                        font.letterSpacing: 1.0
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: root.theme.border
                    }

                    ScrollView {
                        id: slamSettingsScroll

                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                        ColumnLayout {
                            width: slamSettingsScroll.availableWidth
                            spacing: root.theme.spacingS

                            FieldLabel { text: qsTr("NX 地址") }
                            StyledField {
                                Layout.fillWidth: true
                                text: slam.remoteHost
                                onEditingFinished: slam.remoteHost = text.trim()
                            }

                            FieldLabel { text: qsTr("SSH 用户") }
                            StyledField {
                                Layout.fillWidth: true
                                text: slam.remoteUser
                                onEditingFinished: slam.remoteUser = text.trim()
                            }

                            FieldLabel { text: qsTr("Lite 工作区") }
                            StyledField {
                                Layout.fillWidth: true
                                text: slam.remoteWorkspace
                                onEditingFinished: slam.remoteWorkspace = text.trim()
                            }

                            FieldLabel { text: qsTr("SLAM 原始 PCD（NX 路径）") }
                            StyledField {
                                Layout.fillWidth: true
                                text: slam.mapPcdPath
                                onEditingFinished: slam.mapPcdPath = text.trim()
                            }

                            FieldLabel { text: qsTr("地图包根目录（NX 路径）") }
                            StyledField {
                                Layout.fillWidth: true
                                text: slam.mapBundleRoot
                                onEditingFinished: slam.mapBundleRoot = text.trim()
                            }

                            FieldLabel { text: qsTr("地图站点") }
                            StyledField {
                                Layout.fillWidth: true
                                text: slam.mapSite
                                onEditingFinished: slam.mapSite = text.trim()
                            }

                            FieldLabel { text: qsTr("传感器标定/建图配置（NX 路径）") }
                            StyledField {
                                Layout.fillWidth: true
                                text: slam.mapCalibrationPath
                                onEditingFinished: slam.mapCalibrationPath = text.trim()
                            }

                            FieldLabel { text: qsTr("当前激活地图包") }
                            Text {
                                Layout.fillWidth: true
                                text: slam.activeMapBundlePath
                                color: root.theme.tertiaryText
                                elide: Text.ElideMiddle
                                font.family: root.theme.fontFamily
                                font.pixelSize: root.theme.typeCaption
                                ToolTip.visible: activeBundleHover.hovered && truncated
                                ToolTip.text: text

                                HoverHandler { id: activeBundleHover }
                            }

                            FieldLabel { text: qsTr("Zenoh Router") }
                            StyledField {
                                Layout.fillWidth: true
                                text: slam.zenohEndpoint
                                onEditingFinished: slam.zenohEndpoint = text.trim()
                            }

                            FieldLabel { text: qsTr("ROS Domain") }
                            StyledField {
                                Layout.fillWidth: true
                                text: String(slam.rosDomainId)
                                inputMethodHints: Qt.ImhDigitsOnly
                                validator: IntValidator { bottom: 0; top: 232 }
                                onEditingFinished: slam.rosDomainId = Number(text)
                            }
                        }
                    }

                    ActionButton {
                        Layout.fillWidth: true
                        theme: root.theme
                        text: qsTr("应用并重连 ROS")
                        fillColor: root.theme.secondaryAction
                        textColor: root.theme.text
                        enabled: !slam.commandRunning
                        onClicked: slam.restartRos()
                    }
                }
            }
        }
    }

    component FieldLabel: Text {
        color: root.theme.secondaryText
        font.family: root.theme.fontFamily
        font.pixelSize: root.theme.typeLabel
        font.weight: Font.Medium
        Layout.bottomMargin: -9
    }

    component StyledField: TextField {
        color: root.theme.text
        placeholderTextColor: root.theme.tertiaryText
        selectionColor: root.theme.accent
        selectedTextColor: "white"
        font.family: root.theme.fontFamily
        font.pixelSize: root.theme.typeBody
        leftPadding: 11
        rightPadding: 11
        implicitHeight: 40

        background: Rectangle {
            anchors.fill: parent
            anchors.topMargin: 3
            anchors.bottomMargin: 3
            radius: root.theme.radiusControl
            color: root.theme.tile
            border.color: parent.activeFocus ? root.theme.accent : root.theme.border
            border.width: parent.activeFocus ? 2 : 1
        }
    }

}
