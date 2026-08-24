import QtQuick
import QtQuick3D

Node {
    id: root

    required property var theme
    property var joints: []
    property bool telemetryAvailable: false
    // Robot attitude in radians, using the URDF/ROS body axes (X forward,
    // Y left, Z up).
    property real roll: 0
    property real pitch: 0
    property real yaw: 0
    property bool usePreviewPose: true
    property real modelScale: 0.60
    property string meshBaseUrl: "qrc:/qml/assets/l1w/meshes/"
    readonly property real wheelRadius: 0.07993
    readonly property real wheelHalfWidth: 0.0205

    // Fixed startup preview captured from the connected robot's displayed
    // standing pose. These values affect only the Quick 3D model.
    readonly property real initialRoll: -0.233096
    readonly property real initialPitch: -0.002232
    readonly property real initialYaw: 0.020187
    readonly property var initialFrJoint: ({
            "abad": 0.181722,
            "hip": 0.775244,
            "knee": -2.723000,
            "foot": 0
        })
    readonly property var initialFlJoint: ({
            "abad": 0.488695,
            "hip": 0.826024,
            "knee": -2.722996,
            "foot": 0
        })
    readonly property var initialRrJoint: ({
            "abad": 0.181645,
            "hip": 0.781057,
            "knee": -2.722997,
            "foot": 0
        })
    readonly property var initialRlJoint: ({
            "abad": 0.488700,
            "hip": 0.831875,
            "knee": -2.722993,
            "foot": 0
        })
    readonly property var fr: telemetryAvailable ? jointRow("FR") : initialFrJoint
    readonly property var fl: telemetryAvailable ? jointRow("FL") : initialFlJoint
    readonly property var rr: telemetryAvailable ? jointRow("RR") : initialRrJoint
    readonly property var rl: telemetryAvailable ? jointRow("RL") : initialRlJoint
    readonly property real renderedRoll: telemetryAvailable ? roll
                                                             : usePreviewPose ? initialRoll : roll
    readonly property real renderedPitch: telemetryAvailable ? pitch
                                                              : usePreviewPose ? initialPitch : pitch
    readonly property real renderedYaw: telemetryAvailable ? yaw
                                                            : usePreviewPose ? initialYaw : yaw
    // Keep the lowest wheel tread on the fixed ground plane. With consistent
    // IMU and joint telemetry all four computed tread points lie on that plane;
    // using the lowest point also prevents the model sinking into it while a
    // wheel is unloaded.
    readonly property real bodyLift: -Math.min(
        wheelBottomHeight(fr, 0.17449, -0.062, -0.097399, -0.0425),
        wheelBottomHeight(fl, 0.17449, 0.062, 0.097412, 0.0425),
        wheelBottomHeight(rr, -0.17449, -0.062, -0.0974, -0.0425),
        wheelBottomHeight(rl, -0.17449, 0.062, 0.097412, 0.0425))

    function jointRow(name) {
        for (var index = 0; index < joints.length; ++index) {
            if (joints[index].name === name)
                return joints[index];
        }
        if (name === "FR")
            return initialFrJoint;
        if (name === "FL")
            return initialFlJoint;
        if (name === "RR")
            return initialRrJoint;
        return initialRlJoint;
    }

    function degrees(radians) {
        return radians * 180 / Math.PI;
    }

    function wrappedDegrees(radians) {
        var value = degrees(radians) % 360;
        return value > 180 ? value - 360 : value < -180 ? value + 360 : value;
    }

    function rotateX(vector, angle) {
        var cosine = Math.cos(angle);
        var sine = Math.sin(angle);
        return Qt.vector3d(vector.x, cosine * vector.y - sine * vector.z, sine * vector.y + cosine * vector.z);
    }

    function rotateY(vector, angle) {
        var cosine = Math.cos(angle);
        var sine = Math.sin(angle);
        return Qt.vector3d(cosine * vector.x + sine * vector.z, vector.y, -sine * vector.x + cosine * vector.z);
    }

    function wheelBottomHeight(joint, bodyX, bodyY, hipY, wheelY) {
        // Forward kinematics to the wheel centre in the URDF body frame.
        var hipOffset = rotateX(Qt.vector3d(0, hipY, 0), joint.abad);
        var upperLeg = rotateX(rotateY(Qt.vector3d(0, 0, -0.2), joint.hip), joint.abad);
        var lowerLeg = rotateX(rotateY(Qt.vector3d(0, 0, -0.218999), joint.hip + joint.knee), joint.abad);
        var wheelOffset = rotateX(Qt.vector3d(0, wheelY, 0), joint.abad);
        var center = Qt.vector3d(bodyX + hipOffset.x + upperLeg.x + lowerLeg.x + wheelOffset.x, bodyY + hipOffset.y + upperLeg.y + lowerLeg.y + wheelOffset.y, hipOffset.z + upperLeg.z + lowerLeg.z + wheelOffset.z);

        // ROS roll/pitch/yaw order is Rz(yaw) * Ry(pitch) * Rx(roll).
        // Yaw is around world-up and therefore does not change contact height.
        var worldCenter = rotateY(rotateX(center, root.renderedRoll), root.renderedPitch);
        var axle = rotateX(Qt.vector3d(0, 1, 0), joint.abad);
        var worldAxle = rotateY(rotateX(axle, root.renderedRoll), root.renderedPitch);
        var verticalAxle = Math.max(-1, Math.min(1, worldAxle.z));
        var verticalRadius = root.wheelRadius * Math.sqrt(1 - verticalAxle * verticalAxle) + root.wheelHalfWidth * Math.abs(verticalAxle);
        return worldCenter.z - verticalRadius;
    }

    Node {
        id: modelRoot
        // The root origin is the ground plane. bodyGrounding supplies only
        // a world-up translation, so camera orbit never levels the body.
        position: Qt.vector3d(0, 0, 0)
        scale: Qt.vector3d(root.modelScale, root.modelScale, root.modelScale)

        Node {
            id: bodyGrounding
            position.y: root.bodyLift * 100

            Behavior on position.y {
                NumberAnimation {
                    duration: 95
                    easing.type: Easing.Linear
                }
            }

            // Keep each attitude axis explicit so the hierarchy matches
            // Rz(yaw) * Ry(pitch) * Rx(roll) after converting Z-up URDF
            // coordinates to Y-up Quick 3D coordinates.
            Node {
                id: bodyYaw
                eulerRotation.y: root.degrees(root.renderedYaw)

                Node {
                    id: bodyPitch
                    eulerRotation.z: -root.degrees(root.renderedPitch)

                    Behavior on eulerRotation.z {
                        NumberAnimation {
                            duration: 95
                            easing.type: Easing.Linear
                        }
                    }

                    Node {
                        id: bodyRoll
                        eulerRotation.x: root.degrees(root.renderedRoll)

                        Behavior on eulerRotation.x {
                            NumberAnimation {
                                duration: 95
                                easing.type: Easing.Linear
                            }
                        }

                        // URDF uses metres and Z-up; Quick 3D uses Y-up.
                        Node {
                            id: urdfFrame
                            eulerRotation.x: -90
                            scale: Qt.vector3d(100, 100, 100)

                            PrincipledMaterial {
                                id: shellMaterial
                                baseColor: root.theme.dark ? "#D2D5D8" : "#D9DCDF"
                                roughness: 0.7
                                metalness: 0.04
                            }
                            PrincipledMaterial {
                                id: linkMaterial
                                baseColor: root.theme.dark ? "#AEB3B8" : "#B8BDC2"
                                roughness: 0.68
                                metalness: 0.08
                            }
                            PrincipledMaterial {
                                id: wheelMaterial
                                baseColor: root.theme.dark ? "#51565B" : "#5C6166"
                                roughness: 0.86
                                metalness: 0.02
                            }
                            PrincipledMaterial {
                                id: sensorMaterial
                                baseColor: root.theme.dark ? "#858B91" : "#90969C"
                                roughness: 0.65
                                metalness: 0.08
                            }

                            Model {
                                source: root.meshBaseUrl + "base_link.mesh"
                                materials: shellMaterial
                            }
                            Model {
                                source: root.meshBaseUrl + "ssz_uper_link_body.mesh"
                                materials: shellMaterial
                            }
                            Model {
                                source: root.meshBaseUrl + "ssz_lidar_body.mesh"
                                materials: sensorMaterial
                            }
                            Model {
                                source: root.meshBaseUrl + "ssz_lidar_cover.mesh"
                                materials: sensorMaterial
                            }
                            Model {
                                source: root.meshBaseUrl + "ssz_rtk_a_upper.mesh"
                                materials: sensorMaterial
                            }
                            Model {
                                source: root.meshBaseUrl + "ssz_rtk_a_base.mesh"
                                materials: shellMaterial
                            }
                            Model {
                                source: root.meshBaseUrl + "ssz_rtk_b_upper.mesh"
                                materials: sensorMaterial
                            }
                            Model {
                                source: root.meshBaseUrl + "ssz_rtk_b_base.mesh"
                                materials: shellMaterial
                            }

                            LegModel {
                                prefix: "far"
                                abadPosition: Qt.vector3d(0.17449, -0.062, 0)
                                hipPosition: Qt.vector3d(0, -0.097399, 0)
                                abadAngle: root.degrees(root.fr.abad)
                                hipAngle: root.degrees(root.fr.hip)
                                kneeAngle: root.degrees(root.fr.knee)
                                footAngle: root.wrappedDegrees(root.fr.foot)
                            }
                            LegModel {
                                prefix: "fbl"
                                abadPosition: Qt.vector3d(0.17449, 0.062, 0)
                                hipPosition: Qt.vector3d(0, 0.097412, 0)
                                abadAngle: root.degrees(root.fl.abad)
                                hipAngle: root.degrees(root.fl.hip)
                                kneeAngle: root.degrees(root.fl.knee)
                                footAngle: root.wrappedDegrees(root.fl.foot)
                            }
                            LegModel {
                                prefix: "rar"
                                abadPosition: Qt.vector3d(-0.17449, -0.062, 0)
                                hipPosition: Qt.vector3d(0, -0.0974, 0)
                                abadAngle: root.degrees(root.rr.abad)
                                hipAngle: root.degrees(root.rr.hip)
                                kneeAngle: root.degrees(root.rr.knee)
                                footAngle: root.wrappedDegrees(root.rr.foot)
                            }
                            LegModel {
                                prefix: "rbl"
                                abadPosition: Qt.vector3d(-0.17449, 0.062, 0)
                                hipPosition: Qt.vector3d(0, 0.097412, 0)
                                abadAngle: root.degrees(root.rl.abad)
                                hipAngle: root.degrees(root.rl.hip)
                                kneeAngle: root.degrees(root.rl.knee)
                                footAngle: root.wrappedDegrees(root.rl.foot)
                            }
                        }
                    }
                }
            }
        }
    }

    component LegModel: Node {
        id: leg

        required property string prefix
        required property vector3d abadPosition
        required property vector3d hipPosition
        required property real abadAngle
        required property real hipAngle
        required property real kneeAngle
        required property real footAngle

        position: abadPosition
        eulerRotation.x: abadAngle
        Behavior on eulerRotation.x  {
            NumberAnimation {
                duration: 95
                easing.type: Easing.Linear
            }
        }

        Model {
            source: root.meshBaseUrl + leg.prefix + "_abad_link.mesh"
            materials: linkMaterial
        }

        Node {
            position: leg.hipPosition
            eulerRotation.y: leg.hipAngle
            Behavior on eulerRotation.y  {
                NumberAnimation {
                    duration: 95
                    easing.type: Easing.Linear
                }
            }

            Model {
                source: root.meshBaseUrl + leg.prefix + "_hip_link.mesh"
                materials: linkMaterial
            }

            Node {
                position: Qt.vector3d(0, 0, -0.2)
                eulerRotation.y: leg.kneeAngle
                Behavior on eulerRotation.y  {
                    NumberAnimation {
                        duration: 95
                        easing.type: Easing.Linear
                    }
                }

                Model {
                    source: root.meshBaseUrl + leg.prefix + "_knee_link.mesh"
                    materials: linkMaterial
                }

                Node {
                    position: Qt.vector3d(0, 0, -0.218999)
                    eulerRotation.y: leg.footAngle
                    Behavior on eulerRotation.y  {
                        NumberAnimation {
                            duration: 95
                            easing.type: Easing.Linear
                        }
                    }

                    Model {
                        source: root.meshBaseUrl + leg.prefix + "_foot_link_outer_visual.mesh"
                        materials: wheelMaterial
                    }
                    Model {
                        source: root.meshBaseUrl + leg.prefix + "_foot_link_inner_visual.mesh"
                        materials: linkMaterial
                    }
                }
            }
        }
    }
}
