pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DuoJin.L1W.Remote

ColumnLayout {
    id: root

    property string formError: ""
    required property var platform
    required property var remote

    spacing: 14

    GridLayout {
        Layout.fillWidth: true
        columnSpacing: 24
        columns: 2
        rowSpacing: 14

        PilotText {
            Layout.preferredWidth: 210
            text: qsTr("当前 Wi-Fi")
        }
        RowLayout {
            Layout.fillWidth: true
            PilotText {
                Layout.fillWidth: true
                color: RemoteTheme.textMuted
                text: root.platform.wifiSsid || (root.platform.wifiConnected ? qsTr("Wi-Fi 已连接") : qsTr("未连接 Wi-Fi"))
            }
            PilotText {
                color: RemoteTheme.textMuted
                font.pixelSize: RemoteTheme.labelSize
                text: root.platform.hotspotStatus
            }
            PilotButton {
                objectName: "dogHotspotSettings"
                text: qsTr("热点设置")
                visible: Qt.platform.os === "android"
                onClicked: root.platform.configureDogHotspot()
            }
        }
        PilotText {
            text: qsTr("控制网关")
        }
        PilotField {
            id: host

            Layout.fillWidth: true
            inputMethodHints: Qt.ImhUrlCharactersOnly
            objectName: "gatewayHostField"
            text: root.remote.gatewayHost
        }
        PilotText {
            text: qsTr("端口")
        }
        PilotField {
            id: port

            Layout.fillWidth: true
            inputMethodHints: Qt.ImhDigitsOnly
            text: String(root.remote.gatewayPort)

            validator: IntValidator {
                bottom: 1
                top: 65535
            }
        }
        PilotText {
            text: qsTr("认证令牌")
        }
        RowLayout {
            Layout.fillWidth: true

            PilotField {
                id: token

                Layout.fillWidth: true
                echoMode: reveal.checked ? TextInput.Normal : TextInput.Password
                text: root.remote.token
            }
            PilotButton {
                id: reveal

                Layout.preferredWidth: 64
                Accessible.name: checked ? qsTr("隐藏令牌") : qsTr("显示令牌")
                checkable: true
                iconSource: "assets/connection/" + (checked ? "eye-off" : "eye") + (PilotPreferences.nightMode ? "-night.svg" : "-day.svg")
            }
        }
        PilotText {
            text: qsTr("视频服务器")
        }
        PilotField {
            id: video

            Layout.fillWidth: true
            inputMethodHints: Qt.ImhUrlCharactersOnly
            text: root.remote.videoHost
        }
        PilotText {
            text: qsTr("机械臂服务器")
        }
        PilotField {
            id: handoverHost

            Layout.fillWidth: true
            inputMethodHints: Qt.ImhUrlCharactersOnly
            objectName: "handoverHostField"
            placeholderText: qsTr("留空使用视频服务器")
            text: root.remote.handoverHostOverride
        }
    }
    PilotText {
        Layout.fillWidth: true
        color: root.formError || root.remote.lastError ? RemoteTheme.warning : RemoteTheme.textMuted
        elide: Text.ElideNone
        font.pixelSize: RemoteTheme.labelSize
        text: root.formError || root.remote.lastError
        visible: text.length > 0
        wrapMode: Text.Wrap
    }
    Item {
        Layout.fillHeight: true
    }
    RowLayout {
        Layout.alignment: Qt.AlignRight

        PilotButton {
            objectName: "saveConnection"
            primary: true
            text: qsTr("保存")

            onClicked: {
                if (!port.acceptableInput) {
                    root.formError = qsTr("请输入 1–65535 的端口");
                    return;
                }
                if (!root.remote.validateHandoverHost(handoverHost.text)) {
                    root.formError = qsTr("请输入有效的机械臂服务器地址，或留空使用视频服务器");
                    return;
                }
                if (root.remote.saveConnectionSettings(host.text, Number(port.text), token.text, video.text)) {
                    if (!root.remote.saveHandoverHost(handoverHost.text)) {
                        root.formError = qsTr("机械臂服务器地址保存失败");
                        return;
                    }
                    root.formError = "";
                    root.remote.connectGateway();
                } else
                    root.formError = root.remote.lastError;
            }
        }
    }
}
