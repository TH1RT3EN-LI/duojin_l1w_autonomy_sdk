pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DuoJin.L1W.Remote

Item {
    id: root

    required property var library
    required property var handover
    required property var platform
    required property var remote
    required property var session

    Rectangle {
        color: RemoteTheme.surface
        height: parent.height
        width: RemoteTheme.sidebarWidth

        Column {
            anchors.left: parent.left
            anchors.leftMargin: 10
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.top: parent.top
            anchors.topMargin: 24
            spacing: 4

            Repeater {
                model: [
                    {
                        key: "home",
                        icon: "home",
                        label: qsTr("首页")
                    },
                    {
                        key: "health",
                        icon: "health",
                        label: qsTr("状态")
                    },
                    {
                        key: "settings",
                        icon: "settings",
                        label: qsTr("设置")
                    }
                ]

                delegate: PilotButton {
                    id: navigationItem

                    required property var modelData

                    height: 76
                    leftPadding: 28
                    objectName: "nav_" + modelData.key
                    quiet: true
                    rightPadding: 20
                    selected: root.session.page === modelData.key
                    text: modelData.label
                    width: RemoteTheme.sidebarWidth - 20

                    contentItem: RowLayout {
                        spacing: 16

                        Image {
                            Accessible.ignored: true
                            Layout.alignment: Qt.AlignVCenter
                            Layout.preferredHeight: 26
                            Layout.preferredWidth: 26
                            fillMode: Image.PreserveAspectFit
                            source: "assets/pilot/" + navigationItem.modelData.icon + (PilotPreferences.nightMode ? "" : "-day") + ".svg"
                            sourceSize: Qt.size(52, 52)
                        }
                        PilotText {
                            Layout.alignment: Qt.AlignVCenter
                            Layout.fillWidth: true
                            font.weight: Font.Medium
                            text: navigationItem.text
                        }
                    }

                    onClicked: root.session.navigate(modelData.key)

                }
            }
        }
        Rectangle {
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 20
            anchors.horizontalCenter: parent.horizontalCenter
            color: RemoteTheme.surfaceRaised
            height: 28
            radius: 8
            width: versionLabel.implicitWidth + 20

            PilotText {
                id: versionLabel

                anchors.centerIn: parent
                color: RemoteTheme.textMuted
                font.pixelSize: 14
                font.weight: Font.Medium
                text: "v" + Qt.application.version
            }
        }
    }
    Item {
        anchors.fill: parent
        anchors.leftMargin: RemoteTheme.sidebarWidth

        Loader {
            active: root.session.page === "home"
            anchors.fill: parent

            sourceComponent: PilotHome {
                remote: root.remote
                session: root.session
            }
        }
        Loader {
            active: root.session.page === "health"
            anchors.fill: parent
            anchors.margins: 32

            sourceComponent: PilotHealth {
                platform: root.platform
                remote: root.remote
                session: root.session
            }
        }
        Loader {
            active: root.session.page === "settings"
            anchors.fill: parent
            anchors.margins: 32

            sourceComponent: PilotSettings {
                handover: root.handover
                platform: root.platform
                remote: root.remote
                session: root.session
            }
        }
        Loader {
            active: root.session.page === "maps"
            anchors.fill: parent
            anchors.margins: 32

            sourceComponent: PilotMapLibrary {
                library: root.library
                session: root.session
            }
        }
    }
}
