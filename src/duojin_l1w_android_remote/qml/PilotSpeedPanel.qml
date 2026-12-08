pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DuoJin.L1W.Remote

ColumnLayout {
    id: root

    required property var session

    spacing: 20

    PilotText {
        Layout.fillWidth: true
        visible: root.session.remote.motionMode === "crawl"
        color: RemoteTheme.textMuted
        text: qsTr("匍匐时横移上限 0.50 m/s，转向上限 1.00 rad/s")
        wrapMode: Text.Wrap
    }

    PilotText {
        Layout.fillWidth: true
        visible: root.session.remote.connected && !root.session.remote.expandedSpeedLimits
        color: RemoteTheme.textMuted
        text: qsTr("当前网关限速：前后 1.20 m/s，横移 0.70 m/s，转向 1.50 rad/s")
        wrapMode: Text.Wrap
    }

    Repeater {
        model: [
            {
                label: qsTr("前后移动"),
                key: "forwardLimit",
                max: root.session.maxForwardSpeed,
                unit: "m/s"
            },
            {
                label: qsTr("左右横移"),
                key: "lateralLimit",
                max: root.session.maxLateralSpeed,
                unit: "m/s"
            },
            {
                label: qsTr("左右转向"),
                key: "yawLimit",
                max: root.session.maxYawSpeed,
                unit: "rad/s"
            }
        ]

        delegate: ColumnLayout {
            id: axisRow

            required property var modelData

            Layout.fillWidth: true

            PilotRow {
                Layout.fillWidth: true
                label: axisRow.modelData.label + "  (0.10–" + axisRow.modelData.max.toFixed(2) + ")"
                value: Number(PilotPreferences[axisRow.modelData.key]).toFixed(2) + " " + axisRow.modelData.unit
            }
            Slider {
                id: axisSlider

                objectName: axisRow.modelData.key + "Slider"
                Accessible.name: axisRow.modelData.label
                Layout.fillWidth: true
                Layout.preferredHeight: 48
                from: 0.1
                to: axisRow.modelData.max
                value: PilotPreferences[axisRow.modelData.key]

                background: Rectangle {
                    color: RemoteTheme.outline
                    height: 4
                    radius: 2
                    width: axisSlider.availableWidth
                    x: axisSlider.leftPadding
                    y: axisSlider.topPadding + (axisSlider.availableHeight - height) / 2

                    Rectangle {
                        color: RemoteTheme.primary
                        height: parent.height
                        radius: 2
                        width: axisSlider.visualPosition * parent.width
                    }
                }
                handle: Rectangle {
                    border.color: RemoteTheme.primaryText
                    border.width: 2
                    color: RemoteTheme.primary
                    height: 28
                    radius: 14
                    width: 28
                    x: axisSlider.leftPadding + axisSlider.visualPosition * (axisSlider.availableWidth - width)
                    y: axisSlider.topPadding + (axisSlider.availableHeight - height) / 2
                }

                onMoved: PilotPreferences[axisRow.modelData.key] = value
            }

        }
    }
    Item {
        Layout.fillHeight: true
    }
    PilotButton {
        Layout.fillWidth: true
        primary: true
        text: qsTr("完成")

        onClicked: root.session.openPanel("")
    }
}
