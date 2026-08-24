import QtQuick
import QtQuick.Controls.Basic

Item {
    id: root

    property var theme
    property bool telemetryAvailable: false
    property real roll: 0
    property real pitch: 0
    property real yaw: 0
    property real velocityX: 0
    property bool expanded: true

    width: expanded ? 176 : 54
    height: expanded ? 176 : 54

    function keepInBounds() {
        if (!parent)
            return
        x = Math.max(0, Math.min(x, Math.max(0, parent.width - width)))
        y = Math.max(0, Math.min(y, Math.max(0, parent.height - height)))
    }

    onWidthChanged: keepInBounds()
    onHeightChanged: keepInBounds()
    Component.onCompleted: Qt.callLater(keepInBounds)

    DragHandler {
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

    AttitudeInstrument {
        anchors.centerIn: parent
        width: root.expanded ? 168 : 48
        height: width
        theme: root.theme
        active: root.telemetryAvailable
        roll: root.roll
        pitch: root.pitch

    }

    ToolButton {
        id: expandButton

        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: root.expanded ? 3 : 5
        width: root.expanded ? 36 : 44
        height: width
        text: root.expanded ? qsTr("−") : qsTr("+")
        font.family: root.theme ? root.theme.fontFamily : "sans-serif"
        font.pixelSize: root.theme.typeTitle
        focusPolicy: Qt.StrongFocus
        Accessible.name: root.expanded ? qsTr("收起姿态仪") : qsTr("展开姿态仪")
        onClicked: root.expanded = !root.expanded

        contentItem: Text {
            text: expandButton.text
            color: "white"
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            font: expandButton.font
        }

        background: Rectangle {
            anchors.fill: parent
            anchors.margins: 4
            radius: height / 2
            color: expandButton.down ? root.theme.overlayStrong
                                     : expandButton.hovered ? root.theme.overlay
                                                            : root.theme.overlay
            border.color: expandButton.activeFocus && root.theme
                          ? root.theme.accent : "transparent"
            border.width: expandButton.activeFocus ? 2 : 0
        }
    }
}
