import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQml

import "../components"

FocusScope {
    id: root

    required property var theme

    readonly property bool telemetryAvailable: robot.connected
                                               && robot.telemetryAgeMs >= 0
                                               && robot.telemetryAgeMs <= 500
    readonly property var emptyJointRows: [
        { "name": "FR", "abad": 0, "hip": 0, "knee": 0, "foot": 0 },
        { "name": "FL", "abad": 0, "hip": 0, "knee": 0, "foot": 0 },
        { "name": "RR", "abad": 0, "hip": 0, "knee": 0, "foot": 0 },
        { "name": "RL", "abad": 0, "hip": 0, "knee": 0, "foot": 0 }
    ]
    readonly property var jointRows: robot.joints.length === 4 ? robot.joints
                                                               : emptyJointRows

    function degrees(radians) {
        return radians * 180 / Math.PI
    }

    focus: true

    RowLayout {
        anchors.fill: parent
        spacing: root.theme.spacingS

        CameraView {
            id: cameraView

            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: 560
            theme: root.theme
            running: root.visible && robot.connected
            streamUrl: robot.cameraStreamUrl
            overlayLeftMargin: 12
        }

        Rectangle {
            id: rightPanel

            Layout.fillHeight: true
            Layout.minimumWidth: 280
            Layout.preferredWidth: 320
            Layout.maximumWidth: 340
            radius: root.theme.radiusCard
            color: root.theme.inspector
            border.color: root.theme.border
            border.width: 1

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: root.theme.spacingL
                spacing: root.theme.spacingS

                Text {
                    Layout.fillWidth: true
                    text: qsTr("实时状态")
                    color: root.theme.text
                    font.family: root.theme.fontFamily
                    font.pixelSize: root.theme.typeTitle
                    font.weight: Font.DemiBold
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 230
                    Layout.preferredHeight: 290
                    radius: root.theme.radiusControl
                    color: root.theme.tile
                    border.color: root.theme.border
                    border.width: 1

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: root.theme.spacingXs
                        spacing: 0

                        TelemetryBar {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            name: "ROLL"
                            value: root.degrees(robot.roll)
                            minimumValue: -45
                            maximumValue: 45
                            unit: "°"
                            decimals: 1
                            available: root.telemetryAvailable
                        }

                        TelemetryBar {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            name: "PITCH"
                            value: root.degrees(robot.pitch)
                            minimumValue: -45
                            maximumValue: 45
                            unit: "°"
                            decimals: 1
                            available: root.telemetryAvailable
                        }

                        TelemetryBar {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            name: "YAW"
                            value: root.degrees(robot.yaw)
                            minimumValue: -180
                            maximumValue: 180
                            unit: "°"
                            decimals: 1
                            available: root.telemetryAvailable
                        }

                        TelemetryBar {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            name: "VX"
                            value: robot.bodyVelocity.x
                            minimumValue: -3.7
                            maximumValue: 3.7
                            unit: "m/s"
                            decimals: 2
                            rangeDecimals: 1
                            available: root.telemetryAvailable
                        }

                        TelemetryBar {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            name: "VY"
                            value: robot.bodyVelocity.y
                            minimumValue: -1
                            maximumValue: 1
                            unit: "m/s"
                            decimals: 2
                            available: root.telemetryAvailable
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 38
                    radius: root.theme.radiusControl
                    color: root.theme.tile
                    border.width: 0

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10

                        Text {
                            text: qsTr("控制模式")
                            color: root.theme.tertiaryText
                            font.family: root.theme.fontFamily
                            font.pixelSize: root.theme.typeCaption
                            font.weight: Font.Medium
                        }

                        Item { Layout.fillWidth: true }

                        Text {
                            text: robot.connected ? robot.controlModeName : qsTr("—")
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: root.theme.typeLabel
                            font.weight: Font.DemiBold
                        }
                    }
                }

                L1WModelView {
                    theme: root.theme
                    Layout.fillWidth: true
                    Layout.minimumHeight: 190
                    Layout.preferredHeight: 245
                    Layout.maximumHeight: 270
                    Layout.topMargin: 0
                    joints: root.jointRows
                    telemetryAvailable: root.telemetryAvailable
                    roll: robot.roll
                    pitch: robot.pitch
                    yaw: robot.yaw
                }
            }
        }
    }

    component TelemetryBar: Item {
        id: gauge

        required property string name
        required property real value
        required property real minimumValue
        required property real maximumValue
        property string unit
        property int decimals: 1
        property int rangeDecimals: 0
        property bool available: true

        readonly property real boundedValue: Math.max(minimumValue,
                                                      Math.min(maximumValue, value))
        readonly property real valueRatio: (boundedValue - minimumValue)
                                                / (maximumValue - minimumValue)
        readonly property real zeroRatio: Math.max(0, Math.min(1,
                                                (0 - minimumValue)
                                                / (maximumValue - minimumValue)))
        readonly property bool outOfRange: value < minimumValue || value > maximumValue
        readonly property color liveColor: outOfRange ? root.theme.red
                                                       : root.theme.accent

        function formatted(number, precision) {
            var threshold = Math.pow(10, -precision) / 2
            var safeNumber = Math.abs(number) < threshold ? 0 : number
            return safeNumber.toFixed(precision)
        }

        implicitWidth: 52
        implicitHeight: 230
        opacity: available ? 1 : 0.48

        Rectangle {
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.right: parent.right
            anchors.topMargin: root.theme.spacingS
            anchors.bottomMargin: root.theme.spacingS
            width: 1
            color: root.theme.border
        }

        Text {
            id: gaugeName
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.topMargin: 6
            height: 14
            text: gauge.name
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            color: root.theme.secondaryText
            font.family: root.theme.fontFamily
            font.pixelSize: root.theme.typeCaption
            font.weight: Font.DemiBold
        }

        Item {
            id: currentValue

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: gaugeName.bottom
            height: 29

            RowLayout {
                anchors.centerIn: parent
                spacing: 2

                Text {
                    id: currentNumber

                    Layout.alignment: Qt.AlignBaseline
                    text: gauge.available ? gauge.formatted(gauge.value, gauge.decimals) : "—"
                    color: gauge.outOfRange ? root.theme.red : root.theme.text
                    font.family: root.theme.fontFamily
                    font.pixelSize: root.theme.typeLabel
                    font.weight: Font.DemiBold
                }

                Text {
                    Layout.alignment: Qt.AlignBaseline
                    visible: gauge.available && gauge.unit.length > 0
                    text: gauge.unit
                    color: root.theme.tertiaryText
                    font.family: root.theme.fontFamily
                    font.pixelSize: root.theme.typeCaption
                    font.weight: Font.Medium
                }
            }
        }

        Item {
            id: chart
            anchors.top: currentValue.bottom
            anchors.topMargin: 4
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 7
            anchors.left: parent.left
            anchors.right: parent.right

            Rectangle {
                id: track

                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.topMargin: 6
                anchors.bottomMargin: 6
                x: 11
                width: 6
                radius: width / 2
                color: root.theme.muted

                Rectangle {
                    id: liveFill
                    readonly property real valueY: (1 - gauge.valueRatio) * parent.height
                    readonly property real zeroY: (1 - gauge.zeroRatio) * parent.height

                    x: 1
                    width: parent.width - 2
                    y: Math.min(valueY, zeroY)
                    height: Math.max(2, Math.abs(valueY - zeroY))
                    radius: width / 2
                    color: gauge.liveColor
                    visible: gauge.available

                    Behavior on y {
                        NumberAnimation { duration: 90; easing.type: Easing.Linear }
                    }
                    Behavior on height {
                        NumberAnimation { duration: 90; easing.type: Easing.Linear }
                    }
                }
            }

            Repeater {
                model: 3

                Item {
                    id: tickItem

                    required property int index
                    readonly property real tickRatio: index === 0 ? 1
                                                       : index === 1 ? gauge.zeroRatio : 0

                    x: track.x + track.width + 5
                    y: Math.max(0, Math.min(chart.height - height,
                                           track.y + (1 - tickRatio) * track.height
                                           - height / 2))
                    width: chart.width - x
                    height: 12

                    Rectangle {
                        id: tickMark

                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        width: tickItem.index === 1 ? 8 : 5
                        height: 1
                        color: tickItem.index === 1 ? root.theme.secondaryText
                                                    : root.theme.borderStrong
                    }

                    Text {
                        anchors.left: tickMark.right
                        anchors.leftMargin: 3
                        anchors.verticalCenter: parent.verticalCenter
                        text: tickItem.index === 0
                              ? gauge.formatted(gauge.maximumValue, gauge.rangeDecimals)
                              : tickItem.index === 1 ? "0"
                                                     : gauge.formatted(gauge.minimumValue,
                                                                       gauge.rangeDecimals)
                        color: tickItem.index === 1 ? root.theme.secondaryText
                                                    : root.theme.tertiaryText
                        font.family: root.theme.fontFamily
                        font.pixelSize: root.theme.typeCaption
                        font.weight: tickItem.index === 1 ? Font.Medium : Font.Normal
                    }
                }
            }

            Rectangle {
                width: 8
                height: 8
                radius: width / 2
                x: track.x + (track.width - width) / 2
                y: track.y + (1 - gauge.valueRatio) * track.height - height / 2
                color: gauge.liveColor
                border.color: root.theme.tile
                border.width: 2
                visible: gauge.available

                Behavior on y {
                    NumberAnimation { duration: 90; easing.type: Easing.Linear }
                }
            }
        }
    }

}
