import QtQuick

Item {
    id: root

    property var theme
    property int value: -1
    property color gaugeColor: value < 0 ? theme.mutedStrong
                                         : value <= 20 ? theme.red
                                                       : value <= 40 ? theme.orange : theme.green

    implicitWidth: 148
    implicitHeight: 78

    Row {
        id: battery
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        spacing: 3

        Rectangle {
            width: 70
            height: 34
            radius: 9
            color: "transparent"
            border.width: 2
            border.color: theme.tertiaryText

            Rectangle {
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.margins: 4
                width: Math.max(0, (parent.width - 8) * Math.min(100, Math.max(0, root.value)) / 100)
                radius: 5
                color: root.gaugeColor

                Behavior on width { NumberAnimation { duration: 280; easing.type: Easing.OutCubic } }
            }
        }

        Rectangle {
            width: 4
            height: 14
            radius: 2
            anchors.verticalCenter: parent.verticalCenter
            color: theme.tertiaryText
        }
    }

    Text {
        anchors.left: battery.right
        anchors.leftMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        text: root.value < 0 ? "—" : root.value + "%"
        color: theme.text
        font.family: theme.fontFamily
        font.pixelSize: 25
        font.weight: Font.DemiBold
    }
}
