pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import DuoJin.L1W.Remote

Button {
    id: root

    property bool danger: false
    property color foregroundColor: RemoteTheme.textPrimary
    property int iconSize: 24
    property url iconSource
    property bool primary: false
    property bool quiet: false
    property bool selected: false
    property string symbol: ""

    focusPolicy: Qt.StrongFocus
    implicitHeight: 52
    implicitWidth: Math.max(96, contentRow.implicitWidth + 36)
    padding: 12

    background: Rectangle {
        border.color: root.danger ? RemoteTheme.dangerText : root.primary ? RemoteTheme.primaryText : RemoteTheme.primary
        border.width: root.activeFocus ? 2 : 0
        color: !root.enabled ? (root.quiet ? "transparent" : RemoteTheme.surfaceRaised) : root.danger ? (root.down ? RemoteTheme.dangerPressed : RemoteTheme.dangerFill) : root.primary ? (root.down ? RemoteTheme.primaryPressed : RemoteTheme.primary) : root.down || root.selected ? RemoteTheme.selectedFill : root.quiet ? "transparent" : RemoteTheme.surfaceRaised
        radius: RemoteTheme.radiusS

        Behavior on color {
            ColorAnimation {
                duration: PilotPreferences.reduceMotion ? 0 : 80
            }
        }
    }
    contentItem: Item {
        implicitHeight: contentRow.implicitHeight
        implicitWidth: contentRow.implicitWidth

        Row {
            id: contentRow

            anchors.centerIn: parent
            spacing: buttonIcon.visible ? 10 : 0

            Image {
                id: buttonIcon

                Accessible.ignored: true
                anchors.verticalCenter: parent.verticalCenter
                fillMode: Image.PreserveAspectFit
                height: root.iconSize
                opacity: root.enabled ? 1 : 0.55
                source: root.iconSource
                sourceSize: Qt.size(root.iconSize * 2, root.iconSize * 2)
                visible: String(root.iconSource).length > 0
                width: root.iconSize
            }
            PilotText {
                anchors.verticalCenter: parent.verticalCenter
                color: !root.enabled ? RemoteTheme.textMuted : root.danger ? RemoteTheme.dangerText : root.primary ? RemoteTheme.primaryText : root.foregroundColor
                font.weight: Font.Medium
                text: root.symbol.length ? root.symbol + "  " + root.text : root.text
            }
        }
    }
}
