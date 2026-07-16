import QtQuick

Item {
    id: root

    property var theme
    property string text
    property string icon
    property bool selected: false
    signal clicked()

    implicitWidth: 184
    implicitHeight: 42

    Rectangle {
        anchors.fill: parent
        radius: 10
        color: root.selected ? theme.selection : "transparent"

        Behavior on color { ColorAnimation { duration: 140 } }
    }

    GlyphIcon {
        id: glyph
        anchors.left: parent.left
        anchors.leftMargin: 13
        anchors.verticalCenter: parent.verticalCenter
        width: 18
        height: 18
        kind: root.icon
        iconColor: root.selected ? theme.accent : theme.secondaryText
    }

    Text {
        anchors.left: glyph.right
        anchors.leftMargin: 11
        anchors.verticalCenter: parent.verticalCenter
        text: root.text
        color: root.selected ? theme.text : theme.secondaryText
        font.family: theme.fontFamily
        font.pixelSize: 14
        font.weight: root.selected ? Font.DemiBold : Font.Medium
    }

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}

