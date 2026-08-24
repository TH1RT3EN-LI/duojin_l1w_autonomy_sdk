import QtQuick
import QtQuick.Controls.Basic

AbstractButton {
    id: root

    required property var theme
    property bool compact: false

    text: qsTr("软急停")
    implicitWidth: compact ? 124 : 184
    implicitHeight: compact ? 132 : 154
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    scale: down ? 0.98 : hovered ? 1.005 : 1

    Accessible.name: text
    Accessible.description: qsTr("通过 SDK 发送被动模式指令并立即停止运动")

    Behavior on scale {
        NumberAnimation {
            duration: root.down ? 70 : 140
            easing.type: Easing.OutCubic
        }
    }

    contentItem: Item {
        Column {
            anchors.centerIn: parent
            spacing: 6

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: root.compact ? 58 : 66
                height: width
                radius: width / 2
                color: root.enabled ? root.theme.red : root.theme.mutedStrong

                GlyphIcon {
                    anchors.centerIn: parent
                    width: 25
                    height: 25
                    kind: "stop"
                    iconColor: "white"
                    Accessible.ignored: true
                }
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("软急停")
                color: root.enabled ? root.theme.red : root.theme.tertiaryText
                font.family: root.theme.fontFamily
                font.pixelSize: root.theme.typeBody
                font.weight: Font.DemiBold
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("立即停止运动")
                color: root.enabled ? root.theme.secondaryText : root.theme.tertiaryText
                font.family: root.theme.fontFamily
                font.pixelSize: root.theme.typeCaption
            }
        }
    }

    background: Rectangle {
        radius: root.theme.radiusCard
        color: root.down ? Qt.darker(root.theme.redSoft, 1.08)
                         : root.hovered ? Qt.lighter(root.theme.redSoft, 1.06)
                                        : root.theme.redSoft
        border.color: root.activeFocus ? root.theme.accent : "transparent"
        border.width: root.activeFocus ? 2 : 0
    }

    ToolTip.visible: hovered
    ToolTip.delay: 400
    ToolTip.text: qsTr("发送软急停指令并立即停止机器人运动")
}
