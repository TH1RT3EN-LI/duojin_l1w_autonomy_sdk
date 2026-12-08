pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DuoJin.L1W.Remote

Item {
    id: root

    required property var remote
    required property var session
    readonly property bool connectionReady: remote.connected
    property bool waitingForConnection: false

    onConnectionReadyChanged: {
        if (connectionReady && waitingForConnection) {
            waitingForConnection = false;
            startTimeout.stop();
            session.enter("remote");
        }
    }
    Timer {
        id: startTimeout
        interval: 2000
        onTriggered: {
            if (!root.waitingForConnection)
                return;
            root.waitingForConnection = false;
            if (root.connectionReady)
                root.session.enter("remote");
            else {
                root.session.settingsTab = "connection";
                root.session.navigate("settings");
            }
        }
    }

    RowLayout {
        anchors.centerIn: parent
        height: Math.min(parent.height - 24, 660)
        spacing: 48
        width: Math.min(parent.width - 48, 1020)

        ColumnLayout {
            Layout.maximumWidth: 420
            Layout.minimumWidth: 420
            Layout.preferredWidth: 420
            spacing: 16

            PilotButton {
                Layout.fillWidth: true
                Layout.preferredHeight: 60
                objectName: "homeEnter"
                primary: true
                text: root.waitingForConnection ? qsTr("连接中…") : qsTr("开始")
                enabled: !root.waitingForConnection

                onClicked: {
                    if (root.connectionReady) {
                        root.session.enter("remote");
                    } else {
                        root.waitingForConnection = true;
                        startTimeout.restart();
                        if (!root.remote.connectionRequested)
                            root.remote.connectGateway();
                    }
                }
            }
        }
        Item {
            Layout.fillHeight: true
            Layout.fillWidth: true
            Layout.minimumWidth: 0

            Image {
                Accessible.ignored: true
                anchors.fill: parent
                fillMode: Image.PreserveAspectFit
                mipmap: true
                source: "assets/branding/l1w-a1z-home-robot.png"
                sourceSize: Qt.size(1200, 900)
                sourceClipRect: Qt.rect(337, 66, 536, 759)
            }
        }
    }
}
