pragma Singleton
import QtCore

Settings {
    id: root

    property real armPresetSpeed: 0.3
    property bool fourShoulderStop: true
    property string zeroShoulder: "L1"
    property string gripperShortcut: "L1"
    property real forwardLimit: 0.54
    property real lateralLimit: 0.315
    property bool nightMode: true
    property bool reduceMotion: false
    property bool videoOverlay: true
    property real yawLimit: 0.675

    category: "pilot-interface"
}
