import QtQuick

Rectangle {
    id: root

    property var theme
    property string text
    property color fillColor: theme.accent
    property color textColor: "white"
    property bool enabled: true
    property bool destructive: false
    signal clicked()

    implicitWidth: Math.max(96, label.implicitWidth + 32)
    implicitHeight: 38
    radius: 10
    color: !enabled ? theme.muted
                    : mouseArea.pressed ? Qt.darker(fillColor, 1.14)
                    : mouseArea.containsMouse ? Qt.lighter(fillColor, 1.06)
                    : fillColor
    opacity: enabled ? 1.0 : 0.62

    Behavior on color { ColorAnimation { duration: 100 } }

    Text {
        id: label
        anchors.centerIn: parent
        text: root.text
        color: root.enabled ? root.textColor : theme.tertiaryText
        font.family: theme.fontFamily
        font.pixelSize: 13
        font.weight: Font.DemiBold
    }

    MouseArea {
        id: mouseArea
        anchors.fill: parent
        enabled: root.enabled
        hoverEnabled: true
        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: root.clicked()
    }
}

