import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Rectangle {
    id: root

    required property var theme

    radius: theme.radiusCard
    color: theme.inspector
    border.color: theme.border
    border.width: 1

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: theme.spacingM
        spacing: theme.spacingS

        RowLayout {
            Layout.fillWidth: true
            spacing: theme.spacingS

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1

                Text {
                    Layout.fillWidth: true
                    text: qsTr("任务控制")
                    color: theme.text
                    font.family: theme.fontFamily
                    font.pixelSize: theme.typeTitle
                    font.weight: Font.DemiBold
                }

                Text {
                    Layout.fillWidth: true
                    text: qsTr("按 SDK 依赖自动补齐前置进程")
                    color: theme.secondaryText
                    font.family: theme.fontFamily
                    font.pixelSize: theme.typeCaption
                }
            }

            Rectangle {
                Layout.preferredWidth: chainStatus.implicitWidth + 18
                Layout.preferredHeight: 26
                radius: 13
                color: slam.dataConnected ? theme.greenSoft : theme.muted
                border.color: slam.dataConnected ? theme.green : theme.border
                border.width: 1

                Text {
                    id: chainStatus

                    anchors.centerIn: parent
                    text: slam.dataConnected ? qsTr("链路就绪") : qsTr("链路待机")
                    color: slam.dataConnected ? theme.green : theme.secondaryText
                    font.family: theme.fontFamily
                    font.pixelSize: theme.typeCaption
                    font.weight: Font.DemiBold
                }
            }
        }

        ScrollView {
            id: commandScroll

            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            Column {
                width: commandScroll.availableWidth
                spacing: theme.spacingS

                Text {
                    width: parent.width
                    text: qsTr("可从任一主任务直接开始；系统会补齐 Zenoh、Robot Forward、激光雷达与 IMU，并在切换时停止互斥任务。")
                    color: theme.secondaryText
                    wrapMode: Text.WordWrap
                    font.family: theme.fontFamily
                    font.pixelSize: theme.typeCaption
                }

                TaskCard {
                    stepLabel: qsTr("01  共同前置")
                    title: qsTr("准备数据链路")
                    route: qsTr("Zenoh → Robot Forward → LiDAR + IMU")
                    stateText: slam.dataConnected ? qsTr("数据已连接")
                                                   : slam.commandRunning ? qsTr("正在检查")
                                                                         : qsTr("尚未准备")
                    stateReady: slam.dataConnected

                    ActionButton {
                        Layout.fillWidth: true
                        theme: root.theme
                        text: qsTr("一键准备")
                        subtitle: qsTr("只启动共同前置，不进入算法任务")
                        enabled: !slam.commandRunning
                        onClicked: slam.prepareSdkStack()
                    }
                }

                RowLayout {
                    width: parent.width
                    spacing: theme.spacingS

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: theme.border
                    }

                    Text {
                        text: qsTr("选择任务")
                        color: theme.tertiaryText
                        font.family: theme.fontFamily
                        font.pixelSize: theme.typeCaption
                        font.weight: Font.Medium
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: theme.border
                    }
                }

                TaskCard {
                    stepLabel: qsTr("02A  建图链路")
                    title: qsTr("采集并保存地图")
                    route: qsTr("前置链路 → SLAM ACTIVE → 保存 → READY")
                    stateText: slam.slamDataActive ? qsTr("建图数据活跃") : qsTr("可开始")
                    stateReady: slam.slamDataActive

                    ActionButton {
                        Layout.fillWidth: true
                        theme: root.theme
                        text: qsTr("一键开始建图")
                        subtitle: qsTr("自动补齐前置并切换 ACTIVE")
                        enabled: !slam.commandRunning
                        onClicked: slam.startMappingWorkflow()
                    }

                    ActionButton {
                        Layout.fillWidth: true
                        theme: root.theme
                        text: qsTr("保存并结束")
                        subtitle: qsTr("写入原始地图并生成带校验和的 draft 地图包")
                        fillColor: theme.secondaryAction
                        textColor: theme.text
                        enabled: !slam.commandRunning
                        onClicked: saveMapDialog.open()
                    }
                }

                TaskCard {
                    stepLabel: qsTr("02B  定位链路")
                    title: qsTr("加载地图并定位")
                    route: qsTr("前置链路 → 定位进程 → PCD → READY")
                    stateText: slam.localizationDataActive ? qsTr("定位数据活跃") : qsTr("可开始")
                    stateReady: slam.localizationDataActive

                    ActionButton {
                        Layout.fillWidth: true
                        theme: root.theme
                        text: qsTr("一键加载并定位")
                        subtitle: qsTr("只加载已审核并激活的统一地图包")
                        enabled: !slam.commandRunning
                        onClicked: slam.startLocalizationWorkflow()
                    }
                }

                TaskCard {
                    stepLabel: qsTr("02C  导航链路")
                    title: qsTr("启动导航栈")
                    route: qsTr("已激活地图 → LaserScan → TF/里程计门禁 → Navigation")
                    stateText: slam.localizationDataActive ? qsTr("可执行启动检查") : qsTr("需先完成定位")

                    ActionButton {
                        Layout.fillWidth: true
                        theme: root.theme
                        text: qsTr("检查并启动导航")
                        subtitle: qsTr("缺少扫描、TF 或连续里程计时拒绝启动")
                        enabled: !slam.commandRunning
                        onClicked: slam.startNavigationWorkflow()
                    }
                }

                ActionButton {
                    width: parent.width
                    theme: root.theme
                    text: qsTr("停止全部任务")
                    subtitle: qsTr("停止建图、定位与导航，保留数据链路")
                    fillColor: theme.secondaryAction
                    textColor: theme.text
                    enabled: !slam.commandRunning
                    onClicked: stopTaskDialog.open()
                }

                ToolButton {
                    id: advancedToggle

                    width: parent.width
                    checkable: true
                    focusPolicy: Qt.StrongFocus
                    text: checked ? qsTr("收起高级操作") : qsTr("展开高级操作")
                    Accessible.description: qsTr("用于单进程排障，不属于正常任务链")
                }

                Loader {
                    width: parent.width
                    active: advancedToggle.checked
                    sourceComponent: advancedControlsComponent
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 166
            radius: theme.radiusControl
            color: theme.pad
            border.color: slam.commandRunning ? theme.accent
                                              : slam.lastCommandSucceeded ? theme.border
                                                                          : theme.red
            border.width: 1

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 8
                spacing: 5

                RowLayout {
                    Layout.fillWidth: true

                    Text {
                        Layout.fillWidth: true
                        text: slam.commandRunning ? qsTr("执行中 · %1").arg(slam.commandTitle)
                                                  : slam.commandTitle.length > 0
                                                    ? qsTr("最近 · %1").arg(slam.commandTitle)
                                                    : qsTr("任务进度")
                        color: slam.commandRunning ? theme.accent
                                                   : slam.lastCommandSucceeded ? theme.text : theme.red
                        elide: Text.ElideRight
                        font.family: theme.fontFamily
                        font.pixelSize: theme.typeCaption
                        font.weight: Font.DemiBold
                    }

                    ToolButton {
                        Layout.preferredWidth: 42
                        Layout.preferredHeight: 26
                        text: slam.commandRunning ? qsTr("取消") : qsTr("清空")
                        focusPolicy: Qt.StrongFocus
                        onClicked: slam.commandRunning ? slam.cancelCommand() : slam.clearCommandLog()
                    }
                }

                ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true

                    TextArea {
                        id: logArea

                        text: slam.commandLog
                        readOnly: true
                        selectByMouse: true
                        wrapMode: Text.WrapAnywhere
                        color: theme.text
                        font.family: "monospace"
                        font.pixelSize: theme.typeCaption
                        background: null
                        onTextChanged: cursorPosition = length
                    }
                }
            }
        }
    }

    Dialog {
        id: saveMapDialog

        parent: root
        anchors.centerIn: parent
        modal: true
        title: qsTr("保存并结束当前建图？")
        standardButtons: Dialog.Save | Dialog.Cancel
        onAccepted: slam.saveMappingWorkflow()

        Text {
            width: 340
            text: qsTr("地图将写入 NX 并生成不可变 draft 地图包，SLAM 随后返回 READY。定位或导航前仍需人工校验、审核并激活该地图包。")
            wrapMode: Text.WordWrap
            color: theme.text
            font.family: theme.fontFamily
            font.pixelSize: theme.typeBody
        }
    }

    Dialog {
        id: stopTaskDialog

        parent: root
        anchors.centerIn: parent
        modal: true
        title: qsTr("停止全部算法任务？")
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: slam.stopActiveWorkflow()

        Text {
            width: 340
            text: qsTr("将停止建图、定位与导航进程，但保留 Zenoh 和 Robot Forward，方便继续查看传感器数据。")
            wrapMode: Text.WordWrap
            color: theme.text
            font.family: theme.fontFamily
            font.pixelSize: theme.typeBody
        }
    }

    Dialog {
        id: clearPreviewDialog

        parent: root
        anchors.centerIn: parent
        modal: true
        title: qsTr("清空本机地图预览？")
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: slam.clearAccumulatedMap()

        Text {
            width: 330
            text: qsTr("只清空 Console 内的降采样点云，不会删除 NX 上的地图文件或 SLAM 状态。")
            wrapMode: Text.WordWrap
            color: theme.text
            font.family: theme.fontFamily
            font.pixelSize: theme.typeBody
        }
    }

    Component {
        id: advancedControlsComponent

        Rectangle {
            implicitHeight: advancedColumn.implicitHeight + 20
            radius: theme.radiusControl
            color: theme.pad
            border.color: theme.border
            border.width: 1

            ColumnLayout {
                id: advancedColumn

                anchors.fill: parent
                anchors.margins: 10
                spacing: 6

                Text {
                    Layout.fillWidth: true
                    text: qsTr("单进程排障")
                    color: theme.text
                    font.family: theme.fontFamily
                    font.pixelSize: theme.typeLabel
                    font.weight: Font.DemiBold
                }

                Text {
                    Layout.fillWidth: true
                    text: qsTr("正常操作请使用上方任务按钮；这里仅保留恢复与诊断入口。")
                    color: theme.secondaryText
                    wrapMode: Text.WordWrap
                    font.family: theme.fontFamily
                    font.pixelSize: theme.typeCaption
                }

                GridLayout {
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: 6
                    rowSpacing: 2

                    ActionButton {
                        Layout.fillWidth: true
                        theme: root.theme
                        text: qsTr("启动 Zenoh")
                        fillColor: theme.secondaryAction
                        textColor: theme.text
                        enabled: !slam.commandRunning
                        onClicked: slam.startZenohRouter()
                    }
                    ActionButton {
                        Layout.fillWidth: true
                        theme: root.theme
                        text: qsTr("停止 Zenoh")
                        fillColor: theme.secondaryAction
                        textColor: theme.text
                        enabled: !slam.commandRunning
                        onClicked: slam.stopZenohRouter()
                    }
                    ActionButton {
                        Layout.fillWidth: true
                        theme: root.theme
                        text: qsTr("启动转发")
                        fillColor: theme.secondaryAction
                        textColor: theme.text
                        enabled: !slam.commandRunning
                        onClicked: slam.startRobotForward()
                    }
                    ActionButton {
                        Layout.fillWidth: true
                        theme: root.theme
                        text: qsTr("停止转发")
                        fillColor: theme.secondaryAction
                        textColor: theme.text
                        enabled: !slam.commandRunning
                        onClicked: slam.stopRobotForward()
                    }
                    ActionButton {
                        Layout.fillWidth: true
                        theme: root.theme
                        text: qsTr("启动 SLAM")
                        fillColor: theme.secondaryAction
                        textColor: theme.text
                        enabled: !slam.commandRunning
                        onClicked: slam.startSlamProcess()
                    }
                    ActionButton {
                        Layout.fillWidth: true
                        theme: root.theme
                        text: qsTr("SLAM READY")
                        fillColor: theme.secondaryAction
                        textColor: theme.text
                        enabled: !slam.commandRunning
                        onClicked: slam.setMappingReady()
                    }
                    ActionButton {
                        Layout.fillWidth: true
                        theme: root.theme
                        text: qsTr("启动定位")
                        fillColor: theme.secondaryAction
                        textColor: theme.text
                        enabled: !slam.commandRunning
                        onClicked: slam.startLocalizationProcess()
                    }
                    ActionButton {
                        Layout.fillWidth: true
                        theme: root.theme
                        text: qsTr("停止定位")
                        fillColor: theme.secondaryAction
                        textColor: theme.text
                        enabled: !slam.commandRunning
                        onClicked: slam.stopLocalization()
                    }
                    ActionButton {
                        Layout.fillWidth: true
                        theme: root.theme
                        text: qsTr("停止导航")
                        fillColor: theme.secondaryAction
                        textColor: theme.text
                        enabled: !slam.commandRunning
                        onClicked: slam.stopNavigationProcess()
                    }
                    ActionButton {
                        Layout.fillWidth: true
                        theme: root.theme
                        text: qsTr("清空预览")
                        fillColor: theme.secondaryAction
                        textColor: theme.text
                        enabled: !slam.commandRunning
                        onClicked: clearPreviewDialog.open()
                    }
                }
            }
        }
    }

    component TaskCard: Rectangle {
        id: taskCard

        required property string stepLabel
        required property string title
        required property string route
        required property string stateText
        property bool stateReady: false
        default property alias actions: taskActions.data

        width: parent ? parent.width : 0
        implicitHeight: taskColumn.implicitHeight + 20
        radius: theme.radiusControl
        color: theme.pad
        border.color: taskCard.stateReady ? theme.accent : theme.border
        border.width: 1

        ColumnLayout {
            id: taskColumn

            anchors.fill: parent
            anchors.margins: 10
            spacing: 5

            RowLayout {
                Layout.fillWidth: true
                spacing: theme.spacingS

                Text {
                    Layout.fillWidth: true
                    text: taskCard.stepLabel
                    color: theme.accent
                    font.family: theme.fontFamily
                    font.pixelSize: theme.typeCaption
                    font.weight: Font.DemiBold
                }

                Text {
                    text: taskCard.stateText
                    color: taskCard.stateReady ? theme.green : theme.tertiaryText
                    font.family: theme.fontFamily
                    font.pixelSize: theme.typeCaption
                    font.weight: Font.Medium
                }
            }

            Text {
                Layout.fillWidth: true
                text: taskCard.title
                color: theme.text
                font.family: theme.fontFamily
                font.pixelSize: theme.typeLabel
                font.weight: Font.DemiBold
            }

            Text {
                Layout.fillWidth: true
                text: taskCard.route
                color: theme.secondaryText
                wrapMode: Text.WordWrap
                font.family: theme.fontFamily
                font.pixelSize: theme.typeCaption
            }

            ColumnLayout {
                id: taskActions

                Layout.fillWidth: true
                spacing: 2
            }
        }
    }
}
