import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import "components"
import "pages"

ApplicationWindow {
    id: window

    width: 1280
    height: 800
    minimumWidth: 1120
    minimumHeight: 700
    visible: true
    title: "L1W Console"
    color: theme.window
    flags: Qt.Window | Qt.WindowTitleHint | Qt.WindowSystemMenuHint
           | Qt.WindowMinimizeButtonHint | Qt.WindowCloseButtonHint

    property int currentPage: 0
    readonly property var pageTitles: ["概览", "相机", "控制", "状态", "设置"]

    QtObject {
        id: theme

        property bool dark: false
        readonly property string fontFamily: Qt.platform.os === "osx"
                                                    ? ".AppleSystemUIFont"
                                                    : "sans-serif"
        readonly property color window: dark ? "#161719" : "#F2F2F7"
        readonly property color sidebar: dark ? "#B326272A" : "#CCFFFFFF"
        readonly property color toolbar: dark ? "#9E242528" : "#B8FFFFFF"
        readonly property color card: dark ? "#BC242529" : "#D9FFFFFF"
        readonly property color tile: dark ? "#7A333438" : "#A6F7F7FA"
        readonly property color control: dark ? "#3A3B3F" : "#FFFFFF"
        readonly property color pad: dark ? "#6B2C2D31" : "#99FFFFFF"
        readonly property color cameraBackground: "#0C0D10"
        readonly property color text: dark ? "#F5F5F7" : "#1D1D1F"
        readonly property color secondaryText: dark ? "#B0B0B5" : "#5C5C61"
        readonly property color tertiaryText: dark ? "#7D7D83" : "#8E8E93"
        readonly property color border: dark ? "#28FFFFFF" : "#18000000"
        readonly property color borderStrong: dark ? "#45FFFFFF" : "#26000000"
        readonly property color highlight: dark ? "#24FFFFFF" : "#A6FFFFFF"
        readonly property color muted: dark ? "#303136" : "#E9E9ED"
        readonly property color mutedStrong: dark ? "#48494E" : "#D1D1D6"
        readonly property color selection: dark ? "#293A5A83" : "#CCE7F0FF"
        readonly property color selectionStrong: dark ? "#395A7EAD" : "#B8D5E8FF"
        readonly property color accent: dark ? "#0A84FF" : "#007AFF"
        readonly property color green: dark ? "#30D158" : "#248A3D"
        readonly property color greenSoft: dark ? "#2430D158" : "#17248A3D"
        readonly property color orange: dark ? "#FF9F0A" : "#C93400"
        readonly property color orangeSoft: dark ? "#28FF9F0A" : "#17C93400"
        readonly property color red: dark ? "#FF453A" : "#FF3B30"
        readonly property color redSoft: dark ? "#26FF453A" : "#18FF3B30"
        readonly property color purple: dark ? "#BF5AF2" : "#AF52DE"
        readonly property color cyan: dark ? "#64D2FF" : "#32ADE6"
        readonly property color secondaryAction: dark ? "#3A3B3F" : "#E9E9ED"
    }

    Rectangle {
        anchors.fill: parent
        color: theme.window

        Rectangle {
            id: ambientBlue
            width: parent.width * 0.56
            height: width
            radius: width / 2
            x: parent.width * 0.48
            y: -height * 0.58
            color: theme.dark ? "#141B78E8" : "#1F9ED6FF"
        }

        Rectangle {
            width: parent.width * 0.42
            height: width
            radius: width / 2
            x: -width * 0.58
            y: parent.height * 0.55
            color: theme.dark ? "#0FBF5AF2" : "#12D9B8FF"
        }
    }

    Rectangle {
        id: sidebar
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.margins: 14
        width: 212
        radius: 22
        color: theme.sidebar
        border.color: theme.border
        border.width: 1

        Column {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 14
            spacing: 3

            SidebarItem {
                theme: theme
                width: parent.width
                text: "概览"
                icon: "overview"
                selected: window.currentPage === 0
                onClicked: window.currentPage = 0
            }
            SidebarItem {
                theme: theme
                width: parent.width
                text: "相机"
                icon: "camera"
                selected: window.currentPage === 1
                onClicked: window.currentPage = 1
            }
            SidebarItem {
                theme: theme
                width: parent.width
                text: "控制"
                icon: "control"
                selected: window.currentPage === 2
                onClicked: window.currentPage = 2
            }
            SidebarItem {
                theme: theme
                width: parent.width
                text: "状态"
                icon: "status"
                selected: window.currentPage === 3
                onClicked: window.currentPage = 3
            }
        }

        Column {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 14
            spacing: 10

            Rectangle {
                width: parent.width
                height: 1
                color: theme.border
            }

            SidebarItem {
                theme: theme
                width: parent.width
                text: "设置"
                icon: "settings"
                selected: window.currentPage === 4
                onClicked: window.currentPage = 4
            }
        }
    }

    Item {
        id: contentArea
        anchors.left: sidebar.right
        anchors.leftMargin: 14
        anchors.right: parent.right
        anchors.rightMargin: 14
        anchors.top: parent.top
        anchors.topMargin: 14
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 14

        Rectangle {
            id: toolbar
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 62
            radius: 20
            color: theme.toolbar
            border.color: theme.border
            border.width: 1

            Text {
                anchors.left: parent.left
                anchors.leftMargin: 23
                anchors.verticalCenter: parent.verticalCenter
                text: window.pageTitles[window.currentPage]
                color: theme.text
                font.family: theme.fontFamily
                font.pixelSize: 22
                font.weight: Font.DemiBold
            }

            Row {
                anchors.right: parent.right
                anchors.rightMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                spacing: 10

                StatusPill {
                    theme: theme
                    connected: robot.connected
                    connecting: robot.connecting
                    anchors.verticalCenter: parent.verticalCenter
                }

                ToolButton {
                    id: themeToggle
                    width: 34
                    height: 34
                    display: AbstractButton.IconOnly
                    icon.name: theme.dark ? "weather-clear" : "weather-clear-night"
                    icon.width: 18
                    icon.height: 18
                    icon.color: theme.secondaryText
                    onClicked: theme.dark = !theme.dark

                    background: Rectangle {
                        radius: 10
                        color: themeToggle.down ? theme.selectionStrong
                                                : themeToggle.hovered ? theme.selection
                                                                      : theme.muted
                    }

                    ToolTip.visible: hovered
                    ToolTip.delay: 500
                    ToolTip.text: theme.dark ? "浅色外观" : "深色外观"
                }
            }
        }

        StackLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: toolbar.bottom
            anchors.topMargin: 14
            anchors.bottom: parent.bottom
            currentIndex: window.currentPage

            DashboardPage { theme: theme }
            CameraPage { theme: theme }
            ControlPage { theme: theme }
            StatusPage { theme: theme }
            SettingsPage { theme: theme }
        }
    }

    Shortcut {
        sequence: "Escape"
        enabled: robot.connected
        onActivated: robot.stop()
    }
}
