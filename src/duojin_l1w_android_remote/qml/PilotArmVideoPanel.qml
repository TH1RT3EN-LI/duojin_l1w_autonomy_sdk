pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import DuoJin.L1W.Remote

ColumnLayout {
    id: root
    required property bool current
    required property var vision
    required property var handover
    property bool videoShown: true
    property bool modelExpanded: false
    readonly property string activeView: current && typeof vision.view === "string" ? vision.view : "overview"
    spacing: 10
    GridLayout {
        Layout.fillWidth: true
        columns: 3
        Repeater {
            model: [{key:"none",label:qsTr("不显示")}, {key:"overview",label:qsTr("总览")}, {key:"stitch",label:qsTr("拼接")}, {key:"left",label:qsTr("左相机")}, {key:"right",label:qsTr("右相机")}]
            delegate: PilotButton {
                required property var modelData
                objectName: "armView_" + modelData.key
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredHeight: 42
                enabled: modelData.key === "none" || modelData.key === root.activeView || (root.current && !root.handover.viewPending)
                selected: modelData.key === "none" ? !root.videoShown : root.videoShown && modelData.key === root.activeView
                text: modelData.label
                onClicked: {
                    root.videoShown = modelData.key !== "none"
                    if (root.videoShown && modelData.key !== root.activeView)
                        root.handover.selectView(modelData.key)
                }
            }
        }
    }
    PilotText { visible: root.handover.viewError.length > 0; color: RemoteTheme.warning; text: root.handover.viewError }
    PilotButton {
        objectName: "armModelButton"
        Layout.fillWidth: true
        enabled: root.current && !root.handover.viewPending && root.vision.model_loading !== true
        text: root.vision.model_loading === true ? qsTr("模型加载中…")
              : root.current && root.vision.segmenter ? String(root.vision.segmenter) + "  ▾" : qsTr("模型不可用")
        onClicked: root.modelExpanded = !root.modelExpanded
    }
    Repeater {
        model: root.modelExpanded && root.current && root.vision.models ? root.vision.models : []
        delegate: PilotButton {
            required property string modelData
            objectName: "armModel_" + modelData
            Layout.fillWidth: true
            Layout.preferredHeight: 42
            selected: root.vision.segmenter === modelData
            enabled: !root.handover.viewPending && root.vision.model_loading !== true
            text: modelData
            onClicked: {
                root.modelExpanded = false
                if (root.vision.segmenter !== modelData) root.handover.selectModel(modelData)
            }
        }
    }
    PilotText { visible: root.current && !!root.vision.model_error; color: RemoteTheme.warning; text: qsTr("模型加载失败") }
}
