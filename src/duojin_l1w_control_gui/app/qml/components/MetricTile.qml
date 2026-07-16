import QtQuick

Rectangle {
    id: root

    property var theme
    property string label
    property string value
    property string unit
    property color accent: theme.accent

    radius: 13
    color: theme.tile
    border.color: theme.border
    border.width: 1

    Rectangle {
        width: 3
        height: 30
        radius: 1.5
        color: root.accent
        anchors.left: parent.left
        anchors.leftMargin: 13
        anchors.verticalCenter: parent.verticalCenter
    }

    Text {
        anchors.left: parent.left
        anchors.leftMargin: 26
        anchors.top: parent.top
        anchors.topMargin: 12
        text: root.label
        color: theme.secondaryText
        font.family: theme.fontFamily
        font.pixelSize: 11
        font.weight: Font.Medium
    }

    Row {
        anchors.left: parent.left
        anchors.leftMargin: 26
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 11
        spacing: 4

        Text {
            text: root.value
            color: theme.text
            font.family: theme.fontFamily
            font.pixelSize: 19
            font.weight: Font.DemiBold
        }

        Text {
            anchors.baseline: parent.children[0].baseline
            text: root.unit
            color: theme.tertiaryText
            font.family: theme.fontFamily
            font.pixelSize: 11
        }
    }
}

