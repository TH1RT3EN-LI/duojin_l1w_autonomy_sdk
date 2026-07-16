import QtQuick
import QtQuick.Controls

Slider {
    id: root

    property var theme

    implicitHeight: 28

    background: Rectangle {
        x: root.leftPadding
        y: root.topPadding + root.availableHeight / 2 - height / 2
        implicitWidth: 180
        implicitHeight: 5
        width: root.availableWidth
        height: implicitHeight
        radius: height / 2
        color: theme.mutedStrong

        Rectangle {
            width: root.visualPosition * parent.width
            height: parent.height
            radius: parent.radius
            color: theme.accent
        }
    }

    handle: Rectangle {
        x: root.leftPadding + root.visualPosition * (root.availableWidth - width)
        y: root.topPadding + root.availableHeight / 2 - height / 2
        implicitWidth: 20
        implicitHeight: 20
        radius: width / 2
        color: theme.control
        border.color: theme.borderStrong
        border.width: 1

        Rectangle {
            anchors.fill: parent
            anchors.margins: 4
            radius: width / 2
            color: root.pressed ? theme.accent : "transparent"
        }
    }
}

