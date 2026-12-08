pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DuoJin.L1W.Remote

ColumnLayout {
    id: root

    required property var remote
    required property var session

    spacing: 10

    // Mode 18 remains active at zero velocity. Posture requests stop motion
    // through the gateway; the SDK checks actual velocity before switching.
    readonly property bool canRequestPosture: session.robotLocked || (session.robotMotionReady && !session.confirmedCrawl)
    readonly property string stateLabel: remote.actionChannelAvailable && session.robotLocked ? qsTr("锁定模式")
        : !remote.healthy ? qsTr("未知")
        : session.robotState === "passive" ? qsTr("阻尼")
        : session.robotState === "lie_down" ? qsTr("趴下模式")
        : session.confirmedCrawl ? qsTr("匍匐行走模式")
        : remote.lieDownActive ? qsTr("趴下指令已接收")
        : session.robotState === "stand" ? qsTr("站立模式")
        : session.robotState === "locomotion" ? qsTr("运动模式") : qsTr("未知（%1）").arg(remote.controlMode)

    function supportsAction(key) {
        return (key !== "lock" || root.remote.robotLockActionSupported)
            && root.remote.highLevelActions.some(action => action.id === key)
    }

    GridLayout {
        Layout.fillWidth: true
        columnSpacing: 12
        columns: 2
        rowSpacing: 8

        Repeater {
            model: [
                {
                    key: "stand_up",
                    label: qsTr("站立"),
                    asset: "stand"
                },
                {
                    key: "lie_down",
                    label: qsTr("趴下"),
                    asset: "crawl"
                },
                {
                    key: "crawl",
                    label: qsTr("匍匐行走"),
                    asset: "crawl"
                },
                {
                    key: "lock",
                    label: qsTr("锁定"),
                    asset: "lock"
                },
                {
                    key: "stay_mode",
                    label: qsTr("原地模式"),
                    asset: "stay"
                }
            ]

            delegate: PilotButton {
                id: actionButton

                required property var modelData

                Accessible.name: modelData.label
                Layout.fillWidth: true
                Layout.preferredHeight: 100
                enabled: modelData.key === "stand_up" ? root.session.canRequestStand
                         : (root.remote.healthy || (root.remote.actionChannelAvailable && root.session.robotLocked)) && root.remote.actionResultsSupported && !root.remote.actionPending && !root.remote.estopped && !root.session.remoteControlLocked && root.supportsAction(modelData.key)
                         && (modelData.key !== "lock" || root.remote.robotLockState === "unlocked")
                         && root.canRequestPosture
                objectName: "action_" + modelData.key
                visible: modelData.key !== "crawl" && modelData.key !== "lock" && modelData.key !== "stay_mode"

                contentItem: Column {
                    opacity: actionButton.enabled ? 1 : 0.45
                    spacing: 4

                    Image {
                        anchors.horizontalCenter: parent.horizontalCenter
                        fillMode: Image.PreserveAspectFit
                        height: 55
                        source: "assets/dog-controller-actions/" + actionButton.modelData.asset
                                + (PilotPreferences.nightMode ? "" : "-day") + ".png"
                        sourceSize: Qt.size(180, 110)
                        width: 118
                    }
                    PilotText {
                        horizontalAlignment: Text.AlignHCenter
                        text: actionButton.modelData.label
                        width: parent.width
                    }
                }

                onClicked: {
                    if (modelData.key === "stand_up") root.session.requestStand();
                    else if (!root.session.remoteControlLocked && root.remote.actionChannelAvailable && !root.remote.estopped)
                        root.remote.runHighLevelAction(modelData.key);
                }
            }
        }
    }
    Rectangle {
        Layout.fillWidth: true
        color: RemoteTheme.outline
        implicitHeight: 1
    }
    PilotText {
        Layout.fillWidth: true
        objectName: "robotActionState"
        color: RemoteTheme.textMuted
        text: qsTr("机器狗状态：%1").arg(root.stateLabel)
    }
    PilotText {
        Layout.fillWidth: true
        visible: text.length > 0
        color: RemoteTheme.warning
        elide: Text.ElideNone
        text: root.remote.lastError
        wrapMode: Text.Wrap
    }
    Item {
        Layout.fillHeight: true
    }
}
