pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DuoJin.L1W.Remote

Rectangle {
    id: root

    required property var platform
    required property var remote
    required property var session
    required property var handover

    color: RemoteTheme.background
    implicitHeight: RemoteTheme.headerHeight

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 12
        spacing: 12

        Image {
            objectName: "headerLogo"
            Layout.preferredHeight: 40
            Layout.preferredWidth: 180
            fillMode: Image.PreserveAspectFit
            source: PilotPreferences.nightMode ? "assets/branding/duojin-logo-light.svg" : "assets/branding/duojin-logo-dark.svg"
            sourceSize: Qt.size(720, 151)
        }
        Row {
            Layout.leftMargin: 48
            Layout.alignment: Qt.AlignVCenter
            spacing: 0
            visible: root.session.operational

            Repeater {
                model: [
                    { key: "arm", label: qsTr("机械臂") },
                    { key: "remote", label: qsTr("遥控") }
                ]

                delegate: PilotButton {
                    required property var modelData
                    objectName: "mode_" + modelData.key
                    foregroundColor: RemoteTheme.textPrimary
                    height: Math.min(44, RemoteTheme.headerHeight - 12)
                    quiet: true
                    selected: root.session.mode === modelData.key
                    text: modelData.label
                    width: 96
                    onClicked: root.session.selectMode(modelData.key)
                }
            }
        }
        Item {
            Layout.fillWidth: true
        }
        PilotA1zBattery {
            objectName: "batteryBoxHeader"
            visible: root.session.operational && root.session.mode === "arm"
            remote: root.remote
        }
        Item {
            objectName: "wifiStatus"
            readonly property int level: !root.platform.wifiConnected || root.platform.wifiSignalPercent <= 0 ? 0
                                         : root.platform.wifiSignalPercent < 34 ? 1
                                         : root.platform.wifiSignalPercent < 67 ? 2 : 3
            readonly property string signalIcon: !root.platform.wifiConnected ? "off"
                                                  : root.platform.wifiRssi === -127 ? "connected" : level.toString()
            Layout.preferredWidth: 40
            Layout.preferredHeight: 40
            Accessible.role: Accessible.StaticText
            Accessible.name: !root.platform.wifiConnected ? qsTr("Wi-Fi 未连接")
                             : root.platform.wifiRssi === -127 ? qsTr("Wi-Fi 已连接，信号强度未知")
                             : qsTr("Wi-Fi 信号 %1%").arg(Math.max(0, Math.min(100, root.platform.wifiSignalPercent)))
            Image {
                anchors.centerIn: parent
                width: 26
                height: 26
                source: "assets/pilot/wifi-" + parent.signalIcon
                        + (PilotPreferences.nightMode ? "-night.svg" : "-day.svg")
                Accessible.ignored: true
            }
        }
        PilotBattery {
            objectName: "robotBattery"
            Layout.minimumWidth: implicitWidth
            level: root.remote.connected ? root.remote.battery : -1
        }
        PilotButton {
            Layout.preferredHeight: 48
            Layout.preferredWidth: root.session.mode === "arm" ? 176 : root.session.mode === "remote" ? 152 : 128
            danger: true
            iconSource: "assets/pilot/stop.svg"
            objectName: "stopButton"
            text: root.session.mode === "remote" && !root.session.unlockPending
                  && (root.session.stopLatched || root.remote.estopped) ? qsTr("解除停止")
                  : root.session.mode === "remote" ? qsTr("阻尼停止")
                  : root.session.mode === "arm" ? (root.handover.armCanStop ? qsTr("停止并保持") : qsTr("停止不可用")) : qsTr("停止")
            enabled: root.session.operational && root.session.mode === "arm" ? root.handover.armCanStop
                     : (!root.session.operational || root.session.mode !== "remote"
                         || !(root.session.stopLatched || root.remote.estopped)
                         || root.session.unlockPending || root.session.canUnlock)
            visible: root.session.operational || root.remote.navigationRunning || root.remote.mappingSessionLocked

            onClicked: {
                if (root.session.mode === "arm")
                    root.handover.stopArm();
                else if (root.session.mode === "remote" && !root.session.unlockPending
                        && (root.session.stopLatched || root.remote.estopped))
                    root.session.unlock();
                else
                    root.session.stop();
            }
        }
    }
    Connections {
        target: root.handover
        ignoreUnknownSignals: true
        function onArmStopResult(message) { root.session.notice = message }
    }
}
