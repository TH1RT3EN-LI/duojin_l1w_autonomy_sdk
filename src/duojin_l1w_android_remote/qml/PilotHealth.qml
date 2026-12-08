pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DuoJin.L1W.Remote

ColumnLayout {
    id: root

    required property var platform
    required property var remote
    required property var session
    property bool videoHealthy: false

    spacing: 8

    StatusRow {
        detail: root.remote.connected ? qsTr("网关已认证") : qsTr("请检查连接设置")
        label: qsTr("控制连接")
        ok: root.remote.connected
        value: root.remote.connectionState
    }
    StatusRow {
        detail: root.remote.telemetryAgeMs < 0 ? qsTr("暂无数据") : qsTr("最近更新 %1 ms").arg(root.remote.telemetryAgeMs)
        label: qsTr("机器人遥测")
        ok: root.remote.healthy
        value: root.remote.healthy ? qsTr("正常") : qsTr("未就绪")
    }
    StatusRow {
        detail: root.session.sticksNeutral ? qsTr("摇杆已归中") : qsTr("摇杆未归中")
        label: qsTr("实体手柄")
        ok: root.platform.gamepadConnected
        value: root.platform.gamepadConnected ? qsTr("已连接") : qsTr("未连接")
    }
    StatusRow {
        detail: ""
        label: qsTr("遥控锁")
        ok: !root.session.remoteControlLocked && !root.session.stopLatched && !root.remote.estopped
        value: root.session.stopLatched || root.remote.estopped ? qsTr("已停止") : root.session.remoteControlLocked ? qsTr("已锁定") : qsTr("未锁定")
    }
    Item {
        Layout.fillHeight: true
    }
    component StatusRow: ColumnLayout {
        id: row

        required property string detail
        required property string label
        required property bool ok
        required property string value

        Layout.fillWidth: true

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 56

            PilotText {
                Layout.fillWidth: true
                text: row.label
            }
            PilotText {
                color: row.ok ? RemoteTheme.success : RemoteTheme.textMuted
                text: row.value
            }
        }
        Rectangle {
            Layout.fillWidth: true
            color: RemoteTheme.outline
            implicitHeight: 1
        }
    }
}
