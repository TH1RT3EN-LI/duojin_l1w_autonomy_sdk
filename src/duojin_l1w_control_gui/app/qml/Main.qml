import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "components"
import "pages"

ApplicationWindow {
    id: window

    property bool manualDisconnectPending: false
    property bool hadActiveConnection: false
    property int currentMode: 0

    width: 1720
    height: 900
    minimumWidth: 1200
    minimumHeight: 720
    visible: true
    title: qsTr("L1W 控制台")
    color: theme.window
    palette.window: theme.card
    palette.windowText: theme.text
    palette.base: theme.control
    palette.alternateBase: theme.tile
    palette.text: theme.text
    palette.button: theme.secondaryAction
    palette.buttonText: theme.text
    palette.highlight: theme.accent
    palette.highlightedText: "white"
    palette.placeholderText: theme.tertiaryText
    palette.mid: theme.borderStrong
    flags: Qt.Window | Qt.WindowTitleHint | Qt.WindowSystemMenuHint
           | Qt.WindowMinimizeButtonHint | Qt.WindowMaximizeButtonHint
           | Qt.WindowCloseButtonHint

    onActiveChanged: {
        if (!active)
            motionControl.cancelMotionInput()
    }
    onClosing: motionControl.cancelMotionInput()
    onCurrentModeChanged: {
        motionControl.cancelMotionInput()
        motionControl.forceActiveFocus()
    }
    Component.onCompleted: motionControl.forceActiveFocus()

    MacTheme {
        id: theme
    }

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: theme.windowTop }
            GradientStop { position: 1.0; color: theme.windowBottom }
        }
    }

    FocusScope {
        id: contentArea
        anchors.left: parent.left
        anchors.leftMargin: theme.spacingM
        anchors.right: parent.right
        anchors.rightMargin: theme.spacingM
        anchors.top: parent.top
        anchors.topMargin: theme.spacingM
        anchors.bottom: parent.bottom
        anchors.bottomMargin: theme.spacingM
        focus: true

        Keys.onPressed: function(event) {
            motionControl.handleKeyPressed(event)
        }

        Keys.onReleased: function(event) {
            motionControl.handleKeyReleased(event)
        }

        Rectangle {
            id: toolbar
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 54
            radius: theme.radiusCard
            color: theme.toolbar
            border.color: theme.border
            border.width: 1

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: 2
                anchors.rightMargin: 2
                height: 1
                color: theme.glassHighlight
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: theme.spacingL
                anchors.rightMargin: theme.spacingM
                spacing: theme.spacingS

                Text {
                    Layout.alignment: Qt.AlignVCenter
                    Layout.rightMargin: theme.spacingXs
                    text: qsTr("L1W Console")
                    color: theme.text
                    font.family: theme.fontFamily
                    font.pixelSize: theme.typeTitle
                    font.weight: Font.DemiBold
                }

                Rectangle {
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: 24
                    Layout.alignment: Qt.AlignVCenter
                    color: theme.border
                }

                ModeButton {
                    Layout.alignment: Qt.AlignVCenter
                    text: qsTr("机器人控制")
                    selected: window.currentMode === 0
                    onClicked: window.currentMode = 0
                }

                ModeButton {
                    Layout.alignment: Qt.AlignVCenter
                    text: qsTr("建图定位")
                    selected: window.currentMode === 1
                    onClicked: window.currentMode = 1
                }

                Rectangle {
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: 24
                    Layout.alignment: Qt.AlignVCenter
                    color: theme.border
                }

                StatusPill {
                    Layout.alignment: Qt.AlignVCenter
                    theme: theme
                    connected: robot.connected
                    connecting: robot.connecting
                }

                TelemetryStatusPill {
                    Layout.alignment: Qt.AlignVCenter
                    theme: theme
                    connected: robot.connected
                    ageMs: robot.telemetryAgeMs
                }

                ActionButton {
                    Layout.preferredWidth: 84
                    Layout.preferredHeight: 40
                    Layout.alignment: Qt.AlignVCenter
                    theme: theme
                    text: window.manualDisconnectPending ? qsTr("断开中")
                                                         : robot.connected ? qsTr("断开")
                                                                           : robot.connecting ? qsTr("检查中")
                                                                                              : qsTr("连接")
                    fillColor: robot.connected ? theme.secondaryAction : theme.primaryAction
                    textColor: robot.connected ? theme.text : "white"
                    enabled: !robot.connecting && !window.manualDisconnectPending
                    onClicked: {
                        motionControl.cancelMotionInput()
                        if (robot.connected)
                            disconnectConfirmDialog.open()
                        else
                            robot.connectRobot()
                    }
                }

                Text {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                    visible: robot.lastError.length > 0 || robot.actionStatus.length > 0
                    text: (robot.lastError.length > 0
                           ? robot.lastError : robot.actionStatus).replace(/[\r\n\t]+/g, " ")
                    color: robot.lastError.length > 0 ? theme.red
                           : robot.actionPending ? theme.orange
                           : robot.actionSucceeded ? theme.green : theme.red
                    elide: Text.ElideRight
                    maximumLineCount: 1
                    font.family: theme.fontFamily
                    font.pixelSize: theme.typeCaption
                    font.weight: Font.Medium
                    Accessible.name: text

                    ToolTip.visible: diagnosisHover.hovered && truncated
                    ToolTip.text: text

                    HoverHandler { id: diagnosisHover }
                }
                BatteryHud {
                    Layout.alignment: Qt.AlignVCenter
                    theme: theme
                    value: robot.batteryLevel
                }

                SignalHud {
                    Layout.alignment: Qt.AlignVCenter
                    theme: theme
                    value: robot.signalStrength
                }

                Rectangle {
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: 24
                    Layout.alignment: Qt.AlignVCenter
                    color: theme.borderStrong
                }

                ToolButton {
                    id: settingsToggle
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 40
                    display: AbstractButton.IconOnly
                    focusPolicy: Qt.StrongFocus
                    icon.source: "qrc:/qml/assets/icons/cog-6-tooth.svg"
                    icon.width: 18
                    icon.height: 18
                    icon.color: settingsPopup.opened ? theme.accent : theme.secondaryText
                    Accessible.name: settingsPopup.opened ? qsTr("关闭设置") : qsTr("打开设置")
                    onClicked: {
                        motionControl.cancelMotionInput()
                        if (settingsPopup.opened)
                            settingsPopup.close()
                        else
                            settingsPopup.open()
                    }

                    background: Rectangle {
                        anchors.fill: parent
                        anchors.margins: 4
                        radius: theme.radiusControl
                        color: settingsToggle.down ? theme.controlPressed
                                                   : settingsToggle.hovered
                                                     || settingsPopup.opened ? theme.controlHover
                                                                            : "transparent"
                        border.color: settingsToggle.activeFocus ? theme.accent : "transparent"
                        border.width: settingsToggle.activeFocus ? 2 : 0
                    }

                    ToolTip.visible: hovered
                    ToolTip.delay: 500
                    ToolTip.text: settingsPopup.opened ? qsTr("关闭设置") : qsTr("打开设置")
                }

                ToolButton {
                    id: themeToggle
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 40
                    display: AbstractButton.IconOnly
                    focusPolicy: Qt.StrongFocus
                    icon.source: theme.dark ? "qrc:/qml/assets/icons/sun.svg"
                                            : "qrc:/qml/assets/icons/moon.svg"
                    icon.width: 18
                    icon.height: 18
                    icon.color: theme.secondaryText
                    onClicked: theme.dark = !theme.dark
                    Accessible.name: theme.dark ? qsTr("切换到浅色外观") : qsTr("切换到深色外观")

                    background: Rectangle {
                        anchors.fill: parent
                        anchors.margins: 4
                        radius: theme.radiusControl
                        color: themeToggle.down ? theme.controlPressed
                                                : themeToggle.hovered ? theme.controlHover
                                                                      : "transparent"
                        border.color: themeToggle.activeFocus ? theme.accent : "transparent"
                        border.width: themeToggle.activeFocus ? 2 : 0
                    }

                    ToolTip.visible: hovered
                    ToolTip.delay: 500
                    ToolTip.text: theme.dark ? qsTr("浅色外观") : qsTr("深色外观")
                }
            }
        }

        RowLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: toolbar.bottom
            anchors.topMargin: theme.spacingS
            anchors.bottom: parent.bottom
            spacing: theme.spacingS

            MotionControlPanel {
                id: motionControl

                Layout.fillHeight: true
                Layout.minimumWidth: 280
                Layout.preferredWidth: 304
                Layout.maximumWidth: 320
                theme: theme
                dialogParent: window.contentItem
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 0

                UnifiedConsolePage {
                    id: consolePage
                    anchors.fill: parent
                    theme: theme
                    visible: window.currentMode === 0
                }

                SlamPage {
                    id: slamPage
                    anchors.fill: parent
                    theme: theme
                    visible: window.currentMode === 1
                }
            }
        }
    }

    component ModeButton: Button {
        id: modeButton

        required property bool selected
        implicitWidth: 92
        implicitHeight: 36
        focusPolicy: Qt.StrongFocus
        hoverEnabled: true

        contentItem: Text {
            text: modeButton.text
            color: modeButton.selected ? "white" : theme.secondaryText
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            font.family: theme.fontFamily
            font.pixelSize: theme.typeCaption
            font.weight: Font.DemiBold
        }

        background: Rectangle {
            anchors.fill: parent
            anchors.margins: 3
            radius: theme.radiusControl
            color: modeButton.selected ? theme.accent
                                       : modeButton.down ? theme.controlPressed
                                                         : modeButton.hovered ? theme.controlHover
                                                                              : "transparent"
            border.color: modeButton.activeFocus ? theme.accent : "transparent"
            border.width: modeButton.activeFocus ? 2 : 0
        }
    }

    component BatteryHud: Rectangle {
        id: batteryHud

        required property var theme
        property int value: -1

        implicitWidth: 68
        implicitHeight: 28
        radius: implicitHeight / 2
        color: "transparent"
        border.width: 0
        Accessible.name: value < 0 ? qsTr("电量未知")
                                   : qsTr("电量 %1%").arg(Math.round(value))

        Row {
            anchors.centerIn: parent
            spacing: 7

            Item {
                anchors.verticalCenter: parent.verticalCenter
                width: 23
                height: 13

                Rectangle {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    width: 20
                    height: 12
                    radius: 3
                    color: "transparent"
                    border.color: batteryHud.value >= 0 && batteryHud.value <= 20
                                  ? batteryHud.theme.red : batteryHud.theme.secondaryText
                    border.width: 1.4

                    Rectangle {
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        anchors.margins: 2.5
                        width: (parent.width - 5) * Math.max(0, Math.min(100, batteryHud.value)) / 100
                        radius: 1.5
                        color: batteryHud.value >= 0 && batteryHud.value <= 20
                               ? batteryHud.theme.red : batteryHud.theme.green
                    }
                }

                Rectangle {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: 2
                    height: 6
                    radius: 1
                    color: batteryHud.value >= 0 && batteryHud.value <= 20
                           ? batteryHud.theme.red : batteryHud.theme.secondaryText
                }
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: batteryHud.value < 0 ? qsTr("—")
                                           : qsTr("%1%").arg(Math.round(batteryHud.value))
                color: batteryHud.value >= 0 && batteryHud.value <= 20
                       ? batteryHud.theme.red : batteryHud.theme.text
                font.family: batteryHud.theme.fontFamily
                font.pixelSize: batteryHud.theme.typeCaption
                font.weight: Font.DemiBold
            }
        }
    }

    component SignalHud: Rectangle {
        id: signalHud

        required property var theme
        property int value: -1
        readonly property int activeBars: value < 0 ? 0 : value >= 80 ? 4
                                                        : value >= 55 ? 3
                                                        : value >= 30 ? 2 : 1

        implicitWidth: 68
        implicitHeight: 28
        radius: implicitHeight / 2
        color: "transparent"
        border.width: 0
        Accessible.name: value < 0 ? qsTr("无线信号未知")
                                   : qsTr("无线信号 %1%").arg(Math.round(value))

        Row {
            anchors.centerIn: parent
            spacing: 7

            Row {
                anchors.verticalCenter: parent.verticalCenter
                height: 14
                spacing: 2

                Repeater {
                    model: 4

                    Rectangle {
                        required property int index
                        anchors.bottom: parent.bottom
                        width: 3
                        height: 5 + index * 3
                        radius: 1.5
                        color: index < signalHud.activeBars
                               ? signalHud.theme.accent : signalHud.theme.mutedStrong
                    }
                }
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: signalHud.value < 0 ? qsTr("—")
                                          : qsTr("%1%").arg(Math.round(signalHud.value))
                color: signalHud.theme.text
                font.family: signalHud.theme.fontFamily
                font.pixelSize: signalHud.theme.typeCaption
                font.weight: Font.DemiBold
            }
        }
    }

    Popup {
        id: settingsPopup

        parent: window.contentItem
        anchors.centerIn: parent
        width: Math.min(window.width - 96, 1080)
        height: Math.min(window.height - 96, 700)
        padding: theme.spacingL
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onAboutToShow: motionControl.cancelMotionInput()
        onClosed: motionControl.forceActiveFocus()

        background: Rectangle {
            radius: theme.radiusPanel
            color: theme.card
            border.color: theme.border
            border.width: 1
        }

        contentItem: ColumnLayout {
            spacing: theme.spacingM

            RowLayout {
                Layout.fillWidth: true

                Text {
                    text: qsTr("设置")
                    color: theme.text
                    font.family: theme.fontFamily
                    font.pixelSize: theme.typeHeading
                    font.weight: Font.DemiBold
                }

                Item { Layout.fillWidth: true }

                ToolButton {
                    id: closeSettingsButton
                    Layout.preferredWidth: 36
                    Layout.preferredHeight: 36
                    text: qsTr("×")
                    Accessible.name: qsTr("关闭设置")
                    font.pixelSize: 22
                    onClicked: settingsPopup.close()

                    background: Rectangle {
                        anchors.fill: parent
                        anchors.margins: 3
                        radius: theme.radiusControl
                        color: closeSettingsButton.down ? theme.controlPressed
                                                        : closeSettingsButton.hovered
                                                          ? theme.controlHover : "transparent"
                    }
                }
            }

            SettingsPage {
                Layout.fillWidth: true
                Layout.fillHeight: true
                theme: theme
            }
        }
    }

    Dialog {
        id: disconnectConfirmDialog

        parent: window.contentItem
        anchors.centerIn: parent
        width: 420
        modal: true
        focus: true
        title: qsTr("断开机器人连接？")
        onAboutToShow: motionControl.cancelMotionInput()

        onAccepted: {
            if (!robot.connected)
                return
            window.manualDisconnectPending = true
            robot.disconnectRobot()
        }

        onRejected: motionControl.forceActiveFocus()

        contentItem: Text {
            width: 372
            text: qsTr("断开前将先向机器人发送软急停指令，再释放 SDK 连接。确认机器人周围安全后继续。")
            wrapMode: Text.WordWrap
            color: theme.text
            font.family: theme.fontFamily
            font.pixelSize: theme.typeLabel
            lineHeight: 1.35
        }

        footer: DialogButtonBox {
            ActionButton {
                theme: theme
                text: qsTr("取消")
                fillColor: theme.secondaryAction
                textColor: theme.text
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }

            ActionButton {
                theme: theme
                text: qsTr("软急停并断开")
                destructive: true
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
        }
    }

    Dialog {
        id: connectionLostDialog

        parent: window.contentItem
        anchors.centerIn: parent
        width: 420
        modal: true
        focus: true
        title: qsTr("机器人连接已断开")
        standardButtons: Dialog.Ok
        onAccepted: motionControl.forceActiveFocus()

        contentItem: Text {
            width: 372
            text: robot.lastError.length > 0
                  ? robot.lastError
                  : qsTr("与机器人的连接已中断，请检查网络、机器人供电和控制服务。")
            wrapMode: Text.WordWrap
            color: theme.text
            font.family: theme.fontFamily
            font.pixelSize: theme.typeLabel
            lineHeight: 1.35
        }
    }

    Connections {
        target: robot

        function onConnectedChanged() {
            if (robot.connected) {
                window.hadActiveConnection = true
                window.manualDisconnectPending = false
                connectionLostDialog.close()
                return
            }

            if (!window.hadActiveConnection)
                return

            disconnectConfirmDialog.close()
            if (!window.manualDisconnectPending)
                connectionLostDialog.open()

            window.manualDisconnectPending = false
            window.hadActiveConnection = false
        }
    }

    Shortcut {
        sequence: "Escape"
        enabled: robot.connected
        onActivated: motionControl.cancelMotionInput()
    }

}
