pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic

Item {
    id: root

    required property var remote
    property bool expanded: false
    property bool panelVisible: false
    property bool alignLeft: false
    property real forwardSpeed: 0.54
    property real lateralSpeed: 0.315
    property real yawSpeed: 0.675
    signal speedLimitsChanged(real forward, real lateral, real yaw)

    implicitWidth: 836
    implicitHeight: 76

    onExpandedChanged: {
        if (expanded) {
            closeAnimation.stop()
            panelVisible = true
            panelLoader.scale = 0.96
            openAnimation.restart()
        } else if (panelVisible) {
            openAnimation.stop()
            closeAnimation.restart()
        }
    }

    Button {
        id: drawerButton
        anchors.left: root.alignLeft ? parent.left : undefined
        anchors.right: root.alignLeft ? undefined : parent.right
        anchors.bottom: parent.bottom
        width: 76
        height: 76
        padding: 0
        focusPolicy: Qt.NoFocus
        Accessible.name: root.expanded ? qsTr("收起高层动作") : qsTr("打开高层动作")
        onClicked: root.expanded = !root.expanded

        contentItem: Image {
            source: "assets/actions/action-motion.svg"
            sourceSize: Qt.size(68, 68)
            fillMode: Image.PreserveAspectFit
            visible: status !== Image.Error
            Accessible.ignored: true
        }

        background: Rectangle {
            radius: width / 2
            color: drawerButton.down ? "#EEF2FF" : "#FFFFFF"
        }
    }

    Loader {
        id: panelLoader
        anchors.left: root.alignLeft ? parent.left : undefined
        anchors.right: root.alignLeft ? undefined : parent.right
        anchors.bottom: drawerButton.top
        anchors.bottomMargin: 10
        width: parent.width
        height: 470
        z: 2
        active: true
        visible: root.panelVisible
        enabled: root.expanded
        scale: 0.96
        transformOrigin: root.alignLeft ? Item.BottomLeft : Item.BottomRight
        sourceComponent: actionPanel
    }

    ScaleAnimator {
        id: openAnimation
        target: panelLoader
        from: 0.96
        to: 1.0
        duration: 120
        easing.type: Easing.OutCubic
    }

    SequentialAnimation {
        id: closeAnimation

        ScaleAnimator {
            target: panelLoader
            from: 1.0
            to: 0.96
            duration: 90
            easing.type: Easing.InCubic
        }
        ScriptAction { script: root.panelVisible = false }
    }

    Component {
        id: actionPanel

        Rectangle {
            radius: RemoteTheme.radiusM
            color: RemoteTheme.surface
            border.color: RemoteTheme.outline

            Column {
                anchors.fill: parent
                anchors.margins: 10
                spacing: 8

                Text {
                    text: qsTr("速度控制")
                    color: RemoteTheme.textPrimary
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                }

                Row {
                    width: parent.width
                    height: 82
                    spacing: 8

                    Item {
                        width: (parent.width - 16) / 3
                        height: parent.height
                        Text { id: forwardTitle; text: qsTr("前后上限"); color: RemoteTheme.textMuted; font.pixelSize: 13 }
                        Text { anchors.right: parent.right; text: root.forwardSpeed.toFixed(2) + " m/s"; color: RemoteTheme.textPrimary; font.pixelSize: 13; font.weight: Font.DemiBold }
                        Slider {
                            id: forwardSlider
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: forwardTitle.bottom
                            height: 40
                            z: 1
                            from: 0.1; to: 1.2
                            value: root.forwardSpeed; stepSize: 0.05
                            onMoved: root.speedLimitsChanged(value, root.lateralSpeed, root.yawSpeed)
                        }
                    }

                    Item {
                        width: (parent.width - 16) / 3
                        height: parent.height
                        Text { id: lateralTitle; text: qsTr("横移上限"); color: RemoteTheme.textMuted; font.pixelSize: 13 }
                        Text { anchors.right: parent.right; text: root.lateralSpeed.toFixed(2) + " m/s"; color: RemoteTheme.textPrimary; font.pixelSize: 13; font.weight: Font.DemiBold }
                        Slider {
                            id: lateralSlider
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: lateralTitle.bottom
                            height: 40
                            z: 1
                            from: 0.1; to: 0.7
                            value: root.lateralSpeed; stepSize: 0.05
                            onMoved: root.speedLimitsChanged(root.forwardSpeed, value, root.yawSpeed)
                        }
                    }

                    Item {
                        width: (parent.width - 16) / 3
                        height: parent.height
                        Text { id: yawTitle; text: qsTr("转向上限"); color: RemoteTheme.textMuted; font.pixelSize: 13 }
                        Text { anchors.right: parent.right; text: root.yawSpeed.toFixed(2) + " rad/s"; color: RemoteTheme.textPrimary; font.pixelSize: 13; font.weight: Font.DemiBold }
                        Slider {
                            id: yawSlider
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: yawTitle.bottom
                            height: 40
                            z: 1
                            from: 0.1; to: 1.5
                            value: root.yawSpeed; stepSize: 0.05
                            onMoved: root.speedLimitsChanged(root.forwardSpeed, root.lateralSpeed, value)
                        }
                    }
                }

                Rectangle { width: parent.width; height: 1; color: RemoteTheme.outline }

                Text {
                    text: qsTr("动作")
                    color: RemoteTheme.textPrimary
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                }

                Grid {
                    width: parent.width
                    height: 290
                    columns: 2
                    rows: 2
                    columnSpacing: 10
                    rowSpacing: 10

                    Repeater {
                        model: root.remote.highLevelActions

                        Button {
                            id: actionCard
                            required property var modelData
                            width: (parent.width - 10) / 2
                            height: 140
                            focusPolicy: Qt.NoFocus
                            enabled: root.remote.actionChannelAvailable
                                     && !root.remote.estopped
                            onClicked: root.remote.runHighLevelAction(String(modelData.id))

                            contentItem: Column {
                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 6

                                Image {
                                    width: parent.width
                                    height: 102
                                    source: "assets/dog-controller-actions/" + String(actionCard.modelData.icon || "")
                                    sourceSize: Qt.size(182, 166)
                                    fillMode: Image.PreserveAspectFit
                                    asynchronous: false
                                }

                                Text {
                                    width: parent.width
                                    text: actionCard.modelData.label || actionCard.modelData.id
                                    color: actionCard.enabled ? "#FFFFFF" : "#8E8E93"
                                    horizontalAlignment: Text.AlignHCenter
                                    elide: Text.ElideRight
                                    font.pixelSize: 15
                                    font.weight: Font.DemiBold
                                }

                            }

                            background: Rectangle {
                                radius: RemoteTheme.radiusS
                                color: actionCard.down ? "#34343A" : "#1C1C1E"
                                border.color: actionCard.down ? RemoteTheme.primary : "#3A3A3C"
                                border.width: actionCard.down ? 2 : 1
                                opacity: actionCard.enabled ? 1.0 : 0.68
                            }
                        }
                    }
                }
            }
        }
    }
}
