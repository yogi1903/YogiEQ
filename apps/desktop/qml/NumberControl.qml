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
    property string unit: ""
    property color accent: StudioTheme.gold
    signal edited(real result)
    signal began
    signal ended
    spacing: 3
    implicitWidth: sliders ? 82 : 62
    function clamp(x) {
        return Math.min(maximum, Math.max(minimum, x));
    }
    function normalize(x) {
        return logarithmic ? Math.log(clamp(x) / minimum) / Math.log(maximum / minimum) : (clamp(x) - minimum) / (maximum - minimum);
    }
    function denormalize(t) {
        return logarithmic ? minimum * Math.pow(maximum / minimum, t) : minimum + (maximum - minimum) * t;
    }
    function send(x) {
        edited(clamp(Math.round(x / step) * step));
    }
    function str() {
        return unit === 'Hz' ? StudioTheme.hz(value) : Number(value).toFixed(decimals) + (unit ? " " + unit : "");
    }
    LabelSmall {
        text: c.title.toUpperCase()
        Layout.alignment: Qt.AlignHCenter
        font.pixelSize: 9
    }
    Item {
        Layout.fillWidth: true
        Layout.preferredHeight: c.sliders ? 34 : 42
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
        font.pixelSize: 11
        font.family: Qt.platform.os === 'windows' ? 'Consolas' : 'monospace'
        color: StudioTheme.text
        selectByMouse: true
        horizontalAlignment: TextInput.AlignHCenter
        Accessible.name: c.title + " numeric value"
        background: Rectangle {
            radius: 3
            color: '#13171b'
            border.color: field.activeFocus ? c.accent : 'transparent'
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
