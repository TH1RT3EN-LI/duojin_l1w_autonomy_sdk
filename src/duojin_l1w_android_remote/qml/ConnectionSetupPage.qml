pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Rectangle {
    id: root

    required property var remote
    required property var platform

    color: RemoteTheme.background

    function connectGateway() {
        if (root.remote.connectionRequested)
            root.remote.disconnectGateway()
        if (root.remote.saveConnectionSettings(hostField.text, Number(portField.text), tokenField.text,
                                               videoHostField.text))
            root.remote.connectGateway()
    }

    RowLayout {
        anchors.centerIn: parent
        width: 1050
        height: 590
        spacing: 60

        ColumnLayout {
            Layout.preferredWidth: 460
            Layout.fillHeight: true
            spacing: 0

            Item { Layout.fillHeight: true }

            Image {
                Layout.preferredWidth: 300
                Layout.preferredHeight: 300
                Layout.alignment: Qt.AlignHCenter
                source: PilotPreferences.nightMode ? "assets/branding/duojin-logo-light.svg" : "assets/branding/duojin-logo-dark.svg"
                sourceSize: Qt.size(600, 600)
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                Accessible.name: qsTr("DPilot 标志")
            }

            Text {
                Layout.alignment: Qt.AlignHCenter
                text: qsTr("DPilot")
                color: RemoteTheme.textPrimary
                font.pixelSize: 40
                font.weight: Font.DemiBold
            }

            Item { Layout.fillHeight: true }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 24

            Item { Layout.fillHeight: true }

            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 74
                spacing: 18

                Image {
                    Layout.preferredWidth: 54
                    Layout.preferredHeight: 54
                    source: "assets/status/status-wifi.svg"
                    sourceSize: Qt.size(54, 54)
                    fillMode: Image.PreserveAspectFit
                    opacity: root.platform.wifiConnected ? 1.0 : 0.38
                    Accessible.ignored: true
                }

                Text {
                    Layout.fillWidth: true
                    text: root.platform.wifiSsid.length > 0
                          ? root.platform.wifiSsid : "—"
                    textFormat: Text.PlainText
                    color: root.platform.wifiConnected
                           ? RemoteTheme.textPrimary : RemoteTheme.textTertiary
                    font.pixelSize: 27
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    Accessible.name: qsTr("当前 Wi-Fi：%1").arg(text)
                }

                Rectangle {
                    Layout.preferredWidth: 12
                    Layout.preferredHeight: 12
                    radius: 6
                    color: root.platform.wifiConnected
                           ? RemoteTheme.success : RemoteTheme.outline
                    Accessible.ignored: true
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Label { text: qsTr("网关"); font.pixelSize: 20 }
                TextField {
                    id: hostField
                    Layout.fillWidth: true
                    Layout.preferredHeight: 58
                    font.pixelSize: 20
                    placeholderText: qsTr("网关地址")
                    text: root.remote.gatewayHost
                    selectByMouse: true
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Label { text: qsTr("D435"); font.pixelSize: 20 }
                TextField {
                    id: videoHostField
                    Layout.fillWidth: true
                    Layout.preferredHeight: 58
                    font.pixelSize: 20
                    placeholderText: qsTr("NX 视频地址")
                    text: root.remote.videoHost
                    selectByMouse: true
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Label { text: qsTr("端口"); font.pixelSize: 20 }
                TextField {
                    id: portField
                    Layout.preferredWidth: 110
                    Layout.preferredHeight: 58
                    font.pixelSize: 20
                    placeholderText: qsTr("端口")
                    text: String(root.remote.gatewayPort)
                    inputMethodHints: Qt.ImhDigitsOnly
                    validator: IntValidator { bottom: 1; top: 65535 }
                }
                Label { text: qsTr("令牌"); font.pixelSize: 20 }
                TextField {
                    id: tokenField
                    Layout.fillWidth: true
                    Layout.preferredHeight: 58
                    font.pixelSize: 20
                    placeholderText: qsTr("控制令牌")
                    text: root.remote.token
                    echoMode: TextInput.Password
                    selectByMouse: true
                }
            }

            Button {
                id: connectButton

                Layout.fillWidth: true
                Layout.preferredHeight: 70
                focusPolicy: Qt.StrongFocus
                enabled: true
                text: root.remote.connectionRequested && root.remote.lastError.length === 0
                      ? qsTr("取消连接")
                      : root.remote.lastError.length > 0 ? qsTr("重新连接") : qsTr("连接")
                onClicked: {
                    if (root.remote.connectionRequested && root.remote.lastError.length === 0)
                        root.remote.disconnectGateway()
                    else
                        root.connectGateway()
                }

                contentItem: Text {
                    text: connectButton.text
                    color: connectButton.enabled ? RemoteTheme.primaryText : RemoteTheme.textTertiary
                    font.pixelSize: 22
                    font.weight: Font.Bold
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }

                background: Rectangle {
                    radius: 24
                    color: !connectButton.enabled ? RemoteTheme.surfaceRaised
                           : connectButton.down ? RemoteTheme.primaryPressed : RemoteTheme.primary
                    border.color: connectButton.activeFocus
                                  ? RemoteTheme.primaryPressed : "transparent"
                    border.width: 2
                }
            }

            Text {
                Layout.fillWidth: true
                Layout.minimumHeight: 24
                visible: root.remote.lastError.length > 0
                text: root.remote.lastError
                textFormat: Text.PlainText
                color: RemoteTheme.danger
                font.pixelSize: 15
                font.weight: Font.Medium
                elide: Text.ElideRight
            }

            Item { Layout.fillHeight: true }
        }
    }
}
