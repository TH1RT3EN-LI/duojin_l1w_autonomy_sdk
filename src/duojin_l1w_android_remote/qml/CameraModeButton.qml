import QtQuick
import QtQuick.Controls.Basic

Button {
    id: root

    property bool selected: false
    property bool expandIndicatorVisible: false
    property bool expanded: false

    implicitWidth: expandIndicatorVisible ? 96 : 74
    implicitHeight: 48
    focusPolicy: Qt.NoFocus
    Accessible.name: text

    contentItem: Item {
        Text {
            anchors.left: parent.left
            anchors.right: root.expandIndicatorVisible ? expandIndicator.left : parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: root.expandIndicatorVisible ? 10 : 4
            anchors.rightMargin: root.expandIndicatorVisible ? 8 : 4
            text: root.text
            textFormat: Text.PlainText
            color: root.selected ? RemoteTheme.primary : RemoteTheme.textPrimary
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            font.pixelSize: 18
            font.weight: Font.Bold
            font.letterSpacing: 0.3
        }

        Image {
            id: expandIndicator
            visible: root.expandIndicatorVisible
            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            width: 14
            height: 14
            source: "assets/navigation/nav-expand.svg"
            sourceSize: Qt.size(14, 14)
            rotation: root.expanded ? 90 : 0

            Behavior on rotation {
                RotationAnimator { duration: 120; easing.type: Easing.OutCubic }
            }
        }
    }

    background: Rectangle {
        radius: RemoteTheme.radiusS
        color: root.selected ? RemoteTheme.primarySoft
                             : root.down ? RemoteTheme.surfaceRaised : RemoteTheme.overlay
        border.width: 0
    }
}
