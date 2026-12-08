pragma ComponentBehavior: Bound
import QtQuick
import DuoJin.L1W.Remote

Text {
    id: root

    color: RemoteTheme.textPrimary
    elide: Text.ElideRight
    font.pixelSize: RemoteTheme.bodySize
    textFormat: Text.PlainText
    verticalAlignment: Text.AlignVCenter
}
