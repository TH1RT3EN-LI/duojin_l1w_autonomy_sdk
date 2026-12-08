pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DuoJin.L1W.Remote

Item {
    id: root

    readonly property string heading: shownPanel === "actions" ? qsTr("动作") : shownPanel === "speed" ? qsTr("速度上限") : shownPanel === "camera" ? qsTr("相机") : shownPanel === "save" ? qsTr("建图结果") : qsTr("告警详情")
    required property var library
    readonly property bool opened: session.panel !== ""
    required property var remote
    required property var session
    property string shownPanel: ""
    property string videoError: ""
    property bool videoHealthy: false

    visible: opened || closeDelay.running

    Component.onCompleted: shownPanel = session.panel
    onOpenedChanged: {
        if (opened) {
            closeDelay.stop();
            shownPanel = session.panel;
        } else
            closeDelay.restart();
    }

    Connections {
        function onPanelChanged() {
            if (root.session.panel !== "")
                root.shownPanel = root.session.panel;
        }

        target: root.session
    }
    Timer {
        id: closeDelay

        interval: PilotPreferences.reduceMotion ? 0 : 160

        onTriggered: root.shownPanel = ""
    }
    Rectangle {
        anchors.fill: parent
        color: "#26000000"
    }
    MouseArea {
        anchors.fill: parent
        enabled: root.opened

        onClicked: root.session.openPanel("")
    }
    Rectangle {
        id: sheet

        anchors.bottom: parent.bottom
        anchors.margins: 12
        anchors.right: parent.right
        anchors.top: parent.top
        color: RemoteTheme.surface
        radius: RemoteTheme.radiusM
        objectName: "operationDrawer"
        width: RemoteTheme.drawerWidth

        transform: Translate {
            x: root.opened ? 0 : sheet.width + 12

            Behavior on x {
                NumberAnimation {
                    duration: PilotPreferences.reduceMotion ? 0 : root.opened ? 220 : 160
                    easing.type: Easing.OutCubic
                }
            }
        }

        MouseArea {
            anchors.fill: parent
        }
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 24
            spacing: 18

            RowLayout {
                Layout.fillWidth: true

                PilotText {
                    Layout.fillWidth: true
                    font.pixelSize: 28
                    font.weight: Font.DemiBold
                    text: root.heading
                    visible: root.shownPanel === "save" || root.shownPanel === "alert"
                }
                Item { Layout.fillWidth: true; visible: root.shownPanel !== "save" && root.shownPanel !== "alert" }
                PilotButton {
                    Accessible.name: qsTr("关闭面板")
                    Layout.preferredWidth: 48
                    objectName: "closePanel"
                    quiet: true
                    text: "×"

                    onClicked: root.session.openPanel("")
                }
            }
            Loader {
                Layout.fillHeight: true
                Layout.fillWidth: true
                active: root.shownPanel !== ""
                enabled: root.opened
                sourceComponent: root.shownPanel === "actions" ? actions : root.shownPanel === "speed" ? speed : root.shownPanel === "camera" ? camera : root.shownPanel === "save" ? saved : alert
            }
        }
    }
    Component {
        id: actions

        PilotActionPanel {
            remote: root.remote
            session: root.session
        }
    }
    Component {
        id: speed

        PilotSpeedPanel {
            session: root.session
        }
    }
    Component {
        id: camera

        PilotCameraPanel {
            session: root.session
            videoHealthy: root.videoHealthy
        }
    }
    Component {
        id: saved

        PilotSavePanel {
            library: root.library
            session: root.session
        }
    }
    Component {
        id: alert

        PilotAlertPanel {
            remote: root.remote
            session: root.session
            videoError: root.videoError
            videoHealthy: root.videoHealthy
        }
    }
}
