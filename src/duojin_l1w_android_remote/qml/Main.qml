import QtQuick
import QtQuick.Controls.Basic
import DuoJin.L1W.Remote

ApplicationWindow {
    id: window

    readonly property real interfaceScale: Math.min(width / 1334, height / 750)
    required property var platformController
    required property var remoteController

    color: RemoteTheme.background
    height: 750
    title: qsTr("DPilot")
    visibility: Qt.platform.os === "android" ? Window.FullScreen : Window.Windowed
    visible: true
    width: 1334

    onClosing: close => {
        app.session.suspendMotion();
        if (remoteController.mappingSessionLocked) {
            close.accepted = false;
            app.session.notice = qsTr("请先保存或结束建图，再退出应用");
        }
    }

    PilotApp {
        id: app

        appActive: window.active
        height: 750
        objectName: "pilotApp"
        platform: window.platformController
        remote: window.remoteController
        scale: window.interfaceScale
        transformOrigin: Item.TopLeft
        width: 1334
        x: (window.width - width * scale) / 2
        y: (window.height - height * scale) / 2
    }
}
