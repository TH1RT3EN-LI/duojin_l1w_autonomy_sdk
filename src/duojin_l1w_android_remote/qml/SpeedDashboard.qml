pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: root

    required property real forwardThrottle
    required property real lateralThrottle
    required property real yawThrottle
    required property real forwardSpeed
    required property real lateralSpeed
    required property real yawSpeed

    implicitWidth: 118
    implicitHeight: meterColumn.implicitHeight

    Column {
        id: meterColumn
        spacing: 14

        ThrottleMeter {
            accessibilityName: qsTr("前后")
            negativeDirection: qsTr("后")
            positiveDirection: qsTr("前")
            unit: qsTr("m/s")
            throttle: root.forwardThrottle
            command: root.forwardThrottle * root.forwardSpeed
        }

        ThrottleMeter {
            accessibilityName: qsTr("横移")
            negativeDirection: qsTr("左")
            positiveDirection: qsTr("右")
            unit: qsTr("m/s")
            throttle: root.lateralThrottle
            command: root.lateralThrottle * root.lateralSpeed
        }

        ThrottleMeter {
            accessibilityName: qsTr("转向")
            negativeDirection: qsTr("左")
            positiveDirection: qsTr("右")
            unit: qsTr("rad/s")
            throttle: root.yawThrottle
            command: root.yawThrottle * root.yawSpeed
        }
    }

    component ThrottleMeter: Item {
        id: meter

        required property string accessibilityName
        required property string negativeDirection
        required property string positiveDirection
        required property string unit
        required property real throttle
        required property real command
        readonly property real normalizedThrottle: Math.max(-1, Math.min(1, throttle))
        readonly property string commandText: Math.abs(command) < 0.005
                                              ? "0.00"
                                              : (command > 0 ? "+" : "") + command.toFixed(2)

        width: root.implicitWidth
        height: 82

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            spacing: 4

            Text {
                id: commandValue

                width: 70
                text: meter.commandText
                color: RemoteTheme.textPrimary
                font.pixelSize: 23
                font.weight: Font.Bold
                horizontalAlignment: Text.AlignRight
            }

            Text {
                anchors.baseline: commandValue.baseline
                text: meter.unit
                color: RemoteTheme.textMuted
                font.pixelSize: 12
                font.weight: Font.DemiBold
            }
        }

        Rectangle {
            id: track

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            anchors.topMargin: 36
            height: 10
            radius: 5
            color: RemoteTheme.motionTrack

            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                height: 8
                width: Math.abs(meter.normalizedThrottle) * parent.width / 2
                x: meter.normalizedThrottle < 0 ? parent.width / 2 - width : parent.width / 2
                radius: 4
                color: RemoteTheme.motionCommand
            }

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.verticalCenter: parent.verticalCenter
                width: 3
                height: 16
                radius: 1.5
                color: RemoteTheme.surface
            }
        }

        Text {
            anchors.left: track.left
            anchors.top: track.bottom
            anchors.topMargin: 6
            text: meter.negativeDirection
            color: RemoteTheme.textMuted
            font.pixelSize: 14
            font.weight: Font.DemiBold
        }

        Text {
            anchors.right: track.right
            anchors.top: track.bottom
            anchors.topMargin: 6
            text: meter.positiveDirection
            color: RemoteTheme.textMuted
            font.pixelSize: 14
            font.weight: Font.DemiBold
        }

        Accessible.role: Accessible.Indicator
        Accessible.name: qsTr("%1 %2 %3")
                         .arg(accessibilityName).arg(commandText).arg(unit)
    }
}
