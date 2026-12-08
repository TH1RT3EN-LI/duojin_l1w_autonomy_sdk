pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DuoJin.L1W.Remote

Rectangle {
    id: root
    required property var handover
    objectName: "armCollisionStatus"
    width: 226
    height: 56
    radius: RemoteTheme.radiusS
    color: collisionState === "disabled" ? RemoteTheme.surfaceRaised
           : collisionState === "clear" ? (PilotPreferences.nightMode ? "#233B2E" : "#D7E9DB")
           : collisionState === "overlap" ? (PilotPreferences.nightMode ? "#472A28" : "#F0D9D5")
           : RemoteTheme.overlay

    readonly property string collisionState: {
        if (handover.armActionsStale || handover.armActions.connected !== true)
            return "unknown";
        const checks = handover.armActions.motion_checks;
        if (checks && checks.enabled === false) return "disabled";
        if (handover.armActions.feedback_fresh !== true || !checks || checks.enabled !== true)
            return "unknown";
        if (!checks || checks.observer_running !== true || !checks.coverage || !checks.results)
            return "unknown";
        const coverage = checks.coverage;
        const current = checks.results.current;
        if (!coverage.link_boxes || typeof coverage.link_boxes.length !== "number"
                || !coverage.forbidden_boxes || typeof coverage.forbidden_boxes.length !== "number"
                || !current || !current.unknown || typeof current.unknown.length !== "number"
                || !current.issues || typeof current.issues.length !== "number")
            return "unknown";
        const links = Array.from(coverage.link_boxes);
        const zones = Array.from(coverage.forbidden_boxes);
        const issues = Array.from(current.issues);
        if (![1, 2, 3, 4, 5, 6].every(i => links.some(name =>
                    typeof name === "string" && name.indexOf("arm_link" + i + "_") === 0))
                || !zones.includes("body_upper") || !zones.includes("body_base")
                || current.source !== "joint_feedback"
                || (current.state !== "clear" && current.state !== "violation")
                || current.unknown.length !== 0 || typeof current.age_s !== "number"
                || !isFinite(current.age_s) || current.age_s < 0
                || typeof checks.sample_hz !== "number" || !isFinite(checks.sample_hz)
                || checks.sample_hz <= 0 || current.age_s > 2 / checks.sample_hz)
            return "unknown";
        for (const issue of issues) {
            if (!issue || typeof issue.code !== "string")
                return "unknown";
            if (issue.code === "box_overlap"
                    && links.includes(issue.link) && zones.includes(issue.zone))
                return "overlap";
        }
        return "clear";
    }
    readonly property var checks: !handover.armActionsStale ? handover.armActions.motion_checks : undefined
    readonly property color statusColor: collisionState === "overlap" ? RemoteTheme.danger
                                         : collisionState === "clear" ? RemoteTheme.success
                                         : collisionState === "disabled" ? RemoteTheme.textMuted : RemoteTheme.warning
    Accessible.role: Accessible.Button
    Accessible.name: label.text
    Accessible.description: qsTr("点击切换预警，仅检查机械臂与狗身模型的重叠，不包括机械臂自身连杆间碰撞")
    Accessible.onPressAction: toggle()
    function toggle() {
        if (handover.collisionCanToggle && checks && typeof checks.enabled === "boolean")
            handover.setCollisionEnabled(!checks.enabled)
    }
    MouseArea {
        anchors.fill: parent
        enabled: root.handover.collisionCanToggle
        onClicked: root.toggle()
    }

    Rectangle {
        anchors.top: parent.bottom
        anchors.topMargin: 6
        anchors.right: parent.right
        width: parent.width
        height: failureText.implicitHeight + 16
        radius: RemoteTheme.radiusS
        color: RemoteTheme.overlay
        visible: !root.handover.collisionPending && root.handover.collisionMessage.indexOf(qsTr("切换未确认")) === 0
        PilotText { id: failureText; anchors.fill: parent; anchors.margins: 8; wrapMode: Text.Wrap; color: RemoteTheme.warning; font.pixelSize: 15; text: root.handover.collisionMessage }
    }
    RowLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 9
        Rectangle {
            Layout.preferredWidth: 30
            Layout.preferredHeight: 30
            radius: 15
            color: root.statusColor
            PilotText {
                anchors.centerIn: parent
                font.bold: true
                font.pixelSize: 20
                color: RemoteTheme.primaryText
                text: root.collisionState === "overlap" ? "!" : root.collisionState === "clear" ? "✓" : root.collisionState === "disabled" ? "−" : "?"
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            PilotText {
                id: label
                objectName: "armCollisionLabel"
                Layout.fillWidth: true
                color: root.statusColor
                font.pixelSize: 16
                text: root.handover.collisionPending ? qsTr("自碰撞预警：切换中")
                      : root.collisionState === "overlap" ? qsTr("自碰撞预警：有重叠")
                      : root.collisionState === "clear" ? qsTr("自碰撞预警：未重叠")
                      : root.collisionState === "disabled" ? qsTr("自碰撞预警：已关闭")
                      : root.checks && root.checks.enabled === true ? qsTr("自碰撞预警：等待数据") : qsTr("自碰撞预警：未知")
            }
        }
    }
}
