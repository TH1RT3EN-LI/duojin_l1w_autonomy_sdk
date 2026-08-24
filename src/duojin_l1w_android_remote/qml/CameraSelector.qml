pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: root

    required property var remote
    required property string mode
    property bool expanded: false
    signal modeRequested(string mode)

    readonly property string currentLabel: mode === "d435Rgb"
                                              ? qsTr("RGB")
                                              : mode === "d435Infra1"
                                                ? qsTr("IR1")
                                                : mode === "d435Infra2"
                                                  ? qsTr("IR2")
                                                  : mode === "d435PointCloud"
                                                    ? qsTr("PCD")
                                                    : qsTr("DEPTH")

    implicitWidth: selectorRow.implicitWidth
    implicitHeight: selectorRow.implicitHeight

    function selectMode(value) {
        root.modeRequested(value)
        root.expanded = false
    }

    onVisibleChanged: {
        if (!visible)
            expanded = false
    }

    Row {
        id: selectorRow
        spacing: 6

        CameraModeButton {
            text: root.currentLabel
            expandIndicatorVisible: true
            expanded: root.expanded
            selected: root.expanded
            onClicked: root.expanded = !root.expanded
        }

        Row {
            spacing: 6
            visible: root.expanded

            CameraModeButton {
                visible: String(root.remote.d435RgbUrl).length > 0
                text: qsTr("RGB")
                selected: root.mode === "d435Rgb"
                onClicked: root.selectMode("d435Rgb")
            }

            CameraModeButton {
                text: qsTr("DEPTH")
                selected: root.mode === "d435Depth"
                onClicked: root.selectMode("d435Depth")
            }

            CameraModeButton {
                visible: String(root.remote.d435Infra1Url).length > 0
                text: qsTr("IR1")
                selected: root.mode === "d435Infra1"
                onClicked: root.selectMode("d435Infra1")
            }

            CameraModeButton {
                visible: String(root.remote.d435Infra2Url).length > 0
                text: qsTr("IR2")
                selected: root.mode === "d435Infra2"
                onClicked: root.selectMode("d435Infra2")
            }

            CameraModeButton {
                visible: String(root.remote.d435PointCloudUrl).length > 0
                text: qsTr("PCD")
                selected: root.mode === "d435PointCloud"
                onClicked: root.selectMode("d435PointCloud")
            }

        }
    }
}
