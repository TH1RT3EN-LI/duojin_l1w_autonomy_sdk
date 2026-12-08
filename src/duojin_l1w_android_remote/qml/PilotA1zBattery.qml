pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import DuoJin.L1W.Remote

RowLayout {
    id: root
    required property var remote
    readonly property var sample: remote.batteryBox || ({})
    readonly property bool available: remote.connected && remote.telemetryAgeMs >= 0 && remote.telemetryAgeMs <= 2000
                                      && sample.valid === true && typeof sample.voltage_v === "number" && isFinite(sample.voltage_v)
    readonly property bool d7Known: available && typeof sample.d7_high === "boolean"
    readonly property color displayColor: !available ? RemoteTheme.textTertiary
        : sample.voltage_v >= 25.5 ? RemoteTheme.success
        : sample.voltage_v >= 24.0 ? blend(RemoteTheme.warning, RemoteTheme.success, (sample.voltage_v - 24.0) / 1.5)
        : sample.voltage_v >= 23.0 ? blend(RemoteTheme.danger, RemoteTheme.warning, sample.voltage_v - 23.0)
        : RemoteTheme.danger
    function blend(a, b, t) {
        return Qt.rgba(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t,
                       a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t);
    }
    spacing: 3
    Accessible.role: Accessible.StaticText
    Accessible.name: (available ? qsTr("电池盒电压 %1 伏").arg(sample.voltage_v.toFixed(1)) : qsTr("电池盒数据不可用"))
                     + (d7Known ? (sample.d7_high ? qsTr("，供电开关已开启") : qsTr("，供电开关已关闭")) : qsTr("，供电开关状态未知"))
    Canvas {
        id: silhouette
        readonly property url imageUrl: Qt.resolvedUrl("assets/pilot/a1z-reference-silhouette.png")
        objectName: "batteryBoxHeaderIcon"
        Accessible.ignored: true
        Layout.preferredWidth: 48
        Layout.preferredHeight: 40
        Component.onCompleted: loadImage(imageUrl)
        onImageLoaded: requestPaint()
        onPaint: {
            const ctx = getContext("2d");
            ctx.reset();
            ctx.clearRect(0, 0, width, height);
            if (!isImageLoaded(imageUrl)) return;
            const imageHeight = width * 891 / 1765;
            ctx.drawImage(imageUrl, 0, (height - imageHeight) / 2, width, imageHeight);
            ctx.globalCompositeOperation = "source-in";
            ctx.fillStyle = root.displayColor;
            ctx.fillRect(0, 0, width, height);
        }
        Connections {
            target: root
            function onDisplayColorChanged() { silhouette.requestPaint() }
        }
        Rectangle {
            objectName: "batteryBoxPowerIndicator"
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            width: 7
            height: 7
            radius: 4
            color: root.d7Known && root.sample.d7_high ? RemoteTheme.success : RemoteTheme.textTertiary
        }
    }
    PilotText {
        objectName: "batteryBoxHeaderValue"
        Accessible.ignored: true
        Layout.minimumWidth: 72
        Layout.preferredWidth: 72
        color: root.displayColor
        font.weight: Font.Medium
        text: root.available ? qsTr("%1 V").arg(root.sample.voltage_v.toFixed(1)) : "—"
        elide: Text.ElideNone
    }
}
