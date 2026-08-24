import QtQuick
import QtQuick.Controls.Basic

Button {
    id: root

    required property var theme
    property string subtitle: ""
    property string glyph: ""
    property color fillColor: theme.primaryAction
    property color textColor: "white"
    property bool destructive: false
    property int minimumButtonWidth: 78

    implicitWidth: Math.max(minimumButtonWidth, contentRow.implicitWidth + 24)
    implicitHeight: subtitle.length > 0 ? 48 : 40
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    scale: down ? 0.985 : 1

    Accessible.name: text
    Accessible.description: subtitle

    Behavior on scale {
        ScaleAnimator { duration: 90 }
    }

    contentItem: Item {
        Row {
            id: contentRow

            anchors.centerIn: parent
            spacing: root.glyph.length > 0 ? 7 : 0

            GlyphIcon {
                anchors.verticalCenter: parent.verticalCenter
                visible: root.glyph.length > 0
                width: visible ? 16 : 0
                height: width
                kind: root.glyph
                iconColor: root.enabled ? root.textColor : root.theme.tertiaryText
                lineWidth: 1.65
                Accessible.ignored: true
            }

            Column {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 1

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: root.text
                    color: root.enabled ? root.textColor : root.theme.tertiaryText
                    font.family: root.theme.fontFamily
                    font.pixelSize: root.theme.typeLabel
                    font.weight: Font.Medium
                }

                Text {
                    visible: root.subtitle.length > 0
                    text: root.subtitle
                    color: root.enabled
                           ? Qt.rgba(root.textColor.r, root.textColor.g,
                                     root.textColor.b, 0.78)
                           : root.theme.tertiaryText
                    font.family: root.theme.fontFamily
                    font.pixelSize: root.theme.typeCaption
                    font.weight: Font.Medium
                }
            }
        }
    }

    background: Rectangle {
        anchors.fill: parent
        anchors.topMargin: 3
        anchors.bottomMargin: 3
        radius: root.theme.radiusControl
        color: !root.enabled ? root.theme.muted
                             : root.down ? Qt.darker(root.destructive
                                                     ? root.theme.red : root.fillColor, 1.10)
                             : root.hovered ? Qt.lighter(root.destructive
                                                        ? root.theme.red : root.fillColor, 1.035)
                                            : root.destructive ? root.theme.red
                                            : root.fillColor
        border.color: root.activeFocus ? root.theme.accent
                                       : root.fillColor === root.theme.secondaryAction
                                         ? root.theme.border : "transparent"
        border.width: root.activeFocus ? 2
                                       : root.fillColor === root.theme.secondaryAction ? 1 : 0

        Behavior on color {
            ColorAnimation { duration: 100 }
        }
    }
}
