import QtQuick
import QtQuick.Layouts
import DuoJin.L1W.Remote

Item {
    id: root

    required property var remote
    property bool goalSelected: false
    property real selectedGoalX: 0
    property real selectedGoalY: 0
    readonly property bool navigationReady: remote.navigationRunning
                                             && remote.workflowConnected
                                             && remote.mapGridWidth > 0
                                             && remote.mapGridHeight > 0
                                             && remote.cloudAgeMs >= 0
                                             && remote.cloudAgeMs < 1500

    Connections {
        target: root.remote
        function onProgramsChanged() {
            if (!root.remote.navigationRunning)
                root.goalSelected = false
        }
        function onMapChanged() {
            if (root.remote.mapGridWidth <= 0 || root.remote.mapGridHeight <= 0)
                root.goalSelected = false
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 10

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: RemoteTheme.radiusM
            color: RemoteTheme.surface
            border.color: RemoteTheme.outline
            clip: true

            ThemedMapViewport {
                id: mapView
                objectName: "legacyNavigationMap"
                anchors.fill: parent
                anchors.margins: 2
                pointStride: root.remote.geometryPointStride
                gridData: root.remote.mapGridData
                gridWidth: root.remote.mapGridWidth
                gridHeight: root.remote.mapGridHeight
                resolution: root.remote.mapResolution
                originX: root.remote.mapOriginX
                originY: root.remote.mapOriginY
                originYaw: root.remote.mapOriginYaw
                liveScan: root.remote.liveScan
                path: root.remote.navigationPath
                robotX: root.remote.mapPoseX
                robotY: root.remote.mapPoseY
                robotYaw: root.remote.mapPoseYaw
                goalVisible: root.goalSelected
                goalX: root.selectedGoalX
                goalY: root.selectedGoalY

                TapHandler {
                    enabled: root.navigationReady
                             && root.remote.navigationSafetyReleased
                    onTapped: (eventPoint, button) => {
                        const world = mapView.worldAt(eventPoint.position.x,
                                                      eventPoint.position.y)
                        root.selectedGoalX = world.x
                        root.selectedGoalY = world.y
                        root.goalSelected = true
                    }
                }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.margins: 12
                width: 310
                height: 38
                radius: 19
                color: RemoteTheme.surface

                Text {
                    anchors.centerIn: parent
                    text: !root.remote.navigationRunning ? qsTr("导航未启动")
                          : !root.remote.workflowConnected
                            || root.remote.mapGridWidth <= 0
                            ? qsTr("正在加载已审核地图…")
                            : root.remote.cloudAgeMs < 0
                              || root.remote.cloudAgeMs >= 1500
                              ? qsTr("正在等待实时雷达…")
                              : qsTr("导航：%1").arg(root.remote.navigationState)
                    color: root.navigationReady
                           ? RemoteTheme.success : RemoteTheme.textMuted
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                }
            }

            Row {
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 12
                spacing: 12
                Text { text: qsTr("● 地图"); color: RemoteTheme.textTertiary; font.pixelSize: 14 }
                Text { text: qsTr("● 扫描"); color: RemoteTheme.mapScan; font.pixelSize: 14 }
                Text { text: qsTr("— 路径"); color: RemoteTheme.mapPath; font.pixelSize: 14 }
                Text { text: qsTr("◎ 目标"); color: RemoteTheme.mapTarget; font.pixelSize: 14 }
            }
        }

        Rectangle {
            Layout.preferredWidth: 286
            Layout.fillHeight: true
            radius: RemoteTheme.radiusM
            color: RemoteTheme.surface
            border.color: RemoteTheme.outline

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 18
                spacing: 12

                Text {
                    text: qsTr("导航")
                    color: RemoteTheme.textPrimary
                    font.pixelSize: 28
                    font.weight: Font.Bold
                }

                Text {
                    Layout.fillWidth: true
                    text: !root.remote.navigationRunning
                          ? qsTr("启动后加载当前已审核地图。")
                          : !root.remote.navigationSafetyReleased
                            ? qsTr("确认现场安全，再解锁自主运动。")
                            : root.goalSelected
                              ? qsTr("目标 %1, %2 米")
                                .arg(root.selectedGoalX.toFixed(2))
                                .arg(root.selectedGoalY.toFixed(2))
                              : qsTr("点击地图选择目标点。")
                    wrapMode: Text.Wrap
                    color: RemoteTheme.textMuted
                    font.pixelSize: 16
                    lineHeight: 1.35
                }

                Item { Layout.fillHeight: true }

                CompactButton {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 56
                    text: qsTr("启动导航")
                    enabled: root.remote.connected && !root.remote.navigationRunning
                             && !root.remote.mappingRunning
                    onClicked: root.remote.startNavigation()
                }

                HoldActionButton {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 56
                    text: root.remote.navigationSafetyReleased
                          ? qsTr("长按锁定导航") : qsTr("长按解锁导航")
                    accent: root.remote.navigationSafetyReleased
                            ? RemoteTheme.warning : RemoteTheme.success
                    enabled: root.remote.navigationRunning
                             && root.remote.workflowConnected
                             && (root.remote.navigationSafetyReleased
                                 || root.navigationReady)
                    onTriggered: root.remote.setNavigationSafetyReleased(
                                     !root.remote.navigationSafetyReleased)
                }

                CompactButton {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 56
                    text: qsTr("确认目标")
                    enabled: root.goalSelected && root.navigationReady
                             && root.remote.navigationSafetyReleased
                    onClicked: {
                        root.remote.sendNavigationGoal(root.selectedGoalX,
                                                       root.selectedGoalY, 0)
                        root.goalSelected = false
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    CompactButton {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 54
                        text: qsTr("取消任务")
                        enabled: root.remote.navigationRunning
                        onClicked: root.remote.cancelNavigation()
                    }
                    HoldActionButton {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 54
                        text: qsTr("结束")
                        accent: RemoteTheme.danger
                        enabled: root.remote.navigationRunning
                        onTriggered: root.remote.stopNavigation()
                    }
                }
            }
        }
    }
}
