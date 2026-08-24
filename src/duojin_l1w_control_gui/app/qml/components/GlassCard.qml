import QtQuick

Rectangle {
    id: root

    required property var theme
    property int padding: theme.spacingL
    default property alias contentData: content.data

    radius: theme.radiusCard
    color: theme.card
    border.color: theme.border
    border.width: 1

    Item {
        id: content
        anchors.fill: parent
        anchors.margins: root.padding
    }
}
