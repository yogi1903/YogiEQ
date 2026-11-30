import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: pane
    objectName: "bandList"
    required property var host
    readonly property var s: host.s
    readonly property var bands: s.bands || []
    color: StudioTheme.surface

    component RailText: Text {
        color: StudioTheme.secondary
        font.family: StudioTheme.mono
        font.pixelSize: 10
        font.weight: Font.DemiBold
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
    }
    component MiniButton: AbstractButton {
        id: mini
        property string symbol
        property string hint
        property color ink: StudioTheme.secondary
        implicitWidth: 22
        implicitHeight: 24
        hoverEnabled: true
        Accessible.name: hint
        ToolTip.text: hint
        ToolTip.visible: hovered
        ToolTip.delay: 550
        background: Rectangle {
            color: mini.hovered ? "#29313b" : "transparent"
            radius: 5
            border.color: mini.visualFocus ? StudioTheme.accent : "transparent"
        }
        contentItem: Item {
            Glyph {
                anchors.centerIn: parent
                width: 13
                height: 13
                symbol: mini.symbol
                ink: mini.ink
            }
        }
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 9
        anchors.rightMargin: 9
        anchors.bottomMargin: 8
        spacing: 4
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 27
            spacing: 7
            RailText {
                Layout.fillWidth: true
                Layout.leftMargin: 3
                text: pane.bands.length + (pane.bands.length === 1 ? " BAND" : " BANDS")
                font.pixelSize: 10
                font.weight: Font.DemiBold
                font.letterSpacing: 1.3
            }
            Tool {
                text: "Add"
                glyph: "plus"
                hint: "Add band"
                glyphSize: 13
                implicitWidth: 57
                implicitHeight: 24
                enabled: !pane.s.locked
                onClicked: {
                    pane.host.act('addBand', {
                        frequency: 1000,
                        gain: 0
                    });
                    pane.host.showBandEditor();
                }
            }
            Tool {
                glyph: "sort"
                glyphSize: 13
                implicitHeight: 24
                implicitWidth: 24
                hint: pane.s.sortDescending ? "Sort low to high" : "Sort high to low"
                onClicked: pane.host.setValue('sortDescending', !pane.s.sortDescending)
            }
            Tool {
                glyph: "import"
                glyphSize: 13
                implicitHeight: 24
                implicitWidth: 24
                hint: "Import preset"
                enabled: !pane.s.locked
                onClicked: pane.host.showFile("importPreset")
            }
            Tool {
                glyph: "export"
                glyphSize: 13
                implicitHeight: 24
                implicitWidth: 24
                hint: "Export preset"
                onClicked: pane.host.showFile("exportPreset")
            }
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 4
            model: pane.bands
            reuseItems: true
            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded
                width: 4
            }
            Text {
                visible: pane.bands.length === 0
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 2
                anchors.top: parent.top
                anchors.topMargin: 4
                color: StudioTheme.muted
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                text: "No bands yet – click the line on the graph or press + Add"
            }
            delegate: Rectangle {
                id: row
                required property var modelData
                required property int index
                readonly property int bandIndex: index
                readonly property var band: modelData
                readonly property bool selected: pane.s.selected === bandIndex
                readonly property color hue: StudioTheme.bandColor(bandIndex)
                width: list.width
                height: 30
                radius: 6
                color: selected ? Qt.tint("#0c1116", Qt.rgba(hue.r, hue.g, hue.b, .13)) : tracking.hovered ? "#141b23" : "#090d12"
                border.color: selected ? Qt.tint("#242b33", Qt.rgba(hue.r, hue.g, hue.b, .28)) : "#10151b"
                HoverHandler {
                    id: tracking
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        pane.host.setValue('selected', row.bandIndex);
                        pane.host.showBandEditor();
                    }
                }
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 5
                    anchors.rightMargin: 7
                    spacing: 1
                    Item {
                        implicitWidth: row.band.channel === "Left" || row.band.channel === "Right" ? 31 : 25
                        Layout.fillHeight: true
                        Rectangle {
                            anchors.left: parent.left
                            anchors.verticalCenter: parent.verticalCenter
                            width: 3
                            height: 16
                            radius: 1.5
                            color: row.band.enabled === false ? Qt.darker(row.hue, 2) : row.hue
                        }
                        RailText {
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            text: (row.band.channel === "Left" ? "L" : row.band.channel === "Right" ? "R" : "") + (row.bandIndex + 1)
                            color: StudioTheme.text
                        }
                        MouseArea {
                            anchors.fill: parent
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            enabled: !pane.s.locked
                            hoverEnabled: true
                            Accessible.name: "Band " + (row.bandIndex + 1) + " channel " + (row.band.channel || "Both")
                            onClicked: function (event) {
                                if (event.button === Qt.RightButton)
                                    pane.host.act('linkBand', row.bandIndex);
                                else
                                    pane.host.act('swapBand', row.bandIndex);
                            }
                            ToolTip.text: "Switch left/right · right-click to link"
                            ToolTip.visible: containsMouse
                            ToolTip.delay: 550
                        }
                    }
                    MiniButton {
                        symbol: "power"
                        hint: "Enable band " + (row.bandIndex + 1)
                        implicitWidth: 17
                        ink: row.band.enabled !== false ? StudioTheme.accent : StudioTheme.muted
                        enabled: !pane.s.locked
                        onClicked: pane.host.act('band', {
                            index: row.bandIndex,
                            enabled: row.band.enabled === false
                        })
                    }
                    Glyph {
                        symbol: row.band.type === "LowShelf" || row.band.type === "HighPass" ? "low" : row.band.type === "HighShelf" || row.band.type === "LowPass" ? "high" : "peq"
                        implicitWidth: 13
                        implicitHeight: 13
                        ink: StudioTheme.secondary
                    }
                    RailText {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                        text: pane.width < 252 && row.band.frequency >= 1000 ? Number((row.band.frequency / 1000).toFixed(2)) + " kHz" : StudioTheme.hz(row.band.frequency)
                    }
                    RailText {
                        Layout.preferredWidth: pane.width < 252 ? 42 : 47
                        horizontalAlignment: Text.AlignRight
                        text: Number(row.band.gain).toFixed(1) + " dB"
                        color: StudioTheme.text
                    }
                    RailText {
                        Layout.preferredWidth: pane.width < 252 ? 27 : 31
                        horizontalAlignment: Text.AlignRight
                        text: Number(row.band.q).toFixed(2)
                    }
                    Item {
                        Layout.fillWidth: true
                        Layout.maximumWidth: pane.width < 252 ? 2 : 10
                        implicitWidth: 8
                    }
                    MiniButton {
                        symbol: "trash"
                        hint: "Delete band"
                        enabled: !pane.s.locked
                        onClicked: pane.host.act('deleteBand', row.bandIndex)
                    }
                }
            }
        }
        Rectangle {
            id: tilt
            Layout.fillWidth: true
            Layout.preferredHeight: 90
            radius: 16
            color: "#090d12"
            border.color: "#0b1016"
            Rectangle {
                x: 14
                y: -5
                height: 12
                width: 38
                radius: 4
                color: "#171d25"
                RailText {
                    anchors.centerIn: parent
                    text: "TILT"
                    color: StudioTheme.muted
                    font.pixelSize: 9
                    font.letterSpacing: 1.4
                }
            }
            RowLayout {
                anchors.fill: parent
                anchors.margins: 7
                spacing: 3
                Item {
                    Layout.preferredWidth: Math.min(107, tilt.width * .44)
                    Layout.fillHeight: true
                    Rectangle {
                        id: dial
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.topMargin: 3
                        width: 45
                        height: 45
                        radius: 23
                        color: "#141a22"
                        border.color: "#1c222a"
                        border.width: 4
                        Rectangle {
                            anchors.centerIn: parent
                            width: 3
                            height: 36
                            color: "transparent"
                            rotation: (pane.s.tiltDbOct || 0) * 45
                            Rectangle {
                                width: 2
                                height: 18
                                radius: 1
                                anchors.horizontalCenter: parent.horizontalCenter
                                color: StudioTheme.accent
                            }
                        }
                        Rectangle {
                            anchors.centerIn: parent
                            width: 4
                            height: 4
                            radius: 2
                            color: StudioTheme.accent
                        }
                        MouseArea {
                            id: tiltEdit
                            anchors.fill: parent
                            enabled: !pane.s.locked
                            activeFocusOnTab: true
                            Accessible.role: Accessible.Dial
                            Accessible.name: "Spectral tilt"
                            property real initialY
                            property real initialValue
                            function change(value) {
                                pane.host.setValue('tiltDbOct', Math.max(-3, Math.min(3, Math.round(value * 100) / 100)));
                            }
                            onPressed: function (m) {
                                initialY = m.y;
                                initialValue = Number(pane.s.tiltDbOct || 0);
                                pane.host.act('beginGesture');
                            }
                            onPositionChanged: function (m) {
                                if (pressed)
                                    change(initialValue + (initialY - m.y) * (m.modifiers & Qt.ShiftModifier ? .002 : .02));
                            }
                            onReleased: pane.host.act('endGesture')
                            onCanceled: pane.host.act('endGesture')
                            onDoubleClicked: change(0)
                            onWheel: function (w) {
                                change((pane.s.tiltDbOct || 0) + Math.sign(w.angleDelta.y) * (w.modifiers & Qt.ShiftModifier ? .01 : .1));
                                w.accepted = true;
                            }
                            Keys.onLeftPressed: function (e) {
                                change((pane.s.tiltDbOct || 0) - (e.modifiers & Qt.ShiftModifier ? .01 : .1));
                            }
                            Keys.onRightPressed: function (e) {
                                change((pane.s.tiltDbOct || 0) + (e.modifiers & Qt.ShiftModifier ? .01 : .1));
                            }
                        }
                    }
                    TextField {
                        id: tiltNumber
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        height: 18
                        width: parent.width - 3
                        padding: 0
                        enabled: !pane.s.locked
                        color: StudioTheme.text
                        font.family: StudioTheme.mono
                        font.pixelSize: 10
                        horizontalAlignment: TextInput.AlignHCenter
                        verticalAlignment: TextInput.AlignVCenter
                        selectByMouse: true
                        Accessible.name: "Tilt in dB per octave"
                        background: Rectangle {
                            radius: 8
                            color: "#070a0e"
                            border.color: tiltNumber.activeFocus ? StudioTheme.accent : "#10151a"
                        }
                        Binding {
                            target: tiltNumber
                            property: "text"
                            value: Number(pane.s.tiltDbOct || 0).toFixed(2) + " dB/oct"
                            when: !tiltNumber.activeFocus
                        }
                        onActiveFocusChanged: if (activeFocus) {
                            text = Number(pane.s.tiltDbOct || 0).toFixed(2);
                            selectAll();
                        }
                        onEditingFinished: {
                            var value = parseFloat(text);
                            if (Number.isFinite(value))
                                tiltEdit.change(value);
                            focus = false;
                        }
                    }
                }
                CheckBox {
                    id: exclude
                    Layout.fillWidth: true
                    text: "Exclude midrange"
                    checked: !!pane.s.excludeMidrange
                    enabled: !pane.s.locked
                    spacing: 5
                    padding: 0
                    hoverEnabled: true
                    indicator: Rectangle {
                        x: 0
                        y: (exclude.height - height) / 2
                        width: 13
                        height: 13
                        radius: 2
                        color: exclude.checked ? StudioTheme.accent : "#080b0f"
                        border.color: exclude.visualFocus ? StudioTheme.accent : "#363c44"
                        Glyph {
                            anchors.fill: parent
                            visible: exclude.checked
                            symbol: "check"
                            ink: "#11161b"
                        }
                    }
                    contentItem: Text {
                        text: exclude.text
                        leftPadding: 18
                        font.pixelSize: 11
                        color: StudioTheme.text
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: pane.host.setValue('excludeMidrange', checked)
                }
            }
        }
    }
}
