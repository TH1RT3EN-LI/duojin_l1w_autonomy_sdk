import QtQuick
import DuoJin.L1W.Remote

Item {
    id: root

    required property var remote
    readonly property int mapPointCount: remote.mapPoints.length
                                                 / remote.geometryPointStride
    readonly property bool radarFresh: remote.workflowConnected
                                               && remote.cloudAgeMs >= 0
                                               && remote.cloudAgeMs < 1500

    Rectangle {
        anchors.fill: parent
        radius: RemoteTheme.radiusM
        color: RemoteTheme.mapBackground
        border.color: RemoteTheme.outline
        clip: true

        ThemedMapViewport {
            id: mapView
            objectName: "legacyMappingMap"
            anchors.fill: parent
            anchors.margins: 2
            pointStride: root.remote.geometryPointStride
            mapPoints: root.remote.mapPoints
            liveScan: root.remote.liveScan
            path: root.remote.navigationPath
            robotX: root.remote.mapPoseX
            robotY: root.remote.mapPoseY
            robotYaw: root.remote.mapPoseYaw
            robotRoll: root.remote.telemetryAgeMs >= 0
                       && root.remote.telemetryAgeMs < 600 ? root.remote.roll : 0
            robotPitch: root.remote.telemetryAgeMs >= 0
                        && root.remote.telemetryAgeMs < 600 ? root.remote.pitch : 0
            robotJoints: root.remote.joints
            viewYaw: -35
            viewPitch: 55
            interactionActive: orbitHandler.active || zoomHandler.active

            DragHandler {
                id: orbitHandler

                property real startYaw: 0
                property real startPitch: 0

                target: null
                acceptedDevices: PointerDevice.TouchScreen
                onActiveChanged: {
                    if (active) {
                        startYaw = mapView.viewYaw
                        startPitch = mapView.viewPitch
                    }
                }
                onTranslationChanged: {
                    mapView.viewYaw = startYaw + translation.x * 0.25
                    mapView.viewPitch = Math.max(
                                18, Math.min(72, startPitch - translation.y * 0.2))
                }
            }

            PinchHandler {
                id: zoomHandler

                property real startZoom: 1

                target: null
                acceptedDevices: PointerDevice.TouchScreen
                onActiveChanged: {
                    if (active)
                        startZoom = mapView.zoom
                }
                onActiveScaleChanged: mapView.zoom = startZoom * activeScale
            }
        }

        Rectangle {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 14
            width: 190
            height: controlColumn.implicitHeight + 20
            radius: RemoteTheme.radiusM
            color: RemoteTheme.overlay
            border.color: RemoteTheme.outline

            Column {
                id: controlColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                spacing: 8

                CompactButton {
                    width: parent.width
                    height: 54
                    visible: !root.remote.mappingRunning
                    text: qsTr("开始建图")
                    enabled: root.remote.connected && !root.remote.navigationRunning
                    onClicked: root.remote.startMapping()
                }

                HoldActionButton {
                    width: parent.width
                    height: 54
                    visible: root.remote.mappingRunning
                    text: root.remote.mappingSaving ? qsTr("正在保存…")
                                                    : qsTr("长按保存并结束")
                    accent: RemoteTheme.success
                    fillColor: RemoteTheme.surfaceRaised
                    labelColor: RemoteTheme.textPrimary
                    enabled: root.remote.workflowConnected
                             && root.mapPointCount > 0
                             && !root.remote.mappingSaving
                    onTriggered: root.remote.saveMapping()
                }

                HoldActionButton {
                    width: parent.width
                    height: 54
                    visible: root.remote.mappingRunning
                    text: qsTr("长按结束（不保存）")
                    accent: RemoteTheme.warning
                    fillColor: RemoteTheme.surfaceRaised
                    labelColor: RemoteTheme.textPrimary
                    enabled: !root.remote.mappingSaving
                    onTriggered: root.remote.stopMapping()
                }
            }
        }
    }
}
