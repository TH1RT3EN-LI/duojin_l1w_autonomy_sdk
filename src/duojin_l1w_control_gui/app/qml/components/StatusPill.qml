import QtQuick

Rectangle {
    id: root

    required property var theme
    property bool connected: false
    property bool connecting: false

    implicitWidth: label.implicitWidth + 28
    implicitHeight: 28
    radius: implicitHeight / 2
    color: "transparent"
    border.width: 0
    Accessible.name: label.text

    Rectangle {
        id: dot
        width: 7
        height: 7
        radius: width / 2
        anchors.left: parent.left
        anchors.leftMargin: 6
        anchors.verticalCenter: parent.verticalCenter
        color: connected ? theme.green : connecting ? theme.orange : theme.tertiaryText

        SequentialAnimation on opacity {
            running: root.visible && root.connecting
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
        text: root.connected ? qsTr("已连接")
                             : root.connecting ? qsTr("连接中") : qsTr("未连接")
        color: root.theme.text
        font.family: theme.fontFamily
        font.pixelSize: theme.typeCaption
        font.weight: Font.Medium
    }
}
