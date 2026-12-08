pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import DuoJin.L1W.Remote

TextField {
    id: root

    color: RemoteTheme.textPrimary
    font.pixelSize: RemoteTheme.bodySize
    implicitHeight: 52
    leftPadding: 16
    placeholderTextColor: RemoteTheme.textTertiary
    rightPadding: 16
    selectByMouse: true
    selectedTextColor: RemoteTheme.primaryText
    selectionColor: RemoteTheme.primary

    background: Rectangle {
        border.color: RemoteTheme.primary
        border.width: root.activeFocus ? 2 : 0
        color: RemoteTheme.surfaceRaised
        radius: RemoteTheme.radiusS
    }
}
