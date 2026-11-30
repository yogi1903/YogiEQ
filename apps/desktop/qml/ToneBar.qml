import QtQuick
import QtQuick.Controls

Rectangle {
    id: bar
    required property var host
    signal dismiss()
    readonly property var s: host.s
    readonly property bool compact: width < 840
    readonly property bool editable: !s.locked && !s.bypass
    readonly property color aqua: "#83c2c6"
    readonly property real frequency: Number(s.toneFrequency || 1000)
    readonly property real level: Number(s.toneLevel === undefined ? -20 : s.toneLevel)
    implicitHeight: Math.max(50, groups.height + 14)
    radius: 13
    border.color: "#252b35"
    gradient: Gradient {
        GradientStop { position: 0; color: "#1e2530" }
        GradientStop { position: 1; color: "#171d26" }
    }

    function change(key, value) {
        if (editable)
            host.setValue(key, value)
    }
    function hzLabel(hz) {
        return hz < 1000 ? Math.round(hz) + " Hz" : (hz / 1000).toFixed(2) + " kHz"
    }
    function advanceFrequency(semitones) {
        change("toneFrequency", Math.round(Math.max(20, Math.min(20000,
            frequency * Math.pow(2, semitones / 12)))))
    }

    component Caption: Text {
        color: "#a0b0b8"
        font.pixelSize: 9
        font.bold: true
        font.letterSpacing: 1
        font.capitalization: Font.AllUppercase
    }
    component Segment: Rectangle {
        id: segment
        required property string setting
        required property var choices
        required property var labels
        property var widths
        property string defaultChoice: choices[0]
        readonly property string choice: bar.s[setting] || defaultChoice
        radius: 16
        color: "#0c1017"
        border.color: "#262c34"
        width: segments.width + 6
        height: 31
        Row {
            id: segments
            anchors.centerIn: parent
            spacing: 1
            Repeater {
                model: segment.choices
                delegate: AbstractButton {
                    id: part
                    required property string modelData
                    required property int index
                    property bool selected: segment.choice === modelData
                    width: segment.widths[index] * (bar.compact ? 0.86 : 1)
                    height: 25
                    text: segment.labels[index]
                    enabled: bar.editable
                    Accessible.name: (segment.setting === "toneWave" ? "Waveform" :
                        segment.setting === "toneBandwidth" ? "Noise bandwidth" : "Tone channel") + " " + modelData
                    onClicked: bar.change(segment.setting, modelData)
                    background: Rectangle {
                        radius: height / 2
                        color: part.selected ? bar.aqua : part.hovered ? "#272e38" : "transparent"
                        border.width: part.activeFocus ? 1 : 0
                        border.color: "#c6ebed"
                    }
                    contentItem: Text {
                        text: part.text
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        font.pixelSize: 11
                        font.weight: part.selected ? Font.DemiBold : Font.Medium
                        color: part.selected ? "#101a20" : "#bbc0c9"
                    }
                }
            }
        }
    }

    Flow {
        id: groups
        x: bar.width > 920 ? Math.min(48, (bar.width - 920) / 2 + 3) : 9
        width: bar.width - x - 9
        anchors.verticalCenter: parent.verticalCenter
        spacing: bar.compact ? 4 : 8
        height: childrenRect.height
        Row {
            height: 34
            spacing: bar.compact ? 4 : 7
            Caption {
                visible: !bar.compact
                anchors.verticalCenter: parent.verticalCenter
                text: "Tone"
                color: "#91b9bc"
            }
            AbstractButton {
                id: play
                objectName: "tonePlay"
                width: 34
                height: 34
                text: bar.s.tone ? "Pause test tone" : "Play test tone"
                enabled: bar.editable
                Accessible.name: text
                ToolTip.text: text
                ToolTip.visible: hovered
                ToolTip.delay: 550
                onClicked: bar.change("tone", !bar.s.tone)
                background: Rectangle {
                    radius: 17
                    color: bar.s.tone ? bar.aqua : play.hovered ? "#45626b" : "#2b3c46"
                    border.color: play.activeFocus ? "#e1fbff" : "#47636e"
                }
                contentItem: Item {
                    Row {
                        visible: !!bar.s.tone
                        anchors.centerIn: parent
                        spacing: 2
                        Rectangle { width: 2; height: 9; color: "#1c353a"; radius: .6 }
                        Rectangle { width: 2; height: 9; color: "#1c353a"; radius: .6 }
                    }
                    Canvas {
                        visible: !bar.s.tone
                        width: 11
                        height: 12
                        anchors.centerIn: parent
                        onPaint: {
                            const ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            ctx.beginPath()
                            ctx.moveTo(2, 1)
                            ctx.lineTo(10, 6)
                            ctx.lineTo(2, 11)
                            ctx.closePath()
                            ctx.fillStyle = "#c2e2e4"
                            ctx.fill()
                        }
                    }
                }
            }
            Rectangle {
                id: frequencyBox
                objectName: "toneFrequency"
                anchors.verticalCenter: parent.verticalCenter
                width: bar.compact ? 66 : 77
                height: 28
                radius: 5
                color: "#0c1016"
                border.color: frequencyEntry.activeFocus ? bar.aqua : "#303541"
                property bool entering: false
                activeFocusOnTab: bar.editable && !entering
                Accessible.role: Accessible.SpinBox
                Accessible.name: "Tone frequency, " + bar.hzLabel(bar.frequency)
                function editFrequency() {
                    entering = true
                    frequencyEntry.text = String(Math.round(bar.frequency))
                    frequencyEntry.forceActiveFocus()
                    frequencyEntry.selectAll()
                }
                Keys.onReturnPressed: editFrequency()
                Keys.onSpacePressed: editFrequency()
                Keys.onUpPressed: function(event) {
                    bar.advanceFrequency(event.modifiers & Qt.ShiftModifier ? .1 : 1)
                }
                Keys.onDownPressed: function(event) {
                    bar.advanceFrequency(event.modifiers & Qt.ShiftModifier ? -.1 : -1)
                }
                Text {
                    visible: !frequencyBox.entering
                    anchors.centerIn: parent
                    text: bar.hzLabel(bar.frequency)
                    font.family: "monospace"
                    font.pixelSize: 11
                    color: "#e0e6e9"
                }
                TextInput {
                    id: frequencyEntry
                    anchors.fill: parent
                    leftPadding: 4
                    rightPadding: 4
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    visible: frequencyBox.entering
                    activeFocusOnTab: bar.editable
                    enabled: bar.editable
                    color: "#e0e6e9"
                    selectionColor: bar.aqua
                    selectedTextColor: "#0c1619"
                    font.pixelSize: 11
                    Accessible.name: "Tone frequency in hertz"
                    onEditingFinished: {
                        if (frequencyBox.entering) {
                            const m = text.trim().match(/^(\d+(?:\.\d+)?)\s*(k(?:hz)?|hz)?$/i)
                            if (m)
                                bar.change("toneFrequency", Math.max(20, Math.min(20000,
                                    Number(m[1]) * ((m[2] || "").toLowerCase().startsWith("k") ? 1000 : 1))))
                            frequencyBox.entering = false
                        }
                    }
                    Keys.onEscapePressed: frequencyBox.entering = false
                }
                MouseArea {
                    id: sweep
                    anchors.fill: parent
                    enabled: bar.editable && !frequencyBox.entering
                    cursorShape: pressed ? Qt.SizeHorCursor : Qt.PointingHandCursor
                    hoverEnabled: true
                    ToolTip.text: "Drag or scroll to sweep. Click to enter a frequency."
                    ToolTip.visible: containsMouse && !pressed
                    ToolTip.delay: 700
                    property real startX
                    property real startY
                    property real startHz
                    property bool dragged
                    onPressed: function(m) {
                        startX = m.x
                        startY = m.y
                        startHz = bar.frequency
                        dragged = false
                        bar.host.act("beginGesture")
                    }
                    onPositionChanged: function(m) {
                        if (!pressed)
                            return
                        const distance = (m.x - startX) + (startY - m.y)
                        if (Math.abs(distance) > 3)
                            dragged = true
                        if (dragged)
                            bar.change("toneFrequency", Math.round(Math.max(20, Math.min(20000,
                                startHz * Math.pow(2, distance / (m.modifiers & Qt.ShiftModifier ? 450 : 90))))))
                    }
                    onReleased: {
                        bar.host.act("endGesture")
                        if (!dragged)
                            frequencyBox.editFrequency()
                    }
                    onCanceled: bar.host.act("endGesture")
                    onWheel: function(w) {
                        bar.advanceFrequency(w.angleDelta.y / 120 * (w.modifiers & Qt.ShiftModifier ? .1 : 1))
                        w.accepted = true
                    }
                }
            }
        }
        Row {
            height: 34
            spacing: 5
            Item {
                id: levelSlider
                objectName: "toneLevel"
                width: bar.compact ? 70 : 102
                height: parent.height
                readonly property real thumb: Math.pow(Math.max(0, Math.min(1, (bar.level + 90) / 90)), 1.75)
                activeFocusOnTab: bar.editable
                Accessible.role: Accessible.Slider
                Accessible.name: "Test tone level"
                Keys.onLeftPressed: bar.change("toneLevel", Math.max(-90, bar.level - .5))
                Keys.onRightPressed: bar.change("toneLevel", Math.min(0, bar.level + .5))
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width
                    height: 10
                    radius: 4
                    color: "#090d13"
                    Rectangle {
                        x: 3
                        width: (parent.width - 6) * levelSlider.thumb
                        height: 3
                        anchors.verticalCenter: parent.verticalCenter
                        radius: 2
                        color: "#538f98"
                    }
                }
                Rectangle {
                    x: (parent.width - width) * levelSlider.thumb
                    anchors.verticalCenter: parent.verticalCenter
                    width: 17
                    height: 17
                    radius: 9
                    color: "#b9e5e6"
                    border.width: 2
                    border.color: levelSlider.activeFocus ? "#efffff" : "#578b94"
                }
                MouseArea {
                    anchors.fill: parent
                    enabled: bar.editable
                    property real startX
                    property real startDb
                    function update(m) {
                        const ratio = Math.min(1, Math.max(0, (m.x - 8) / (width - 16)))
                        const db = m.modifiers & Qt.ShiftModifier ? startDb + (m.x - startX) * .08
                            : -90 + 90 * Math.pow(ratio, 1 / 1.75)
                        bar.change("toneLevel", Math.max(-90, Math.min(0, Math.round(db * 10) / 10)))
                    }
                    onPressed: function(m) {
                        startX = m.x
                        startDb = bar.level
                        bar.host.act("beginGesture")
                        update(m)
                    }
                    onPositionChanged: function(m) { if (pressed) update(m) }
                    onReleased: bar.host.act("endGesture")
                    onCanceled: bar.host.act("endGesture")
                    onDoubleClicked: bar.change("toneLevel", -20)
                    onWheel: function(w) {
                        bar.change("toneLevel", Math.max(-90, Math.min(0, bar.level + Math.sign(w.angleDelta.y)
                            * (w.modifiers & Qt.ShiftModifier ? .1 : .5))))
                        w.accepted = true
                    }
                }
            }
            Text {
                width: bar.compact ? 43 : 63
                anchors.verticalCenter: parent.verticalCenter
                text: bar.level.toFixed(1) + " dB"
                font.family: "monospace"
                font.pixelSize: bar.compact ? 9 : 10
                color: "#c8d0d9"
            }
        }
        Item {
            width: wave.width
            height: 34
            Segment {
                id: wave
                anchors.verticalCenter: parent.verticalCenter
                setting: "toneWave"
                choices: ["Sine", "Pink noise"]
                labels: ["Sine", "Pink"]
                widths: [49, 48]
            }
        }
        Row {
            height: 34
            spacing: 4
            Segment {
                anchors.verticalCenter: parent.verticalCenter
                setting: "toneBandwidth"
                choices: ["Full", "1 octave", "1/3 octave"]
                labels: ["Full", "1", "⅓"]
                widths: [41, 32, 36]
            }
            Caption {
                visible: !bar.compact
                anchors.verticalCenter: parent.verticalCenter
                text: "Oct"
            }
        }
        Item {
            width: channels.width
            height: 34
            Segment {
                id: channels
                anchors.verticalCenter: parent.verticalCenter
                setting: "toneChannel"
                defaultChoice: "Both"
                choices: ["Left", "Both", "Right"]
                labels: ["L", "Both", "R"]
                widths: [31, 52, 31]
            }
        }
        Row {
            height: 34
            spacing: bar.compact ? 0 : 2
            Repeater {
                model: 4
                delegate: AbstractButton {
                    id: correction
                    required property int index
                    width: bar.compact ? 26 : 30
                    height: 30
                    anchors.verticalCenter: parent.verticalCenter
                    readonly property bool broad: index % 2 === 0
                    readonly property bool heardPeak: index < 2
                    readonly property string tip: "I hear a " + (broad ? "broad " : "narrow ") + (heardPeak ? "peak" : "dip")
                    objectName: "toneCorrect" + index
                    Accessible.name: tip
                    ToolTip.text: tip
                    ToolTip.visible: hovered
                    ToolTip.delay: 400
                    enabled: bar.editable
                    onClicked: bar.host.act(heardPeak ? "tonePeak" : "toneDip", { broad: broad })
                    background: Rectangle {
                        radius: 7
                        color: correction.hovered || correction.activeFocus ? "#303a47" : "#202630"
                    }
                    contentItem: Item {
                        Glyph {
                            anchors.centerIn: parent
                            width: correction.broad ? 15 : 12
                            height: correction.broad ? 8 : 13
                            symbol: "peq"
                            ink: "#d7e0e7"
                            rotation: correction.heardPeak ? 0 : 180
                        }
                    }
                }
            }
        }
        AbstractButton {
            id: closeButton
            parent: bar.width >= 965 ? bar : groups
            anchors.right: parent === bar ? parent.right : undefined
            anchors.rightMargin: 9
            anchors.verticalCenter: parent === bar ? parent.verticalCenter : undefined
            objectName: "closeTone"
            width: 28
            height: 34
            Accessible.name: "Close tone generator"
            onClicked: bar.dismiss()
            ToolTip.text: "Close tone generator"
            ToolTip.visible: hovered
            ToolTip.delay: 500
            background: Rectangle {
                radius: 12
                color: closeButton.hovered || closeButton.activeFocus ? "#333b45" : "transparent"
            }
            contentItem: Item {
                Glyph {
                    anchors.centerIn: parent
                    width: 15
                    height: 15
                    symbol: "close"
                    ink: "#d0dbe4"
                }
            }
        }
    }
}
