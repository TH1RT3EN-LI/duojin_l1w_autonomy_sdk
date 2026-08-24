import QtQuick
import QtMultimedia
import QtQuick.Shapes
import DuoJin.L1W.Remote

Rectangle {
    id: root

    required property url source
    property bool running: false
    property string playbackError
    readonly property bool mjpegSource: {
        const value = String(root.source).toLowerCase()
        return (value.startsWith("http://") || value.startsWith("https://"))
               && value.indexOf(".mjpg") >= 0
    }
    readonly property bool rtspSource: String(root.source).toLowerCase().startsWith("rtsp://")
    readonly property bool hasVideo: mjpegSource
                                     ? mjpegVideo.hasFrame
                                     : rtspSource
                                       ? rtspVideo.hasFrame
                                     : player.hasVideo
                                       && player.playbackState === MediaPlayer.PlayingState
    readonly property string visibleError: mjpegSource
                                             ? mjpegVideo.errorString
                                             : rtspSource
                                               ? rtspVideo.errorString
                                             : playbackError
    readonly property bool loading: running
                                    && String(source).length > 0
                                    && !hasVideo
                                    && visibleError.length === 0

    color: RemoteTheme.videoBackground
    radius: 28
    clip: true
    border.color: RemoteTheme.outline
    border.width: 1

    function updatePlayback() {
        if (root.mjpegSource || root.rtspSource) {
            player.stop()
            player.source = ""
        } else if (root.running && String(root.source).length > 0) {
            root.playbackError = ""
            player.source = root.source
            player.play()
        } else {
            player.stop()
            player.source = ""
        }
    }

    onRunningChanged: updatePlayback()
    onSourceChanged: {
        playbackError = ""
        player.source = root.mjpegSource || root.rtspSource ? "" : root.source
        updatePlayback()
    }

    MediaPlayer {
        id: player
        source: ""
        videoOutput: videoOutput
        onErrorOccurred: (error, errorString) => root.playbackError = errorString
        onPlaybackStateChanged: {
            if (playbackState === MediaPlayer.PlayingState)
                root.playbackError = ""
        }
    }

    Item {
        id: videoContent
        anchors.fill: parent

        VideoOutput {
            id: videoOutput
            anchors.fill: parent
            anchors.margins: 2
            fillMode: VideoOutput.PreserveAspectFit
            visible: !root.mjpegSource
                     && !root.rtspSource
        }

        RtspStreamItem {
            id: rtspVideo
            anchors.fill: parent
            anchors.margins: 2
            source: root.source
            running: root.running && root.rtspSource
            visible: root.rtspSource
        }

        MjpegStreamItem {
            id: mjpegVideo
            anchors.fill: parent
            anchors.margins: 2
            source: root.source
            running: root.running && root.mjpegSource
            visible: root.mjpegSource
        }
    }

    Image {
        z: 2
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.rightMargin: 28
        anchors.bottomMargin: 24
        width: Math.min(parent.width * 0.62, 520)
        height: width
        source: "assets/branding/app-logo.png"
        sourceSize: Qt.size(512, 512)
        fillMode: Image.PreserveAspectFit
        opacity: 0.32
        visible: !root.hasVideo
        asynchronous: true
    }

    Item {
        id: loadingSpinner

        z: 4
        anchors.centerIn: parent
        width: 62
        height: 62
        visible: root.loading
        Accessible.ignored: true

        Shape {
            anchors.fill: parent

            ShapePath {
                strokeColor: "#42FFFFFF"
                strokeWidth: 4
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                PathAngleArc {
                    centerX: loadingSpinner.width / 2
                    centerY: loadingSpinner.height / 2
                    radiusX: 25
                    radiusY: 25
                    startAngle: 0
                    sweepAngle: 360
                }
            }

            ShapePath {
                strokeColor: RemoteTheme.primary
                strokeWidth: 5
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                PathAngleArc {
                    centerX: loadingSpinner.width / 2
                    centerY: loadingSpinner.height / 2
                    radiusX: 25
                    radiusY: 25
                    startAngle: -90
                    sweepAngle: 235
                }
            }
        }

        RotationAnimator on rotation {
            from: 0
            to: 360
            duration: 820
            loops: Animation.Infinite
            running: loadingSpinner.visible
        }
    }

    Rectangle {
        z: 3
        anchors.centerIn: parent
        width: Math.min(parent.width - 64, 620)
        height: errorText.implicitHeight + 32
        visible: root.visibleError.length > 0 && !root.hasVideo
        radius: 18
        color: "#D9FFFFFF"
        border.color: RemoteTheme.warning
        border.width: 1

        Text {
            id: errorText
            anchors.fill: parent
            anchors.margins: 16
            text: qsTr("视频连接失败\n%1").arg(root.visibleError)
            textFormat: Text.PlainText
            color: RemoteTheme.textPrimary
            font.pixelSize: 17
            font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.Wrap
        }
    }

    Rectangle {
        z: 6
        anchors.fill: parent
        radius: root.radius
        color: "transparent"
        border.color: RemoteTheme.outline
        border.width: 1
    }

    Shape {
        id: cornerMask

        readonly property real curve: 0.55228475
        z: 5
        anchors.fill: parent

        ShapePath {
            fillColor: RemoteTheme.background
            strokeColor: "transparent"
            startX: 0
            startY: root.radius
            PathLine { x: 0; y: 0 }
            PathLine { x: root.radius; y: 0 }
            PathCubic {
                x: 0
                y: root.radius
                control1X: root.radius * (1 - cornerMask.curve)
                control1Y: 0
                control2X: 0
                control2Y: root.radius * (1 - cornerMask.curve)
            }
        }

        ShapePath {
            fillColor: RemoteTheme.background
            strokeColor: "transparent"
            startX: cornerMask.width - root.radius
            startY: 0
            PathLine { x: cornerMask.width; y: 0 }
            PathLine { x: cornerMask.width; y: root.radius }
            PathCubic {
                x: cornerMask.width - root.radius
                y: 0
                control1X: cornerMask.width
                control1Y: root.radius * (1 - cornerMask.curve)
                control2X: cornerMask.width - root.radius * (1 - cornerMask.curve)
                control2Y: 0
            }
        }

        ShapePath {
            fillColor: RemoteTheme.background
            strokeColor: "transparent"
            startX: cornerMask.width
            startY: cornerMask.height - root.radius
            PathLine { x: cornerMask.width; y: cornerMask.height }
            PathLine { x: cornerMask.width - root.radius; y: cornerMask.height }
            PathCubic {
                x: cornerMask.width
                y: cornerMask.height - root.radius
                control1X: cornerMask.width - root.radius * (1 - cornerMask.curve)
                control1Y: cornerMask.height
                control2X: cornerMask.width
                control2Y: cornerMask.height - root.radius * (1 - cornerMask.curve)
            }
        }

        ShapePath {
            fillColor: RemoteTheme.background
            strokeColor: "transparent"
            startX: root.radius
            startY: cornerMask.height
            PathLine { x: 0; y: cornerMask.height }
            PathLine { x: 0; y: cornerMask.height - root.radius }
            PathCubic {
                x: root.radius
                y: cornerMask.height
                control1X: 0
                control1Y: cornerMask.height - root.radius * (1 - cornerMask.curve)
                control2X: root.radius * (1 - cornerMask.curve)
                control2Y: cornerMask.height
            }
        }
    }

}
