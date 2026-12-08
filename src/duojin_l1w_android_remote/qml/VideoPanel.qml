import QtQuick
import QtMultimedia
import QtQuick.Shapes
import DuoJin.L1W.Remote

Rectangle {
    id: root

    property url hardwareSource: source
    readonly property bool hasVideo: mjpegSource ? mjpegVideo.hasFrame : rtspSource ? rtspVideo.hasFrame
                                     : media.item !== null && media.item.hasVideo && media.item.playbackState === MediaPlayer.PlayingState
    readonly property bool loading: running && String(source).length > 0 && !hasVideo && visibleError.length === 0
    readonly property string backend: backendFor(source)
    readonly property bool mjpegSource: backend === "mjpeg"
    property bool showErrorOverlay: true
    property bool showLoadingIndicator: true
    readonly property bool rtspSource: backend === "rtsp"
    property bool running: false
    required property url source
    readonly property string visibleError: mjpegSource ? mjpegVideo.errorString : rtspSource ? rtspVideo.errorString
                                           : media.item ? media.item.errorString : ""

    function backendFor(url) {
        const value = String(url).toLowerCase()
        if (value.startsWith("rtsp://")) return "rtsp"
        if ((value.startsWith("http://") || value.startsWith("https://")) && value.includes(".mjpg")) return "mjpeg"
        return value.length ? "media" : ""
    }

    border.width: 0
    clip: true
    color: RemoteTheme.videoBackground
    radius: 0

    Loader {
        id: media
        // Derive each player's URL from the same source snapshot. QML can
        // deliver source and running notifications in either order.
        readonly property url mediaUrl: root.running && root.backendFor(root.source) === "media" ? root.source : ""
        active: String(mediaUrl).length > 0
        sourceComponent: MediaPlayer {
            autoPlay: true
            source: media.mediaUrl
            videoOutput: videoOutput
        }
    }
    Item {
        id: videoContent

        anchors.fill: parent

        VideoOutput {
            id: videoOutput

            anchors.fill: parent
            fillMode: VideoOutput.PreserveAspectFit
            visible: !root.mjpegSource && !root.rtspSource
        }
        VideoOutput {
            id: hardwareVideo

            anchors.fill: parent
            fillMode: VideoOutput.PreserveAspectFit
            visible: root.rtspSource && rtspVideo.hardwareActive
        }
        RtspStreamItem {
            id: rtspVideo

            anchors.fill: parent
            hardwareSource: root.hardwareSource
            running: root.running && root.rtspSource
            source: root.backendFor(root.source) === "rtsp" ? root.source : ""
            videoSink: hardwareVideo.videoSink
            visible: root.rtspSource && !hardwareActive
        }
        MjpegStreamItem {
            id: mjpegVideo

            anchors.fill: parent
            running: root.running && root.mjpegSource
            source: root.backendFor(root.source) === "mjpeg" ? root.source : ""
            visible: root.mjpegSource
        }
    }
    Image {
        anchors.centerIn: parent
        asynchronous: true
        fillMode: Image.PreserveAspectFit
        height: width * 347 / 1658
        opacity: 0.08
        source: "assets/branding/duojin-logo-light.svg"
        sourceSize: Qt.size(1040, 218)
        visible: !root.hasVideo
        width: Math.min(parent.width * 0.62, 520)
        z: 2
    }
    Item {
        id: loadingSpinner

        Accessible.ignored: true
        anchors.centerIn: parent
        height: 62
        visible: root.showLoadingIndicator && root.loading
        width: 62
        z: 4

        RotationAnimator on rotation {
            duration: PilotPreferences.reduceMotion ? 0 : 820
            from: 0
            loops: Animation.Infinite
            running: loadingSpinner.visible && !PilotPreferences.reduceMotion
            to: 360
        }

        Shape {
            anchors.fill: parent

            ShapePath {
                capStyle: ShapePath.RoundCap
                fillColor: "transparent"
                strokeColor: "#42FFFFFF"
                strokeWidth: 4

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
                capStyle: ShapePath.RoundCap
                fillColor: "transparent"
                strokeColor: RemoteTheme.videoAccent
                strokeWidth: 5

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
    }
    Rectangle {
        anchors.centerIn: parent
        border.color: RemoteTheme.warning
        border.width: 1
        color: RemoteTheme.overlay
        height: errorText.implicitHeight + 32
        radius: 8
        visible: root.showErrorOverlay && root.visibleError.length > 0 && !root.hasVideo
        width: Math.min(parent.width - 64, 620)
        z: 3

        Text {
            id: errorText

            anchors.fill: parent
            anchors.margins: 16
            color: RemoteTheme.textPrimary
            font.pixelSize: 17
            font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("视频连接失败\n%1").arg(root.visibleError)
            textFormat: Text.PlainText
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.Wrap
        }
    }
    Shape {
        id: cornerMask

        readonly property real curve: 0.55228475

        anchors.fill: parent
        visible: root.radius > 0
        z: 5

        ShapePath {
            fillColor: RemoteTheme.background
            startX: 0
            startY: root.radius
            strokeColor: "transparent"

            PathLine {
                x: 0
                y: 0
            }
            PathLine {
                x: root.radius
                y: 0
            }
            PathCubic {
                control1X: root.radius * (1 - cornerMask.curve)
                control1Y: 0
                control2X: 0
                control2Y: root.radius * (1 - cornerMask.curve)
                x: 0
                y: root.radius
            }
        }
        ShapePath {
            fillColor: RemoteTheme.background
            startX: cornerMask.width - root.radius
            startY: 0
            strokeColor: "transparent"

            PathLine {
                x: cornerMask.width
                y: 0
            }
            PathLine {
                x: cornerMask.width
                y: root.radius
            }
            PathCubic {
                control1X: cornerMask.width
                control1Y: root.radius * (1 - cornerMask.curve)
                control2X: cornerMask.width - root.radius * (1 - cornerMask.curve)
                control2Y: 0
                x: cornerMask.width - root.radius
                y: 0
            }
        }
        ShapePath {
            fillColor: RemoteTheme.background
            startX: cornerMask.width
            startY: cornerMask.height - root.radius
            strokeColor: "transparent"

            PathLine {
                x: cornerMask.width
                y: cornerMask.height
            }
            PathLine {
                x: cornerMask.width - root.radius
                y: cornerMask.height
            }
            PathCubic {
                control1X: cornerMask.width - root.radius * (1 - cornerMask.curve)
                control1Y: cornerMask.height
                control2X: cornerMask.width
                control2Y: cornerMask.height - root.radius * (1 - cornerMask.curve)
                x: cornerMask.width
                y: cornerMask.height - root.radius
            }
        }
        ShapePath {
            fillColor: RemoteTheme.background
            startX: root.radius
            startY: cornerMask.height
            strokeColor: "transparent"

            PathLine {
                x: 0
                y: cornerMask.height
            }
            PathLine {
                x: 0
                y: cornerMask.height - root.radius
            }
            PathCubic {
                control1X: 0
                control1Y: cornerMask.height - root.radius * (1 - cornerMask.curve)
                control2X: root.radius * (1 - cornerMask.curve)
                control2Y: cornerMask.height
                x: root.radius
                y: cornerMask.height
            }
        }
    }
}
