pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DuoJin.L1W.Remote

ColumnLayout {
    id: root

    required property var library
    required property var session

    spacing: 14

    PilotText {
        color: RemoteTheme.success
        font.pixelSize: 28
        text: qsTr("✓ 地图已保存")
    }
    ScrollView {
        id: details

        Layout.fillHeight: true
        Layout.fillWidth: true
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            spacing: 10
            width: details.availableWidth

            ThemedMapViewport {
                objectName: "savedMap"
                Layout.fillWidth: true
                Layout.preferredHeight: 130
                mapPoints: root.session.savedRecord.points || []
                pointStride: root.session.savedRecord.stride || 2
                viewPitch: 55
                viewYaw: -35
            }
            PilotRow {
                Layout.fillWidth: true
                label: qsTr("地图名称")
                value: root.session.savedRecord.name || qsTr("新地图")
            }
            PilotRow {
                Layout.fillWidth: true
                label: qsTr("保存时间")
                value: root.session.savedRecord.date || ""
            }
            PilotText {
                Layout.fillWidth: true
                color: RemoteTheme.textMuted
                elide: Text.ElideNone
                font.pixelSize: 16
                text: root.session.savedRecord.path || ""
                wrapMode: Text.WrapAnywhere
            }
            PilotText {
                Layout.fillWidth: true
                color: root.library.error ? RemoteTheme.warning : RemoteTheme.textMuted
                elide: Text.ElideNone
                font.pixelSize: 16
                text: root.library.error
                visible: root.library.error.length > 0
                wrapMode: Text.Wrap
            }
        }
    }
    PilotButton {
        Layout.fillWidth: true
        text: qsTr("返回作业")

        onClicked: root.session.openPanel("")
    }
}
