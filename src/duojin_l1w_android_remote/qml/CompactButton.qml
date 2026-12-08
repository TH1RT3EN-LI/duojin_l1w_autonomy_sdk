import QtQuick
import QtQuick.Controls.Basic
import DuoJin.L1W.Remote

Button {
    id: root

    focusPolicy: Qt.NoFocus

    implicitWidth: 82
    implicitHeight: 48

    contentItem: Text {
        text: root.text
        color: root.enabled ? RemoteTheme.textPrimary : RemoteTheme.textMuted
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        font.pixelSize: RemoteTheme.bodySize
        font.weight: Font.DemiBold
    }

    background: Rectangle {
        radius: RemoteTheme.radiusS
        color: root.down ? RemoteTheme.outline : RemoteTheme.surfaceRaised
        border.color: root.activeFocus ? RemoteTheme.primary : RemoteTheme.outline
        border.width: root.activeFocus ? 2 : 1
    }
}
