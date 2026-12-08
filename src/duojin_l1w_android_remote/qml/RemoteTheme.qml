pragma Singleton
import QtQuick
import DuoJin.L1W.Remote

QtObject {
    id: root

    readonly property color background: PilotPreferences.nightMode ? "#0E0E0E" : "#F5F4F1"
    readonly property int bodySize: 20
    readonly property color danger: PilotPreferences.nightMode ? "#D38E86" : "#914D47"
    readonly property color dangerFill: PilotPreferences.nightMode ? "#D38E86" : "#C88179"
    readonly property color dangerText: "#1B1413"
    readonly property color dangerPressed: PilotPreferences.nightMode ? "#BD7C75" : "#B7736C"
    readonly property int drawerWidth: 460
    readonly property color emergencyBorder: danger
    readonly property color emergencyFill: dangerFill
    readonly property int footerHeight: 70
    readonly property int headerHeight: 60
    readonly property int labelSize: 16
    readonly property color mapBackground: PilotPreferences.nightMode ? "#171A19" : "#E7E9E4"
    readonly property color mapGrid: PilotPreferences.nightMode ? "#303A33" : "#B8C0B7"
    readonly property color mapPoint: PilotPreferences.nightMode ? "#9BA99E" : "#5D7062"
    readonly property color mapScan: PilotPreferences.nightMode ? "#91B49C" : "#527C61"
    readonly property color mapPath: PilotPreferences.nightMode ? "#C2D1C5" : "#536D5B"
    readonly property color mapGoal: PilotPreferences.nightMode ? "#D1B074" : "#866322"
    readonly property color mapTarget: mapGoal
    readonly property color mapGridUnknown: PilotPreferences.nightMode ? "#252A27" : "#D7DCD5"
    readonly property color mapGridOccupied: PilotPreferences.nightMode ? "#B1BDB1" : "#59665A"
    readonly property color mapGridFree: PilotPreferences.nightMode ? "#353E37" : "#CDD5CC"
    readonly property color motionCommand: primary
    readonly property color motionTrack: surfaceRaised
    readonly property color outline: PilotPreferences.nightMode ? "#484848" : "#C7C6C1"
    readonly property color overlay: PilotPreferences.nightMode ? "#EB1B1B1B" : "#EBF8F7F4"
    readonly property color primary: PilotPreferences.nightMode ? "#EDEDED" : "#343432"
    readonly property color primaryText: PilotPreferences.nightMode ? "#141414" : "#FAF9F6"
    readonly property color primaryPressed: PilotPreferences.nightMode ? "#C9C9C9" : "#4A4A47"
    readonly property color primarySoft: PilotPreferences.nightMode ? "#303030" : "#E1E0DC"
    readonly property color selectedFill: PilotPreferences.nightMode ? "#484848" : "#C8C7C1"
    readonly property int radiusM: 20
    readonly property int radiusS: 14
    readonly property int sidebarWidth: 216
    readonly property int spaceM: 16
    readonly property int spaceS: 12
    readonly property int spaceXs: 8
    readonly property color success: PilotPreferences.nightMode ? "#91B49C" : "#456F55"
    readonly property color surface: PilotPreferences.nightMode ? "#1B1B1B" : "#ECEBE7"
    readonly property color surfaceRaised: PilotPreferences.nightMode ? "#303030" : "#DFDED9"
    readonly property color textMuted: PilotPreferences.nightMode ? "#AFAFAF" : "#62625D"
    readonly property color textPrimary: PilotPreferences.nightMode ? "#EDEDED" : "#242423"
    readonly property color textTertiary: PilotPreferences.nightMode ? "#969696" : "#70706A"
    readonly property int titleSize: 28
    readonly property int valueSize: 26
    readonly property color videoAccent: "#EDEDED"
    readonly property color videoBackground: "#0B0B0B"
    readonly property color warning: PilotPreferences.nightMode ? "#D1B074" : "#866322"
}
