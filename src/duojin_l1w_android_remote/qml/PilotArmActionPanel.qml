pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DuoJin.L1W.Remote

ColumnLayout {
    id: root
    required property var handover
    readonly property var armState: handover.armActionsStale ? ({}) : handover.armActions
    readonly property var speedOptions: armState.speed_options_rad_s ?? []
    readonly property real selectedSpeed: PilotPreferences.armPresetSpeed
    readonly property var previewAngles: ({
        zero: [0, 0, 0, 0, 0, 0],
        take: [0, 0, 0, -15, 0, 0]
    })
    readonly property var displayedActions: {
        const actions = Array.from(armState.actions ?? [])
        const zero = actions.find(a => a.name === "zero") ?? actions.find(a => a.name === "home")
        const take = actions.find(a => a.name === "take")
        // Taught poses have a generated command ID and a user-visible label.
        const wp = actions.find(a => a.name === "wp")
                   ?? actions.find(a => a.label === "wp" && a !== zero && a !== take)
        return [zero ?? {name: "zero", unavailable: true},
                take ?? {name: "take", unavailable: true},
                wp ?? {name: "wp", unavailable: true}]
    }
    function previewSource(name, joints) {
        const expected = previewAngles[name]
        if (!expected || !joints || joints.length !== 6)
            return ""
        for (let i = 0; i < 6; ++i) {
            if (typeof joints[i] !== "number" || !Number.isFinite(joints[i]) || Math.abs(joints[i] - expected[i]) > 0.001)
                return ""
        }
        return "assets/pilot/arm-poses/" + name + ".png"
    }
    spacing: 10

    ColumnLayout {
        Layout.fillWidth: true
        visible: root.armState.can_save_pose === true
        spacing: 6
        PilotField {
            id: poseName
            objectName: "newPoseName"
            Layout.fillWidth: true
            placeholderText: qsTr("新动作名称")
            Accessible.name: placeholderText
            maximumLength: 24
            enabled: !root.handover.poseSavePending
            onAccepted: Qt.inputMethod.hide()
        }
        PilotButton {
            objectName: "saveCurrentPose"
            Layout.fillWidth: true
            text: root.handover.poseSavePending ? qsTr("正在保存…") : qsTr("保存当前姿态")
            enabled: poseName.text.trim().length > 0 && root.handover.armCanCommand
                     && root.armState.feedback_fresh === true && !root.handover.poseSavePending
            onClicked: {
                Qt.inputMethod.hide()
                root.handover.saveCurrentPose(poseName.text)
            }
        }
        PilotText {
            Layout.fillWidth: true
            visible: text.length > 0
            text: root.handover.poseSaveMessage ?? ""
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }
        Connections {
            target: root.handover
            ignoreUnknownSignals: true
            function onPoseSaved(label) {
                if (poseName.text.trim() === label) poseName.clear()
            }
        }
    }

    PilotText {
        Layout.fillWidth: true
        visible: root.armState.connected !== true || root.armState.ready === false
                 || root.armState.hold_code === "HANDHELD_LOST" || root.armState.hold_code === "HANDHELD_STOP"
        color: RemoteTheme.warning
        wrapMode: Text.Wrap
        text: root.armState.connected !== true ? qsTr("等待机械臂动作服务")
              : root.armState.hold_code === "HANDHELD_LOST" ? qsTr("连接中断后已保持，选择动作继续")
              : root.armState.hold_code === "HANDHELD_STOP" ? qsTr("已停止并保持") : qsTr("机械臂尚未就绪")
    }
    PilotText {
        Layout.fillWidth: true
        visible: root.armState.gravity_mode === true
        color: RemoteTheme.warning
        wrapMode: Text.Wrap
        text: qsTr("请先在模式中确认切换到位置模式，再执行预设动作。")
    }
    PilotText {
        Layout.fillWidth: true
        visible: root.speedOptions.length > 0 && !Array.from(root.speedOptions).includes(root.selectedSpeed)
        color: RemoteTheme.warning
        wrapMode: Text.Wrap
        text: qsTr("已保存的预设动作速度不可用，请在设置中重新选择。")
    }
    GridLayout {
        Layout.fillWidth: true
        columns: 2
        columnSpacing: 18
        rowSpacing: 18
        Repeater {
            model: root.displayedActions
            delegate: Button {
                id: poseButton
                required property var modelData
                readonly property bool available: modelData.unavailable !== true
                readonly property bool oldHome: modelData.name === "home"
                readonly property bool zeroAction: available && modelData.name === "zero"
                readonly property bool zeroValid: zeroAction && modelData.joints_deg?.length === 6
                                                  && modelData.joints_deg.every(value => typeof value === "number" && value === 0)
                readonly property string preview: root.previewSource(modelData.name, modelData.joints_deg)
                Layout.fillWidth: true
                Layout.columnSpan: oldHome || (zeroAction && !zeroValid) ? 2 : 1
                Layout.preferredHeight: oldHome || (zeroAction && !zeroValid) ? 64 : 136
                objectName: "armAction_" + modelData.name
                text: oldHome ? qsTr("归零（等待控制器更新）")
                      : modelData.name === "zero" && !available ? qsTr("归零")
                      : zeroAction ? (zeroValid ? qsTr("归零") : qsTr("归零（配置异常）")) : modelData.name === "take" ? qsTr("拿") : "wp"
                Accessible.name: text
                enabled: available && root.handover.armCanCommand && root.armState.gravity_mode === false
                         && (root.speedOptions.length === 0 || Array.from(root.speedOptions).includes(root.selectedSpeed)) && !oldHome && (!zeroAction || zeroValid)
                onClicked: root.handover.commandArmAction(modelData.name, false, root.speedOptions.length > 0 ? root.selectedSpeed : 0)
                background: Rectangle {
                    color: poseButton.down ? RemoteTheme.selectedFill : RemoteTheme.surfaceRaised
                    border.color: RemoteTheme.primary
                    border.width: poseButton.activeFocus ? 2 : 0
                    radius: RemoteTheme.radiusS
                    opacity: poseButton.enabled ? 1 : 0.65
                }
                contentItem: ColumnLayout {
                    spacing: 3
                    Image {
                        objectName: "armPosePreview_" + poseButton.modelData.name
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        visible: poseButton.preview.length > 0
                        source: poseButton.preview
                        sourceSize: Qt.size(320, 420)
                        fillMode: Image.PreserveAspectFit
                        opacity: poseButton.enabled ? 1 : 0.55
                        Accessible.ignored: true
                    }
                    PilotText {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        visible: poseButton.preview.length === 0 && !poseButton.oldHome && (!poseButton.zeroAction || poseButton.zeroValid)
                        color: RemoteTheme.textTertiary
                        font.pixelSize: 14
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        text: poseButton.available ? qsTr("暂无姿态图")
                              : root.armState.connected === true ? qsTr("狗端未提供") : qsTr("等待动作目录")
                    }
                    PilotText {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        color: poseButton.enabled ? RemoteTheme.textPrimary : RemoteTheme.textMuted
                        font.pixelSize: 17
                        textFormat: Text.PlainText
                        text: poseButton.text
                        elide: Text.ElideRight
                    }
                }
            }
        }
    }
    PilotText {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: RemoteTheme.textMuted
        text: root.handover.armActionPending ? qsTr("正在执行…") : root.handover.armActionMessage
        visible: text.length > 0
    }
}
