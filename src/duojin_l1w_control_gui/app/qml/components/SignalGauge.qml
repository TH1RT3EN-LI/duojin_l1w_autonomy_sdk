import QtQuick

Item {
    id: root

    property var theme
    property int value: -1
    readonly property int activeBars: value < 0 ? 0 : value >= 80 ? 4 : value >= 55 ? 3 : value >= 30 ? 2 : 1

    implicitWidth: 148
    implicitHeight: 78

    Row {
        id: bars
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 20
        height: 36
        spacing: 5

        Repeater {
            model: 4

            Rectangle {
                required property int index
                width: 9
                height: 10 + index * 8
                anchors.bottom: parent.bottom
                radius: 3
                color: index < root.activeBars ? theme.accent : theme.mutedStrong

                Behavior on color { ColorAnimation { duration: 180 } }
            }
        }
    }

    Text {
        anchors.left: bars.right
        anchors.leftMargin: 14
        anchors.verticalCenter: parent.verticalCenter
        text: root.value < 0 ? "—" : root.value + "%"
        color: theme.text
        font.family: theme.fontFamily
        font.pixelSize: 25
        font.weight: Font.DemiBold
    }
}

