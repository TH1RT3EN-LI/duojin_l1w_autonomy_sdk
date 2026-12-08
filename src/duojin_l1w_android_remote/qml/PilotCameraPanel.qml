pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DuoJin.L1W.Remote

ColumnLayout {
    id: root

    required property var session
    property bool videoHealthy: false

    spacing: 8

    Repeater {
        model: root.session.cameraOptions

        delegate: PilotButton {
            required property var modelData

            Layout.fillWidth: true
            Layout.preferredHeight: 64
            selected: root.session.cameraMode === modelData.key
            text: modelData.label

            onClicked: root.session.cameraMode = modelData.key
        }
    }
    Item {
        Layout.fillHeight: true
    }
}
