import QtQuick

QtObject {
    property bool dark: false

    readonly property string fontFamily: Qt.platform.os === "osx"
                                                ? ".AppleSystemUIFont"
                                                : "Noto Sans CJK SC"

    // macOS window and material hierarchy
    readonly property color window: dark ? "#1B1B1D" : "#E7E8EC"
    readonly property color windowTop: dark ? "#252527" : "#F0F1F4"
    readonly property color windowBottom: dark ? "#19191B" : "#E4E5E9"
    readonly property color toolbar: dark ? "#E62B2B2D" : "#E6FAFAFB"
    readonly property color card: dark ? "#F02C2C2E" : "#F7F7F8"
    readonly property color tile: dark ? "#FF373739" : "#FFFFFFFF"
    readonly property color control: dark ? "#FF414143" : "#FFF7F7F8"
    readonly property color pad: dark ? "#FF222224" : "#FFEDEEF1"
    readonly property color sidebar: dark ? "#E6242426" : "#E6ECEDEF"
    readonly property color inspector: dark ? "#F02C2C2E" : "#F7F7F8"
    readonly property color cameraBackground: "#0B0B0D"
    readonly property color overlay: "#B31C1C1E"
    readonly property color overlayStrong: "#EB1C1C1E"
    readonly property color glassHighlight: dark ? "#24FFFFFF" : "#B8FFFFFF"

    // macOS label hierarchy
    readonly property color text: dark ? "#FFF5F5F7" : "#FF202124"
    readonly property color secondaryText: dark ? "#FFB7B7BC" : "#FF66666B"
    readonly property color tertiaryText: dark ? "#FF7D7D82" : "#FF8A8A8F"
    readonly property color quaternaryText: dark ? "#FF5C5C61" : "#FFAEAEB2"

    // Separators and fills
    readonly property color border: dark ? "#33545458" : "#1F000000"
    readonly property color borderStrong: dark ? "#59545458" : "#38000000"
    readonly property color highlight: glassHighlight
    readonly property color muted: dark ? "#FF333335" : "#FFE3E4E8"
    readonly property color mutedStrong: dark ? "#FF4A4A4C" : "#FFCACBD0"
    readonly property color controlHover: dark ? "#FF4A4A4C" : "#FFFFFFFF"
    readonly property color controlPressed: dark ? "#FF565658" : "#FFDADBE0"
    readonly property color selection: dark ? "#380A84FF" : "#26007AFF"
    readonly property color selectionStrong: dark ? "#5C0A84FF" : "#42007AFF"

    // Apple system colours
    readonly property color accent: dark ? "#FF0A84FF" : "#FF007AFF"
    readonly property color accentSoft: dark ? "#3D0A84FF" : "#29007AFF"
    readonly property color primaryAction: accent
    readonly property color secondaryAction: dark ? "#FF414143" : "#FFF0F0F2"
    readonly property color green: dark ? "#FF30D158" : "#FF248A3D"
    readonly property color greenSoft: dark ? "#3330D158" : "#29248A3D"
    readonly property color orange: dark ? "#FFFF9F0A" : "#FFC93400"
    readonly property color orangeSoft: dark ? "#33FF9F0A" : "#29C93400"
    readonly property color red: dark ? "#FFFF453A" : "#FFD70015"
    readonly property color redSoft: dark ? "#33FF453A" : "#29D70015"
    readonly property color purple: dark ? "#FFBF5AF2" : "#FFAF52DE"
    readonly property color cyan: dark ? "#FF64D2FF" : "#FF0071A4"

    // Point-cloud hierarchy
    readonly property color mapBase: secondaryText
    readonly property color mapReference: tertiaryText
    readonly property color mapLive: accent
    readonly property color mapAligned: cyan
    readonly property color mapPath: text

    // Shared geometry and type scale
    readonly property int spacingXs: 4
    readonly property int spacingS: 8
    readonly property int spacingM: 10
    readonly property int spacingL: 14
    readonly property int spacingXl: 20
    readonly property int radiusSmall: 6
    readonly property int radiusControl: 8
    readonly property int radiusCard: 12
    readonly property int radiusPanel: 14
    readonly property int typeCaption: 11
    readonly property int typeLabel: 13
    readonly property int typeBody: 14
    readonly property int typeTitle: 15
    readonly property int typeHeading: 18
}
