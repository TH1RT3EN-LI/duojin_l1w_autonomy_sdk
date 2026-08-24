import QtQuick

Rectangle {
    id: root

    property bool saving: false
    property bool starting: false
    property bool exitAttempt: false

    function warnExit() {
        exitAttempt = true
        exitTimer.restart()
    }

    width: 448
    height: 48
    radius: 14
    color: exitAttempt ? "#E63A2208" : "#D9221A0B"
    border.color: exitAttempt ? RemoteTheme.danger : RemoteTheme.warning
    border.width: 2
    Accessible.role: Accessible.AlertMessage
    Accessible.name: message.text

    Row {
        anchors.centerIn: parent
        spacing: 12

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 26
            height: 26
            radius: 13
            color: root.exitAttempt ? RemoteTheme.danger : RemoteTheme.warning

            Text {
                anchors.centerIn: parent
                text: "!"
                color: "#101010"
                font.pixelSize: 19
                font.weight: Font.Bold
            }
        }

        Text {
            id: message
            anchors.verticalCenter: parent.verticalCenter
            text: root.exitAttempt
                  ? qsTr("请先保存或结束建图，再退出应用")
                  : root.saving ? qsTr("正在保存地图，完成后自动结束")
                  : root.starting ? qsTr("正在启动建图")
                  : qsTr("建图进行中，可切换页面")
            color: "#FFFFFF"
            textFormat: Text.PlainText
            font.pixelSize: 16
            font.weight: Font.DemiBold
        }
    }

    Timer {
        id: exitTimer
        interval: 1800
        onTriggered: root.exitAttempt = false
    }
}
