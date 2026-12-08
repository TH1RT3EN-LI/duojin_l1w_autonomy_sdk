pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DuoJin.L1W.Remote

ColumnLayout {
    id: root
    required property var handover
    readonly property var camera: handover.status.camera_settings ?? ({})
    readonly property bool live: handover.running && !handover.stale && handover.status.state === "running"
    spacing: 12

    PilotText { text: qsTr("双 D405 相机"); font.pixelSize: 28; font.weight: Font.DemiBold }
    PilotText {
        visible: !root.live || !root.camera.groups
        text: !root.live ? qsTr("等待视觉服务与相机连接") : qsTr("当前视觉服务未提供双机设置")
    }
    Repeater {
        model: ["exposure", "white_balance"]
        delegate: ColumnLayout {
            id: group
            required property string modelData
            readonly property bool exposure: modelData === "exposure"
            readonly property var info: (root.camera.groups ?? ({}))[modelData]
            readonly property string toggle: exposure ? "enable_auto_exposure" : "enable_auto_white_balance"
            readonly property string firstKey: exposure ? "exposure" : "white_balance"
            readonly property var readings: info?.values ?? []
            visible: root.live && !!root.camera.groups
            Layout.fillWidth: true
            spacing: 6
            function reference(key) {
                return readings.length === 2 ? String(readings[0][key]) : ""
            }
            function rangeText(key) {
                if (!info || !info.limits[0][key]) return ""
                const a = info.limits[0][key], b = info.limits[1][key]
                return Math.max(a.min, b.min) + "–" + Math.min(a.max, b.max)
            }
            function valid(key, value) {
                return !!info && Number.isFinite(value) && value > 0 && info.limits.every(side => {
                    const r = side[key], steps = r.step ? (value - r.min) / r.step : 0
                    return value >= r.min && value <= r.max && Math.abs(steps - Math.round(steps)) < 0.00001
                })
            }
            function reading(index) {
                const side = readings[index]
                if (!side) return "—"
                const mode = side[toggle] ? qsTr("自动") : qsTr("手动")
                return exposure ? qsTr("%1 · %2 µs · 增益 %3").arg(mode).arg(side.exposure).arg(side.gain)
                                : qsTr("%1 · %2 K").arg(mode).arg(side.white_balance)
            }
            PilotText {
                font.weight: Font.DemiBold
                text: group.exposure ? qsTr("曝光与增益") : qsTr("白平衡")
            }
            PilotText {
                color: RemoteTheme.textMuted
                text: !group.info ? qsTr("双机未共同提供此项手动控制")
                      : qsTr("设置回读　左：%1　　右：%2").arg(group.reading(0)).arg(group.reading(1))
            }
            RowLayout {
                visible: !!group.info
                enabled: !root.handover.viewPending
                spacing: 10
                PilotText { text: (group.exposure ? qsTr("曝光 µs") : qsTr("色温 K")) + " (" + group.rangeText(group.firstKey) + ")" }
                PilotField {
                    id: first
                    objectName: group.modelData + "Input"
                    Layout.preferredWidth: 108
                    placeholderText: group.reference(group.firstKey)
                    Accessible.name: group.exposure ? qsTr("曝光时间，微秒") : qsTr("色温，开尔文")
                    inputMethodHints: Qt.ImhDigitsOnly
                    validator: IntValidator { bottom: 1; top: 10000000 }
                }
                PilotText { visible: group.exposure; text: qsTr("增益") + " (" + group.rangeText("gain") + ")" }
                PilotField {
                    id: gain
                    visible: group.exposure
                    Layout.preferredWidth: 76
                    placeholderText: group.exposure ? group.reference("gain") : ""
                    Accessible.name: qsTr("增益")
                    inputMethodHints: Qt.ImhDigitsOnly
                    validator: IntValidator { bottom: 1; top: 10000000 }
                }
                PilotButton {
                    objectName: "lock_" + group.modelData
                    readonly property real primaryValue: Number(first.text || first.placeholderText)
                    readonly property real gainValue: Number(gain.text || gain.placeholderText)
                    text: qsTr("双机锁定")
                    enabled: group.valid(group.firstKey, primaryValue) && (!group.exposure || group.valid("gain", gainValue))
                    onClicked: {
                        const data = { group: group.modelData, auto: false }
                        data[group.firstKey] = primaryValue
                        if (group.exposure) data.gain = gainValue
                        root.handover.setCameraSettings(data)
                    }
                }
                PilotButton {
                    text: qsTr("恢复自动")
                    onClicked: root.handover.setCameraSettings({ group: group.modelData, auto: true })
                }
            }
        }
    }
    PilotText {
        visible: text.length > 0
        Layout.fillWidth: true
        color: RemoteTheme.textMuted
        wrapMode: Text.Wrap
        text: root.handover.viewPending ? qsTr("正在设置并回读两台相机…")
            : root.handover.viewError || root.camera.error || ""
    }
    Item { Layout.fillHeight: true }
}
