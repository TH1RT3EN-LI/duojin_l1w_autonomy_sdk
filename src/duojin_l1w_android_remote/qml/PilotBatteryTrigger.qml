pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import DuoJin.L1W.Remote

Button {
    id: root
    objectName: "batteryBoxButton"
    Accessible.name: qsTr("打开电池盒数据")
    width: 54
    height: 54
    padding: 0
    background: Rectangle {
        radius: width / 2
        color: root.down ? RemoteTheme.selectedFill : RemoteTheme.surfaceRaised
    }
    contentItem: Item {
        Image {
            anchors.centerIn: parent
            width: 26
            height: 26
            source: PilotPreferences.nightMode ? "assets/pilot/bolt-night.svg" : "assets/pilot/bolt-day.svg"
            sourceSize: Qt.size(52, 52)
            fillMode: Image.PreserveAspectFit
        }
    }
}
