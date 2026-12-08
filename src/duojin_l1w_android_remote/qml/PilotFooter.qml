pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DuoJin.L1W.Remote

Rectangle {
    id: root

    required property var remote
    required property var session

    color: RemoteTheme.background

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        spacing: 24

        PilotButton {
            Layout.preferredHeight: 48
            Layout.preferredWidth: 230
            objectName: "toggleRemoteControlLock"
            selected: root.session.remoteControlLocked
            text: root.session.remoteControlLocked ? qsTr("解除遥控锁定") : qsTr("锁定遥控")
            visible: root.session.mode === "remote"

            onClicked: root.session.toggleRemoteControlLock()
        }
        PilotText {
            Layout.preferredWidth: 230
            text: root.session.mode === "mapping" ? qsTr("建图中，运动锁定") : root.remote.navigationSafetyReleased ? qsTr("导航已解锁") : qsTr("导航已锁定")
            visible: root.session.mode !== "remote"
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 0
            visible: root.session.mode === "remote"
            PilotText {
                objectName: "speedForward"
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                font.pixelSize: 22
                text: qsTr("前后 %1 m/s").arg(root.session.commandForward.toFixed(2))
            }
            PilotText {
                objectName: "speedLateral"
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                font.pixelSize: 22
                text: qsTr("横移 %1 m/s").arg(root.session.commandLateral.toFixed(2))
            }
            PilotText {
                objectName: "speedYaw"
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                font.pixelSize: 22
                text: qsTr("转向 %1 rad/s").arg(root.session.commandYaw.toFixed(2))
            }
        }
        PilotText {
            Layout.fillWidth: true
            color: RemoteTheme.textMuted
            text: root.session.mode === "mapping" ? root.remote.mappingInputStatus : root.remote.navigationState
            visible: root.session.mode !== "remote"
        }
    }
}
