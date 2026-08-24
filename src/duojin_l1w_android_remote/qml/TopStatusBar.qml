import QtQuick
import QtQuick.Layouts

Item {
    id: root

    required property var remote
    required property var platform
    required property string cameraMode
    property bool cameraSwitchVisible: false
    signal cameraModeRequested(string mode)
    readonly property bool batteryAvailable: root.remote.battery >= 0
    readonly property int batteryLevel: Math.max(0, Math.min(100, root.remote.battery))
    readonly property int wifiLevel: Math.max(0, Math.min(100, root.platform.wifiSignalPercent))
    readonly property string wifiSpeedText: root.platform.wifiDownloadKbps >= 1024
                                               ? "%1 MB/s".arg((root.platform.wifiDownloadKbps / 1024).toFixed(1))
                                               : "%1 KB/s".arg(Math.round(root.platform.wifiDownloadKbps))

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 8
        spacing: 16

        RowLayout {
            Layout.preferredWidth: 110
            spacing: 6
            Accessible.name: !root.batteryAvailable
                             ? qsTr("电量未知")
                             : qsTr("电量 %1%").arg(root.batteryLevel)

            Item {
                Layout.preferredWidth: 38
                Layout.preferredHeight: 34
                Accessible.ignored: true

                Rectangle {
                    id: batteryBody

                    x: 1
                    anchors.verticalCenter: parent.verticalCenter
                    width: 30
                    height: 17
                    radius: 4
                    color: "transparent"
                    border.color: RemoteTheme.textPrimary
                    border.width: 2

                    Rectangle {
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        anchors.margins: 2.5
                        width: !root.batteryAvailable ? 0
                               : root.batteryLevel * (parent.width - 5) / 100
                        radius: 1.5
                        color: root.batteryAvailable && root.batteryLevel <= 20
                               ? RemoteTheme.warning : RemoteTheme.success
                    }
                }

                Rectangle {
                    anchors.left: batteryBody.right
                    anchors.leftMargin: 1
                    anchors.verticalCenter: parent.verticalCenter
                    width: 4
                    height: 8
                    radius: 1.5
                    color: RemoteTheme.textPrimary
                }
            }

            Text {
                Layout.preferredWidth: 50
                text: !root.batteryAvailable
                      ? "—" : "%1%".arg(root.batteryLevel)
                color: RemoteTheme.textPrimary
                horizontalAlignment: Text.AlignLeft
                font.pixelSize: 16
                font.weight: Font.Medium
            }
        }

        RowLayout {
            Layout.preferredWidth: 146
            spacing: 6
            Accessible.name: !root.platform.wifiConnected
                             ? qsTr("Wi-Fi 未连接")
                             : qsTr("Wi-Fi 信号 %1%").arg(root.wifiLevel)

            Item {
                Layout.preferredWidth: 38
                Layout.preferredHeight: 34
                Accessible.ignored: true

                Image {
                    anchors.centerIn: parent
                    width: 34
                    height: 34
                    source: !root.platform.wifiConnected || root.wifiLevel <= 0
                            ? "assets/status/status-wifi-0.svg"
                            : root.wifiLevel < 34
                              ? "assets/status/status-wifi-1.svg"
                              : root.wifiLevel < 67
                                ? "assets/status/status-wifi-2.svg"
                                : "assets/status/status-wifi-3.svg"
                    sourceSize.width: 102
                    sourceSize.height: 102
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                    mipmap: true
                }
            }

            Text {
                Layout.preferredWidth: 96
                text: !root.platform.wifiConnected
                      ? "—" : root.wifiSpeedText
                color: RemoteTheme.textPrimary
                horizontalAlignment: Text.AlignLeft
                font.pixelSize: 16
                font.weight: Font.Medium
            }
        }

        Item { Layout.fillWidth: true }

        Text {
            visible: root.remote.lastError.length > 0
            Layout.maximumWidth: 430
            text: root.remote.lastError
            textFormat: Text.PlainText
            color: RemoteTheme.warning
            elide: Text.ElideRight
            font.pixelSize: 15
        }

        HoldActionButton {
            Layout.preferredWidth: 140
            Layout.preferredHeight: 50
            text: root.remote.estopped ? qsTr("解锁") : qsTr("STOP")
            accent: root.remote.estopped ? RemoteTheme.success : RemoteTheme.danger
            fillColor: root.remote.estopped ? RemoteTheme.success : RemoteTheme.emergencyFill
            borderColor: root.remote.estopped ? "#248A3D" : RemoteTheme.emergencyBorder
            labelColor: "#FFFFFF"
            outlineWidth: 3
            cornerRadius: 16
            labelPixelSize: 21
            labelWeight: Font.Bold
            showHoldPrompt: false
            retainDisabledColors: true
            matteMetal: true
            triggerOnClick: !root.remote.estopped
            enabled: root.remote.connected
            holdDuration: 500
            onTriggered: root.remote.estopped
                         ? root.remote.clearEstop()
                         : root.remote.softEstop()
        }
    }

    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
        spacing: 8
        visible: root.cameraSwitchVisible

        CameraModeButton {
            text: qsTr("MONO")
            selected: root.cameraMode === "mono"
            onClicked: root.cameraModeRequested("mono")
        }

        CameraModeButton {
            text: qsTr("DEPTH")
            selected: root.cameraMode.startsWith("d435")
            onClicked: root.cameraModeRequested("depth")
        }

        CameraModeButton {
            text: qsTr("THERM")
            selected: root.cameraMode === "thermal"
            onClicked: root.cameraModeRequested("thermal")
        }
    }

}
