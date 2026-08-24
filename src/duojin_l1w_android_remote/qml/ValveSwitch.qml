import QtQuick
import QtQuick.Controls.Basic

Button {
    id: root

    required property bool valveOpen
    required property bool commandPending
    signal toggleRequested()

    focusPolicy: Qt.NoFocus
    implicitWidth: 104
    implicitHeight: 72
    onClicked: {
        if (!root.commandPending)
            root.toggleRequested()
    }

    contentItem: Item {
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            height: 8
            color: RemoteTheme.textMuted
        }

        Rectangle {
            id: valveBody

            anchors.centerIn: parent
            width: 44
            height: 44
            radius: 22
            color: root.commandPending ? RemoteTheme.motionTrack
                  : root.down ? RemoteTheme.primarySoft : RemoteTheme.surface

            Rectangle {
                id: valveDirection

                anchors.centerIn: parent
                width: 32
                height: 8
                radius: 4
                rotation: root.valveOpen ? 0 : 90
                color: root.commandPending ? RemoteTheme.textMuted
                      : root.valveOpen ? RemoteTheme.success : RemoteTheme.danger

                Behavior on rotation {
                    RotationAnimation {
                        duration: 180
                        direction: RotationAnimation.Shortest
                        easing.type: Easing.OutCubic
                    }
                }
            }
        }
    }

    background: Item {}

    Accessible.name: root.valveOpen ? qsTr("关闭阀门") : qsTr("打开阀门")
    Accessible.description: qsTr("也可同时按下 L1、R1、L2 和 R2 切换")
}
