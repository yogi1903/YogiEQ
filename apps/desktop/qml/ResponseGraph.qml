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
    property real chartLeft: 1
    property real chartRight: width - 1
    property real chartTop: 1
    property real chartBottom: height - 27
    readonly property bool hasMeasurement: !!s.measurementName
    readonly property bool measurementVisible: hasMeasurement && s.displayMeasured !== false
    readonly property bool toneOpen: host.toneOpen === true
    property bool individualCurve: false
    readonly property real editorBaseX: toneOpen ? width * 0.146 : (width - editor.width) / 2
    readonly property real editorBaseY: height - editor.height - (toneOpen ? 130 : 39)
    readonly property bool showToneCursor: !!s.tone
    readonly property var spectrum: s.spectrumEnabled !== false ? (s.spectrumDb || []) : []
    onIndividualCurveChanged: grid.requestPaint()
    onSpectrumChanged: spectrumCanvas.requestPaint()
    function bandY(index) {
        var b = bands[index];
        return Math.max(chartTop + 4, Math.min(chartBottom, ypos(b.gain)));
    }
    function axisFrequency(f) {
        return f >= 1000 ? (f / 1000).toFixed(2) + " kHz" : Math.round(f) + " Hz";
    }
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
            var b = bands[i], dx = x - xpos(b.frequency), dy = y - bandY(i);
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
        gradient: Gradient {
            GradientStop { position: 0; color: "#1a1e31" }
            GradientStop { position: 1; color: "#0f1220" }
        }
    }
    Canvas {
        id: spectrumCanvas
        anchors.fill: parent
        onPaint: {
            var p = getContext("2d");
            p.reset();
            var a = g.spectrum;
            if (!a || a.length < 2) return;
            var bottom = height - 1, w = g.chartRight - g.chartLeft;
            p.beginPath();
            p.moveTo(g.chartLeft, bottom);
            for (var i = 0; i < a.length; ++i) {
                var value = isFinite(a[i]) ? Math.max(0, Math.min(1, (a[i] + 90) / 90)) : 0;
                p.lineTo(g.chartLeft + i * w / (a.length - 1), bottom - value * (bottom - g.chartTop) * .65);
            }
            p.lineTo(g.chartRight, bottom);
            p.closePath();
            p.fillStyle = "rgba(170,185,204,0.042)";
            p.fill();
            p.strokeStyle = "rgba(170,185,204,0.075)";
            p.lineWidth = 1;
            p.stroke();
        }
    }
    Canvas {
        id: grid
        anchors.fill: parent
        onPaint: {
            var p = getContext("2d");
            p.reset();
            var left = g.chartLeft, right = g.chartRight, top = g.chartTop, bottom = g.chartBottom;
            if (right <= left || bottom <= top) return;
            function line(x, y, x2, y2, color) {
                p.lineWidth = 1;
                p.strokeStyle = color;
                p.beginPath();
                p.moveTo(x, y);
                p.lineTo(x2, y2);
                p.stroke();
            }
            var markers = [20,30,40,50,60,70,80,90,100,200,300,400,500,600,700,800,900,1000,
                           2000,3000,4000,5000,6000,7000,8000,9000,10000,20000];
            var labels = width > 820 ? [20,30,40,50,60,70,80,100,200,300,400,500,600,800,1000,2000,3000,4000,5000,6000,8000,10000,20000]
                                    : [20,30,50,70,100,200,300,500,800,1000,2000,3000,5000,8000,10000,20000];
            var i, x, major;
            for (i = 1; i < markers.length - 1; ++i) {
                x = Math.floor(g.xpos(markers[i])) + .5;
                major = markers[i] === 100 || markers[i] === 1000 || markers[i] === 10000;
                line(x, top, x, height - 1, major ? "rgba(161,172,189,.19)" : "rgba(155,166,183,.071)");
            }
            var spacing = g.span <= 5 ? 1 : g.span <= 10 ? 2.5 : g.span <= 20 ? 5 : g.span <= 40 ? 10 : 15;
            for (var value = -g.span; value <= g.span + .01; value += spacing) {
                var yy = Math.floor(g.ypos(value)) + .5;
                line(left, yy, right, yy, value === 0 ? "#50535c" : "rgba(154,167,186,.085)");
            }
            function trace(a, color, lw, dash, fill) {
                if (!a || a.length < 2) return;
                p.strokeStyle = color;
                p.lineWidth = lw;
                p.lineJoin = "round";
                p.lineCap = "round";
                p.setLineDash(dash || []);
                p.beginPath();
                var started = false;
                for (var j = 0; j < a.length; ++j) {
                    if (a[j] === null || !isFinite(a[j])) {
                        started = false;
                        continue;
                    }
                    var xx = left + (right - left) * j / (a.length - 1);
                    if (started) p.lineTo(xx, g.ypos(a[j]));
                    else p.moveTo(xx, g.ypos(a[j]));
                    started = true;
                }
                p.stroke();
                if (fill) {
                    p.lineTo(right, g.ypos(0));
                    p.lineTo(left, g.ypos(0));
                    p.closePath();
                    p.fillStyle = fill; p.fill();
                }
                p.setLineDash([]);
            }
            p.save();
            p.beginPath(); p.rect(left, top, right - left, height - top - 1); p.clip();
            var lower = g.lines[4] || [], upper = g.lines[5] || [];
            if (g.measurementVisible && s.displayBounds !== false && lower.length > 1 && lower.length === upper.length) {
                p.beginPath();
                for (var j = 0; j < upper.length; j++) {
                    x = left + (right - left) * j / (upper.length - 1);
                    if (j === 0) p.moveTo(x, g.ypos(upper[j]));
                    else p.lineTo(x, g.ypos(upper[j]));
                }
                for (var k = lower.length - 1; k >= 0; k--)
                    p.lineTo(left + (right - left) * k / (lower.length - 1), g.ypos(lower[k]));
                p.closePath(); p.fillStyle = "rgba(191,187,185,.37)"; p.fill();
            }
            if (g.measurementVisible && s.displayOriginal) trace(g.lines[2], "#918ca6", 1.2);
            trace(g.lines[6], "#a9b8d4", 1.2, [4,3]);
            if (s.convolution) trace(g.lines[7], "#9b9bb5", 1);
            if (g.measurementVisible) {
                trace(g.lines[3], StudioTheme.accent, 2.2);
            } else {
                var a = g.lines[0] || [], b = g.lines[1] || [], split = false;
                for (var c = 0; c < Math.min(a.length, b.length); c += 3) {
                    if (Math.abs(a[c] - b[c]) > .02) { split = true; break; }
                }
                if (split && s.editChannel === "Both") trace(b, "#cc8d94", 1.3, [4,3]);
                trace(s.editChannel === "Right" ? b : a, StudioTheme.accent, 2.2, [], "rgba(165,168,255,.12)");
            }
            if ((g.individualCurve || g.measurementVisible) && g.selected >= 0)
                trace(g.lines[9], StudioTheme.bandColor(g.selected), 1);
            trace(g.lines[8], "#c5b0ea", 1.6, [5,4]);
            p.restore();

            p.font = "9px monospace";
            p.textBaseline = "middle";
            p.textAlign = "left"; p.fillStyle = "#b5b8c1";
            for (value = -g.span; value <= g.span + .01; value += spacing) {
                p.fillText((value > 0 ? "+" : "") + Number(value.toFixed(1)) + " dB", left + 6, Math.max(9, g.ypos(value)));
            }
            for (i = 0; i < labels.length; ++i) {
                var f = labels[i];
                p.textAlign = i === 0 ? "left" : i === labels.length - 1 ? "right" : "center";
                x = i === 0 ? left + 13 : i === labels.length - 1 ? right - 10 : g.xpos(f);
                p.fillText(f >= 1000 ? (f / 1000) + "k" : String(f), x, height - 11);
            }
            p.strokeStyle = "#393d46"; p.lineWidth = 1;
            p.strokeRect(.5, .5, width - 1, height - 1);
        }
    }
    Repeater {
        model: g.bands
        delegate: Item {
            required property int index
            required property var modelData
            readonly property bool selected: g.selected === index
            readonly property color ink: modelData.enabled === false ? "#646b75" : StudioTheme.bandColor(index)
            width: selected ? 17 : 11
            height: width
            x: g.xpos(modelData.frequency) - width / 2
            y: g.bandY(index) - height / 2
            Rectangle {
                anchors.fill: parent
                radius: width / 2
                visible: selected
                color: "#222f36"
                border.width: 1
                border.color: Qt.lighter(parent.ink, 1.3)
            }
            Rectangle {
                anchors.centerIn: parent
                width: selected ? 12 : 10
                height: width; radius: width / 2
                color: parent.ink
                Text {
                    anchors.centerIn: parent
                    text: index + 1; font.pixelSize: index < 9 ? 7 : 5
                    font.bold: true; color: "#15151c"
                }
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
        property bool sweeping: false
        cursorShape: g.hoveredBand >= 0 ? (pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor) : Qt.CrossCursor
        function finish() {
            if (inGesture)
                g.host.act('endGesture');
            inGesture = false;
            dragging = -1;
            sweeping = false;
        }
        onPressed: function (m) {
            pressedIndex = g.at(m.x, m.y);
            anchorX = m.x;
            anchorY = m.y;
            dragging = -1;
            if (m.button === Qt.RightButton) {
                if (pressedIndex >= 0 && !s.locked) {
                    g.host.act("deleteBand", pressedIndex);
                    g.hoveredBand = -1;
                }
                return;
            }
            if (pressedIndex >= 0) {
                g.host.setValue("selected", pressedIndex);
                g.showEditor = true;
                editor.collapsed = false;
                if (!s.locked) dragging = pressedIndex;
            } else if (g.toneOpen && !s.locked && m.y < g.chartBottom) {
                sweeping = true;
                g.host.setValue("toneFrequency", Math.round(g.frequency(m.x)));
            }
        }
        onPositionChanged: function (m) {
            g.hoveredBand = dragging >= 0 ? dragging : g.at(m.x, m.y);
            if (sweeping && pressed && !s.locked) {
                g.host.setValue("toneFrequency", Math.round(g.frequency(m.x)));
                return;
            }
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
            if (g.toneOpen || m.button !== Qt.LeftButton || pressedIndex >= 0 || s.locked || m.x < g.chartLeft || m.x > g.chartRight)
                return;
            var values = g.lines[g.measurementVisible ? 3 : (s.editChannel === "Right" ? 1 : 0)] || [];
            var idx = Math.round((m.x - g.chartLeft) / (g.chartRight - g.chartLeft) * (values.length - 1));
            if (idx >= 0 && idx < values.length && Math.abs(m.y - g.ypos(values[idx])) < 4) {
                lineClick.frequency = Math.round(g.frequency(m.x));
                lineClick.gain = g.measurementVisible ? 0 : Math.round(g.gain(m.y) * 10) / 10;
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
    }

    Canvas {
        id: guides
        anchors.fill: parent
        readonly property int node: g.hoveredBand < g.bands.length ? g.hoveredBand : -1
        readonly property real cx: node >= 0 ? g.xpos(g.bands[node].frequency) : -1
        readonly property real cy: node >= 0 ? g.bandY(node) : -1
        readonly property real toneX: g.showToneCursor ? g.xpos(g.s.toneFrequency || 1000) : -1
        onCxChanged: requestPaint()
        onCyChanged: requestPaint()
        onToneXChanged: requestPaint()
        onPaint: {
            var p = getContext("2d");
            p.reset();
            if (node >= 0) {
                p.strokeStyle = "rgba(187,194,205,.50)";
                p.setLineDash([3,4]); p.lineWidth = 1;
                p.beginPath();
                p.moveTo(cx, 1); p.lineTo(cx, height - 1);
                p.moveTo(1, cy); p.lineTo(width - 1, cy);
                p.stroke();
            }
            if (toneX >= 0) {
                p.strokeStyle = "#65969d"; p.setLineDash([3,4]); p.lineWidth = 1;
                p.beginPath(); p.moveTo(toneX, 1); p.lineTo(toneX, height - 1); p.stroke();
            }
        }
    }
    Rectangle {
        visible: guides.node >= 0
        x: Math.max(2, Math.min(parent.width - width - 2, guides.cx + 13))
        y: Math.max(2, Math.min(parent.height - height, guides.cy - height - 10))
        width: tip.implicitWidth + 15; height: 23; radius: 5
        color: "#151a22"; border.color: "#444954"
        Text {
            id: tip
            anchors.centerIn: parent
            color: "#e1e6ed"; font.pixelSize: 11; font.family: "monospace"; font.bold: true
            text: {
                var b = g.bands[guides.node];
                return b ? g.axisFrequency(b.frequency) + "  " + Number(b.gain).toFixed(1) + " dB  Q " + Number(b.q).toFixed(2) : "";
            }
        }
    }
    Rectangle {
        objectName: "toneCursor"
        visible: g.showToneCursor
        x: Math.max(2, Math.min(parent.width - width - 2, guides.toneX - width / 2))
        y: 48; height: 23; width: toneText.implicitWidth + 16
        radius: 5; color: "#131923"; border.color: "#46747b"
        Text {
            id: toneText
            anchors.centerIn: parent
            text: g.axisFrequency(s.toneFrequency || 1000) + "  " + (s.toneWave || "Sine")
            color: "#dfe9ee"; font.pixelSize: 11; font.family: "monospace"; font.bold: true
        }
    }
    component RoundButton: AbstractButton {
        id: button
        required property string iconName
        required property string hint
        property bool lit: false
        width: 24; height: 24
        hoverEnabled: true
        Accessible.name: hint
        ToolTip.visible: hovered
        ToolTip.text: hint
        ToolTip.delay: 550
        background: Rectangle {
            radius: width / 2
            gradient: Gradient {
                GradientStop { position: 0; color: button.lit ? StudioTheme.accent : button.hovered ? "#2c3440" : "#1c222c" }
                GradientStop { position: 1; color: button.lit ? Qt.darker(StudioTheme.accent, 1.12) : "#11161e" }
            }
        }
        contentItem: Item {
            Glyph { anchors.centerIn: parent; width: 15; height: 15; symbol: button.iconName; ink: button.lit ? "#1b190e" : "#a6acb7" }
        }
    }
    Row {
        anchors.right: parent.right; anchors.top: parent.top
        anchors.rightMargin: 9; anchors.topMargin: 9; spacing: 4
        RoundButton { iconName: "peq"; hint: "Selected band response"; lit: g.individualCurve; onClicked: g.individualCurve = !g.individualCurve }
        RoundButton { iconName: "plus"; hint: "Zoom in"; onClicked: g.zoom(true) }
        RoundButton { iconName: "minus"; hint: "Zoom out"; onClicked: g.zoom(false) }
        RoundButton { iconName: "bars"; hint: "Spectrum analyzer"; lit: s.spectrumEnabled !== false; onClicked: g.host.setValue("spectrumEnabled", !lit) }
        RoundButton { iconName: "down"; hint: "Graph display settings"; onClicked: g.host.openPage("Display") }
    }

    Rectangle {
        id: measurementPill
        visible: g.hasMeasurement
        x: 43; y: 9
        width: Math.min(g.width - 210, measureControls.implicitWidth + 14); height: 31; radius: 16
        gradient: Gradient {
            GradientStop { position: 0; color: "#222733" }
            GradientStop { position: 1; color: "#171b25" }
        }
        Row {
            id: measureControls
            anchors.centerIn: parent; spacing: 4
            Item {
                width: 20; height: 24
                Accessible.role: Accessible.Slider
                Accessible.name: "Measurement vertical offset"
                Rectangle {
                    anchors.centerIn: parent; width: 19; height: 19; radius: width / 2
                    color: "#151b26"; rotation: Math.max(-135, Math.min(135, (s.curveOffset || 0) * 3.75))
                    Rectangle { anchors.horizontalCenter: parent.horizontalCenter; y: 2; width: 1; height: 8; color: "#c9bde8" }
                }
                MouseArea {
                    anchors.fill: parent; enabled: !s.locked
                    cursorShape: Qt.SizeVerCursor
                    property real previousY
                    property real offset
                    onPressed: function(m) { previousY = m.y; offset = s.curveOffset || 0; g.host.act("beginGesture"); }
                    onPositionChanged: function(m) {
                        if (!pressed) return;
                        offset = Math.max(-36, Math.min(36, offset + (previousY - m.y) * ((m.modifiers & Qt.ShiftModifier) ? .012 : .12)));
                        previousY = m.y; g.host.setValue("curveOffset", Math.round(offset * 100) / 100);
                    }
                    onReleased: g.host.act("endGesture")
                    onCanceled: g.host.act("endGesture")
                    onDoubleClicked: g.host.setValue("curveOffset", 0)
                    onWheel: function(w) { g.host.setValue("curveOffset", (s.curveOffset || 0) + Math.sign(w.angleDelta.y) * ((w.modifiers & Qt.ShiftModifier) ? .1 : .5)); w.accepted = true; }
                    ToolTip.visible: containsMouse || pressed
                    ToolTip.text: "Vertical offset " + StudioTheme.db(s.curveOffset || 0) + " dB"
                    ToolTip.delay: 550
                    hoverEnabled: true
                }
            }
            Text {
                width: Math.min(implicitWidth + 6, 315, Math.max(30, g.width - 390))
                anchors.verticalCenter: parent.verticalCenter
                text: s.measurementName || ""; color: "#b5a9e1"; elide: Text.ElideRight
                font.pixelSize: 10; font.family: "monospace"; font.bold: true
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: g.host.editMeasurement() }
            }
            RoundButton { iconName: "eye"; hint: "Show headphone curve"; lit: g.measurementVisible; onClicked: g.host.setValue("displayMeasured", !lit) }
            RoundButton { iconName: "tone"; hint: "Overlay original response"; lit: !!s.displayOriginal; onClicked: g.host.setValue("displayOriginal", !lit) }
            RoundButton { iconName: "waves"; hint: "Show preference bounds"; lit: s.displayBounds !== false; onClicked: g.host.setValue("displayBounds", !lit) }
            RoundButton { iconName: "close"; hint: "Remove measurement"; enabled: !s.locked; onClicked: g.host.act("removeMeasurement") }
        }
    }
    BandEditor {
        id: editor
        host: g.host
        visible: g.showEditor && g.selected >= 0 && g.selected < g.bands.length
        x: Math.max(0, Math.min(parent.width - width, g.editorBaseX + g.editorDX))
        y: Math.max(8, Math.min(parent.height - height, g.editorBaseY + g.editorDY))
        onMoved: function(dx, dy) {
            g.editorDX = x + dx - g.editorBaseX;
            g.editorDY = y + dy - g.editorBaseY;
        }
    }
}
