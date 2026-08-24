import QtQuick
import QtQuick.Controls.Basic
import QtQml

AbstractButton {
    id: root

    property color accent: RemoteTheme.primary
    property color fillColor: RemoteTheme.surfaceRaised
    property color borderColor: accent
    property color labelColor: RemoteTheme.textPrimary
    property int outlineWidth: 1
    property real cornerRadius: RemoteTheme.radiusS
    property int labelPixelSize: RemoteTheme.bodySize
    property int labelWeight: Font.DemiBold
    property bool showHoldPrompt: true
    property bool retainDisabledColors: false
    property bool triggerOnClick: false
    property bool matteMetal: false
    property int holdDuration: 850
    property bool clickModeForCurrentPress: false
    property bool holdTriggeredForCurrentPress: false
    signal triggered()

    implicitHeight: 58
    focusPolicy: Qt.NoFocus
    Accessible.name: text
    scale: down ? 0.98 : 1

    onPressedChanged: {
        if (pressed) {
            // Snapshot the gesture mode. The action itself may change external
            // state (for example unlock -> STOP) before the finger is released.
            // That state change must not reinterpret the release as a click.
            root.clickModeForCurrentPress = root.triggerOnClick
            root.holdTriggeredForCurrentPress = false
            if (!root.clickModeForCurrentPress)
                holdTimer.restart()
        } else {
            holdTimer.stop()
        }
    }

    onClicked: {
        if (root.clickModeForCurrentPress && !root.holdTriggeredForCurrentPress)
            root.triggered()
    }

    Timer {
        id: holdTimer
        interval: root.holdDuration
        onTriggered: {
            root.holdTriggeredForCurrentPress = true
            root.triggered()
        }
    }

    contentItem: Text {
        text: root.down && root.showHoldPrompt ? qsTr("继续按住…") : root.text
        color: root.labelColor
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        font.pixelSize: root.labelPixelSize
        font.weight: root.labelWeight
    }

    background: Rectangle {
        id: buttonBackground
        radius: root.cornerRadius
        color: root.fillColor
        gradient: root.matteMetal ? matteGradient : undefined
        border.color: root.enabled || root.retainDisabledColors
                      ? root.borderColor : RemoteTheme.outline
        border.width: root.outlineWidth + (root.down || root.activeFocus ? 1 : 0)

        Gradient {
            id: matteGradient
            GradientStop {
                position: 0.0
                color: root.down ? Qt.darker(root.fillColor, 1.12)
                                 : Qt.lighter(root.fillColor, 1.18)
            }
            GradientStop {
                position: 0.45
                color: root.down ? Qt.darker(root.fillColor, 1.22) : root.fillColor
            }
            GradientStop {
                position: 1.0
                color: root.down ? Qt.darker(root.fillColor, 1.32)
                                 : Qt.darker(root.fillColor, 1.12)
            }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 2
            height: 1
            radius: 1
            color: root.matteMetal && !root.down ? "#66FFFFFF" : "transparent"
        }
    }
}
