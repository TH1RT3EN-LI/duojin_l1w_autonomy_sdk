pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DuoJin.L1W.Remote

Rectangle {
    id: root

    required property var remote
    readonly property var sample: remote.batteryBox || ({})
    readonly property bool available: remote.connected && remote.telemetryAgeMs >= 0
                                      && remote.telemetryAgeMs <= 2000 && sample.valid === true
    objectName: "batteryBoxPanel"
    width: 340
    height: content.implicitHeight + 28
    radius: RemoteTheme.radiusM
    color: RemoteTheme.surface
    border.color: RemoteTheme.outline
    border.width: 1

    MouseArea { anchors.fill: parent }
    ColumnLayout {
        id: content
        anchors.fill: parent
        anchors.margins: 14
        spacing: 8

        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 42
            MouseArea {
                anchors.fill: parent
                drag.target: root
                drag.minimumX: 0
                drag.maximumX: Math.max(0, root.parent.width - root.width)
                drag.minimumY: RemoteTheme.headerHeight
                drag.maximumY: Math.max(RemoteTheme.headerHeight, root.parent.height - root.height)
            }
            PilotButton {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                objectName: "batteryBoxClose"
                width: 48
                height: 42
                quiet: true
                text: "×"
                Accessible.name: qsTr("关闭面板")
                onClicked: root.visible = false
            }
        }
        PilotText {
            objectName: "batteryBoxStatus"
            color: RemoteTheme.textMuted
            visible: !root.available
            text: root.statusText()
        }
        Reading { label: qsTr("母线电压"); value: root.format("voltage_v", 2, "V") }
        Reading { label: qsTr("分流电压"); value: root.format("shunt_mv", 2, "mV") }
        Reading { label: qsTr("电流（估算）"); value: root.format("current_a", 2, "A") }
        Reading { label: qsTr("功率（估算）"); value: root.format("power_w", 1, "W") }
        HoldActionButton {
            objectName: "batteryBoxPowerButton"
            Layout.fillWidth: true
            Layout.preferredHeight: 52
            fillColor: RemoteTheme.surfaceRaised
            labelColor: enabled ? RemoteTheme.textPrimary : RemoteTheme.textMuted
            labelWeight: Font.Medium
            outlineWidth: 0
            showHoldPrompt: false
            holdDuration: 3000
            triggerOnClick: root.sample.d7_high === false
            text: root.remote.batteryD7Pending ? qsTr("切换中…")
                  : !enabled ? qsTr("供电控制不可用")
                  : root.sample.d7_high ? qsTr("供电已开启 · 长按关闭") : qsTr("供电已关闭 · 点击开启")
            Accessible.description: root.sample.d7_high ? qsTr("按住三秒关闭供电") : qsTr("点击开启供电")
            enabled: root.visible && root.available && root.sample.d7_control_ready === true
                     && typeof root.sample.d7_high === "boolean" && !root.remote.batteryD7Pending
            onTriggered: {
                // The requested direction is fixed at press time. A remote
                // state change during the gesture must never invert it.
                if (clickModeForCurrentPress && root.sample.d7_high === false)
                    root.remote.setBatteryD7Level(true);
                else if (!clickModeForCurrentPress && root.sample.d7_high === true)
                    root.remote.setBatteryD7Level(false);
            }
        }
        PilotText {
            Layout.fillWidth: true
            visible: root.remote.batteryD7Status !== ""
            text: root.remote.batteryD7Status
            color: RemoteTheme.textMuted
            wrapMode: Text.Wrap
        }
    }
    function statusText() {
        if (root.available) return qsTr("实时数据");
        if (!root.remote.connected) return qsTr("网关未连接");
        if (root.remote.telemetryAgeMs < 0 || root.remote.telemetryAgeMs > 2000) return qsTr("网关数据超时");
        switch (root.sample.reason) {
        case "disabled": return qsTr("电池盒未配置");
        case "disconnected": return qsTr("电池盒串口未连接");
        case "waiting_data": return qsTr("电池盒已连接，等待数据");
        case "sensor_error": return qsTr("电池传感器异常");
        case "adc_mode": return qsTr("传感器采集模式异常");
        case "stale": return qsTr("电池盒数据超时");
        default: return qsTr("数据不可用");
        }
    }
    function format(key, digits, unit) {
        const value = root.sample[key];
        return root.available && typeof value === "number" && isFinite(value)
                ? value.toFixed(digits) + " " + unit : "—";
    }
    component Reading: RowLayout {
        id: row
        required property string label
        required property string value
        Layout.fillWidth: true
        PilotText { Layout.fillWidth: true; text: row.label; color: RemoteTheme.textMuted }
        PilotText { objectName: "reading_" + row.label; text: row.value }
    }
}
