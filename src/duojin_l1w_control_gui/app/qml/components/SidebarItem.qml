import QtQuick
import QtQuick.Controls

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
        visible: root.icon !== "settings"
    }

    ToolButton {
        id: settingsGlyph
        visible: root.icon === "settings"
        anchors.left: parent.left
        anchors.leftMargin: 13
        anchors.verticalCenter: parent.verticalCenter
        width: 18
        height: 18
        display: AbstractButton.IconOnly
        focusPolicy: Qt.NoFocus
        padding: 0
        icon.source: "qrc:/qml/assets/icons/cog-6-tooth.svg"
        icon.width: 18
        icon.height: 18
        icon.color: root.selected ? theme.accent : theme.secondaryText

        background: Item { }
    }

    Text {
        anchors.left: root.icon === "settings" ? settingsGlyph.right : glyph.right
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
