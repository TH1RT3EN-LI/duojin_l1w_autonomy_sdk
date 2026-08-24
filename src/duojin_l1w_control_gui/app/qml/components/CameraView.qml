import QtQuick
import QtQml
import QtMultimedia
import DuoJin.Video

Rectangle {
    id: root

    property var theme
    property bool running: false
    property url streamUrl
    property bool screenshotInProgress: false
    property int overlayLeftMargin: 14
    property int overlayBottomMargin: 14
    readonly property bool streaming: player.playing && player.hasVideo

    radius: theme.radiusCard
    color: theme.cameraBackground
    border.color: theme.border
    border.width: 1
    clip: true

    function reconnect() {
        if (!running || streamUrl.toString().length === 0)
            return
        retryTimer.stop()
        reconnectTimer.stop()
        player.stop()
        player.source = ""
        reconnectTimer.start()
    }

    function showCameraMessage(message, failed) {
        cameraMessage.text = message
        cameraMessage.color = failed ? root.theme.red : "white"
        cameraMessagePanel.visible = true
        messageTimer.restart()
    }

    function takeScreenshot() {
        if (!streaming || screenshotInProgress)
            return

        const path = robot.nextScreenshotPath()
        if (path.length === 0) {
            showCameraMessage(qsTr("截图失败，请检查设置中的保存位置"), true)
            return
        }

        screenshotInProgress = true
        videoOutput.grabToImage(function(result) {
            screenshotInProgress = false
            if (result && result.saveToFile(path))
                showCameraMessage(qsTr("截图已保存：%1").arg(path), false)
            else
                showCameraMessage(qsTr("截图保存失败：%1").arg(path), true)
        })
    }

    onRunningChanged: {
        if (running)
            reconnect()
        else {
            reconnectTimer.stop()
            player.stop()
            player.source = ""
        }
    }

    onStreamUrlChanged: reconnect()

    RtspVideoPlayer {
        id: player

        videoSink: videoOutput.videoSink
        onErrorOccurred: function(errorString) {
            root.showCameraMessage(errorString.length > 0 ? errorString
                                                          : qsTr("视频流连接失败"), true)
            retryTimer.restart()
        }
        onEndOfStream: {
            if (root.running)
                retryTimer.restart()
        }
    }

    VideoOutput {
        id: videoOutput
        anchors.fill: parent
        fillMode: VideoOutput.PreserveAspectFit
        visible: root.streaming
    }

    Rectangle {
        anchors.fill: parent
        color: root.theme.cameraBackground
        visible: !root.streaming

        Column {
            anchors.centerIn: parent
            spacing: 12

            GlyphIcon {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 30
                height: 30
                kind: "camera"
                iconColor: root.theme.tertiaryText
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: root.running ? qsTr("正在连接视频流") : qsTr("未连接")
                color: root.theme.secondaryText
                font.family: root.theme.fontFamily
                font.pixelSize: root.theme.typeBody
                font.weight: Font.Medium
            }
        }
    }

    Row {
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.leftMargin: root.overlayLeftMargin
        anchors.bottomMargin: root.overlayBottomMargin
        spacing: 8
        visible: root.running
        z: 30

        ActionButton {
            theme: root.theme
            minimumButtonWidth: 72
            text: qsTr("重连")
            glyph: "reconnect"
            fillColor: root.theme.overlay
            textColor: "white"
            onClicked: root.reconnect()
        }

        ActionButton {
            theme: root.theme
            minimumButtonWidth: 72
            text: root.screenshotInProgress ? qsTr("保存中") : qsTr("截图")
            glyph: "camera"
            fillColor: root.theme.overlay
            textColor: "white"
            enabled: root.streaming && !root.screenshotInProgress
            onClicked: root.takeScreenshot()
        }
    }

    Rectangle {
        id: cameraMessagePanel
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 66
        width: Math.min(parent.width - 28, cameraMessage.implicitWidth + 28)
        height: 36
        radius: root.theme.radiusControl
        color: root.theme.overlayStrong
        visible: false
        z: 40

        Text {
            id: cameraMessage
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideMiddle
            color: "white"
            font.family: root.theme.fontFamily
            font.pixelSize: root.theme.typeCaption
            font.weight: Font.Medium
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.leftMargin: root.overlayLeftMargin
        anchors.topMargin: 14
        width: liveRow.width + 18
        height: 28
        radius: height / 2
        color: root.theme.overlay
        visible: root.streaming

        Row {
            id: liveRow
            anchors.centerIn: parent
            spacing: 7

            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 7
                height: 7
                radius: width / 2
                color: root.theme.red
            }

            Text {
                text: qsTr("实时")
                color: "white"
                font.family: root.theme.fontFamily
                font.pixelSize: root.theme.typeCaption
                font.weight: Font.DemiBold
            }
        }
    }

    Timer {
        id: reconnectTimer
        interval: 120
        repeat: false
        onTriggered: {
            if (root.running && root.streamUrl.toString().length > 0) {
                player.source = root.streamUrl
                player.play()
            }
        }
    }

    Timer {
        id: retryTimer
        interval: 2500
        repeat: false
        onTriggered: root.reconnect()
    }

    Timer {
        id: messageTimer
        interval: 5000
        repeat: false
        onTriggered: cameraMessagePanel.visible = false
    }
}
