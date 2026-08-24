import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Rectangle {
    id: root

    required property var remote
    required property var platform

    radius: RemoteTheme.radiusM
    color: RemoteTheme.surface
    border.color: RemoteTheme.outline

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width - 40, 1040)
        spacing: 24

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 286
            spacing: 42

            Item { Layout.fillWidth: true }

            Image {
                Layout.preferredWidth: 260
                Layout.preferredHeight: 260
                Layout.alignment: Qt.AlignVCenter
                source: "assets/branding/app-logo.png"
                sourceSize: Qt.size(520, 520)
                fillMode: Image.PreserveAspectFit
                visible: status !== Image.Error
                Accessible.name: qsTr("PawPilot logo")
            }

            ColumnLayout {
                Layout.preferredWidth: 560
                Layout.alignment: Qt.AlignVCenter
                spacing: 14

                Text {
                    text: qsTr("PawPilot")
                    horizontalAlignment: Text.AlignHCenter
                    Layout.fillWidth: true
                    color: RemoteTheme.textPrimary
                    font.pixelSize: 48
                    font.weight: Font.Bold
                }

                Text {
                    text: qsTr("Version %1").arg(Qt.application.version)
                    horizontalAlignment: Text.AlignHCenter
                    Layout.fillWidth: true
                    color: RemoteTheme.textMuted
                    font.pixelSize: 25
                    font.weight: Font.Medium
                }

                Text {
                    text: qsTr("Author TH1RT3EN (litianshun.cn@gmail.com)")
                    horizontalAlignment: Text.AlignHCenter
                    Layout.fillWidth: true
                    color: RemoteTheme.textMuted
                    font.pixelSize: 23
                    font.weight: Font.Medium
                }
            }

            Item { Layout.fillWidth: true }
        }

        Item { Layout.preferredHeight: 1 }
    }
}
