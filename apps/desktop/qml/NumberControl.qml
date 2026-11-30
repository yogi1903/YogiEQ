import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: c
    required property string title
    property real value: 0
    property real minimum: -24
    property real maximum: 24
    property real initial: 0
    property real step: 0.1
    property int decimals: 1
    property bool logarithmic: false
    property bool sliders: false
    property bool bandKnob: false
    property string unit: ""
    property color accent: StudioTheme.accent
    signal edited(real result)
    signal began
    signal ended
    spacing: bandKnob ? 2 : 3
    implicitWidth: sliders ? 82 : 62
    function clamp(x) {
        return Math.min(maximum, Math.max(minimum, x));
    }
    // Reserve the upper end of the Q dial for narrow corrective filters.
    // A broader section around unity gives more travel for everyday edits.
    function normalize(x) {
        if (bandKnob && title === "Q") {
            var knee = Math.log(3 / minimum) / Math.log(10 / minimum);
            return x <= 3 ? Math.log(clamp(x) / minimum) / Math.log(10 / minimum)
                          : knee + (1 - knee) * Math.log(clamp(x) / 3) / Math.log(maximum / 3);
        }
        if (bandKnob && unit === "dB") {
            var amount = Math.abs(clamp(x));
            return .5 + Math.sign(x) * (amount <= 12 ? amount / 40 : .3 + .2 * (amount - 12) / (maximum - 12));
        }
        return logarithmic ? Math.log(clamp(x) / minimum) / Math.log(maximum / minimum) : (clamp(x) - minimum) / (maximum - minimum);
    }
    function denormalize(t) {
        if (bandKnob && title === "Q") {
            var knee = Math.log(3 / minimum) / Math.log(10 / minimum);
            return t <= knee ? minimum * Math.pow(10 / minimum, t) : 3 * Math.pow(maximum / 3, (t - knee) / (1 - knee));
        }
        if (bandKnob && unit === "dB") {
            var v = Math.abs(t - .5);
            return Math.sign(t - .5) * (v <= .3 ? v * 40 : 12 + (maximum - 12) * (v - .3) / .2);
        }
        return logarithmic ? minimum * Math.pow(maximum / minimum, t) : minimum + (maximum - minimum) * t;
    }
    function send(x) {
        edited(clamp(Math.round(x / step) * step));
    }
    function str() {
        if (bandKnob && unit === "Hz")
            return value >= 1000 ? (value / 1000).toFixed(2) + " kHz" : Math.round(value) + " Hz";
        return unit === 'Hz' ? StudioTheme.hz(value) : Number(value).toFixed(decimals) + (unit ? " " + unit : "");
    }
    LabelSmall {
        text: c.title.toUpperCase()
        Layout.alignment: Qt.AlignHCenter
        font.pixelSize: 9
        color: c.bandKnob ? "#a7afbd" : StudioTheme.muted
        Layout.preferredHeight: c.bandKnob ? 13 : implicitHeight
    }
    Item {
        Layout.fillWidth: true
        Layout.preferredHeight: c.bandKnob ? 68 : c.sliders ? 34 : 42
        Accessible.role: Accessible.Slider
        Accessible.name: c.title
        Accessible.description: c.str()
        activeFocusOnTab: true
        Keys.onLeftPressed: function (e) {
            c.began();
            c.send(c.value - c.step);
            c.ended();
        }
        Keys.onRightPressed: function (e) {
            c.began();
            c.send(c.value + c.step);
            c.ended();
        }
        Canvas {
            id: paint
            anchors.fill: parent
            property real phase: c.normalize(c.value)
            onPhaseChanged: requestPaint()
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            Connections {
                target: c
                function onSlidersChanged() {
                    paint.requestPaint();
                }
                function onAccentChanged() {
                    paint.requestPaint();
                }
            }
            onPaint: {
                var p = getContext('2d');
                p.reset();
                p.lineCap = 'round';
                var v = Math.min(1, Math.max(0, phase)), x = width / 2, y = height / 2;
                if (c.sliders) {
                    var left = 8, right = width - 8, at = left + (right - left) * v;
                    p.lineWidth = 4;
                    p.strokeStyle = '#35404a';
                    p.beginPath();
                    p.moveTo(left, y);
                    p.lineTo(right, y);
                    p.stroke();
                    p.strokeStyle = c.accent;
                    p.beginPath();
                    p.moveTo(left, y);
                    p.lineTo(at, y);
                    p.stroke();
                    p.fillStyle = c.accent;
                    p.beginPath();
                    p.arc(at, y, 5, 0, Math.PI * 2);
                    p.fill();
                } else if (c.bandKnob) {
                    var radius = Math.min(31.5, x - 1, y - 1), sweep = Math.PI * 1.50, first = Math.PI * .75;
                    function disc(ring, fill) {
                        p.fillStyle = fill;
                        p.beginPath();
                        p.arc(x, y, ring, 0, 2 * Math.PI);
                        p.fill();
                    }
                    var rim = p.createLinearGradient(x, y - radius, x, y + radius);
                    rim.addColorStop(0, '#0b1017');
                    rim.addColorStop(.55, '#111720');
                    rim.addColorStop(1, '#1c222d');
                    disc(radius, rim);
                    disc(radius - 3, '#0d1219');
                    disc(radius - 7, '#171d27');
                    disc(radius - 11, '#10151d');
                    var face = p.createLinearGradient(x, y - radius, x, y + radius);
                    face.addColorStop(0, '#252e3a');
                    face.addColorStop(.53, '#1c2330');
                    face.addColorStop(1, '#141922');
                    disc(radius - 12, face);
                    var end = first + sweep * v;
                    p.lineWidth = 2.4;
                    p.strokeStyle = '#1e2631';
                    p.beginPath();
                    p.arc(x, y, radius - 5, first, first + sweep);
                    p.stroke();
                    p.strokeStyle = c.accent;
                    p.beginPath();
                    if (c.minimum < 0 && !c.logarithmic) {
                        var centre = first + sweep * c.normalize(0);
                        p.arc(x, y, radius - 5, Math.min(centre, end), Math.max(centre, end));
                    } else {
                        p.arc(x, y, radius - 5, first, end);
                    }
                    p.stroke();
                    p.lineWidth = 1.45;
                    p.strokeStyle = '#e4e9ef';
                    p.beginPath();
                    p.moveTo(x, y);
                    p.lineTo(x + Math.cos(end) * (radius - 14), y + Math.sin(end) * (radius - 14));
                    p.stroke();
                } else {
                    var r = Math.min(x - 3, y - 3), start = .75 * Math.PI, span = 1.5 * Math.PI;
                    p.fillStyle = '#293139';
                    p.beginPath();
                    p.arc(x, y, r - 3, 0, Math.PI * 2);
                    p.fill();
                    p.lineWidth = 2.5;
                    p.strokeStyle = '#38424a';
                    p.beginPath();
                    p.arc(x, y, r, start, start + span);
                    p.stroke();
                    p.strokeStyle = c.accent;
                    p.beginPath();
                    p.arc(x, y, r, start, start + span * v);
                    p.stroke();
                    var a = start + span * v;
                    p.lineWidth = 2;
                    p.beginPath();
                    p.moveTo(x + Math.cos(a) * 4, y + Math.sin(a) * 4);
                    p.lineTo(x + Math.cos(a) * (r - 6), y + Math.sin(a) * (r - 6));
                    p.stroke();
                }
            }
        }
        MouseArea {
            id: drag
            anchors.fill: parent
            property real previous
            property real fraction
            onPressed: function (m) {
                previous = c.sliders ? m.x : m.y;
                fraction = c.normalize(c.value);
                c.began();
            }
            onPositionChanged: function (m) {
                if (!pressed)
                    return;
                var p = c.sliders ? m.x : m.y;
                var delta = (p - previous) * (c.sliders ? 1 : -1) / (c.sliders ? Math.max(40, width) : 130);
                previous = p;
                fraction = Math.max(0, Math.min(1, fraction + delta * ((m.modifiers & Qt.ShiftModifier) ? 0.1 : 1)));
                c.send(c.denormalize(fraction));
            }
            onReleased: c.ended()
            onCanceled: c.ended()
            onDoubleClicked: {
                c.began();
                c.send(c.initial);
                c.ended();
            }
            onWheel: function (w) {
                var fine = (w.modifiers & Qt.ShiftModifier) ? 0.1 : 1;
                c.began();
                c.send(c.denormalize(c.normalize(c.value) + Math.sign(w.angleDelta.y) * 0.015 * fine));
                c.ended();
                w.accepted = true;
            }
        }
    }
    TextField {
        id: field
        Layout.fillWidth: true
        Layout.preferredHeight: 22
        padding: 1
        font.pixelSize: c.bandKnob ? 12 : 11
        font.weight: c.bandKnob ? Font.DemiBold : Font.Normal
        font.family: Qt.platform.os === 'windows' ? 'Consolas' : 'monospace'
        color: c.bandKnob && !activeFocus ? "transparent" : StudioTheme.text
        selectByMouse: true
        horizontalAlignment: TextInput.AlignHCenter
        Accessible.name: c.title + " numeric value"
        background: Rectangle {
            radius: c.bandKnob ? 7 : 3
            color: c.bandKnob ? '#080c10' : '#13171b'
            border.color: field.activeFocus ? c.accent : 'transparent'
        }
        Row {
            visible: c.bandKnob && !field.activeFocus
            anchors.centerIn: parent
            spacing: 2
            Text {
                anchors.baseline: unitText.baseline
                color: "#dbe0e7"
                font.family: field.font.family; font.pixelSize: 11; font.weight: Font.DemiBold
                text: c.unit === "Hz" ? (c.value >= 1000 ? (c.value / 1000).toFixed(2) : String(Math.round(c.value))) : c.value.toFixed(c.decimals)
            }
            Text {
                id: unitText
                anchors.verticalCenter: parent.verticalCenter
                color: "#a3a8b1"; font.family: field.font.family; font.pixelSize: 10
                text: c.unit === "Hz" && c.value >= 1000 ? "kHz" : c.unit
            }
        }
        Binding {
            target: field
            property: 'text'
            value: c.str()
            when: !field.activeFocus
        }
        onEditingFinished: {
            var s = text.toLowerCase().replace(/\s/g, '');
            var n = parseFloat(s);
            if (c.unit === 'Hz' && s.indexOf('k') >= 0)
                n *= 1000;
            if (isFinite(n)) {
                c.began();
                c.send(n);
                c.ended();
            }
            focus = false;
        }
    }
}
