import QtQuick
import QtQuick.Controls.Basic

Slider {
    id: root

    property var theme

    implicitHeight: 36
    focusPolicy: Qt.StrongFocus

    background: Rectangle {
        x: root.leftPadding
        y: root.topPadding + root.availableHeight / 2 - height / 2
        implicitWidth: 180
        implicitHeight: root.activeFocus ? 5 : 4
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
        border.color: root.activeFocus ? theme.accent : theme.borderStrong
        border.width: root.activeFocus ? 2 : 1
        scale: root.pressed ? 1.08 : 1

        Behavior on scale { ScaleAnimator { duration: 100 } }

    }
}
