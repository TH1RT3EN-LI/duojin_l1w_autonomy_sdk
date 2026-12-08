pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DuoJin.L1W.Remote

Rectangle {
    id: root

    property bool goalSelected: false
    property real goalX: 0
    property real goalY: 0
    property bool navigationReady: false
    required property var remote
    required property var session

    signal goalCleared

    color: RemoteTheme.overlay
    height: content.implicitHeight + 32
    radius: RemoteTheme.radiusM

    ColumnLayout {
        id: content

        anchors.left: parent.left
        anchors.margins: 16
        anchors.right: parent.right
        anchors.top: parent.top
        spacing: 10

        PilotText {
            font.weight: Font.DemiBold
            text: root.session.mode === "mapping" ? qsTr("本次建图") : root.goalSelected ? qsTr("目标已选择") : qsTr("导航任务")
        }
        PilotText {
            Layout.fillWidth: true
            color: RemoteTheme.textMuted
            font.pixelSize: 16
            text: root.session.mode === "mapping" ? qsTr("已采集 %1:%2").arg(Math.floor(root.session.mappingSeconds / 60).toString().padStart(2, "0")).arg((root.session.mappingSeconds % 60).toString().padStart(2, "0")) : root.goalSelected ? qsTr("X %1 m    Y %2 m").arg(root.goalX.toFixed(2)).arg(root.goalY.toFixed(2)) : root.remote.navigationState
        }
        PilotButton {
            Layout.fillWidth: true
            enabled: root.remote.connected && !root.remote.navigationRunning
            primary: true
            text: qsTr("开始建图")
            visible: root.session.mode === "mapping" && !root.remote.mappingSessionLocked

            onClicked: {
                root.session.lockMotion();
                root.session.mappingSeconds = 0;
                root.remote.startMapping();
            }
        }
        HoldActionButton {
            Layout.fillWidth: true
            accent: RemoteTheme.primary
            enabled: root.remote.workflowConnected && root.remote.mapPoints.length > 0 && !root.remote.mappingSaving && root.remote.mappingRunning
            fillColor: RemoteTheme.primary
            labelColor: RemoteTheme.primaryText
            text: root.remote.mappingSaving ? qsTr("正在保存…") : qsTr("长按保存并结束")
            visible: root.session.mode === "mapping" && root.remote.mappingSessionLocked

            onTriggered: root.remote.saveMapping()
        }
        HoldActionButton {
            Layout.fillWidth: true
            accent: RemoteTheme.warning
            enabled: !root.remote.mappingSaving
            text: qsTr("长按结束，不保存")
            visible: root.session.mode === "mapping" && root.remote.mappingSessionLocked

            onTriggered: root.remote.stopMapping()
        }
        PilotButton {
            Layout.fillWidth: true
            enabled: root.remote.connected && !root.remote.mappingSessionLocked
            primary: true
            text: qsTr("启动导航")
            visible: root.session.mode === "navigation" && !root.remote.navigationRunning

            onClicked: root.remote.startNavigation()
        }
        HoldActionButton {
            Layout.fillWidth: true
            accent: RemoteTheme.warning
            enabled: root.remote.workflowConnected && (root.remote.navigationSafetyReleased || root.navigationReady)
            text: root.remote.navigationSafetyReleased ? qsTr("长按锁定导航") : qsTr("长按解锁导航")
            visible: root.session.mode === "navigation" && root.remote.navigationRunning

            onTriggered: root.remote.setNavigationSafetyReleased(!root.remote.navigationSafetyReleased)
        }
        PilotButton {
            Layout.fillWidth: true
            enabled: root.navigationReady && root.remote.navigationSafetyReleased
            primary: true
            text: qsTr("确认目标")
            visible: root.session.mode === "navigation" && root.goalSelected

            onClicked: {
                root.remote.sendNavigationGoal(root.goalX, root.goalY, 0);
                root.goalCleared();
            }
        }
        PilotButton {
            Layout.fillWidth: true
            text: root.goalSelected ? qsTr("取消选择") : qsTr("取消任务")
            visible: root.session.mode === "navigation" && root.remote.navigationRunning

            onClicked: {
                if (root.goalSelected)
                    root.goalCleared();
                else
                    root.remote.cancelNavigation();
            }
        }
        HoldActionButton {
            Layout.fillWidth: true
            text: qsTr("长按结束导航")
            visible: root.session.mode === "navigation" && root.remote.navigationRunning

            onTriggered: root.remote.stopNavigation()
        }
    }
}
