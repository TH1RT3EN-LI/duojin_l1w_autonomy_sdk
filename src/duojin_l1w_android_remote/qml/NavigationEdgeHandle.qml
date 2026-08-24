import QtQuick
import QtQuick.Controls.Basic

Button {
    id: root

    property real progress: 0
    readonly property bool expanded: progress >= 0.5

    padding: 0
    focusPolicy: Qt.NoFocus
    Accessible.name: expanded ? qsTr("收起导航") : qsTr("打开导航")

    contentItem: Item {
        Image {
            anchors.centerIn: parent
            width: 24
            height: 24
            source: "assets/navigation/nav-expand.svg"
            sourceSize: Qt.size(24, 24)
            fillMode: Image.PreserveAspectFit
            rotation: 180 * root.progress
            visible: status !== Image.Error
            Accessible.ignored: true
        }
    }

    background: Item {}
}
