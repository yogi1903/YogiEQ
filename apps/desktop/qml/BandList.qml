import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: panel
    required property var host
    readonly property var s: host.s
    readonly property var bands: s.bands || []
    readonly property var sorted: {
        var items = [];
        for (var i = 0; i < bands.length; i++)
            items.push({
                idx: i,
                band: bands[i]
            });
        return items.sort(function (a, b) {
            return (s.sortDescending ? -1 : 1) * (a.band.frequency - b.band.frequency) || a.idx - b.idx;
        });
    }
    color: StudioTheme.surface
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 14
        spacing: 8
        RowLayout {
            Layout.fillWidth: true
            Text {
                text: "Bands"
                color: StudioTheme.text
                font.pixelSize: 20
                font.weight: Font.DemiBold
            }
            Text {
                text: panel.bands.length
                color: StudioTheme.muted
                font.pixelSize: 13
            }
            Item {
                Layout.fillWidth: true
            }
            Tool {
                glyph: "sort"
                quiet: true
                hint: panel.s.sortDescending ? "Sort low to high" : "Sort high to low"
                onClicked: panel.host.setValue('sortDescending', !panel.s.sortDescending)
            }
            Tool {
                glyph: "menu"
                quiet: true
                hint: "Band and preset actions"
                onClicked: bandActions.popup()
                Menu {
                    id: bandActions
                    MenuItem {
                        text: "Import preset…"
                        enabled: !panel.s.locked
                        onTriggered: panel.host.showFile("importPreset")
                    }
                    MenuItem {
                        text: "Export preset…"
                        onTriggered: panel.host.showFile("exportPreset")
                    }
                    MenuSeparator {}
                    MenuItem {
                        text: "Reset EQ and tilt"
                        enabled: !panel.s.locked
                        onTriggered: panel.host.confirmReset()
                    }
                }
            }
        }
        Tool {
            Layout.fillWidth: true
            text: "Add band"
            glyph: "plus"
            active: true
            enabled: !panel.s.locked
            onClicked: {
                panel.host.act('addBand', {
                    frequency: 1000,
                    gain: 0
                });
                panel.host.showBandEditor();
            }
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 5
            model: panel.sorted
            reuseItems: true
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: row
                required property var modelData
                readonly property int bandIndex: modelData.idx
                readonly property var band: modelData.band
                readonly property bool selected: panel.s.selected === bandIndex
                width: list.width
                height: 57
                radius: 5
                color: selected ? "#2b3137" : rowHover.hovered ? "#21272d" : "#1b2026"
                border.color: selected ? "#515962" : "#262d33"
                Rectangle {
                    width: 3
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.margins: 1
                    radius: 2
                    color: StudioTheme.bandColor(row.bandIndex)
                }
                HoverHandler {
                    id: rowHover
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        panel.host.setValue('selected', row.bandIndex);
                        panel.host.showBandEditor();
                    }
                }
                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 7
                    anchors.leftMargin: 9
                    spacing: 5
                    Tool {
                        glyph: "power"
                        quiet: true
                        active: row.band.enabled !== false
                        accent: StudioTheme.bandColor(row.bandIndex)
                        hint: "Enable band " + (row.bandIndex + 1)
                        enabled: !panel.s.locked
                        implicitWidth: 23
                        implicitHeight: 24
                        onClicked: panel.host.act('band', {
                            index: row.bandIndex,
                            enabled: row.band.enabled === false
                        })
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3
                        RowLayout {
                            spacing: 5
                            Text {
                                text: String(row.bandIndex + 1).padStart(2, '0')
                                color: StudioTheme.bandColor(row.bandIndex)
                                font.pixelSize: 10
                                font.weight: Font.DemiBold
                            }
                            Text {
                                text: StudioTheme.hz(row.band.frequency)
                                color: StudioTheme.text
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            text: String(row.band.type || 'Peak').replace(/([a-z])([A-Z])/g, '$1 $2') + "  ·  " + StudioTheme.db(row.band.gain) + " dB  ·  Q " + Number(row.band.q).toFixed(2)
                            font.pixelSize: 10
                            color: StudioTheme.secondary
                        }
                    }
                    Tool {
                        id: badge
                        quiet: true
                        text: row.band.channel === 'Left' ? 'L' : row.band.channel === 'Right' ? 'R' : 'LR'
                        hint: "Swap channel · right-click to link"
                        enabled: !panel.s.locked
                        pad: 3
                        implicitWidth: 24
                        onClicked: panel.host.act('swapBand', row.bandIndex)
                        TapHandler {
                            acceptedButtons: Qt.RightButton
                            onTapped: panel.host.act('linkBand', row.bandIndex)
                        }
                    }
                    Tool {
                        glyph: 'trash'
                        quiet: true
                        hint: "Delete band"
                        enabled: !panel.s.locked
                        implicitWidth: 22
                        implicitHeight: 24
                        onClicked: panel.host.act('deleteBand', row.bandIndex)
                    }
                }
            }
            ColumnLayout {
                visible: panel.bands.length === 0
                anchors.top: parent.top
                anchors.topMargin: 24
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 5
                Text {
                    text: "No bands"
                    color: StudioTheme.secondary
                    font.pixelSize: 14
                    font.weight: Font.Medium
                }
                Text {
                    Layout.fillWidth: true
                    text: "Add a band here or double-click the graph."
                    color: StudioTheme.muted
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: StudioTheme.line
        }
        RowLayout {
            Layout.fillWidth: true
            Tool {
                glyph: "undo"
                quiet: true
                hint: "Undo"
                enabled: !panel.s.locked && panel.s.canUndo !== false
                onClicked: panel.host.act('undo')
            }
            Tool {
                glyph: "redo"
                quiet: true
                hint: "Redo"
                enabled: !panel.s.locked && panel.s.canRedo !== false
                onClicked: panel.host.act('redo')
            }
            Item {
                Layout.fillWidth: true
            }
            Tool {
                glyph: "trash"
                quiet: true
                hint: "Reset EQ and tilt"
                enabled: !panel.s.locked
                onClicked: panel.host.confirmReset()
            }
        }
    }
}
