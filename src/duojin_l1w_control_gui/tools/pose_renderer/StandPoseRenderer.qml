import QtQuick
import QtQuick3D
import "../../app/qml/components" as Components

Window {
    id: root

    width: 512
    height: 512
    visible: true
    color: "#071019"
    title: "L1W standing-pose renderer"

    QtObject {
        id: previewTheme

        readonly property bool dark: true
    }

    View3D {
        anchors.fill: parent
        camera: camera

        environment: SceneEnvironment {
            backgroundMode: SceneEnvironment.Color
            clearColor: root.color
            antialiasingMode: SceneEnvironment.MSAA
            antialiasingQuality: SceneEnvironment.High
        }

        Node {
            position: Qt.vector3d(0, -18, 0)
            eulerRotation.x: -16
            eulerRotation.y: -38

            PerspectiveCamera {
                id: camera

                position: Qt.vector3d(0, 0, 112)
                clipNear: 1
                clipFar: 500
                fieldOfView: 34
            }
        }

        DirectionalLight {
            eulerRotation.x: -38
            eulerRotation.y: -34
            brightness: 1.35
            ambientColor: "#74787D"
            color: "#FFFFFF"
            castsShadow: true
            shadowFactor: 35
            shadowMapQuality: Light.ShadowMapQualityHigh
        }

        DirectionalLight {
            eulerRotation.x: 24
            eulerRotation.y: 150
            brightness: 0.6
            color: "#D8DBDE"
        }

        Model {
            source: "#Rectangle"
            position: Qt.vector3d(0, -23, 0)
            eulerRotation.x: -90
            scale: Qt.vector3d(0.86, 0.86, 0.86)
            materials: PrincipledMaterial {
                baseColor: "#29343C"
                roughness: 1.0
                opacity: 0.62
            }
        }

        Components.L1WRobotModel {
            position: Qt.vector3d(0, -23, 0)
            theme: previewTheme
            telemetryAvailable: false
            usePreviewPose: true
            modelScale: 0.74
            meshBaseUrl: Qt.resolvedUrl("../../app/qml/assets/l1w/meshes/")
        }
    }
}
