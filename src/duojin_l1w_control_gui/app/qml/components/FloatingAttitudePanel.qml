import QtQuick

Rectangle {
    id: root

    property var theme
    property bool telemetryAvailable: false
    property real roll: 0
    property real pitch: 0
    property real yaw: 0
    property real velocityX: 0
    property bool expanded: true

    width: expanded ? 330 : 50
    height: expanded ? 144 : 50
    radius: expanded ? 20 : height / 2
    color: theme.dark ? "#D9242529" : "#E8FFFFFF"
    border.color: theme.dark ? "#52FFFFFF" : "#26000000"
    border.width: 1
    clip: true

    function keepInBounds() {
        if (!parent)
            return
        x = Math.max(0, Math.min(x, Math.max(0, parent.width - width)))
        y = Math.max(0, Math.min(y, Math.max(0, parent.height - height)))
    }

    Behavior on width {
        NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
    }
    Behavior on height {
        NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
    }
    Behavior on radius {
        NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
    }

    onWidthChanged: keepInBounds()
    onHeightChanged: keepInBounds()
    Component.onCompleted: Qt.callLater(keepInBounds)

    DragHandler {
        id: dragHandler

        target: root
        xAxis.minimum: 0
        xAxis.maximum: root.parent ? Math.max(0, root.parent.width - root.width) : 0
        yAxis.minimum: 0
        yAxis.maximum: root.parent ? Math.max(0, root.parent.height - root.height) : 0
        onActiveChanged: {
            if (!active)
                root.keepInBounds()
        }
    }

    Connections {
        target: root.parent
        ignoreUnknownSignals: true

        function onWidthChanged() {
            root.keepInBounds()
        }

        function onHeightChanged() {
            root.keepInBounds()
        }
    }

    Item {
        id: expandedContent

        anchors.fill: parent
        opacity: root.expanded ? 1 : 0
        visible: opacity > 0

        Behavior on opacity {
            NumberAnimation { duration: 110 }
        }

        AttitudeInstrument {
            anchors.left: parent.left
            anchors.leftMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            width: 116
            height: 116
            theme: root.theme
            active: root.telemetryAvailable
            roll: root.roll
            pitch: root.pitch
        }

        Column {
            anchors.left: parent.left
            anchors.leftMargin: 146
            anchors.top: parent.top
            anchors.topMargin: 18
            width: 140
            spacing: 7

            ValueLine {
                label: "ROLL"
                value: root.telemetryAvailable ? root.roll.toFixed(1) + "°" : "—"
                accent: root.theme.cyan
            }
            ValueLine {
                label: "PITCH"
                value: root.telemetryAvailable ? root.pitch.toFixed(1) + "°" : "—"
                accent: root.theme.purple
            }
            ValueLine {
                label: "YAW"
                value: root.telemetryAvailable ? root.yaw.toFixed(1) + "°" : "—"
                accent: root.theme.orange
            }
            ValueLine {
                label: "VX"
                value: root.telemetryAvailable ? root.velocityX.toFixed(2) + " m/s" : "—"
                accent: root.theme.green
            }
        }

        Rectangle {
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: 10
            width: 26
            height: 26
            radius: 13
            color: collapseHover.hovered ? root.theme.mutedStrong : root.theme.muted

            Text {
                anchors.centerIn: parent
                anchors.verticalCenterOffset: -1
                text: "−"
                color: root.theme.secondaryText
                font.family: root.theme.fontFamily
                font.pixelSize: 17
                font.weight: Font.Medium
            }

            HoverHandler {
                id: collapseHover
                cursorShape: Qt.PointingHandCursor
            }

            TapHandler {
                onTapped: root.expanded = false
            }
        }
    }

    Item {
        anchors.fill: parent
        opacity: root.expanded ? 0 : 1
        visible: opacity > 0

        Behavior on opacity {
            NumberAnimation { duration: 110 }
        }

        AttitudeInstrument {
            anchors.centerIn: parent
            width: 40
            height: 40
            theme: root.theme
            active: root.telemetryAvailable
            roll: root.roll
            pitch: root.pitch
        }

        HoverHandler {
            cursorShape: Qt.PointingHandCursor
        }

        TapHandler {
            onTapped: root.expanded = true
        }
    }

    component ValueLine: Item {
        required property string label
        required property string value
        required property color accent

        width: 140
        height: 20

        Rectangle {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            width: 3
            height: 12
            radius: 1.5
            color: parent.accent
        }

        Text {
            anchors.left: parent.left
            anchors.leftMargin: 11
            anchors.verticalCenter: parent.verticalCenter
            text: parent.label
            color: root.theme.secondaryText
            font.family: root.theme.fontFamily
            font.pixelSize: 10
            font.weight: Font.Medium
        }

        Text {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            text: parent.value
            color: root.theme.text
            font.family: root.theme.fontFamily
            font.pixelSize: 12
            font.weight: Font.DemiBold
        }
    }
}
