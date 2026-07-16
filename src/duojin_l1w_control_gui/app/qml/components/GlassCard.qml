import QtQuick

Rectangle {
    id: root

    property var theme
    property int padding: 20
    default property alias contentData: content.data

    radius: 18
    color: theme.card
    border.color: theme.border
    border.width: 1

    Rectangle {
        anchors.fill: parent
        anchors.margins: 1
        radius: root.radius - 1
        color: "transparent"
        border.color: theme.highlight
        border.width: 1
        opacity: 0.55
    }

    Item {
        id: content
        anchors.fill: parent
        anchors.margins: root.padding
    }
}

