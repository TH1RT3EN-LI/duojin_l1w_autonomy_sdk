pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Drawer {
    id: root

    property int currentIndex: 0
    property real panelWidth: 224
    signal pageRequested(int index)

    edge: Qt.LeftEdge
    dragMargin: 0
    interactive: false
    modal: true
    dim: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    Overlay.onPressed: root.close()

    enter: Transition {
        NumberAnimation {
            duration: 140
            easing.type: Easing.OutCubic
        }
    }

    exit: Transition {
        NumberAnimation {
            duration: 110
            easing.type: Easing.InCubic
        }
    }

    background: Rectangle {
        color: RemoteTheme.surface
        border.color: RemoteTheme.outline
        border.width: 1
    }

    contentItem: Item {

        ColumnLayout {
            anchors.fill: parent
            spacing: 4

            Item { Layout.fillHeight: true }

            Repeater {
                model: [
                    {
                        "label": qsTr("遥控"),
                        "pageIndex": 0,
                        "icon": "assets/navigation/nav-remote.svg",
                        "activeIcon": "assets/navigation/nav-remote-active.svg"
                    },
                    {
                        "label": qsTr("建图"),
                        "pageIndex": 1,
                        "icon": "assets/navigation/nav-map.svg",
                        "activeIcon": "assets/navigation/nav-map-active.svg"
                    },
                    {
                        "label": qsTr("About"),
                        "pageIndex": 3,
                        "icon": "assets/navigation/nav-settings.svg",
                        "activeIcon": "assets/navigation/nav-settings-active.svg"
                    }
                ]

                Button {
                    id: pageButton

                    required property int index
                    required property var modelData
                    readonly property bool selected: Number(modelData.pageIndex) === root.currentIndex
                    Layout.fillWidth: true
                    Layout.leftMargin: 10
                    Layout.rightMargin: 10
                    Layout.preferredHeight: 68
                    padding: 0
                    focusPolicy: Qt.NoFocus
                    text: String(modelData.label)
                    Accessible.name: text
                    onClicked: {
                        root.pageRequested(Number(modelData.pageIndex))
                        root.close()
                    }

                    contentItem: Item {
                        Row {
                            anchors.centerIn: parent
                            spacing: 16

                            Image {
                                width: 30
                                height: 30
                                source: pageButton.selected
                                        ? String(pageButton.modelData.activeIcon)
                                        : String(pageButton.modelData.icon)
                                sourceSize: Qt.size(30, 30)
                                fillMode: Image.PreserveAspectFit
                                visible: status !== Image.Error
                                Accessible.ignored: true
                            }

                            Text {
                                height: 30
                                text: pageButton.text
                                color: pageButton.selected
                                       ? RemoteTheme.primary : RemoteTheme.textPrimary
                                verticalAlignment: Text.AlignVCenter
                                font.pixelSize: 17
                                font.weight: pageButton.selected ? Font.Bold : Font.Medium
                            }
                        }
                    }

                    background: Rectangle {
                        radius: 14
                        color: pageButton.selected
                               ? RemoteTheme.primarySoft : pageButton.down
                                 ? RemoteTheme.surfaceRaised : "transparent"
                    }
                }
            }

            Item { Layout.fillHeight: true }
        }
    }
}
