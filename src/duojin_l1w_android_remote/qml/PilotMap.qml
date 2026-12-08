pragma ComponentBehavior: Bound
import QtQuick
import DuoJin.L1W.Remote

ThemedMapViewport {
    id: root

    property bool active: true
    property real orbitPitch: 55
    property real orbitYaw: -35
    property bool perspective: false
    required property var remote

    gridData: active ? remote.mapGridData : ""
    gridHeight: active ? remote.mapGridHeight : 0
    gridWidth: active ? remote.mapGridWidth : 0
    liveScan: active ? remote.liveScan : []
    mapPoints: active ? remote.mapPoints : []
    originX: remote.mapOriginX
    originY: remote.mapOriginY
    originYaw: remote.mapOriginYaw
    path: active ? remote.navigationPath : []
    pointStride: remote.geometryPointStride
    resolution: remote.mapResolution
    robotJoints: remote.joints
    robotPitch: remote.healthy ? remote.pitch : 0
    robotRoll: remote.healthy ? remote.roll : 0
    robotX: remote.mapPoseX
    robotY: remote.mapPoseY
    robotYaw: remote.mapPoseYaw
    viewPitch: perspective ? orbitPitch : 0
    viewYaw: perspective ? orbitYaw : 0
}
