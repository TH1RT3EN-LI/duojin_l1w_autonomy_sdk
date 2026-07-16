import QtQuick

Rectangle {
    id: root

    property var theme
    property bool connected: false
    property bool connecting: false

    implicitWidth: label.implicitWidth + 34
    implicitHeight: 30
    radius: 15
    color: connected ? theme.greenSoft : connecting ? theme.orangeSoft : theme.muted

    Rectangle {
        id: dot
        width: 7
        height: 7
        radius: width / 2
        anchors.left: parent.left
        anchors.leftMargin: 11
        anchors.verticalCenter: parent.verticalCenter
        color: connected ? theme.green : connecting ? theme.orange : theme.tertiaryText

        SequentialAnimation on opacity {
            running: root.connecting
            loops: Animation.Infinite
            NumberAnimation { to: 0.3; duration: 600 }
            NumberAnimation { to: 1.0; duration: 600 }
        }
    }

    Text {
        id: label
        anchors.left: dot.right
        anchors.leftMargin: 7
        anchors.verticalCenter: parent.verticalCenter
        text: root.connected ? "已连接" : root.connecting ? "连接中" : "未连接"
        color: root.connected ? theme.green : root.connecting ? theme.orange : theme.secondaryText
        font.family: theme.fontFamily
        font.pixelSize: 12
        font.weight: Font.DemiBold
    }
}

