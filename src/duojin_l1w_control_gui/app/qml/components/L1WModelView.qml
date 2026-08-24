import QtQuick
import QtQuick.Controls.Basic
import QtQuick3D

Rectangle {
    id: root

    required property var theme
    property var joints: []
    property bool telemetryAvailable: false
    property real roll: 0
    property real pitch: 0
    property real yaw: 0
    property real orbitYaw: -38
    property real orbitPitch: -16
    function resetView() {
        orbitYaw = -38;
        orbitPitch = -16;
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
            position: Qt.vector3d(0, -5, 0)
            eulerRotation.x: root.orbitPitch
            eulerRotation.y: root.orbitYaw

            PerspectiveCamera {
                id: camera
                position: Qt.vector3d(0, 0, 118)
                clipNear: 1
                clipFar: 500
                fieldOfView: 34
            }
        }

        DirectionalLight {
            eulerRotation.x: -38
            eulerRotation.y: -34
            brightness: 1.2
            ambientColor: root.theme.dark ? "#74787D" : "#B9BDC1"
            color: "#FFFFFF"
            castsShadow: true
            shadowFactor: 35
            shadowMapQuality: Light.ShadowMapQualityHigh
        }

        DirectionalLight {
            eulerRotation.x: 24
            eulerRotation.y: 150
            brightness: 0.55
            color: root.theme.dark ? "#D8DBDE" : "#F5F6F7"
        }

        Model {
            source: "#Rectangle"
            position: Qt.vector3d(0, -23, 0)
            eulerRotation.x: -90
            scale: Qt.vector3d(0.72, 0.72, 0.72)
            materials: PrincipledMaterial {
                baseColor: root.theme.dark ? "#35383C" : "#D7D9DC"
                roughness: 1.0
                opacity: 0.58
            }
        }

        L1WRobotModel {
            position: Qt.vector3d(0, -23, 0)
            theme: root.theme
            joints: root.joints
            telemetryAvailable: root.telemetryAvailable
            roll: root.roll
            pitch: root.pitch
            yaw: root.yaw
            modelScale: 0.60
        }
    }

    ViewButton {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 10
        label: "↻"
        accessibleLabel: qsTr("复位视角")
        onClicked: root.resetView()
    }

    DragHandler {
        id: orbitHandler
        property real startYaw: 0
        property real startPitch: 0

        target: null
        acceptedButtons: Qt.LeftButton
        onActiveChanged: {
            if (active) {
                startYaw = root.orbitYaw;
                startPitch = root.orbitPitch;
            }
        }
        onTranslationChanged: {
            root.orbitYaw = startYaw - translation.x * 0.28;
            root.orbitPitch = Math.max(-70, Math.min(45, startPitch - translation.y * 0.22));
        }
    }

    component ViewButton: Button {
        id: viewButton

        required property string label
        required property string accessibleLabel
        implicitWidth: 44
        implicitHeight: 44
        text: label
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        Accessible.name: accessibleLabel

        contentItem: Text {
            text: viewButton.label
            color: root.theme.secondaryText
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            font.family: root.theme.fontFamily
            font.pixelSize: viewButton.label === "↻" ? root.theme.typeTitle
                                                     : root.theme.typeBody
            font.weight: Font.Medium
        }

        background: Rectangle {
            anchors.fill: parent
            anchors.margins: 5
            radius: root.theme.radiusControl
            color: viewButton.down ? root.theme.controlPressed
                                   : viewButton.hovered ? root.theme.controlHover
                                      : root.theme.control
            border.color: viewButton.activeFocus ? root.theme.accent : root.theme.border
            border.width: viewButton.activeFocus ? 2 : 1
        }
    }
}
