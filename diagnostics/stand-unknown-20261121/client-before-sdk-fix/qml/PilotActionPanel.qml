pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DuoJin.L1W.Remote

ColumnLayout {
    id: root

    required property var remote
    required property var session

    spacing: 10

    readonly property bool standing: remote.healthy && remote.controlMode === 1 && !session.confirmedCrawl && !remote.lieDownActive
    readonly property bool canRequestStand: remote.controlMode >= 0
    readonly property string stateLabel: !remote.healthy ? qsTr("未知")
        : remote.controlMode === 0 ? qsTr("阻尼")
        : session.confirmedCrawl ? qsTr("匍匐行走模式")
        : remote.lieDownActive ? qsTr("趴下指令已接收")
        : remote.controlMode === 1 ? qsTr("站立模式")
        : remote.controlMode === 3 ? qsTr("运动模式") : qsTr("未知（%1）").arg(remote.controlMode)

    function supportsAction(key) {
        return root.remote.highLevelActions.some(action => action.id === key)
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
                enabled: root.remote.healthy && root.remote.actionResultsSupported && !root.remote.actionPending && !root.remote.estopped && !root.session.remoteControlLocked && root.supportsAction(modelData.key)
                         && (modelData.key === "stand_up" ? root.canRequestStand : root.standing)
                objectName: "action_" + modelData.key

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
                    if (!root.session.remoteControlLocked && root.remote.actionChannelAvailable && !root.remote.estopped)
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
        visible: !root.supportsAction("lock") || !root.supportsAction("stay_mode")
        color: RemoteTheme.textMuted
        text: qsTr("锁定和原地模式在当前 SDK 中不可用")
        wrapMode: Text.Wrap
    }
    PilotText {
        Layout.fillWidth: true
        objectName: "robotActionState"
        color: RemoteTheme.textMuted
        text: qsTr("机器狗状态：%1").arg(root.stateLabel)
    }
    PilotText {
        color: RemoteTheme.textMuted
        font.pixelSize: 16
        text: qsTr("动作反馈")
    }
    PilotText {
        Layout.fillWidth: true
        color: root.remote.lastError ? RemoteTheme.warning : RemoteTheme.textPrimary
        elide: Text.ElideNone
        text: root.session.remoteControlLocked ? qsTr("遥控已锁定，动作不可用")
            : root.remote.lastError || root.remote.actionStatus
              || (root.remote.estopped ? qsTr("设备已停止")
                  : !root.remote.healthy ? qsTr("运动状态不可用")
                  : !root.remote.actionResultsSupported ? qsTr("请更新网关以确认动作结果")
                  : root.remote.controlMode === 0 ? qsTr("请先站立，站稳后可趴下或匍匐行走")
                  : root.session.confirmedCrawl ? qsTr("可用摇杆匍匐行走；选择站立退出匍匐")
                  : root.remote.lieDownActive ? qsTr("请确认趴下动作完成；选择站立可退出")
                  : root.remote.controlMode === 3 ? qsTr("请先停止移动并切换至站立模式")
                  : !root.standing ? qsTr("机器狗状态未识别，请检查状态后选择站立") : qsTr("等待选择动作"))
        wrapMode: Text.Wrap
    }
    Item {
        Layout.fillHeight: true
    }
}
