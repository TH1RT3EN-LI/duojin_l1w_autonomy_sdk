pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DuoJin.L1W.Remote

ColumnLayout {
    id: root

    property bool controlsOther: false
    required property var platform
    required property var remote
    required property var session
    required property var handover

    spacing: 18

    Row {
        spacing: 16

        Repeater {
            model: [
                {
                    key: "connection",
                    label: qsTr("连接")
                },
                {
                    key: "controls",
                    label: qsTr("操控说明")
                },
                {
                    key: "display",
                    label: qsTr("显示")
                },
                {
                    key: "arm",
                    label: qsTr("机械臂")
                },
                {
                    key: "handover",
                    label: qsTr("交接")
                },
                {
                    key: "camera",
                    label: qsTr("相机")
                },
                {
                    key: "about",
                    label: qsTr("关于")
                }
            ]

            delegate: PilotButton {
                required property var modelData

                objectName: "settings_" + modelData.key
                quiet: true
                selected: root.session.settingsTab === modelData.key
                text: modelData.label
                width: Math.min(150, (root.width - 6 * 16) / 7)

                onClicked: root.session.settingsTab = modelData.key

            }
        }
    }
    Loader {
        Layout.fillHeight: true
        Layout.fillWidth: true
        active: root.session.settingsTab === "camera"
        visible: active
        sourceComponent: PilotCameraSettings { handover: root.handover }
    }
    Loader {
        Layout.fillHeight: true
        Layout.fillWidth: true
        active: root.session.settingsTab === "arm"
        visible: active

        sourceComponent: ColumnLayout {
            id: armSettings
            readonly property var state: root.handover.armActionsStale ? ({}) : root.handover.armActions
            readonly property bool online: state.connected === true
            readonly property var options: state.speed_options_rad_s ?? []
            readonly property bool legacy: online && options.length === 0
            spacing: 20

            PilotText {
                font.pixelSize: 28
                font.weight: Font.DemiBold
                text: qsTr("预设动作速度")
            }
            RowLayout {
                spacing: 16
                Repeater {
                    model: [0.3, 0.45, 0.6]
                    delegate: PilotButton {
                        required property real modelData
                        objectName: "armSpeed_" + modelData
                        Layout.preferredWidth: 180
                        Layout.preferredHeight: 70
                        text: Number(modelData).toString() + " rad/s"
                        enabled: armSettings.online && (armSettings.legacy
                                 ? modelData === armSettings.state.max_move_speed_rad_s
                                 : Array.from(armSettings.options).includes(modelData))
                        selected: armSettings.legacy ? enabled : PilotPreferences.armPresetSpeed === modelData && enabled
                        onClicked: PilotPreferences.armPresetSpeed = modelData
                    }
                }
            }
            PilotText {
                objectName: "armSpeedSettingStatus"
                visible: text.length > 0
                Layout.fillWidth: true
                color: RemoteTheme.textMuted
                wrapMode: Text.Wrap
                text: !armSettings.online ? qsTr("连接机械臂服务后读取可用速度。")
                      : armSettings.legacy && typeof armSettings.state.max_move_speed_rad_s === "number"
                        ? qsTr("当前控制器使用固定速度 %1 rad/s；升级控制服务后可选择其他档位。")
                            .arg(armSettings.state.max_move_speed_rad_s)
                      : armSettings.legacy ? qsTr("当前控制器未提供速度信息。")
                      : !Array.from(armSettings.options).includes(PilotPreferences.armPresetSpeed)
                        ? qsTr("已保存的速度不可用，请选择当前支持的档位。")
                      : ""
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 16
                PilotText { text: qsTr("夹爪开合快捷键") }
                Repeater {
                    model: ["L1", "R1", ""]
                    delegate: PilotButton {
                        required property string modelData
                        objectName: "gripperShortcut_" + modelData
                        Layout.preferredWidth: 130
                        text: modelData ? modelData + " + A" : qsTr("关闭")
                        selected: PilotPreferences.gripperShortcut === modelData
                        onClicked: PilotPreferences.gripperShortcut = modelData
                    }
                }
            }
            RowLayout {
                spacing: 12
                PilotText { text: qsTr("机械臂归零") }
                Repeater {
                    model: ["L1", "R1", ""]
                    delegate: PilotButton {
                        required property string modelData
                        text: modelData ? modelData + " + B" : qsTr("关闭")
                        selected: PilotPreferences.zeroShoulder === modelData
                        onClicked: PilotPreferences.zeroShoulder = modelData
                    }
                }
                Item { Layout.fillWidth: true }
                PilotText { text: qsTr("四肩键同时按：停止并保持") }
                SettingsSwitch {
                    Accessible.name: qsTr("四肩键停止机械臂")
                    checked: PilotPreferences.fourShoulderStop
                    onToggled: PilotPreferences.fourShoulderStop = checked
                }
            }
            PilotText {
                font.pixelSize: 28
                font.weight: Font.DemiBold
                text: qsTr("画面显示")
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 20
                Repeater {
                    model: [{key: "show_edges", label: qsTr("板边线")},
                            {key: "show_hands", label: qsTr("手部骨架")},
                            {key: "show_masks", label: qsTr("分割遮罩")}]
                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        PilotText { Layout.fillWidth: true; text: parent.modelData.label }
                        SettingsSwitch {
                            objectName: "visionOverlay_" + parent.modelData.key
                            Accessible.name: parent.modelData.label
                            checkable: false
                            checked: root.handover.status[parent.modelData.key] === true
                            enabled: root.handover.running && !root.handover.stale && !root.handover.viewPending
                                     && root.handover.status.overlay_display_version === 1
                                     && typeof root.handover.status[parent.modelData.key] === "boolean"
                            onClicked: root.handover.setVisionOverlay(parent.modelData.key, !checked)
                        }
                    }
                }
            }
            PilotText {
                objectName: "visionOverlaySettingStatus"
                visible: text.length > 0
                Layout.fillWidth: true
                color: RemoteTheme.textMuted
                wrapMode: Text.Wrap
                text: root.handover.viewPending ? qsTr("正在保存…")
                      : root.handover.viewError ? root.handover.viewError
                      : root.handover.stale ? qsTr("交接服务未连接")
                      : root.handover.status.overlay_display_version !== 1 ? qsTr("画面显示设置需要更新视觉服务")
                      : ""
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 16
                PilotText { text: qsTr("预览帧率上限") }
                Repeater {
                    model: [2, 5, 10]
                    delegate: PilotButton {
                        required property int modelData
                        objectName: "previewFps_" + modelData
                        Layout.preferredWidth: 110
                        Layout.preferredHeight: 48
                        text: modelData + " fps"
                        selected: root.handover.status.preview_fps === modelData
                        enabled: root.handover.running && !root.handover.stale && !root.handover.viewPending
                                 && Array.from(root.handover.status.preview_fps_options ?? []).includes(modelData)
                        onClicked: root.handover.setPreviewFrameRate(modelData)
                    }
                }
                Item { Layout.fillWidth: true }
            }
            Item { Layout.fillHeight: true }
        }
    }
    Loader {
        Layout.fillHeight: true
        Layout.fillWidth: true
        active: root.session.settingsTab === "handover"
        visible: active

        sourceComponent: ColumnLayout {
            spacing: 20

            PilotText {
                font.pixelSize: 28
                font.weight: Font.DemiBold
                text: qsTr("手部识别")
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 20
                PilotText {
                    Layout.fillWidth: true
                    text: qsTr("识别到抓握后自动松爪")
                }
                SettingsSwitch {
                    objectName: "autoReleaseSwitch"
                    Accessible.name: qsTr("识别到抓握后自动松爪")
                    checkable: false
                    checked: root.handover.status.auto_release_enabled === true
                    enabled: root.handover.running && !root.handover.stale && !root.handover.viewPending
                             && typeof root.handover.status.auto_release_enabled === "boolean"
                    onClicked: root.handover.setAutoReleaseEnabled(!checked)
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 20

                PilotText {
                    Layout.fillWidth: true
                    text: qsTr("夹爪打开时仍检测")
                }
                SettingsSwitch {
                    objectName: "detectWhenOpenSwitch"
                    Accessible.name: qsTr("夹爪打开时仍检测")
                    checkable: false
                    checked: root.handover.status.detect_when_open === true
                    enabled: root.handover.running && !root.handover.stale && !root.handover.viewPending
                             && typeof root.handover.status.detect_when_open === "boolean"
                    onClicked: root.handover.setDetectWhenOpen(!checked)
                }
            }
            PilotText {
                objectName: "handoverSettingStatus"
                visible: text.length > 0
                Layout.fillWidth: true
                color: RemoteTheme.textMuted
                wrapMode: Text.Wrap
                text: root.handover.viewPending ? qsTr("正在保存…")
                      : root.handover.viewError ? root.handover.viewError
                      : root.handover.stale ? qsTr("交接服务未连接")
                      : typeof root.handover.status.auto_release_enabled !== "boolean" ? qsTr("自动松爪开关需要更新狗端交接服务")
                      : typeof root.handover.status.detect_when_open !== "boolean" ? qsTr("交接服务需要更新")
                      : ""
            }
            Item { Layout.fillHeight: true }
        }
    }
    Loader {
        Layout.fillHeight: true
        Layout.fillWidth: true
        active: root.session.settingsTab === "connection"
        visible: active

        sourceComponent: PilotConnection {
            platform: root.platform
            remote: root.remote
        }
    }
    Loader {
        Layout.fillHeight: true
        Layout.fillWidth: true
        active: root.session.settingsTab === "controls"
        visible: active

        sourceComponent: ColumnLayout {
            spacing: 16

            Row {
                spacing: 12
                PilotButton {
                    objectName: "controlsSticks"
                    text: qsTr("摇杆")
                    selected: !root.controlsOther
                    onClicked: root.controlsOther = false
                }
                PilotButton {
                    objectName: "controlsOther"
                    text: qsTr("其他")
                    selected: root.controlsOther
                    onClicked: root.controlsOther = true
                }
            }
            RowLayout {
                Layout.fillHeight: !root.controlsOther
                Layout.preferredHeight: root.controlsOther ? implicitHeight : -1
                Layout.fillWidth: true
                spacing: 32

                PilotStickDiagram {
                    Layout.fillHeight: true
                    Layout.fillWidth: true
                    Layout.minimumWidth: 300
                    Layout.preferredWidth: 340
                    visible: !root.controlsOther
                    title: qsTr("左摇杆")
                }
                PilotStickDiagram {
                    Layout.fillHeight: true
                    Layout.fillWidth: true
                    Layout.minimumWidth: 300
                    Layout.preferredWidth: 340
                    visible: !root.controlsOther
                    title: qsTr("右摇杆")
                    verticalAxis: false
                }
                ColumnLayout {
                    visible: root.controlsOther
                    Layout.alignment: Qt.AlignTop
                    Layout.fillHeight: false
                    Layout.preferredHeight: implicitHeight
                    Layout.maximumWidth: 600
                    Layout.preferredWidth: 600
                    spacing: 24

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        Rectangle {
                            Accessible.ignored: true
                            Layout.preferredHeight: 48
                            Layout.preferredWidth: 128
                            color: RemoteTheme.dangerFill
                            radius: RemoteTheme.radiusS

                            Row {
                                anchors.centerIn: parent
                                spacing: 10

                                Image {
                                    anchors.verticalCenter: parent.verticalCenter
                                    height: 24
                                    source: "assets/pilot/stop.svg"
                                    sourceSize: Qt.size(48, 48)
                                    width: 24
                                }
                                PilotText {
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: RemoteTheme.dangerText
                                    font.weight: Font.Medium
                                    text: qsTr("停止")
                                }
                            }
                        }
                        PilotText {
                            Accessible.name: qsTr("点击遥控页右上角的停止按钮，再次点击可解除停止。")
                            Layout.fillWidth: true
                            color: RemoteTheme.textMuted
                            text: qsTr("点击遥控页右上角的按钮停止，再次点击可解除停止。")
                            wrapMode: Text.Wrap
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        Rectangle {
                            Accessible.ignored: true
                            Layout.preferredHeight: 48
                            Layout.preferredWidth: 230
                            color: RemoteTheme.surfaceRaised
                            radius: RemoteTheme.radiusS

                            PilotText {
                                anchors.centerIn: parent
                                font.weight: Font.DemiBold
                                text: qsTr("锁定遥控")
                            }
                        }
                        PilotText {
                            Accessible.name: qsTr("点击遥控页左下角按钮锁定或解除锁定。锁定时摇杆和动作无效。")
                            Layout.fillWidth: true
                            color: RemoteTheme.textMuted
                            text: qsTr("点击遥控页左下角按钮切换。锁定时摇杆和动作无效。")
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
            Item {
                Layout.fillHeight: true
                visible: root.controlsOther
            }
        }
    }
    Loader {
        Layout.fillHeight: true
        Layout.fillWidth: true
        active: root.session.settingsTab === "display"
        visible: active

        sourceComponent: ColumnLayout {
            spacing: 24

            PilotText {
                text: qsTr("外观")
            }
            Row {
                spacing: 16

                PilotButton {
                    height: 90
                    iconSource: "assets/pilot/moon" + (PilotPreferences.nightMode ? "" : "-day") + ".svg"
                    selected: PilotPreferences.nightMode
                    text: qsTr("夜间")
                    width: 220

                    onClicked: PilotPreferences.nightMode = true
                }
                PilotButton {
                    height: 90
                    iconSource: "assets/pilot/sun" + (PilotPreferences.nightMode ? "" : "-day") + ".svg"
                    selected: !PilotPreferences.nightMode
                    text: qsTr("日间")
                    width: 220

                    onClicked: PilotPreferences.nightMode = false
                }
            }
            RowLayout {
                Layout.fillWidth: true

                PilotText {
                    Layout.fillWidth: true
                    text: qsTr("减少动画")
                }
                SettingsSwitch {
                    Accessible.name: qsTr("减少动画")
                    checked: PilotPreferences.reduceMotion

                    onToggled: PilotPreferences.reduceMotion = checked
                }
            }
            RowLayout {
                Layout.fillWidth: true

                PilotText {
                    Layout.fillWidth: true
                    text: qsTr("视频叠加信息")
                }
                SettingsSwitch {
                    Accessible.name: qsTr("视频叠加信息")
                    checked: PilotPreferences.videoOverlay

                    onToggled: PilotPreferences.videoOverlay = checked
                }
            }
            Item {
                Layout.fillHeight: true
            }
        }
    }
    Loader {
        Layout.fillHeight: true
        Layout.fillWidth: true
        active: root.session.settingsTab === "about"
        visible: active

        sourceComponent: ColumnLayout {
            spacing: 16

            PilotText {
                font.pixelSize: 38
                font.weight: Font.Bold
                text: "DPilot"
            }
            PilotRow {
                Layout.fillWidth: true
                label: qsTr("应用版本")
                value: Qt.application.version
            }
            PilotRow {
                Layout.fillWidth: true
                label: qsTr("作者")
                value: "TH1RT3EN (litianshun.cn@gmail.com)"
            }
            Item {
                Layout.fillHeight: true
            }
        }
    }

    component SettingsSwitch: Switch {
        id: toggle

        implicitHeight: 52
        implicitWidth: 64

        indicator: Rectangle {
            anchors.centerIn: parent
            color: toggle.checked ? RemoteTheme.primary : RemoteTheme.outline
            height: 30
            radius: 15
            width: 54

            Rectangle {
                color: toggle.checked ? RemoteTheme.primaryText : RemoteTheme.surface
                height: 22
                radius: 11
                width: 22
                x: toggle.checked ? 26 : 4
                y: 4

                Behavior on x {
                    NumberAnimation {
                        duration: PilotPreferences.reduceMotion ? 0 : 100
                    }
                }
            }
        }
    }
}
