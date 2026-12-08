pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import DuoJin.L1W.Remote

AbstractButton {
    id: root

    property string iconName
    property bool selected: false

    Accessible.name: text
    focusPolicy: Qt.StrongFocus
    implicitHeight: 84
    implicitWidth: 76
    topPadding: 10

    background: Rectangle {
        border.color: RemoteTheme.primary
        border.width: root.activeFocus ? 2 : 0
        color: root.down || root.selected ? RemoteTheme.selectedFill : RemoteTheme.overlay
        radius: RemoteTheme.radiusS
    }
    contentItem: Column {
        spacing: 5

        Image {
            anchors.horizontalCenter: parent.horizontalCenter
            height: 30
            source: "assets/pilot/" + root.iconName + (PilotPreferences.nightMode ? "" : "-day") + ".svg"
            sourceSize: Qt.size(32, 32)
            width: 30
        }
        PilotText {
            color: RemoteTheme.textPrimary
            font.pixelSize: 18
            horizontalAlignment: Text.AlignHCenter
            text: root.text
            width: parent.width
        }
    }
}
