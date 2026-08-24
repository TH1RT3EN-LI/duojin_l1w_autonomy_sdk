import QtQuick

Rectangle {
    id: root

    required property var theme
    property bool connected: false
    property int ageMs: -1

    readonly property bool fresh: connected && ageMs >= 0 && ageMs <= 250
    readonly property bool delayed: connected && ageMs > 250 && ageMs <= 500
    readonly property string statusText: !connected ? qsTr("遥测 —")
                                        : ageMs < 0 ? qsTr("遥测等待中")
                                        : fresh ? qsTr("遥测 %1 ms").arg(ageMs)
                                        : delayed ? qsTr("遥测延迟 %1 ms").arg(ageMs)
                                                  : qsTr("遥测超时")

    implicitWidth: Math.ceil(Math.max(disconnectedMetrics.advanceWidth,
                                      waitingMetrics.advanceWidth,
                                      freshMetrics.advanceWidth,
                                      delayedMetrics.advanceWidth,
                                      timeoutMetrics.advanceWidth)) + 28
    implicitHeight: 28
    radius: implicitHeight / 2
    color: "transparent"
    border.width: 0

    Accessible.name: statusText

    TextMetrics {
        id: disconnectedMetrics

        font: label.font
        text: qsTr("遥测 —")
    }

    TextMetrics {
        id: waitingMetrics

        font: label.font
        text: qsTr("遥测等待中")
    }

    TextMetrics {
        id: freshMetrics

        font: label.font
        text: qsTr("遥测 %1 ms").arg(888)
    }

    TextMetrics {
        id: delayedMetrics

        font: label.font
        text: qsTr("遥测延迟 %1 ms").arg(888)
    }

    TextMetrics {
        id: timeoutMetrics

        font: label.font
        text: qsTr("遥测超时")
    }

    Rectangle {
        id: dot

        anchors.left: parent.left
        anchors.leftMargin: 6
        anchors.verticalCenter: parent.verticalCenter
        width: 7
        height: 7
        radius: width / 2
        color: root.fresh ? root.theme.green
                          : root.delayed ? root.theme.orange
                                         : root.connected ? root.theme.red
                                                          : root.theme.tertiaryText
    }

    Text {
        id: label

        anchors.left: dot.right
        anchors.leftMargin: 7
        anchors.verticalCenter: parent.verticalCenter
        text: root.statusText
        color: root.theme.text
        font.family: root.theme.fontFamily
        font.pixelSize: root.theme.typeCaption
        font.weight: Font.Medium
    }
}
