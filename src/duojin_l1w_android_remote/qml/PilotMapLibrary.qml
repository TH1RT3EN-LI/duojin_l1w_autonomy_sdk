pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import DuoJin.L1W.Remote

ColumnLayout {
    id: root

    property bool deleting: false
    property bool editing: false
    readonly property bool hasSelection: String(library.selected.id || "").length > 0
    required property var library
    required property var session

    spacing: 16

    RowLayout {
        Layout.fillWidth: true

        PilotText {
            Layout.fillWidth: true
            font.pixelSize: 32
            font.weight: Font.DemiBold
            text: qsTr("地图库")
        }
        PilotButton {
            objectName: "libraryNewMap"
            primary: true
            text: qsTr("＋ 新建地图")

            onClicked: root.session.enter("mapping")
        }
    }
    PilotText {
        color: RemoteTheme.textMuted
        font.pixelSize: 16
        text: qsTr("建图和导航暂未开启")
        visible: !root.session.remote.connected
    }
    RowLayout {
        Layout.fillHeight: true
        Layout.fillWidth: true
        spacing: 24

        ListView {
            Layout.fillHeight: true
            Layout.preferredWidth: 280
            clip: true
            model: root.library.entries
            spacing: 8

            ScrollBar.vertical: ScrollBar {
            }
            delegate: PilotButton {
                required property var modelData

                height: 100
                selected: root.library.selected.id === modelData.id
                text: modelData.name + "\n" + modelData.date
                width: ListView.view.width

                onClicked: {
                    root.editing = false;
                    root.deleting = false;
                    root.library.select(modelData.id);
                }
            }
        }
        ColumnLayout {
            Layout.fillHeight: true
            Layout.fillWidth: true

            ThemedMapViewport {
                objectName: "libraryMap"
                Layout.fillHeight: true
                Layout.fillWidth: true
                mapPoints: root.library.selected.points || []
                pointStride: root.library.selected.stride || 2
                viewPitch: 55
                viewYaw: -35
                visible: root.hasSelection
            }
            PilotText {
                Layout.fillHeight: true
                Layout.fillWidth: true
                color: RemoteTheme.textMuted
                elide: Text.ElideNone
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("暂无地图")
                visible: !root.hasSelection
                wrapMode: Text.Wrap
            }
            PilotText {
                Layout.fillWidth: true
                font.pixelSize: 24
                text: root.library.selected.name || ""
                visible: root.hasSelection
            }
            PilotText {
                Layout.fillWidth: true
                color: RemoteTheme.textMuted
                font.pixelSize: 16
                text: root.library.selected.path || ""
                visible: root.hasSelection
            }
            PilotText {
                Layout.fillWidth: true
                color: RemoteTheme.textMuted
                font.pixelSize: 16
                text: qsTr("本机记录仅供查看，进入导航不会切换机器人地图")
                visible: root.hasSelection
                wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.fillWidth: true
                visible: root.hasSelection && !root.editing && !root.deleting

                PilotButton {
                    text: qsTr("重命名")

                    onClicked: {
                        nameField.text = root.library.selected.name;
                        root.editing = true;
                    }
                }
                PilotButton {
                    text: qsTr("移除记录")

                    onClicked: root.deleting = true
                }
                Item {
                    Layout.fillWidth: true
                }
                PilotButton {
                    objectName: "libraryOpenNavigation"
                    primary: true
                    text: qsTr("进入导航")

                    onClicked: root.session.enter("navigation")
                }
            }
            RowLayout {
                Layout.fillWidth: true
                visible: root.editing

                PilotField {
                    id: nameField

                    Layout.fillWidth: true
                    maximumLength: 80
                }
                PilotButton {
                    primary: true
                    text: qsTr("保存")

                    onClicked: {
                        if (root.library.rename(root.library.selected.id, nameField.text))
                            root.editing = false;
                    }
                }
                PilotButton {
                    text: qsTr("取消")

                    onClicked: root.editing = false
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                visible: root.deleting

                PilotText {
                    font.pixelSize: 16
                    text: qsTr("移除此记录？")
                }
                RowLayout {
                    PilotButton {
                        danger: true
                        text: qsTr("移除记录")

                        onClicked: {
                            root.library.remove(root.library.selected.id);
                            root.deleting = false;
                        }
                    }
                    PilotButton {
                        text: qsTr("取消")

                        onClicked: root.deleting = false
                    }
                }
            }
            PilotText {
                Layout.fillWidth: true
                color: RemoteTheme.warning
                font.pixelSize: 16
                text: root.library.error
                visible: root.library.error.length > 0
                wrapMode: Text.Wrap
            }
        }
    }
}
