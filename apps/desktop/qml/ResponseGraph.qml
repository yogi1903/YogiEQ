import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: g
    objectName: "responseGraph"
    required property var host
    readonly property var s: host.s
    readonly property var bands: s.bands || []
    readonly property int selected: s.selected === undefined ? -1 : s.selected
    readonly property real span: Math.max(3, s.zoomDb || 15)
    property real chartLeft: 42
    property real chartRight: width - 20
    property real chartTop: 18
    property real chartBottom: height - 34
    property int hoveredBand: -1
    property var lines: []
    property bool showEditor: true
    property real editorDX: 0
    property real editorDY: 0
    function xpos(f) {
        return chartLeft + Math.log(Math.max(20, Math.min(20000, f)) / 20) / Math.log(1000) * (chartRight - chartLeft);
    }
    function ypos(db) {
        return chartTop + (span - db) / (2 * span) * (chartBottom - chartTop);
    }
    function frequency(x) {
        return 20 * Math.pow(1000, Math.max(0, Math.min(1, (x - chartLeft) / (chartRight - chartLeft))));
    }
    function gain(y) {
        return Math.max(-span, Math.min(span, span - 2 * span * (y - chartTop) / (chartBottom - chartTop)));
    }
    function at(x, y) {
        var closest = -1, best = 14 * 14;
        for (var i = 0; i < bands.length; i++) {
            var b = bands[i], dx = x - xpos(b.frequency), dy = y - ypos(b.gain);
            var d = dx * dx + dy * dy;
            if (d < best) {
                best = d;
                closest = i;
            }
        }
        return closest;
    }
    function zoom(up) {
        var levels = [5, 10, 15, 20, 30, 40, 60];
        var index = levels.indexOf(span);
        if (index < 0)
            index = 2;
        host.setValue('zoomDb', levels[Math.max(0, Math.min(levels.length - 1, index + (up ? -1 : 1)))]);
    }
    function refresh() {
        var n = Math.min(900, Math.max(192, Math.round(chartRight - chartLeft))), snapshots = [];
        snapshots.push(studio.response(n, 0), studio.response(n, 1));
        for (var k = 2; k < 9; k++)
            snapshots.push((s.measurementName || s.target || s.irName) ? studio.response(n, k) : []);
        snapshots.push(selected >= 0 ? studio.response(n, 9) : []);
        lines = snapshots;
        grid.requestPaint();
    }
    Connections {
        target: studio
        function onStateChanged() {
            if (!debounce.running)
                debounce.start();
        }
    }
    Timer {
        id: debounce
        interval: 30
        onTriggered: g.refresh()
    }
    Component.onCompleted: debounce.start()
    onWidthChanged: debounce.restart()
    onHeightChanged: debounce.restart()
    Rectangle {
        anchors.fill: parent
        color: "#101419"
    }
    Canvas {
        id: grid
        anchors.fill: parent
        onPaint: {
            var p = getContext("2d");
            p.reset();
            if (g.chartRight <= g.chartLeft || g.chartBottom <= g.chartTop)
                return;
            var left = g.chartLeft, right = g.chartRight, top = g.chartTop, bottom = g.chartBottom;
            function line(x, y, x2, y2, color, lw) {
                p.lineWidth = lw;
                p.strokeStyle = color;
                p.beginPath();
                p.moveTo(x, y);
                p.lineTo(x2, y2);
                p.stroke();
            }
            p.font = "10px sans-serif";
            p.textAlign = "center";
            p.textBaseline = "top";
            var markers = [20, 30, 40, 50, 60, 70, 80, 90, 100, 200, 300, 400, 500, 600, 700, 800, 900, 1000, 2000, 3000, 4000, 5000, 6000, 7000, 8000, 9000, 10000, 20000];
            var wide = width > 850;
            var labelled = wide ? [20, 30, 50, 70, 100, 200, 300, 500, 700, 1000, 2000, 3000, 5000, 7000, 10000, 20000] : [20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000];
            for (var i = 0; i < markers.length; i++) {
                var f = markers[i], x = g.xpos(f), major = labelled.indexOf(f) >= 0;
                line(x, top, x, bottom, major ? "#2c333a" : "#1c2228", 1);
                if (major) {
                    p.fillStyle = "#8d9aa4";
                    p.fillText(f >= 1000 ? (f / 1000) + "k" : String(f), x, bottom + 9);
                }
            }
            var spacing = g.span <= 15 ? g.span / 3 : g.span / 4;
            p.textAlign = "right";
            p.textBaseline = "middle";
            for (var v = -g.span; v <= g.span + 0.001; v += spacing) {
                var yy = g.ypos(v);
                line(left, yy, right, yy, Math.abs(v) < 0.01 ? "#62696d" : "#2a3137", Math.abs(v) < 0.01 ? 1.3 : 1);
                p.fillStyle = "#8d9aa4";
                p.fillText((v > 0 ? "+" : "") + Number(v.toFixed(1)), left - 8, yy);
            }
            function trace(a, color, lw, dash) {
                if (!a || a.length < 2)
                    return;
                p.strokeStyle = color;
                p.lineWidth = lw;
                p.setLineDash(dash || []);
                p.beginPath();
                var started = false;
                for (var j = 0; j < a.length; j++) {
                    var xx = left + (right - left) * j / (a.length - 1), val = a[j];
                    if (val === null || !isFinite(val)) {
                        started = false;
                        continue;
                    }
                    var xy = g.ypos(val);
                    if (started)
                        p.lineTo(xx, xy);
                    else {
                        p.moveTo(xx, xy);
                        started = true;
                    }
                }
                p.stroke();
                p.setLineDash([]);
            }
            p.save();
            p.beginPath();
            p.rect(left - 1, top - 1, right - left + 2, bottom - top + 2);
            p.clip();
            var lower = g.lines[4] || [], upper = g.lines[5] || [];
            if (s.displayBounds !== false && lower.length > 1 && lower.length === upper.length) {
                p.fillStyle = "rgba(192,200,207,.17)";
                p.beginPath();
                for (var j = 0; j < upper.length; j++) {
                    var ax = left + (right - left) * j / (upper.length - 1);
                    if (j === 0)
                        p.moveTo(ax, g.ypos(upper[j]));
                    else
                        p.lineTo(ax, g.ypos(upper[j]));
                }
                for (var jj = lower.length - 1; jj >= 0; jj--)
                    p.lineTo(left + (right - left) * jj / (lower.length - 1), g.ypos(lower[jj]));
                p.closePath();
                p.fill();
            }
            if (s.displayOriginal)
                trace(g.lines[2], "#ada1d0", 1.3, [4, 3]);
            if (s.displayMeasured !== false)
                trace(g.lines[3], "#8fd7c0", 2);
            if (g.selected >= 0 && g.bands.length > 1)
                trace(g.lines[9], StudioTheme.bandColor(g.selected), 1.1);
            trace(g.lines[8], "#c5b0ea", 1.7, [5, 4]);
            trace(g.lines[6], "#a6bbd6", 1.3, [6, 3]);
            if (s.convolution)
                trace(g.lines[7], "#a6a7c4", 1.1);
            if (s.editChannel === 'Right')
                trace(g.lines[1], StudioTheme.teal, 2.1);
            else {
                var a = g.lines[0] || [], bb = g.lines[1] || [], different = false;
                for (var c = 0; c < Math.min(a.length, bb.length); c += 4) {
                    if (Math.abs(a[c] - bb[c]) > 0.02) {
                        different = true;
                        break;
                    }
                }
                if (different)
                    trace(bb, "#83c9ce", 1.6, [4, 3]);
                trace(a, StudioTheme.gold, 2.25);
            }
            p.restore();
        }
    }
    Repeater {
        model: g.bands
        delegate: Rectangle {
            required property int index
            required property var modelData
            width: g.selected === index ? 18 : 14
            height: width
            radius: width / 2
            x: g.xpos(modelData.frequency) - width / 2
            y: Math.max(g.chartTop, Math.min(g.chartBottom, g.ypos(modelData.gain))) - height / 2
            color: modelData.enabled === false ? StudioTheme.raised : StudioTheme.bandColor(index)
            border.width: g.selected === index ? 2 : 1
            border.color: g.selected === index ? StudioTheme.text : StudioTheme.background
            Text {
                anchors.centerIn: parent
                text: index + 1
                font.pixelSize: 9
                font.weight: Font.Bold
                color: modelData.enabled === false ? StudioTheme.secondary : StudioTheme.background
            }
        }
    }
    MouseArea {
        id: surface
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        property int dragging: -1
        property int pressedIndex: -1
        property real anchorX
        property real anchorY
        property bool inGesture: false
        function finish() {
            if (inGesture)
                g.host.act('endGesture');
            inGesture = false;
            dragging = -1;
        }
        onPressed: function (m) {
            pressedIndex = g.at(m.x, m.y);
            anchorX = m.x;
            anchorY = m.y;
            dragging = -1;
            if (pressedIndex >= 0) {
                g.host.setValue('selected', pressedIndex);
                g.showEditor = true;
            }
            if (m.button === Qt.RightButton) {
                if (pressedIndex >= 0)
                    nodeMenu.popup();
                return;
            }
            if (pressedIndex >= 0 && !s.locked)
                dragging = pressedIndex;
        }
        onPositionChanged: function (m) {
            g.hoveredBand = g.at(m.x, m.y);
            if (dragging < 0 || !pressed || s.locked)
                return;
            if (!inGesture && Math.abs(m.x - anchorX) + Math.abs(m.y - anchorY) < 2)
                return;
            if (!inGesture) {
                g.host.act('beginGesture');
                inGesture = true;
            }
            g.host.act('band', {
                index: dragging,
                frequency: Math.round(g.frequency(m.x)),
                gain: Math.round(10 * g.gain(m.y)) / 10
            });
        }
        onReleased: finish()
        onCanceled: finish()
        onExited: g.hoveredBand = -1
        Timer {
            id: lineClick
            interval: Qt.styleHints.mouseDoubleClickInterval + 10
            property real frequency: 1000
            property real gain: 0
            onTriggered: if (!s.locked) {
                g.host.act("addBand", {
                    frequency: frequency,
                    gain: gain
                });
                g.showEditor = true;
            }
        }
        onClicked: function (m) {
            if (m.button !== Qt.LeftButton || pressedIndex >= 0 || s.locked || m.x < g.chartLeft || m.x > g.chartRight)
                return;
            var values = g.lines[s.editChannel === "Right" ? 1 : 0] || [];
            var idx = Math.round((m.x - g.chartLeft) / (g.chartRight - g.chartLeft) * (values.length - 1));
            if (idx >= 0 && idx < values.length && Math.abs(m.y - g.ypos(values[idx])) < 4) {
                lineClick.frequency = Math.round(g.frequency(m.x));
                lineClick.gain = Math.round(g.gain(m.y) * 10) / 10;
                lineClick.restart();
            }
        }
        onDoubleClicked: function (m) {
            lineClick.stop();
            if (!s.locked && m.button === Qt.LeftButton && pressedIndex < 0 && m.x >= g.chartLeft && m.x <= g.chartRight && m.y >= g.chartTop && m.y <= g.chartBottom) {
                g.host.act('addBand', {
                    frequency: Math.round(g.frequency(m.x)),
                    gain: Math.round(g.gain(m.y) * 10) / 10
                });
                g.showEditor = true;
            }
        }
        onWheel: function (w) {
            var idx = g.at(w.x, w.y);
            if (idx >= 0 && !s.locked) {
                var scale = w.modifiers & Qt.ShiftModifier ? .025 : .1;
                g.host.act('beginGesture');
                g.host.act('band', {
                    index: idx,
                    q: Math.max(.1, Math.min(50, g.bands[idx].q * Math.exp(Math.sign(w.angleDelta.y) * scale)))
                });
                g.host.act('endGesture');
                w.accepted = true;
            } else if (w.modifiers & Qt.ControlModifier) {
                g.zoom(w.angleDelta.y > 0);
                w.accepted = true;
            } else
                w.accepted = false;
        }
        Menu {
            id: nodeMenu
            MenuItem {
                text: "Delete band"
                enabled: !s.locked
                onTriggered: g.host.act('deleteBand', surface.pressedIndex)
            }
        }
    }
    Rectangle {
        visible: g.hoveredBand >= 0 && g.hoveredBand < g.bands.length && !surface.pressed
        x: Math.max(g.chartLeft, Math.min(g.chartRight - width, surface.mouseX + 12))
        y: Math.max(g.chartTop, Math.min(g.chartBottom - height, surface.mouseY - 30))
        width: tip.implicitWidth + 14
        height: 22
        radius: 4
        color: StudioTheme.raised
        border.color: StudioTheme.line
        Text {
            id: tip
            anchors.centerIn: parent
            color: StudioTheme.text
            font.pixelSize: 10
            text: {
                var b = g.bands[g.hoveredBand];
                return b ? StudioTheme.hz(b.frequency) + "   " + StudioTheme.db(b.gain) + " dB   Q " + Number(b.q).toFixed(2) : "";
            }
        }
    }
    BandEditor {
        host: g.host
        visible: g.showEditor && g.selected >= 0 && g.selected < g.bands.length
        x: Math.max(0, Math.min(parent.width - width, (parent.width - width) / 2 + g.editorDX))
        y: Math.max(0, Math.min(parent.height - height, parent.height - height - 38 + g.editorDY))
        onMoved: function (dx, dy) {
            g.editorDX = x + dx - (parent.width - width) / 2;
            g.editorDY = y + dy - (parent.height - height - 38);
        }
        onHideRequested: g.showEditor = false
    }
}
