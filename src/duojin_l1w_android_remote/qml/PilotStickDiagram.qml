pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DuoJin.L1W.Remote

ColumnLayout {
    id: root

    readonly property url arrowSource: "assets/pilot/stick-" + (verticalAxis ? "move" : "turn") + (PilotPreferences.nightMode ? "" : "-day") + ".svg"
    required property string title
    property bool verticalAxis: true

    Accessible.name: verticalAxis ? qsTr("左摇杆：前进、后退、左移、右移") : qsTr("右摇杆：左转、右转")
    Accessible.role: Accessible.Graphic
    implicitWidth: 300
    spacing: 16

    PilotText {
        Layout.alignment: Qt.AlignHCenter
        font.pixelSize: 28
        text: root.title
    }
    Item {
        Layout.fillHeight: true
        Layout.fillWidth: true
        implicitHeight: 320

        Image {
            Accessible.ignored: true
            anchors.centerIn: parent
            fillMode: Image.PreserveAspectFit
            height: width
            mipmap: true
            source: "assets/pilot/thumbstick.png"
            sourceSize: Qt.size(512, 512)
            width: Math.min(210, parent.width - 112)
        }
        DirectionArrow {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.topMargin: 24
            visible: root.verticalAxis
        }
        DirectionArrow {
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 24
            anchors.horizontalCenter: parent.horizontalCenter
            rotation: 180
            visible: root.verticalAxis
        }
        DirectionArrow {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            mirrored: !root.verticalAxis
            rotation: root.verticalAxis ? -90 : 0
        }
        DirectionArrow {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            rotation: root.verticalAxis ? 90 : 0
        }
    }

    component DirectionArrow: Item {
        id: arrow

        property bool mirrored: false

        Accessible.ignored: true
        implicitHeight: 40
        implicitWidth: 40

        Image {
            Accessible.ignored: true
            anchors.fill: parent
            fillMode: Image.PreserveAspectFit
            mirror: arrow.mirrored
            source: root.arrowSource
            sourceSize: Qt.size(80, 80)
        }
    }
}
