pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DuoJin.L1W.Remote

RowLayout {
    id: root

    property string label
    property string value
    property color valueColor: RemoteTheme.textPrimary

    implicitHeight: 56
    spacing: 16

    PilotText {
        Layout.fillWidth: true
        color: RemoteTheme.textMuted
        text: root.label
    }
    PilotText {
        Layout.maximumWidth: 600
        color: root.valueColor
        text: root.value
    }
}
