pragma ComponentBehavior: Bound
import QtQml
import QtQuick
import QtQuick.Controls.Basic
import DuoJin.L1W.Remote

AbstractButton {
    id: root

    property color accent: RemoteTheme.primary
    property color borderColor: accent
    property bool clickModeForCurrentPress: false
    property real cornerRadius: RemoteTheme.radiusS
    property color fillColor: RemoteTheme.surfaceRaised
    property bool gestureActive: false
    property int holdDuration: 850
    property real holdProgress: 0
    property bool holdTriggeredForCurrentPress: false
    property color labelColor: RemoteTheme.textPrimary
    property int labelPixelSize: RemoteTheme.bodySize
    property int labelWeight: Font.DemiBold
    property bool matteMetal: false
    property int outlineWidth: 1
    property bool retainDisabledColors: false
    property bool showHoldPrompt: true
    property bool triggerOnClick: false

    signal triggered

    Accessible.name: text
    focusPolicy: Qt.StrongFocus
    implicitHeight: 58
    scale: 1

    background: Rectangle {
        id: buttonBackground

        border.color: root.enabled || root.retainDisabledColors ? root.borderColor : RemoteTheme.outline
        border.width: root.outlineWidth + (root.down || root.activeFocus ? 1 : 0)
        color: root.fillColor
        gradient: root.matteMetal ? matteGradient : undefined
        radius: root.cornerRadius

        Rectangle {
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            color: root.labelColor
            height: 4
            radius: 2
            visible: root.gestureActive && !root.clickModeForCurrentPress
            width: parent.width * root.holdProgress
        }
        Gradient {
            id: matteGradient

            GradientStop {
                color: root.down ? Qt.darker(root.fillColor, 1.12) : Qt.lighter(root.fillColor, 1.18)
                position: 0.0
            }
            GradientStop {
                color: root.down ? Qt.darker(root.fillColor, 1.22) : root.fillColor
                position: 0.45
            }
            GradientStop {
                color: root.down ? Qt.darker(root.fillColor, 1.32) : Qt.darker(root.fillColor, 1.12)
                position: 1.0
            }
        }
        Rectangle {
            anchors.left: parent.left
            anchors.margins: 2
            anchors.right: parent.right
            anchors.top: parent.top
            color: root.matteMetal && !root.down ? "#66FFFFFF" : "transparent"
            height: 1
            radius: 1
        }
    }
    contentItem: Text {
        color: root.labelColor
        font.pixelSize: root.labelPixelSize
        font.weight: root.labelWeight
        horizontalAlignment: Text.AlignHCenter
        text: root.down && root.showHoldPrompt ? qsTr("继续按住…") : root.text
        textFormat: Text.PlainText
        verticalAlignment: Text.AlignVCenter
    }

    onCanceled: {
        root.gestureActive = false;
        holdTimer.stop();
        progressAnimation.stop();
        root.holdProgress = 0;
    }
    onClicked: {
        if (root.clickModeForCurrentPress && !root.holdTriggeredForCurrentPress)
            root.triggered();
    }
    onEnabledChanged: {
        if (!enabled) {
            holdTimer.stop();
            progressAnimation.stop();
            root.holdProgress = 0;
        }
    }
    onPressed: {
        // One gesture can only trigger once, including pointer reentry and
        // keyboard autorepeat. Snapshot click/hold mode until release.
        if (root.gestureActive)
            return;
        root.gestureActive = true;
        root.clickModeForCurrentPress = root.triggerOnClick;
        root.holdTriggeredForCurrentPress = false;
        if (!root.clickModeForCurrentPress) {
            holdTimer.restart();
            progressAnimation.restart();
        }
    }
    onPressedChanged: {
        if (!pressed) {
            holdTimer.stop();
            progressAnimation.stop();
            root.holdProgress = 0;
        }
    }
    onReleased: root.gestureActive = false

    NumberAnimation {
        id: progressAnimation

        duration: root.holdDuration
        from: 0
        property: "holdProgress"
        target: root
        to: 1
    }
    Timer {
        id: holdTimer

        interval: root.holdDuration

        onTriggered: {
            if (!root.enabled || !root.pressed)
                return;
            root.holdTriggeredForCurrentPress = true;
            root.triggered();
        }
    }
}
