pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DuoJin.L1W.Remote

ColumnLayout {
    id: root

    required property var remote
    required property var session
    property string videoError: ""
    property bool videoHealthy: false

    spacing: 20

    PilotText {
        color: root.remote.healthy && root.videoHealthy && !root.remote.lastError ? RemoteTheme.success : RemoteTheme.warning
        font.pixelSize: 25
        objectName: "alertSummary"
        text: !root.remote.healthy || root.remote.lastError.length ? qsTr("控制状态需要检查") : !root.videoHealthy ? qsTr("视频画面未就绪") : qsTr("当前无活动告警")
    }
    PilotText {
        color: RemoteTheme.textMuted
        font.pixelSize: 16
        text: qsTr("现象")
    }
    PilotText {
        Layout.fillWidth: true
        elide: Text.ElideNone
        text: root.remote.lastError || (!root.remote.healthy ? root.remote.connectionState : root.videoError || (root.videoHealthy ? qsTr("控制与画面状态正常") : qsTr("尚未收到可用画面")))
        wrapMode: Text.Wrap
    }
    PilotText {
        color: RemoteTheme.textMuted
        font.pixelSize: 16
        text: qsTr("控制连接")
    }
    PilotText {
        text: root.remote.connectionState
    }
    Item {
        Layout.fillHeight: true
    }
    PilotButton {
        Layout.fillWidth: true
        primary: true
        text: qsTr("连接设置")

        onClicked: {
            root.session.settingsTab = "connection";
            root.session.navigate("settings");
        }
    }
    PilotButton {
        Layout.fillWidth: true
        text: qsTr("关闭详情")

        onClicked: root.session.openPanel("")
    }
}
