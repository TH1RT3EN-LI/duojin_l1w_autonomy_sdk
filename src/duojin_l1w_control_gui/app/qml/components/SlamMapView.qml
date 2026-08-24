import QtQuick
import QtQuick.Controls.Basic
import QtQuick3D

Rectangle {
    id: root

    required property var theme
    property string layerProfile: "mapping"
    property bool showCurrentScan: true
    property bool showAccumulatedMap: true
    property bool showAlignedScan: false
    property bool showGlobalMap: false
    property bool showPath: true
    property bool followRobot: false
    property real pointSize: 2
    property real orbitYaw: -28
    property real orbitPitch: -64
    property real cameraDistance: 1900
    property real panX: 0
    property real panZ: 0

    function resetView() {
        orbitYaw = -28
        orbitPitch = -64
        cameraDistance = 1900
        panX = 0
        panZ = 0
    }

    function topView() {
        orbitYaw = 0
        orbitPitch = -89
        cameraDistance = 2200
    }

    radius: theme.radiusCard
    color: theme.pad
    border.color: theme.border
    border.width: 1
    clip: true

    View3D {
        id: view

        anchors.fill: parent
        anchors.margins: 1
        camera: camera

        environment: SceneEnvironment {
            backgroundMode: SceneEnvironment.Color
            clearColor: root.color
            antialiasingMode: SceneEnvironment.MSAA
            antialiasingQuality: SceneEnvironment.High
        }

        Node {
            id: cameraOrbit

            position: root.followRobot
                      ? Qt.vector3d(-slam.positionY * 100,
                                    slam.positionZ * 100,
                                    -slam.positionX * 100)
                      : Qt.vector3d(root.panX, 0, root.panZ)
            eulerRotation.x: root.orbitPitch
            eulerRotation.y: root.orbitYaw

            PerspectiveCamera {
                id: camera

                position: Qt.vector3d(0, 0, root.cameraDistance)
                clipNear: 5
                clipFar: 30000
                fieldOfView: 42
            }
        }

        DirectionalLight {
            eulerRotation.x: -55
            eulerRotation.y: -35
            brightness: 1.0
            ambientColor: root.theme.dark ? "#73787D" : "#C7CBCF"
        }

        Node {
            id: gridRoot

            position.y: -4

            Repeater3D {
                model: 41

                delegate: Model {
                    id: xGridLine

                    required property int index

                    source: "#Cube"
                    position: Qt.vector3d((index - 20) * 100, 0, 0)
                    readonly property bool majorLine: index % 5 === 0

                    scale: Qt.vector3d(index === 20 ? 0.012
                                                   : majorLine ? 0.008 : 0.004,
                                           0.004,
                                           40)
                    materials: PrincipledMaterial {
                        baseColor: index === 20 || xGridLine.majorLine
                                   ? root.theme.secondaryText : root.theme.borderStrong
                        roughness: 1
                        opacity: index === 20 ? 0.42 : xGridLine.majorLine ? 0.22 : 0.1
                    }
                }
            }

            Repeater3D {
                model: 41

                delegate: Model {
                    id: zGridLine

                    required property int index

                    source: "#Cube"
                    position: Qt.vector3d(0, 0, (index - 20) * 100)
                    readonly property bool majorLine: index % 5 === 0

                    scale: Qt.vector3d(40,
                                           0.004,
                                           index === 20 ? 0.012
                                                        : majorLine ? 0.008 : 0.004)
                    materials: PrincipledMaterial {
                        baseColor: index === 20 || zGridLine.majorLine
                                   ? root.theme.secondaryText : root.theme.borderStrong
                        roughness: 1
                        opacity: index === 20 ? 0.42 : zGridLine.majorLine ? 0.22 : 0.1
                    }
                }
            }
        }

        Model {
            visible: root.showAccumulatedMap && accumulatedPointGeometry.vertexCount > 0
            geometry: accumulatedPointGeometry
            materials: DefaultMaterial {
                lighting: DefaultMaterial.NoLighting
                diffuseColor: root.theme.mapBase
                opacity: 0.64
                pointSize: Math.max(1, root.pointSize - 0.25)
            }
        }

        Model {
            visible: root.showGlobalMap && globalMapPointGeometry.vertexCount > 0
            geometry: globalMapPointGeometry
            materials: DefaultMaterial {
                lighting: DefaultMaterial.NoLighting
                diffuseColor: root.theme.mapReference
                opacity: 0.5
                pointSize: Math.max(1, root.pointSize - 0.45)
            }
        }

        Model {
            visible: root.showCurrentScan && worldPointGeometry.vertexCount > 0
            geometry: worldPointGeometry
            materials: DefaultMaterial {
                lighting: DefaultMaterial.NoLighting
                diffuseColor: root.theme.mapLive
                pointSize: root.pointSize + 0.75
            }
        }

        Model {
            visible: root.showAlignedScan && alignedPointGeometry.vertexCount > 0
            geometry: alignedPointGeometry
            materials: DefaultMaterial {
                lighting: DefaultMaterial.NoLighting
                diffuseColor: root.theme.mapAligned
                opacity: 0.9
                pointSize: root.pointSize + 0.3
            }
        }

        Model {
            visible: root.showPath && slamPathGeometry.vertexCount > 1
            geometry: slamPathGeometry
            materials: DefaultMaterial {
                lighting: DefaultMaterial.NoLighting
                diffuseColor: root.theme.mapPath
                lineWidth: 2
            }
        }

        Node {
            id: robotMarker

            position: Qt.vector3d(-slam.positionY * 100,
                                  0,
                                  -slam.positionX * 100)
            eulerRotation.y: slam.yaw * 180 / Math.PI + 90

            L1WRobotModel {
                theme: root.theme
                joints: robot.joints
                telemetryAvailable: robot.connected
                                    && robot.telemetryAgeMs >= 0
                                    && robot.telemetryAgeMs <= 500
                roll: robot.roll
                pitch: robot.pitch
                yaw: 0
                usePreviewPose: false
                modelScale: 1.0
            }
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.margins: 12
        implicitWidth: coordinateText.implicitWidth + 20
        implicitHeight: 30
        radius: theme.radiusControl
        color: theme.overlay
        border.color: theme.borderStrong

        Text {
            id: coordinateText

            anchors.centerIn: parent
            text: qsTr("map  X %1  Y %2  Yaw %3°")
                      .arg(slam.positionX.toFixed(2))
                      .arg(slam.positionY.toFixed(2))
                      .arg((slam.yaw * 180 / Math.PI).toFixed(1))
            color: "white"
            font.family: theme.fontFamily
            font.pixelSize: theme.typeCaption
            font.weight: Font.Medium
        }
    }

    Row {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 10
        spacing: 6

        ViewButton {
            text: qsTr("跟随")
            checked: root.followRobot
            checkable: true
            onToggled: root.followRobot = checked
        }

        ViewButton {
            text: qsTr("俯视")
            onClicked: root.topView()
        }

        ViewButton {
            text: qsTr("复位")
            onClicked: root.resetView()
        }
    }

    Text {
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: 12
        text: qsTr("左键拖动旋转 · 滚轮缩放 · 细网格 1 m / 主网格 5 m")
        color: theme.secondaryText
        font.family: theme.fontFamily
        font.pixelSize: theme.typeCaption
    }

    Rectangle {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 12
        implicitWidth: legendColumn.implicitWidth + 20
        implicitHeight: legendColumn.implicitHeight + 14
        radius: theme.radiusControl
        color: theme.overlay
        border.color: theme.borderStrong

        Column {
            id: legendColumn

            anchors.centerIn: parent
            spacing: 4

            Text {
                text: root.layerProfile === "localization" ? qsTr("定位图层")
                                                            : root.layerProfile === "custom"
                                                              ? qsTr("自定义图层")
                                                              : qsTr("建图图层")
                color: "white"
                font.family: theme.fontFamily
                font.pixelSize: theme.typeCaption
                font.weight: Font.DemiBold
            }

            LayerLegendRow {
                visible: root.showCurrentScan
                layerColor: theme.mapLive
                label: qsTr("实时扫描")
                count: worldPointGeometry.vertexCount
            }

            LayerLegendRow {
                visible: root.showAccumulatedMap
                layerColor: theme.mapBase
                label: qsTr("累计地图")
                count: accumulatedPointGeometry.vertexCount
            }

            LayerLegendRow {
                visible: root.showAlignedScan
                layerColor: theme.mapAligned
                label: qsTr("配准点云")
                count: alignedPointGeometry.vertexCount
            }

            LayerLegendRow {
                visible: root.showGlobalMap
                layerColor: theme.mapReference
                label: qsTr("参考地图")
                count: globalMapPointGeometry.vertexCount
            }

            LayerLegendRow {
                visible: root.showPath
                layerColor: theme.mapPath
                label: qsTr("运动轨迹")
                count: slamPathGeometry.vertexCount
            }
        }
    }

    DragHandler {
        id: orbitHandler

        property real startYaw: 0
        property real startPitch: 0

        target: null
        acceptedButtons: Qt.LeftButton
        onActiveChanged: {
            if (active) {
                startYaw = root.orbitYaw
                startPitch = root.orbitPitch
            }
        }
        onTranslationChanged: {
            root.orbitYaw = startYaw - translation.x * 0.25
            root.orbitPitch = Math.max(-89, Math.min(25, startPitch - translation.y * 0.2))
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.NoButton
        onWheel: wheel => {
            root.cameraDistance = Math.max(220,
                                           Math.min(10000,
                                                    root.cameraDistance - wheel.angleDelta.y * 2.2))
            wheel.accepted = true
        }
    }

    component ViewButton: Button {
        id: viewButton

        implicitWidth: 54
        implicitHeight: 34
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus

        contentItem: Text {
            text: viewButton.text
            color: viewButton.checked ? "white" : root.theme.text
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            font.family: root.theme.fontFamily
            font.pixelSize: root.theme.typeCaption
            font.weight: Font.Medium
        }

        background: Rectangle {
            radius: root.theme.radiusControl
            color: viewButton.checked ? root.theme.accent
                                      : viewButton.down ? root.theme.controlPressed
                                                        : viewButton.hovered ? root.theme.controlHover
                                                                             : root.theme.toolbar
            border.color: viewButton.activeFocus ? root.theme.accent : root.theme.borderStrong
            border.width: viewButton.activeFocus ? 2 : 1
        }
    }

    component LayerLegendRow: Row {
        id: legendRow

        required property color layerColor
        required property string label
        required property int count

        spacing: 7

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 8
            height: 8
            radius: 4
            color: legendRow.layerColor
        }

        Text {
            text: qsTr("%1 · %2 点").arg(legendRow.label).arg(legendRow.count)
            color: "white"
            font.family: theme.fontFamily
            font.pixelSize: theme.typeCaption
        }
    }
}
