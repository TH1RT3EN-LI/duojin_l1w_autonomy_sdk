import QtQuick

Rectangle {
    id: root

    property string message: ""

    function showRemoteOnly() {
        message = qsTr("摇杆遥控仅在控制页面生效")
        hideTimer.restart()
    }

    function showValveOnly() {
        message = qsTr("阀门仅可在控制页面操作")
        hideTimer.restart()
    }

    visible: message.length > 0
    width: 390
    height: 48
    radius: 14
    color: "#E63A2208"
    border.color: RemoteTheme.danger
    border.width: 2
    Accessible.role: Accessible.AlertMessage
    Accessible.name: messageText.text

    Row {
        anchors.centerIn: parent
        spacing: 12

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 26
            height: 26
            radius: 13
            color: RemoteTheme.danger

            Text {
                anchors.centerIn: parent
                text: "!"
                color: "#FFFFFF"
                font.pixelSize: 19
                font.weight: Font.Bold
            }
        }

        Text {
            id: messageText
            anchors.verticalCenter: parent.verticalCenter
            text: root.message
            color: "#FFFFFF"
            textFormat: Text.PlainText
            font.pixelSize: 16
            font.weight: Font.DemiBold
        }
    }

    Timer {
        id: hideTimer
        interval: 1800
        onTriggered: root.message = ""
    }
}
