pragma ComponentBehavior: Bound
import QtQuick
import DuoJin.L1W.Remote

Rectangle {
    id: root

    property bool appActive: true
    readonly property alias mapLibrary: library
    readonly property alias handover: handoverClient
    readonly property string gripperError: handoverClient.gripperCommandError
    required property var platform
    required property var remote
    readonly property alias session: session

    color: RemoteTheme.background
    onGripperErrorChanged: {
        if (handoverClient.controlContext && gripperError)
            session.notice = gripperError
    }

    HandoverClient {
        id: handoverClient

        host: root.remote.handoverHost
        running: root.appActive && ((session.operational && session.mode === "arm")
                 || (!session.operational && session.page === "settings" && (session.settingsTab === "handover" || session.settingsTab === "arm" || session.settingsTab === "camera")))
        controlToken: root.remote.token
        controlContext: root.appActive && session.operational && session.mode === "arm" && root.remote.connected
    }
    PilotSession {
        id: session

        appActive: root.appActive
        platform: root.platform
        remote: root.remote
    }
    Binding {
        target: root.platform
        property: "shoulderAShortcut"
        value: handoverClient.controlContext && root.platform.gamepadConnected && !session.remoteControlLocked
               ? PilotPreferences.gripperShortcut
               : root.appActive && session.operational && session.mode === "remote" && root.remote.connected
                 && root.platform.gamepadConnected && !session.remoteControlLocked ? "stand" : ""
    }
    Binding {
        target: root.platform
        property: "armChords"
        value: !handoverClient.controlContext || !root.platform.gamepadConnected ? 0
               : (PilotPreferences.fourShoulderStop ? 4 : 0)
                 + (session.remoteControlLocked ? 0 : PilotPreferences.zeroShoulder === "L1" ? 1
                    : PilotPreferences.zeroShoulder === "R1" ? 2 : 0)
    }
    Connections {
        target: root.platform
        function onShoulderARequested() {
            if (root.platform.shoulderAShortcut === "stand") {
                session.requestStand()
                return
            }
            const arm = armOperationLoader.item
            if (handoverClient.controlContext && root.platform.shoulderAShortcut && arm
                    && !arm.modeDialogOpen && !arm.restartConfirm)
                session.notice = handoverClient.toggleGripper()
        }
    }
    MapLibrary {
        id: library

    }
    Connections {
        function onMappingSaved(record) {
            library.record(record);
            if (!root.remote.connected)
                return;
            session.notice = qsTr("地图已保存");
        }

        target: root.remote
    }
    Connections {
        target: session
        function onOperationalChanged() {
            if (!session.operational)
                batteryBox.visible = false;
        }
        function onModeChanged() {
            if (session.mode !== "arm") {
                batteryBox.visible = false;
                if (armOperationLoader.item)
                    armOperationLoader.item.closePanel();
            }
        }
    }
    Connections {
        target: session
        function onUnavailableRequested() { unavailableToast.restart(); }
    }
    Rectangle {
        objectName: "unavailableAlert"
        z: 20
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 90
        width: unavailableText.implicitWidth + 40
        height: 48
        radius: RemoteTheme.radiusS
        color: RemoteTheme.overlay
        visible: unavailableToast.running
        Accessible.role: Accessible.AlertMessage
        Accessible.name: qsTr("暂未开启")
        PilotText { id: unavailableText; anchors.centerIn: parent; text: qsTr("暂未开启") }
        Timer { id: unavailableToast; interval: 2500 }
    }
    PilotHeader {
        id: header
        handover: handoverClient

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: RemoteTheme.headerHeight
        platform: root.platform
        remote: root.remote
        session: root.session
    }
    Loader {
        active: !session.operational
        anchors.fill: parent
        anchors.topMargin: RemoteTheme.headerHeight

        sourceComponent: PilotManagement {
            handover: handoverClient
            library: root.mapLibrary
            platform: root.platform
            remote: root.remote
            session: root.session
        }
    }
    Loader {
        id: operation

        active: session.operational
        visible: active && session.mode !== "arm"
        enabled: visible
        asynchronous: session.mode === "arm"
        anchors.fill: parent
        anchors.topMargin: RemoteTheme.headerHeight

        sourceComponent: PilotOperation {
            library: root.mapLibrary
            platform: root.platform
            remote: root.remote
            session: root.session
        }
    }
    Loader {
        id: armOperationLoader
        active: session.operational
        visible: active && session.mode === "arm"
        enabled: visible
        asynchronous: session.mode !== "arm"
        anchors.fill: parent
        anchors.topMargin: RemoteTheme.headerHeight

        sourceComponent: PilotArmOperation {
            handover: handoverClient
            remote: root.remote
            session: root.session
            batteryBoxOpen: batteryBox.visible
            onDrawerOpened: batteryBox.visible = false
            onBackgroundTapped: batteryBox.visible = false
        }
    }
    PilotBatteryTrigger {
        visible: session.operational && session.mode === "arm"
        anchors.right: parent.right
        anchors.rightMargin: 20
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 18
        z: 11
        onClicked: {
            if (!batteryBox.visible && armOperationLoader.item)
                armOperationLoader.item.closePanel();
            batteryBox.visible = !batteryBox.visible;
        }
    }
    PilotBatteryBox {
        id: batteryBox
        x: Math.max(0, root.width - width - 16)
        y: RemoteTheme.headerHeight + 12
        remote: root.remote
        visible: false
        z: 10
    }
    Rectangle {
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 84
        anchors.horizontalCenter: parent.horizontalCenter
        border.color: RemoteTheme.warning
        color: RemoteTheme.surface
        height: 56
        radius: RemoteTheme.radiusS
        visible: session.notice.length > 0
        width: Math.min(700, message.implicitWidth + 40)

        PilotText {
            id: message

            anchors.centerIn: parent
            font.pixelSize: 18
            text: session.notice
        }
        TapHandler {
            onTapped: session.notice = ""
        }
        Timer {
            interval: 4500
            running: session.notice.length > 0

            onTriggered: session.notice = ""
        }
    }
}
