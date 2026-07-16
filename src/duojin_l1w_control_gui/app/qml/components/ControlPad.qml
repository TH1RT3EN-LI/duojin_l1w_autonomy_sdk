import QtQuick

Item {
    id: root

    property var theme
    property bool enabled: true
    property real linearSpeed: 0.45
    property real lateralSpeed: 0.30
    property real angularSpeed: 0.65

    signal command(real forward, real lateral, real yawRate)
    signal released()
    signal emergencyStop()

    implicitWidth: 330
    implicitHeight: 330
    opacity: enabled ? 1.0 : 0.5

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width, parent.height)
        height: width
        radius: width / 2
        color: theme.pad
        border.color: theme.border
        border.width: 1

        Rectangle {
            anchors.centerIn: parent
            width: parent.width * 0.62
            height: width
            radius: width / 2
            color: "transparent"
            border.color: theme.border
            border.width: 1
            opacity: 0.7
        }
    }

    PadButton {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: 27
        icon: "arrow-up"
        enabled: root.enabled
        onPressed: root.command(root.linearSpeed, 0, 0)
        onReleased: root.released()
    }

    PadButton {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 27
        icon: "arrow-down"
        enabled: root.enabled
        onPressed: root.command(-root.linearSpeed, 0, 0)
        onReleased: root.released()
    }

    PadButton {
        anchors.left: parent.left
        anchors.leftMargin: 27
        anchors.verticalCenter: parent.verticalCenter
        icon: "arrow-left"
        enabled: root.enabled
        onPressed: root.command(0, root.lateralSpeed, 0)
        onReleased: root.released()
    }

    PadButton {
        anchors.right: parent.right
        anchors.rightMargin: 27
        anchors.verticalCenter: parent.verticalCenter
        icon: "arrow-right"
        enabled: root.enabled
        onPressed: root.command(0, -root.lateralSpeed, 0)
        onReleased: root.released()
    }

    PadButton {
        anchors.left: parent.left
        anchors.leftMargin: 70
        anchors.top: parent.top
        anchors.topMargin: 70
        icon: "rotate-left"
        enabled: root.enabled
        compact: true
        onPressed: root.command(0, 0, root.angularSpeed)
        onReleased: root.released()
    }

    PadButton {
        anchors.right: parent.right
        anchors.rightMargin: 70
        anchors.top: parent.top
        anchors.topMargin: 70
        icon: "rotate-right"
        enabled: root.enabled
        compact: true
        onPressed: root.command(0, 0, -root.angularSpeed)
        onReleased: root.released()
    }

    Rectangle {
        id: stopButton
        anchors.centerIn: parent
        width: 78
        height: 78
        radius: width / 2
        color: stopMouse.pressed ? Qt.darker(theme.red, 1.15) : theme.red

        Rectangle {
            anchors.centerIn: parent
            width: 22
            height: 22
            radius: 5
            color: "white"
        }

        MouseArea {
            id: stopMouse
            anchors.fill: parent
            enabled: root.enabled
            hoverEnabled: true
            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: root.emergencyStop()
        }
    }

    component PadButton: Rectangle {
        id: padButton

        property string icon
        property bool compact: false
        signal pressed()
        signal released()

        width: compact ? 43 : 56
        height: width
        radius: width / 2
        color: pointer.pressed ? theme.selectionStrong
                               : pointer.containsMouse ? theme.selection
                               : "transparent"

        GlyphIcon {
            anchors.centerIn: parent
            width: padButton.compact ? 18 : 21
            height: width
            kind: padButton.icon
            iconColor: theme.text
        }

        MouseArea {
            id: pointer
            anchors.fill: parent
            enabled: padButton.enabled
            hoverEnabled: true
            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
            onPressed: padButton.pressed()
            onReleased: padButton.released()
            onCanceled: padButton.released()
        }
    }
}

