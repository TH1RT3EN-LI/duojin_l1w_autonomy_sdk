pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DuoJin.L1W.Remote

Rectangle {
    id: root
    required property bool current
    required property var vision
    required property string loopText
    required property string feedbackText
    height: 64
    radius: RemoteTheme.radiusS
    color: RemoteTheme.overlay
    function number(key, unit, decimals) {
        const value = vision[key];
        return current && typeof value === "number" && isFinite(value) && value >= 0 ? value.toFixed(decimals) + unit : "—";
    }
    GridLayout {
        anchors.fill: parent
        anchors.margins: 10
        columns: 7
        columnSpacing: 10
        Repeater {
            model: [
                {label:qsTr("处理帧率"),value:root.current && root.vision.state === "running" ? root.number("processing_fps", " fps", 1) : "—"},
                {label:qsTr("模型推理"),value:root.number("model_ms", " ms", 0)},
                {label:qsTr("推理频率"),value:root.number("inference_hz", " Hz", 1)},
                {label:qsTr("手部识别"),value:root.number("hand_ms", " ms", 0)},
                {label:qsTr("模型"),value:root.current && root.vision.segmenter ? String(root.vision.segmenter) : "—"},
                {label:qsTr("控制频率"),value:root.loopText},
                {label:qsTr("关节反馈"),value:root.feedbackText}
            ]
            delegate: ColumnLayout {
                required property var modelData
                Layout.fillWidth: true
                Layout.minimumWidth: 75
                spacing: 2
                PilotText { Layout.fillWidth: true; font.pixelSize: 14; color: RemoteTheme.textMuted; text: parent.modelData.label }
                PilotText { Layout.fillWidth: true; font.pixelSize: 16; text: parent.modelData.value; elide: Text.ElideRight }
            }
        }
    }
}
