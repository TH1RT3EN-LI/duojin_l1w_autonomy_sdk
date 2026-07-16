import QtQuick
import QtMultimedia

Rectangle {
    id: root

    property var theme
    property bool running: false
    property url streamUrl
    readonly property bool streaming: player.playbackState === MediaPlayer.PlayingState
                                      && player.hasVideo

    signal cameraError(string message)

    radius: 16
    color: theme.cameraBackground
    clip: true

    onRunningChanged: {
        if (running && streamUrl.toString().length > 0)
            player.play()
        else
            player.stop()
    }

    onStreamUrlChanged: {
        if (running) {
            player.stop()
            player.play()
        }
    }

    MediaPlayer {
        id: player

        source: root.streamUrl
        videoOutput: videoOutput
        onErrorOccurred: function(error, errorString) {
            root.cameraError(errorString)
        }
        onMediaStatusChanged: {
            if (mediaStatus === MediaPlayer.EndOfMedia && root.running)
                play()
        }
    }

    VideoOutput {
        id: videoOutput
        anchors.fill: parent
        fillMode: VideoOutput.PreserveAspectCrop
        visible: root.streaming
    }

    Rectangle {
        anchors.fill: parent
        color: "#0C0D10"
        visible: !root.streaming

        Column {
            anchors.centerIn: parent
            spacing: 12

            GlyphIcon {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 30
                height: 30
                kind: "camera"
                iconColor: "#8E8E93"
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: root.running ? "正在连接视频流" : "未连接"
                color: "#8E8E93"
                font.family: root.theme.fontFamily
                font.pixelSize: 13
                font.weight: Font.Medium
            }
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.margins: 14
        width: liveRow.width + 18
        height: 28
        radius: 14
        color: "#99000000"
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
                color: "#FF453A"
            }

            Text {
                text: "LIVE"
                color: "white"
                font.family: root.theme.fontFamily
                font.pixelSize: 10
                font.weight: Font.Bold
                font.letterSpacing: 0.8
            }
        }
    }

    Timer {
        interval: 2500
        repeat: true
        running: root.running && player.error !== MediaPlayer.NoError
        onTriggered: {
            player.stop()
            player.play()
        }
    }
}
