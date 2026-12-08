pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DuoJin.L1W.Remote

Item {
    id: root

    readonly property bool available: level >= 0
    readonly property color chargeColor: !available ? RemoteTheme.textTertiary : percentage <= 10 ? RemoteTheme.danger : percentage <= 20 ? RemoteTheme.warning : RemoteTheme.success
    required property int level
    readonly property int numberWidth: Math.ceil(Math.max(64, percentageMetrics.advanceWidth + 4))
    readonly property int percentage: Math.max(0, Math.min(100, level))

    Accessible.name: available ? qsTr("机器人电量 %1%").arg(percentage) : qsTr("机器人电量未知")
    Accessible.role: Accessible.StaticText
    implicitHeight: 32
    implicitWidth: 56 + numberWidth

    TextMetrics {
        id: percentageMetrics

        font: percentageText.font
        text: "100%"
    }
    RowLayout {
        anchors.fill: parent
        spacing: 10

        Item {
            Accessible.ignored: true
            Layout.maximumWidth: 46
            Layout.minimumWidth: 46
            Layout.preferredHeight: 32
            Layout.preferredWidth: 46

            Rectangle {
                id: body

                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                border.color: root.available ? RemoteTheme.textPrimary : RemoteTheme.textTertiary
                border.width: 2
                color: "transparent"
                height: 24
                radius: 7
                width: 40

                Rectangle {
                    anchors.left: parent.left
                    anchors.leftMargin: body.border.width
                    anchors.verticalCenter: parent.verticalCenter
                    color: root.chargeColor
                    height: body.height - body.border.width * 2
                    radius: Math.min(body.radius - body.border.width, width / 2)
                    visible: root.available
                    width: (body.width - body.border.width * 2) * root.percentage / 100

                    Behavior on width {
                        enabled: root.visible && root.available && !PilotPreferences.reduceMotion

                        NumberAnimation {
                            duration: 180
                            easing.type: Easing.OutCubic
                        }
                    }
                }

            }
            Rectangle {
                anchors.left: body.right
                anchors.leftMargin: 2
                anchors.verticalCenter: parent.verticalCenter
                color: body.border.color
                height: 10
                radius: width / 2
                width: 3
            }
        }
        PilotText {
            id: percentageText
            objectName: "robotBatteryPercentage"

            Accessible.ignored: true
            Layout.fillWidth: true
            Layout.minimumWidth: root.numberWidth
            color: root.available && root.percentage <= 20 ? root.chargeColor : RemoteTheme.textPrimary
            elide: Text.ElideNone
            font.weight: Font.Medium
            text: root.available ? qsTr("%1%").arg(root.percentage) : "—"
        }
    }
}
