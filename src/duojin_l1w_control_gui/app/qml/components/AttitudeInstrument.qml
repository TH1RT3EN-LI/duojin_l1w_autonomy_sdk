// Adapted from QmlFlightInstruments BasicSix/AttitudeIndicator.qml.
// Copyright (c) 2025 Berk Bavas; SVG artwork copyright (c) 2021 Marek M. Cel.
// MIT license: see ../../../THIRD_PARTY_NOTICES.md.
import QtQuick
import QtQml

Item {
    id: root

    property var theme
    property bool active: false
    property real roll: 0
    property real pitch: 0

    readonly property real limitedPitch: Math.max(-20, Math.min(20, pitch))
    readonly property real pixelsPerDegree: 1.7
    readonly property real faceOffsetX: (face.width / 240) * pixelsPerDegree
                                        * limitedPitch * Math.sin(Math.PI * roll / 180)
    readonly property real faceOffsetY: (face.height / 240) * pixelsPerDegree
                                        * limitedPitch * Math.cos(Math.PI * roll / 180)

    implicitWidth: 112
    implicitHeight: 112

    Rectangle {
        anchors.fill: parent
        anchors.margins: parent.width * 0.055
        radius: width / 2
        color: root.theme ? root.theme.cameraBackground : "#22242A"
        visible: !root.active
    }

    InstrumentImage {
        anchors.fill: parent
        source: "qrc:/qml/assets/attitude/ai_back.svg"
        rotation: -root.roll
        visible: root.active
    }

    InstrumentImage {
        id: face

        anchors.fill: parent
        source: "qrc:/qml/assets/attitude/ai_face.svg"
        visible: root.active
        transform: [
            Rotation {
                origin.x: face.width / 2
                origin.y: face.height / 2
                axis.x: 0
                axis.y: 0
                axis.z: 1
                angle: -root.roll
            },
            Translate {
                x: root.faceOffsetX
                y: root.faceOffsetY
            }
        ]
    }

    InstrumentImage {
        anchors.fill: parent
        source: "qrc:/qml/assets/attitude/ai_ring.svg"
        rotation: -root.roll
        visible: root.active
    }

    InstrumentImage {
        anchors.fill: parent
        source: "qrc:/qml/assets/attitude/ai_case.svg"
        opacity: root.active ? 1 : 0.62
    }

    Text {
        anchors.centerIn: parent
        visible: !root.active
        text: "—"
        color: root.theme ? root.theme.secondaryText : "#B8FFFFFF"
        font.family: root.theme ? root.theme.fontFamily : "sans-serif"
        font.pixelSize: Math.max(12, root.width * 0.16)
        font.weight: Font.DemiBold
    }

    component InstrumentImage: Image {
        fillMode: Image.PreserveAspectFit
        sourceSize: Qt.size(Math.max(64, width * 2), Math.max(64, height * 2))
        smooth: true
        antialiasing: true
        mipmap: true
    }
}
