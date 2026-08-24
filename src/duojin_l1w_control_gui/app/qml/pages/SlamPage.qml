import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "../components"

FocusScope {
    id: root

    required property var theme
    property string layerProfile: "auto"
    property bool customShowCurrent: true
    property bool customShowAccumulated: true
    property bool customShowAligned: false
    property bool customShowGlobal: false
    property bool customShowPath: true

    readonly property string effectiveLayerProfile: layerProfile === "auto"
                                                    ? slam.localizationDataActive
                                                      ? "localization" : "mapping"
                                                    : layerProfile
    readonly property bool showCurrentLayer: effectiveLayerProfile === "custom"
                                              ? customShowCurrent
                                              : effectiveLayerProfile === "mapping"
    readonly property bool showAccumulatedLayer: effectiveLayerProfile === "custom"
                                                  ? customShowAccumulated
                                                  : effectiveLayerProfile === "mapping"
    readonly property bool showAlignedLayer: effectiveLayerProfile === "custom"
                                              ? customShowAligned
                                              : effectiveLayerProfile === "localization"
    readonly property bool showGlobalLayer: effectiveLayerProfile === "custom"
                                             ? customShowGlobal
                                             : effectiveLayerProfile === "localization"
    readonly property bool showPathLayer: effectiveLayerProfile === "custom"
                                           ? customShowPath
                                           : effectiveLayerProfile === "mapping"

    function openLayerPopup() {
        if (effectiveLayerProfile !== "custom") {
            customShowCurrent = showCurrentLayer
            customShowAccumulated = showAccumulatedLayer
            customShowAligned = showAlignedLayer
            customShowGlobal = showGlobalLayer
            customShowPath = showPathLayer
        }
        layerPopup.open()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: theme.spacingS

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 52
            radius: theme.radiusCard
            color: theme.toolbar
            border.color: theme.border
            border.width: 1

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: theme.spacingL
                anchors.rightMargin: theme.spacingL
                spacing: theme.spacingL

                StatusMetric {
                    label: qsTr("数据链路")
                    value: !slam.rosReady ? qsTr("ROS 不可用")
                                          : slam.dataConnected ? qsTr("实时") : qsTr("等待")
                    healthy: slam.dataConnected
                    warning: slam.rosReady && !slam.dataConnected
                }

                StatusMetric {
                    label: qsTr("当前模式")
                    value: slam.localizationDataActive ? qsTr("定位")
                                                       : slam.slamDataActive ? qsTr("建图")
                                                                             : qsTr("待机")
                    healthy: slam.slamDataActive || slam.localizationDataActive
                }

                Rectangle {
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: 28
                    color: theme.borderStrong
                }

                ValueMetric {
                    label: qsTr("点云")
                    value: slam.cloudRate <= 0 ? qsTr("—")
                                               : slam.cloudAgeMs < 0
                                                 ? qsTr("%1 Hz").arg(slam.cloudRate.toFixed(1))
                                                 : qsTr("%1 Hz · %2 ms")
                                                   .arg(slam.cloudRate.toFixed(1))
                                                   .arg(slam.cloudAgeMs)
                    warning: slam.cloudAgeMs > 1000
                }

                ValueMetric {
                    label: qsTr("地图")
                    value: qsTr("%1 点").arg(slam.accumulatedPoints)
                    warning: slam.mapSaturated
                }

                Item { Layout.fillWidth: true }

                Text {
                    visible: slam.mapSaturated
                    text: qsTr("地图预览已达点数上限")
                    color: theme.orange
                    font.family: theme.fontFamily
                    font.pixelSize: theme.typeCaption
                    font.weight: Font.DemiBold
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: theme.spacingS

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 480
                spacing: theme.spacingS

                Rectangle {
                    id: mapToolbar

                    Layout.fillWidth: true
                    Layout.preferredHeight: 48
                    radius: theme.radiusCard
                    color: theme.card
                    border.color: theme.border
                    border.width: 1

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: theme.spacingM
                        anchors.rightMargin: theme.spacingM
                        spacing: theme.spacingM

                        Text {
                            text: qsTr("点云视图")
                            color: theme.text
                            font.family: theme.fontFamily
                            font.pixelSize: theme.typeLabel
                            font.weight: Font.DemiBold
                        }

                        ProfileButton {
                            text: qsTr("自动")
                            checked: root.layerProfile === "auto"
                            onClicked: root.layerProfile = "auto"
                        }

                        ProfileButton {
                            text: qsTr("建图")
                            checked: root.layerProfile === "mapping"
                            onClicked: root.layerProfile = "mapping"
                        }

                        ProfileButton {
                            text: qsTr("定位")
                            checked: root.layerProfile === "localization"
                            onClicked: root.layerProfile = "localization"
                        }

                        ProfileButton {
                            text: qsTr("自定义")
                            checked: root.layerProfile === "custom"
                            onClicked: root.openLayerPopup()
                        }

                        Item { Layout.fillWidth: true }

                        Text {
                            text: qsTr("点大小")
                            color: theme.secondaryText
                            font.family: theme.fontFamily
                            font.pixelSize: theme.typeCaption
                        }

                        Slider {
                            id: pointSizeSlider

                            Layout.preferredWidth: 92
                            from: 1
                            to: 5
                            stepSize: 0.5
                            value: 2
                            focusPolicy: Qt.StrongFocus
                            Accessible.name: qsTr("点云点大小")
                        }
                    }
                }

                SlamMapView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    theme: root.theme
                    layerProfile: root.effectiveLayerProfile
                    showCurrentScan: root.showCurrentLayer
                    showAccumulatedMap: root.showAccumulatedLayer
                    showAlignedScan: root.showAlignedLayer
                    showGlobalMap: root.showGlobalLayer
                    showPath: root.showPathLayer
                    pointSize: pointSizeSlider.value
                }

                Popup {
                    id: layerPopup

                    parent: mapToolbar
                    x: Math.max(0, mapToolbar.width - width)
                    y: mapToolbar.height + 4
                    width: 248
                    padding: 10
                    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

                    background: Rectangle {
                        radius: theme.radiusControl
                        color: theme.card
                        border.color: theme.borderStrong
                        border.width: 1
                    }

                    contentItem: ColumnLayout {
                        spacing: 3

                        Text {
                            Layout.fillWidth: true
                            text: qsTr("自定义图层")
                            color: theme.text
                            font.family: theme.fontFamily
                            font.pixelSize: theme.typeLabel
                            font.weight: Font.DemiBold
                        }

                        Text {
                            Layout.fillWidth: true
                            text: qsTr("用于配准排障；日常建议使用自动模式")
                            color: theme.secondaryText
                            wrapMode: Text.WordWrap
                            font.family: theme.fontFamily
                            font.pixelSize: theme.typeCaption
                        }

                        LayerCheckBox {
                            text: qsTr("实时扫描")
                            checked: root.customShowCurrent
                            accentColor: theme.mapLive
                            onToggled: {
                                root.customShowCurrent = checked
                                root.layerProfile = "custom"
                            }
                        }

                        LayerCheckBox {
                            text: qsTr("累计地图")
                            checked: root.customShowAccumulated
                            accentColor: theme.mapBase
                            onToggled: {
                                root.customShowAccumulated = checked
                                root.layerProfile = "custom"
                            }
                        }

                        LayerCheckBox {
                            text: qsTr("配准点云")
                            checked: root.customShowAligned
                            accentColor: theme.mapAligned
                            onToggled: {
                                root.customShowAligned = checked
                                root.layerProfile = "custom"
                            }
                        }

                        LayerCheckBox {
                            text: qsTr("参考地图")
                            checked: root.customShowGlobal
                            accentColor: theme.mapReference
                            onToggled: {
                                root.customShowGlobal = checked
                                root.layerProfile = "custom"
                            }
                        }

                        LayerCheckBox {
                            text: qsTr("运动轨迹")
                            checked: root.customShowPath
                            accentColor: theme.mapPath
                            onToggled: {
                                root.customShowPath = checked
                                root.layerProfile = "custom"
                            }
                        }
                    }
                }
            }

            LiteCommandPanel {
                Layout.preferredWidth: root.width < 1450 ? 338 : 372
                Layout.minimumWidth: 320
                Layout.maximumWidth: 390
                Layout.fillHeight: true
                theme: root.theme
            }
        }
    }

    component StatusMetric: RowLayout {
        id: statusMetric

        required property string label
        required property string value
        property bool healthy: false
        property bool warning: false

        spacing: 6

        Rectangle {
            Layout.preferredWidth: 8
            Layout.preferredHeight: 8
            radius: 4
            color: statusMetric.healthy ? theme.green
                                        : statusMetric.warning ? theme.orange : theme.tertiaryText
        }

        ColumnLayout {
            spacing: 0

            Text {
                text: statusMetric.label
                color: theme.secondaryText
                font.family: theme.fontFamily
                font.pixelSize: theme.typeCaption
            }

            Text {
                text: statusMetric.value
                color: theme.text
                font.family: theme.fontFamily
                font.pixelSize: theme.typeCaption
                font.weight: Font.DemiBold
            }
        }
    }

    component ValueMetric: ColumnLayout {
        id: valueMetric

        required property string label
        required property string value
        property bool warning: false

        Layout.minimumWidth: 68
        spacing: 0

        Text {
            text: valueMetric.label
            color: theme.secondaryText
            font.family: theme.fontFamily
            font.pixelSize: theme.typeCaption
        }

        Text {
            text: valueMetric.value
            color: valueMetric.warning ? theme.orange : theme.text
            font.family: theme.fontFamily
            font.pixelSize: theme.typeCaption
            font.weight: Font.DemiBold
        }
    }

    component ProfileButton: Button {
        id: profileButton

        checkable: true
        implicitHeight: 30
        implicitWidth: contentLabel.implicitWidth + 20
        focusPolicy: Qt.StrongFocus
        hoverEnabled: true

        contentItem: Text {
            id: contentLabel

            text: profileButton.text
            color: profileButton.checked ? "white" : theme.text
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            font.family: theme.fontFamily
            font.pixelSize: theme.typeCaption
            font.weight: Font.Medium
        }

        background: Rectangle {
            radius: theme.radiusControl
            color: profileButton.checked ? theme.accent
                                          : profileButton.down ? theme.controlPressed
                                                               : profileButton.hovered
                                                                 ? theme.controlHover
                                                                 : theme.secondaryAction
            border.color: profileButton.activeFocus ? theme.accent : theme.border
            border.width: profileButton.activeFocus ? 2 : 1
        }
    }

    component LayerCheckBox: CheckBox {
        id: layerCheckBox

        required property color accentColor

        focusPolicy: Qt.StrongFocus
        spacing: 6
        indicator: Rectangle {
            implicitWidth: 15
            implicitHeight: 15
            x: layerCheckBox.leftPadding
            y: (layerCheckBox.height - height) / 2
            radius: 4
            color: layerCheckBox.checked ? layerCheckBox.accentColor : "transparent"
            border.color: layerCheckBox.activeFocus ? theme.accent
                                                    : layerCheckBox.checked
                                                      ? layerCheckBox.accentColor : theme.borderStrong
            border.width: layerCheckBox.activeFocus ? 2 : 1

            Text {
                anchors.centerIn: parent
                visible: layerCheckBox.checked
                text: "✓"
                color: 0.299 * layerCheckBox.accentColor.r
                       + 0.587 * layerCheckBox.accentColor.g
                       + 0.114 * layerCheckBox.accentColor.b > 0.62
                       ? "#202124" : "white"
                font.pixelSize: 10
                font.weight: Font.Bold
            }
        }
        contentItem: Text {
            leftPadding: layerCheckBox.indicator.width + layerCheckBox.spacing
            text: layerCheckBox.text
            color: theme.text
            verticalAlignment: Text.AlignVCenter
            font.family: theme.fontFamily
            font.pixelSize: theme.typeCaption
        }
    }
}
