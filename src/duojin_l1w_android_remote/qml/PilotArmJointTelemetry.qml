pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DuoJin.L1W.Remote

Rectangle {
    id: root
    required property var handover
    objectName: "armJointTelemetry"
    height: 136
    radius: RemoteTheme.radiusS
    color: RemoteTheme.overlay
    property int refreshTick: 0
    readonly property var sample: !handover.armActionsStale && handover.armActions.connected === true
                                  ? (handover.armActions.joint_telemetry ?? ({})) : ({})
    readonly property real elapsedMs: typeof handover.armActionsAgeMs === "number" ? handover.armActionsAgeMs : -1
    readonly property string worstAgeText: {
        const t = refreshTick;
        if (elapsedMs < 0 || !sample.age_s || !sample.fresh || sample.age_s.length !== 6 || sample.fresh.length !== 6)
            return qsTr("未知");
        let worst = 0;
        for (let i = 0; i < 6; ++i) {
            if (!jointFresh(i)) return qsTr("过期");
            worst = Math.max(worst, sample.age_s[i] + elapsedMs / 1000);
        }
        return qsTr("%1 s").arg(worst.toFixed(1));
    }
    readonly property string loopText: {
        const t = refreshTick;
        if (elapsedMs < 0 || typeof sample.loop_hz !== "number" || !isFinite(sample.loop_hz)
                || sample.loop_hz < 0 || typeof sample.loop_age_s !== "number"
                || !isFinite(sample.loop_age_s) || sample.loop_age_s < 0
                || sample.loop_age_s + elapsedMs / 1000 > 5)
            return "—";
        return qsTr("%1 Hz").arg(sample.loop_hz.toFixed(1));
    }
    function jointFresh(i) {
        const t = refreshTick;
        return elapsedMs >= 0 && sample.fresh && sample.age_s && sample.fresh.length === 6
                && sample.age_s.length === 6 && sample.fresh[i] === true
                && typeof sample.age_s[i] === "number" && isFinite(sample.age_s[i])
                && sample.age_s[i] >= 0 && sample.age_s[i] + elapsedMs / 1000 <= 2;
    }
    function number(field, i, digits) {
        const v = sample[field];
        if (!jointFresh(i) || !v || v.length !== 6 || typeof v[i] !== "number" || !isFinite(v[i])) return "—";
        return (v[i] > 0 ? "+" : "") + v[i].toFixed(digits);
    }
    function status(i) {
        if (!jointFresh(i)) return qsTr("未知");
        const codes = sample.error_codes;
        if (!codes || codes.length !== 6 || typeof codes[i] !== "number" || !Number.isInteger(codes[i])) return qsTr("未知");
        const a = {0:qsTr("无故障"), 1:qsTr("电机过温"), 2:qsTr("过流"), 3:qsTr("过压"), 4:qsTr("欠压"),
                   5:qsTr("编码器故障"), 6:qsTr("制动电压过高"), 7:qsTr("驱动故障")};
        const b = {0:qsTr("未使能"), 1:qsTr("已使能"), 8:qsTr("过压"), 9:qsTr("欠压"), 10:qsTr("过流"),
                   11:qsTr("MOS 过温"), 12:qsTr("电机线圈过温"), 13:qsTr("通信中断"), 14:qsTr("过载"), 15:qsTr("位置超限")};
        return (i < 3 ? a[codes[i]] : b[codes[i]]) ?? qsTr("未知");
    }
    function statusColor(i) {
        const state = status(i);
        return state === qsTr("未知") ? RemoteTheme.textMuted
             : state === qsTr("无故障") || state === qsTr("已使能") ? RemoteTheme.success : RemoteTheme.danger;
    }
    Timer { interval: 250; running: root.visible; repeat: true; onTriggered: root.refreshTick++ }
    GridLayout {
        anchors.fill: parent
        anchors.margins: 10
        columns: 7
        rowSpacing: 2
        columnSpacing: 6
        Repeater {
            model: 35
            delegate: PilotText {
                required property int index
                readonly property int row: Math.floor(index / 7)
                readonly property int col: index % 7
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: col === 0 ? 90 : 70
                Layout.preferredWidth: col === 0 ? 90 : 150
                horizontalAlignment: col === 0 ? Text.AlignLeft : Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                font.pixelSize: row === 0 ? 17 : 16
                font.weight: row === 0 ? Font.DemiBold : Font.Normal
                objectName: col === 0 ? "" : row === 4 ? "armJointStatus" + col
                            : row === 1 ? "armJointPos" + col : row === 2 ? "armJointVel" + col
                            : row === 3 ? "armJointTorque" + col : ""
                color: col === 0 ? RemoteTheme.textMuted : row === 4 ? root.statusColor(col - 1) : RemoteTheme.textPrimary
                text: col === 0 ? ["", qsTr("角度 (°)"), qsTr("速度 (rad/s)"), qsTr("力矩 (N·m)"), qsTr("状态")][row]
                      : row === 0 ? "J" + col
                      : row === 1 ? root.number("pos_deg", col - 1, 1)
                      : row === 2 ? root.number("vel_rad_s", col - 1, 2)
                      : row === 3 ? root.number("torque_nm", col - 1, 2) : root.status(col - 1)
            }
        }
    }
}
