import QtQuick
import QtQuick.Controls.Basic
import DuoJin.L1W.Remote

ApplicationWindow {
    id: window

    required property var remoteController
    required property var platformController

    width: 1334
    height: 750
    visible: true
    visibility: Window.FullScreen
    color: RemoteTheme.background
    title: qsTr("L1W 掌机遥控器")

    property int currentPage: 0
    property string cameraMode: "mono"
    property string lastDepthCameraMode: "d435Depth"
    property bool enteredApp: false
    property bool restrictedControlInputLatched: false
    readonly property var enabledPages: [0, 1, 3]
    readonly property real interfaceScale: Math.min(width / 1334, height / 750)

    Component.onCompleted: enteredApp = remoteController.connected

    function switchPage(index) {
        if (!enteredApp)
            return
        if (enabledPages.indexOf(index) === -1)
            return
        if (currentPage === index)
            return
        remoteController.stopMotion()
        if (index !== 0 && hasActiveSticks()) {
            restrictedControlInputLatched = true
            controlScopeAlarm.showRemoteOnly()
        }
        currentPage = index
    }

    function stepPage(direction) {
        if (!enteredApp || direction === 0)
            return
        navigationDrawer.close()
        const currentPosition = enabledPages.indexOf(currentPage)
        const step = direction < 0 ? enabledPages.length - 1 : 1
        switchPage(enabledPages[(currentPosition + step) % enabledPages.length])
    }

    function stepNavigationDrawer(direction) {
        if (!enteredApp)
            return
        if (direction < 0)
            navigationDrawer.close()
        else
            navigationDrawer.open()
    }

    function hasActiveSticks() {
        return Math.abs(platformController.leftStickX) > 0.15
               || Math.abs(platformController.leftStickY) > 0.15
               || Math.abs(platformController.rightStickX) > 0.15
               || Math.abs(platformController.rightStickY) > 0.15
    }

    onActiveChanged: {
        if (!active)
            remoteController.stopMotion()
    }
    onClosing: close => {
        remoteController.stopMotion()
        if (remoteController.mappingSessionLocked) {
            close.accepted = false
            mappingLockAlarm.warnExit()
        }
    }

    Connections {
        target: window.platformController
        function onNavigationStepRequested(direction) { window.stepPage(direction) }
        function onNavigationDrawerStepRequested(direction) {
            window.stepNavigationDrawer(direction)
        }
        function onGamepadChanged() {
            const activeInput = window.hasActiveSticks()
            if (!activeInput) {
                window.restrictedControlInputLatched = false
            } else if (!remoteControlPage.active
                       && !window.restrictedControlInputLatched) {
                window.restrictedControlInputLatched = true
                controlScopeAlarm.showRemoteOnly()
            }
        }
        function onValveToggleRequested() {
            if (!remoteControlPage.active)
                controlScopeAlarm.showValveOnly()
        }
    }

    Connections {
        target: window.remoteController
        function onConnectionStateChanged() {
            if (window.remoteController.connected)
                window.enteredApp = true
        }
    }

    Item {
        id: fixedDeck

        width: 1334
        height: 750
        x: (window.width - width * scale) / 2
        y: (window.height - height * scale) / 2
        scale: window.interfaceScale
        transformOrigin: Item.TopLeft

        Rectangle {
            anchors.fill: parent
            color: RemoteTheme.background
        }

        TopStatusBar {
            id: statusBar
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 12
            height: 56
            visible: window.enteredApp
            remote: window.remoteController
            platform: window.platformController
            cameraMode: window.cameraMode
            cameraSwitchVisible: window.currentPage === 0
            onCameraModeRequested: mode => {
                window.cameraMode = mode === "mono" ? "mono"
                                  : mode === "thermal" ? "thermal"
                                  : window.lastDepthCameraMode
            }
        }

        Item {
            id: pageArea
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: statusBar.bottom
            anchors.bottom: parent.bottom
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            anchors.topMargin: 10
            anchors.bottomMargin: 12
            visible: window.enteredApp

            RemoteControlPage {
                id: remoteControlPage
                anchors.fill: parent
                visible: window.currentPage === 0
                active: window.enteredApp && visible && window.currentPage === 0
                remote: window.remoteController
                platform: window.platformController
                cameraMode: window.cameraMode
                onCameraModeRequested: mode => {
                    window.cameraMode = mode
                    if (mode.startsWith("d435"))
                        window.lastDepthCameraMode = mode
                }
            }

            MappingPage {
                anchors.fill: parent
                visible: window.currentPage === 1
                remote: window.remoteController
            }

            SettingsPage {
                anchors.fill: parent
                visible: window.currentPage === 3
                remote: window.remoteController
                platform: window.platformController
            }
        }

        ConnectionSetupPage {
            anchors.fill: parent
            visible: !window.enteredApp
            z: 100
            remote: window.remoteController
            platform: window.platformController
        }

        MappingLockAlarm {
            id: mappingLockAlarm
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.topMargin: 78
            visible: window.enteredApp
                     && window.remoteController.mappingSessionLocked
            saving: window.remoteController.mappingSaving
            starting: !window.remoteController.mappingRunning
            z: 900
        }

        ControlScopeAlarm {
            id: controlScopeAlarm
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.topMargin: window.remoteController.mappingSessionLocked ? 134 : 78
            z: 901
        }

    }

    NavigationEdgeHandle {
        parent: Overlay.overlay
        x: -2 * window.interfaceScale
           + navigationDrawer.position * navigationDrawer.panelWidth
        anchors.verticalCenter: parent.verticalCenter
        width: 56 * window.interfaceScale
        height: 76 * window.interfaceScale
        progress: navigationDrawer.position
        visible: window.enteredApp
        z: 1000
        onClicked: {
            if (navigationDrawer.position >= 0.5)
                navigationDrawer.close()
            else
                navigationDrawer.open()
        }
    }

    LeftNavigationDrawer {
        id: navigationDrawer
        panelWidth: 224 * window.interfaceScale
        width: panelWidth
        height: window.height
        enabled: window.enteredApp
        currentIndex: window.currentPage
        onPageRequested: index => window.switchPage(index)
    }
}
