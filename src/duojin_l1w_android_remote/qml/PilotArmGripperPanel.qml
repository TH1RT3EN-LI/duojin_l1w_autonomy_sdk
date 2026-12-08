pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DuoJin.L1W.Remote

ColumnLayout {
    required property string stateText
    required property string targetText
    required property string measuredText
    required property var handover
    id: root
    spacing: 12
    PilotText { text: root.stateText; color: RemoteTheme.textMuted }
    RowLayout {
        Layout.fillWidth: true
        PilotButton { objectName: "armGripperOpen"; Layout.fillWidth: true; enabled: root.handover.gripperCanCommand; text: qsTr("打开"); onClicked: root.handover.commandGripper("open") }
        PilotButton { objectName: "armGripperClose"; Layout.fillWidth: true; enabled: root.handover.gripperCanCommand; text: qsTr("关闭"); onClicked: root.handover.commandGripper("close") }
    }
    PilotText { Layout.fillWidth: true; visible: root.handover.gripperCommandPending; color: RemoteTheme.textMuted; text: qsTr("发送中…") }
    PilotText { Layout.fillWidth: true; visible: root.handover.gripperCommandError.length > 0; color: RemoteTheme.warning; text: root.handover.gripperCommandError; wrapMode: Text.Wrap }
    PilotText { Layout.fillWidth: true; visible: root.handover.gripperUncertain && !root.handover.gripperCommandPending; color: RemoteTheme.warning; text: qsTr("命令结果未知，请检查夹爪后复核"); wrapMode: Text.Wrap }
    PilotButton { objectName: "armGripperRecheck"; Layout.fillWidth: true; visible: root.handover.gripperUncertain; enabled: root.handover.controlContext && !root.handover.gripperStale && !root.handover.gripperCommandPending; text: qsTr("复核状态"); onClicked: root.handover.recheckGripper() }
    PilotText { text: qsTr("目标开度：%1").arg(root.targetText); font.pixelSize: 16 }
    PilotText { text: qsTr("实际开度：%1").arg(root.measuredText); font.pixelSize: 16 }
}
