import QtQuick
import QtQuick.Controls

Rectangle {
    id: ed
    objectName: "floatingBandEditor"
    required property var host
    readonly property var s: host.s
    readonly property int index: s.selected === undefined ? -1 : s.selected
    readonly property var band: (s.bands || [])[index] || {}
    readonly property color bandColor: StudioTheme.bandColor(index)
    readonly property var typeNames: ["Peak", "LowShelf", "HighShelf", "LowPass", "HighPass", "Notch"]
    readonly property var typeLabels: ["Peaking", "Low shelf", "High shelf", "Low pass", "High pass", "Notch"]
    readonly property var typeIcons: ["peq", "low", "high", "low", "high", "peq"]
    readonly property int typeIndex: Math.max(0, typeNames.indexOf(String(band.type || "Peak").replace(/ /g, "")))
    property bool sliders: false
    property bool collapsed: false
    signal moved(real dx, real dy)
    width: Math.min(parent.width - 10, 394)
    height: collapsed ? 16 : 124
    radius: 15
    border.color: "#2a303c"
    gradient: Gradient {
        GradientStop { position: 0; color: "#1b2330" }
        GradientStop { position: 1; color: "#181c27" }
    }
    Item {
        z: -1
        anchors.fill: parent
        Repeater {
            model: 5
            delegate: Rectangle {
                required property int index
                x: -index - 1; y: 4 - index
                width: ed.width + index * 2 + 2; height: ed.height + index * 2 + 2
                radius: ed.radius + index
                color: "#0d000000"
            }
        }
    }
    function update(field, value) {
        var change = {index: index};
        change[field] = value;
        host.act("band", change);
    }
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        cursorShape: Qt.SizeAllCursor
        property point previous
        onPressed: function(m) { previous = mapToItem(null, m.x, m.y); }
        onPositionChanged: function(m) {
            if (!pressed) return;
            var position = mapToItem(null, m.x, m.y);
            ed.moved(position.x - previous.x, position.y - previous.y);
            previous = position;
        }
        onWheel: function(w) { w.accepted = true; }
    }
    Rectangle {
        x: 11
        y: -7
        width: 29
        height: 14
        radius: 7
        color: "#1b2330"
        border.color: "#2a303c"
        Rectangle { visible: !ed.collapsed; x: 1; y: 7; width: parent.width - 2; height: 7; color: parent.color }
        Glyph {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 0; width: 12; height: 10
            symbol: "down"; ink: "#acb4c0"
            rotation: ed.collapsed ? 180 : 0
        }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: ed.collapsed = !ed.collapsed
            Accessible.role: Accessible.Button
            Accessible.name: ed.collapsed ? "Expand band editor" : "Collapse band editor"
        }
    }
    Item {
        anchors.fill: parent
        visible: !ed.collapsed
        Item {
            x: 12; y: 8; width: 105; height: 29
            Rectangle {
                width: 4; height: 28; radius: 1
                color: ed.bandColor
            }
            Text {
                x: 8; anchors.verticalCenter: parent.verticalCenter
                text: ed.index + 1
                color: "#e8eaf4"; font.pixelSize: 12; font.bold: true
            }
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.NoButton
                onWheel: function(w) {
                    var n = ed.s.bands.length;
                    if (n > 0) ed.host.setValue("selected", (ed.index + (w.angleDelta.y > 0 ? -1 : 1) + n) % n);
                    w.accepted = true;
                }
            }
        }
        Rectangle {
            x: 12; y: 48; width: 101; height: 32; radius: 16
            color: "#080c10"; border.color: "#1e2530"
            Row {
                anchors.centerIn: parent
                Repeater {
                    model: 3
                    delegate: AbstractButton {
                        id: filter
                        required property int index
                        readonly property int choice: index === 0 && ed.typeIndex > 2 ? ed.typeIndex : index
                        width: 32; height: 27
                        enabled: !ed.s.locked
                        readonly property bool active: choice === ed.typeIndex
                        Accessible.name: ed.typeLabels[choice] + " filter"
                        ToolTip.visible: hovered
                        ToolTip.text: ed.typeLabels[choice] + (active ? " · All filter types" : "")
                        ToolTip.delay: 550
                        background: Rectangle {
                            radius: height / 2
                            color: filter.active ? StudioTheme.accent : filter.hovered ? "#212632" : "transparent"
                        }
                        contentItem: Item {
                            Glyph {
                                symbol: ed.typeIcons[filter.choice]
                                ink: filter.active ? "#11151a" : "#c0c3cc"
                                anchors.centerIn: parent
                                width: 14; height: 14
                            }
                        }
                        onClicked: active ? allTypes.popup() : ed.update("type", ed.typeNames[choice])
                        Keys.onDownPressed: allTypes.popup()
                        TapHandler {
                            acceptedButtons: Qt.RightButton
                            onTapped: allTypes.popup()
                        }
                    }
                }
            }
            Menu {
                id: allTypes
                Repeater {
                    model: ed.typeLabels
                    delegate: MenuItem {
                        required property int index
                        required property string modelData
                        text: modelData
                        checkable: true; checked: index === ed.typeIndex
                        onTriggered: ed.update("type", ed.typeNames[index])
                    }
                }
            }
        }
        Row {
            x: 12; y: 89; spacing: 7
            Repeater {
                model: ["power", "settings", "trash", "lock"]
                delegate: AbstractButton {
                    id: key
                    required property int index
                    required property string modelData
                    width: 25; height: 25
                    enabled: index === 3 || !ed.s.locked
                    readonly property bool active: index === 0 ? ed.band.enabled !== false : index === 1 ? ed.sliders : index === 3 && !!ed.s.locked
                    Accessible.name: ["Enable band", "Switch dials and sliders", "Delete band", "Lock EQ and DSP"][index]
                    ToolTip.visible: hovered
                    ToolTip.text: Accessible.name
                    ToolTip.delay: 550
                    background: Rectangle {
                        radius: height / 2
                        gradient: Gradient {
                            GradientStop { position: 0; color: key.active ? StudioTheme.accent : key.hovered ? "#343d4d" : "#252d38" }
                            GradientStop { position: 1; color: key.active ? Qt.darker(StudioTheme.accent, 1.12) : "#161b24" }
                        }
                    }
                    contentItem: Item {
                        Glyph {
                            anchors.centerIn: parent
                            width: 14; height: 14
                            symbol: key.modelData; ink: key.active ? "#17160c" : "#c4c8d1"
                        }
                    }
                    onClicked: {
                        if (index === 0) ed.update("enabled", ed.band.enabled === false);
                        else if (index === 1) ed.sliders = !ed.sliders;
                        else if (index === 2) ed.host.act("deleteBand", ed.index);
                        else ed.host.setValue("locked", !ed.s.locked);
                    }
                }
            }
        }
        Row {
            x: 142
            y: 8
            width: parent.width - x - 11
            spacing: 12
            Repeater {
                model: [
                    {key: "frequency", name: "Freq", min: 20, max: 20000, d: 0, step: 1, unit: "Hz", init: 1000, log: true},
                    {key: "gain", name: "Gain", min: -24, max: 24, d: 1, step: .1, unit: "dB", init: 0, log: false},
                    {key: "q", name: "Q", min: .1, max: 50, d: 2, step: .01, unit: "", init: 1, log: true}
                ]
                delegate: NumberControl {
                    required property var modelData
                    width: (parent.width - 2 * parent.spacing) / 3
                    enabled: !ed.s.locked
                    title: modelData.name; minimum: modelData.min; maximum: modelData.max
                    decimals: modelData.d; step: modelData.step; initial: modelData.init
                    unit: modelData.unit; logarithmic: modelData.log
                    value: ed.band[modelData.key] === undefined ? initial : ed.band[modelData.key]
                    sliders: ed.sliders; bandKnob: true; accent: ed.bandColor
                    onBegan: ed.host.act("beginGesture")
                    onEnded: ed.host.act("endGesture")
                    onEdited: function(result) { ed.update(modelData.key, result); }
                }
            }
        }
    }
}
