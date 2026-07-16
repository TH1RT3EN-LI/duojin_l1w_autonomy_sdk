import QtQuick

import "../components"

Item {
    id: root

    property var theme

    GlassCard {
        anchors.fill: parent
        theme: root.theme
        padding: 9

        CameraView {
            anchors.fill: parent
            theme: root.theme
            running: root.visible && robot.connected
            streamUrl: robot.cameraStreamUrl
        }
    }
}
