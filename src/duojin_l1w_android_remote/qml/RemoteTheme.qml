pragma Singleton
import QtQuick

QtObject {
    // Apple-style light appearance; theme switching is intentionally deferred.
    readonly property color background: "#F2F2F7"
    readonly property color surface: "#FFFFFF"
    readonly property color surfaceRaised: "#F2F2F7"
    readonly property color outline: "#C6C6C8"
    readonly property color primary: "#007AFF"
    readonly property color primarySoft: "#E5F1FF"
    readonly property color primaryPressed: "#0056B3"
    readonly property color textPrimary: "#000000"
    readonly property color textMuted: "#3C3C43"
    readonly property color textTertiary: "#8E8E93"
    readonly property color success: "#34C759"
    readonly property color warning: "#FFCC00"
    readonly property color danger: "#FF383C"
    readonly property color dangerPressed: "#C91C26"
    readonly property color emergencyFill: "#C62828"
    readonly property color emergencyBorder: "#F4C95D"
    readonly property color videoBackground: "#000000"
    readonly property color overlay: "#D9FFFFFF"
    readonly property color mapScan: "#00C7BE"
    readonly property color mapPath: "#007AFF"
    readonly property color mapTarget: "#FF8D28"
    readonly property color motionCommand: "#0A8F87"
    readonly property color motionTrack: "#E5E5EA"

    readonly property int spaceXs: 6
    readonly property int spaceS: 10
    readonly property int spaceM: 16
    readonly property int radiusS: 10
    readonly property int radiusM: 16
    readonly property int bodySize: 16
    readonly property int labelSize: 14
    readonly property int titleSize: 20
    readonly property int valueSize: 24
}
