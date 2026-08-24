import QtQuick
import QtQml
import QtQuick.Layouts

import "../components"

Item {
    id: root

    property var theme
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

    function wrappedDegrees(radians) {
        var value = degrees(radians) % 360
        return value > 180 ? value - 360 : value < -180 ? value + 360 : value
    }

    function tint(color, alpha) {
        return Qt.rgba(color.r, color.g, color.b, alpha)
    }

    function legName(name) {
        if (name === "FR")
            return "右前腿"
        if (name === "FL")
            return "左前腿"
        if (name === "RR")
            return "右后腿"
        return "左后腿"
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 14

        GlassCard {
            theme: root.theme
            Layout.fillWidth: true
            Layout.preferredHeight: Math.max(200, Math.min(235, root.height * 0.32))
            Layout.minimumHeight: 200

            ColumnLayout {
                anchors.fill: parent
                spacing: 10

                SectionHeader {
                    title: "机体姿态与速度"
                    detail: robot.connected ? "100 ms 实时更新" : "等待机器人连接"
                    active: robot.connected
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 9

                    TelemetryBar {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        name: "ROLL"
                        value: root.degrees(robot.roll)
                        minimumValue: -45
                        maximumValue: 45
                        unit: "°"
                        decimals: 1
                        available: robot.connected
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
                        available: robot.connected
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
                        available: robot.connected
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
                        available: robot.connected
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
                        available: robot.connected
                    }
                }
            }
        }

        GlassCard {
            theme: root.theme
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 360

            ColumnLayout {
                anchors.fill: parent
                spacing: 12

                SectionHeader {
                    title: "四足关节角度"
                    detail: robot.connected ? "16 路实时遥测" : "离线预览"
                    active: robot.connected
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 9

                    ColumnLayout {
                        Layout.preferredWidth: 225
                        Layout.fillHeight: true
                        spacing: 9

                        LegTelemetryCard {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            rowData: root.jointRows[1]
                        }
                        LegTelemetryCard {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            rowData: root.jointRows[3]
                        }
                    }

                    L1WModelView {
                        theme: root.theme
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumWidth: 380
                        joints: root.jointRows
                        telemetryAvailable: robot.connected
                        roll: robot.roll
                        pitch: robot.pitch
                        yaw: robot.yaw
                    }

                    ColumnLayout {
                        Layout.preferredWidth: 225
                        Layout.fillHeight: true
                        spacing: 9

                        LegTelemetryCard {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            rowData: root.jointRows[0]
                        }
                        LegTelemetryCard {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            rowData: root.jointRows[2]
                        }
                    }
                }
            }
        }
    }

    component LegTelemetryCard: Rectangle {
        id: legCard

        required property var rowData
        readonly property color legColor: root.theme.accent

        radius: 12
        color: root.theme.tile
        border.color: root.theme.border
        border.width: 1

        Rectangle {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: 1
            height: 3
            radius: 1.5
            color: legCard.legColor
            opacity: robot.connected ? 0.9 : 0.42
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 9
            spacing: 4

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Rectangle {
                    width: 7
                    height: 7
                    radius: 3.5
                    color: legCard.legColor
                }

                Text {
                    text: legCard.rowData.name
                    color: root.theme.text
                    font.family: root.theme.fontFamily
                    font.pixelSize: 12
                    font.weight: Font.Bold
                }

                Text {
                    text: root.legName(legCard.rowData.name)
                    color: root.theme.tertiaryText
                    font.family: root.theme.fontFamily
                    font.pixelSize: 9
                }

                Item { Layout.fillWidth: true }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 1

                TelemetryBar {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    compact: true
                    name: "ABAD"
                    value: root.degrees(legCard.rowData.abad)
                    minimumValue: -28
                    maximumValue: 28
                    unit: "°"
                    decimals: 1
                    available: robot.connected
                }
                TelemetryBar {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    compact: true
                    name: "HIP"
                    value: root.degrees(legCard.rowData.hip)
                    minimumValue: -66
                    maximumValue: 170
                    unit: "°"
                    decimals: 1
                    available: robot.connected
                }
                TelemetryBar {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    compact: true
                    name: "KNEE"
                    value: root.degrees(legCard.rowData.knee)
                    minimumValue: -156
                    maximumValue: -34
                    unit: "°"
                    decimals: 1
                    available: robot.connected
                }
                TelemetryBar {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    compact: true
                    name: "FOOT"
                    value: root.wrappedDegrees(legCard.rowData.foot)
                    minimumValue: -180
                    maximumValue: 180
                    unit: "°"
                    decimals: 1
                    available: robot.connected
                }
            }
        }
    }

    component SectionHeader: RowLayout {
        id: header

        required property string title
        required property string detail
        property bool active: false

        Layout.fillWidth: true

        Text {
            text: header.title
            color: root.theme.text
            font.family: root.theme.fontFamily
            font.pixelSize: 17
            font.weight: Font.DemiBold
        }

        Item { Layout.fillWidth: true }

        Rectangle {
            width: 7
            height: 7
            radius: 3.5
            color: header.active ? root.theme.green : root.theme.tertiaryText

            SequentialAnimation on opacity {
                running: header.active
                loops: Animation.Infinite
                NumberAnimation { to: 0.4; duration: 750 }
                NumberAnimation { to: 1; duration: 750 }
            }
        }

        Text {
            text: header.detail
            color: root.theme.tertiaryText
            font.family: root.theme.fontFamily
            font.pixelSize: 11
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
        property color accent: root.theme.accent
        property bool available: true
        property bool compact: false

        readonly property real boundedValue: Math.max(minimumValue,
                                                      Math.min(maximumValue, value))
        readonly property real valueRatio: (boundedValue - minimumValue)
                                                / (maximumValue - minimumValue)
        readonly property real zeroRatio: Math.max(0, Math.min(1,
                                                (0 - minimumValue)
                                                / (maximumValue - minimumValue)))
        readonly property bool outOfRange: value < minimumValue || value > maximumValue
        readonly property color liveColor: outOfRange ? root.theme.red : accent

        function formatted(number, precision) {
            var safeNumber = Math.abs(number) < Math.pow(10, -precision) / 2 ? 0 : number
            return safeNumber.toFixed(precision)
        }

        implicitWidth: compact ? 38 : 120
        implicitHeight: compact ? 135 : 190
        opacity: available ? 1 : 0.48

        Rectangle {
            anchors.fill: parent
            radius: gauge.compact ? 8 : 12
            color: gauge.compact ? "transparent" : root.theme.tile
            border.color: gauge.compact ? "transparent" : root.theme.border
            border.width: 1
        }

        Text {
            id: gaugeName
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: gauge.compact ? 14 : 17
            text: gauge.name
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            color: root.theme.secondaryText
            font.family: root.theme.fontFamily
            font.pixelSize: gauge.compact ? 9 : 11
            font.weight: Font.Bold
        }

        Text {
            id: currentValue
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: gaugeName.bottom
            anchors.topMargin: gauge.compact ? 0 : 1
            height: gauge.compact ? 18 : 24
            text: gauge.available ? gauge.formatted(gauge.value, gauge.decimals)
                                    + gauge.unit : "—"
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            color: gauge.outOfRange ? root.theme.red : root.theme.text
            font.family: root.theme.fontFamily
            font.pixelSize: gauge.compact ? 11 : 16
            font.weight: Font.DemiBold
        }

        Item {
            id: chart
            anchors.top: currentValue.bottom
            anchors.topMargin: gauge.compact ? 3 : 5
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right

            Rectangle {
                id: track
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.horizontalCenter: parent.horizontalCenter
                width: gauge.compact ? 9 : 12
                radius: width / 2
                color: root.theme.muted
                border.color: root.theme.borderStrong
                border.width: 1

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
                model: 5

                Rectangle {
                    required property int index

                    width: gauge.compact ? 14 : 19
                    height: 1
                    anchors.horizontalCenter: track.horizontalCenter
                    y: index * (chart.height - 1) / 4
                    color: root.theme.border
                }
            }

            Rectangle {
                width: gauge.compact ? 17 : 22
                height: 1
                anchors.horizontalCenter: track.horizontalCenter
                y: (1 - gauge.zeroRatio) * chart.height
                color: root.theme.borderStrong
            }

            Rectangle {
                width: gauge.compact ? 17 : 22
                height: gauge.compact ? 2 : 3
                radius: height / 2
                anchors.horizontalCenter: track.horizontalCenter
                y: (1 - gauge.valueRatio) * chart.height - height / 2
                color: gauge.liveColor
                visible: gauge.available

                Behavior on y {
                    NumberAnimation { duration: 90; easing.type: Easing.Linear }
                }
            }

            Text {
                anchors.left: track.right
                anchors.leftMargin: gauge.compact ? 3 : 5
                anchors.top: parent.top
                text: gauge.formatted(gauge.maximumValue, gauge.rangeDecimals)
                color: root.theme.tertiaryText
                font.family: root.theme.fontFamily
                font.pixelSize: gauge.compact ? 7 : 9
            }

            Text {
                anchors.left: track.right
                anchors.leftMargin: gauge.compact ? 3 : 5
                anchors.bottom: parent.bottom
                text: gauge.formatted(gauge.minimumValue, gauge.rangeDecimals)
                color: root.theme.tertiaryText
                font.family: root.theme.fontFamily
                font.pixelSize: gauge.compact ? 7 : 9
            }
        }
    }
}
