import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: ed
    required property var host
    readonly property var s: host.s
    readonly property int index: s.selected === undefined ? -1 : s.selected
    readonly property var band: (s.bands || [])[index] || {}
    readonly property color bandColor: StudioTheme.bandColor(index)
    property bool sliders: false
    signal hideRequested
    signal moved(real dx, real dy)
    width: Math.min(parent.width - 10, sliders ? 392 : 340)
    height: 116
    radius: 8
    color: "#20262d"
    border.color: "#48515a"
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onWheel: function (w) {
            w.accepted = true;
        }
    }
    function update(field, val) {
        var arg = {
            index: index
        };
        arg[field] = val;
        host.act('band', arg);
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 9
        spacing: 4
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            Rectangle {
                width: 3
                height: 13
                color: ed.bandColor
                radius: 1
            }
            Text {
                text: "Band " + (ed.index + 1)
                color: StudioTheme.text
                font.pixelSize: 12
                font.weight: Font.DemiBold
                MouseArea {
                    anchors.fill: parent
                    onWheel: function (w) {
                        var n = (ed.s.bands || []).length;
                        if (n > 0)
                            ed.host.setValue('selected', (ed.index + (w.angleDelta.y > 0 ? -1 : 1) + n) % n);
                        w.accepted = true;
                    }
                }
            }
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.SizeAllCursor
                    property point previous
                    onPressed: function (m) {
                        previous = mapToItem(null, m.x, m.y);
                    }
                    onPositionChanged: function (m) {
                        if (!pressed)
                            return;
                        var p = mapToItem(null, m.x, m.y);
                        ed.moved(p.x - previous.x, p.y - previous.y);
                        previous = p;
                    }
                }
            }
            Tool {
                glyph: "settings"
                quiet: true
                active: ed.sliders
                hint: "Switch dials and sliders"
                implicitHeight: 22
                onClicked: ed.sliders = !ed.sliders
            }
            Tool {
                glyph: "close"
                quiet: true
                hint: "Close band editor"
                implicitHeight: 22
                onClicked: ed.hideRequested()
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            ColumnLayout {
                Layout.preferredWidth: 84
                spacing: 4
                ComboBox {
                    id: types
                    Layout.fillWidth: true
                    Layout.preferredHeight: 27
                    font.pixelSize: 11
                    model: ["Peak", "Low shelf", "High shelf", "Low pass", "High pass", "Notch"]
                    currentIndex: Math.max(0, model.map(function (t) {
                        return t.replace(/ /g, '').toLowerCase();
                    }).indexOf(String(ed.band.type || 'Peak').replace(/ /g, '').toLowerCase()))
                    enabled: !ed.s.locked
                    onActivated: ed.update('type', currentText)
                }
                RowLayout {
                    spacing: 1
                    Tool {
                        glyph: "power"
                        hint: "Enable band"
                        quiet: true
                        implicitWidth: 24
                        implicitHeight: 24
                        active: ed.band.enabled !== false
                        enabled: !ed.s.locked
                        onClicked: ed.update('enabled', ed.band.enabled === false)
                    }
                    Tool {
                        glyph: "lock"
                        hint: "Lock EQ and DSP"
                        quiet: true
                        implicitWidth: 24
                        implicitHeight: 24
                        active: !!ed.s.locked
                        onClicked: ed.host.setValue('locked', !ed.s.locked)
                    }
                    Tool {
                        glyph: "trash"
                        hint: "Delete band"
                        quiet: true
                        implicitWidth: 24
                        implicitHeight: 24
                        enabled: !ed.s.locked
                        onClicked: ed.host.act('deleteBand', ed.index)
                    }
                }
            }
            Repeater {
                model: [
                    {
                        key: 'frequency',
                        name: 'Freq',
                        min: 20,
                        max: 20000,
                        d: 0,
                        step: 1,
                        unit: 'Hz',
                        init: 1000,
                        log: true
                    },
                    {
                        key: 'gain',
                        name: 'Gain',
                        min: -24,
                        max: 24,
                        d: 1,
                        step: .1,
                        unit: 'dB',
                        init: 0,
                        log: false
                    },
                    {
                        key: 'q',
                        name: 'Q',
                        min: .1,
                        max: 50,
                        d: 2,
                        step: .01,
                        unit: '',
                        init: 1,
                        log: true
                    }
                ]
                delegate: NumberControl {
                    required property var modelData
                    Layout.fillWidth: true
                    enabled: !ed.s.locked
                    title: modelData.name
                    minimum: modelData.min
                    maximum: modelData.max
                    decimals: modelData.d
                    step: modelData.step
                    initial: modelData.init
                    unit: modelData.unit
                    logarithmic: modelData.log
                    value: ed.band[modelData.key] === undefined ? initial : ed.band[modelData.key]
                    sliders: ed.sliders
                    accent: ed.bandColor
                    onBegan: ed.host.act('beginGesture')
                    onEnded: ed.host.act('endGesture')
                    onEdited: function (result) {
                        ed.update(modelData.key, result);
                    }
                }
            }
        }
    }
}
