import QtQuick
import QtQuick.Controls.Basic

Item {
    id: root

    property var theme
    property real linearSpeed: 0.45
    property real lateralSpeed: 0.30
    property real angularSpeed: 0.65

    signal command(real forward, real lateral, real yawRate)
    signal released()

    implicitWidth: 280
    implicitHeight: 150
    opacity: enabled ? 1.0 : 0.45

    Behavior on opacity { NumberAnimation { duration: 140 } }

    Item {
        id: keyCluster

        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(parent.width, 244)
        height: Math.min(142, parent.height)

        readonly property real gap: root.theme.spacingS
        readonly property real keySize: Math.min(66, (width - gap * 2) / 3,
                                                 (height - gap) / 2)

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            spacing: keyCluster.gap

            KeyCap {
                width: keyCluster.keySize
                height: width
                keyText: "Q"
                iconSource: "qrc:/qml/assets/icons/rotate-ccw.svg"
                accessibleLabel: qsTr("左转")
                onPressed: root.command(0, 0, root.angularSpeed)
                onReleased: root.released()
            }

            KeyCap {
                width: keyCluster.keySize
                height: width
                keyText: "W"
                directionText: "↑"
                accessibleLabel: qsTr("前进")
                onPressed: root.command(root.linearSpeed, 0, 0)
                onReleased: root.released()
            }

            KeyCap {
                width: keyCluster.keySize
                height: width
                keyText: "E"
                iconSource: "qrc:/qml/assets/icons/rotate-cw.svg"
                accessibleLabel: qsTr("右转")
                onPressed: root.command(0, 0, -root.angularSpeed)
                onReleased: root.released()
            }
        }

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            spacing: keyCluster.gap

            KeyCap {
                width: keyCluster.keySize
                height: width
                keyText: "A"
                directionText: "←"
                accessibleLabel: qsTr("左移")
                onPressed: root.command(0, root.lateralSpeed, 0)
                onReleased: root.released()
            }

            KeyCap {
                width: keyCluster.keySize
                height: width
                keyText: "S"
                directionText: "↓"
                accessibleLabel: qsTr("后退")
                onPressed: root.command(-root.linearSpeed, 0, 0)
                onReleased: root.released()
            }

            KeyCap {
                width: keyCluster.keySize
                height: width
                keyText: "D"
                directionText: "→"
                accessibleLabel: qsTr("右移")
                onPressed: root.command(0, -root.lateralSpeed, 0)
                onReleased: root.released()
            }
        }
    }

    component KeyCap: AbstractButton {
        id: keyCap

        required property string keyText
        property string directionText: ""
        property url iconSource: ""
        required property string accessibleLabel
        focusPolicy: Qt.StrongFocus
        hoverEnabled: true
        scale: down ? 0.98 : 1
        Accessible.name: accessibleLabel

        Behavior on scale {
            ScaleAnimator { duration: 80 }
        }

        contentItem: Item {
            Text {
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.margins: 9
                text: keyCap.keyText
                color: root.theme.tertiaryText
                font.family: root.theme.fontFamily
                font.pixelSize: root.theme.typeCaption
                font.weight: Font.Medium
            }

            Text {
                anchors.centerIn: parent
                anchors.verticalCenterOffset: 4
                text: keyCap.directionText
                visible: keyCap.iconSource.toString().length === 0
                color: root.theme.text
                font.family: root.theme.fontFamily
                font.pixelSize: Math.max(22, parent.width * 0.40)
                font.weight: Font.Medium
            }

            Image {
                anchors.centerIn: parent
                anchors.verticalCenterOffset: 4
                width: Math.max(21, parent.width * 0.36)
                height: width
                visible: keyCap.iconSource.toString().length > 0
                source: keyCap.iconSource
                sourceSize: Qt.size(42, 42)
                smooth: true
                Accessible.ignored: true
            }
        }

        background: Rectangle {
            radius: root.theme.radiusControl
            color: keyCap.down ? root.theme.controlPressed
                               : keyCap.hovered ? root.theme.controlHover
                                                : root.theme.control
            border.color: keyCap.activeFocus ? root.theme.accent
                                             : keyCap.hovered ? root.theme.borderStrong
                                                              : root.theme.border
            border.width: keyCap.activeFocus ? 2 : 1

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: 2
                anchors.rightMargin: 2
                height: 1
                color: root.theme.highlight
                visible: !keyCap.down
            }

            Behavior on color {
                ColorAnimation { duration: 90 }
            }
        }
    }

}
