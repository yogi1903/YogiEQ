import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: panel
    required property var host
    readonly property var s: host.s
    property string page: ""
    property string deviceChoice: ""
    property bool sharedChoice: false
    property int bitChoice: 0
    property int latencyChoice: 30
    property int holdChoice: 0
    property string periodChoice: "Auto"
    property string memoryChoice: "Ask"
    property bool diagnosticsChoice: false
    function loadOutput(id) {
        var all = s.deviceOptions || {};
        var settings = all[id] || {};
        var current = id === String(s.device || "");
        deviceChoice = id;
        sharedChoice = settings.shared === undefined ? (current && !!s.shared) : !!settings.shared;
        bitChoice = Number(settings.bits === undefined ? (s.bits || 0) : settings.bits);
        latencyChoice = Number(settings.latencyMs || s.latencyMs || 30);
        holdChoice = Number(settings.holdSeconds === undefined ? (s.holdSeconds || 0) : settings.holdSeconds);
        periodChoice = String(settings.period || s.period || "Auto");
        memoryChoice = String(settings.presetMemory || s.presetMemory || "Ask");
        diagnosticsChoice = !!(settings.diagnostics || s.diagnostics);
    }
    function resetOutput() {
        loadOutput(String(s.device || ""));
    }
    signal browse(string action)
    width: Math.min(390, parent.width - 20)
    height: Math.min(parent.height - 72, body.implicitHeight + 98)
    x: parent.width - width - 12
    y: 55
    padding: 16
    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    background: Rectangle {
        color: "#1c2229"
        radius: 8
        border.color: "#47515a"
    }
    function selectPage(name) {
        page = name;
        if (name === 'Output')
            resetOutput();
        open();
    }
    component Section: LabelSmall {
        Layout.topMargin: 9
    }
    component Detail: Text {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: StudioTheme.secondary
        font.pixelSize: 12
        lineHeight: 1.2
    }
    component Toggle: CheckBox {
        Layout.fillWidth: true
        font.pixelSize: 13
    }
    component Choice: ComboBox {
        Layout.fillWidth: true
        font.pixelSize: 13
        implicitHeight: 34
    }
    component BoxNumber: TextField {
        id: box
        property real number: 0
        property real minimum: -1000000
        property real maximum: 1000000
        property bool integral: false
        signal acceptedNumber(real n)
        Layout.fillWidth: true
        implicitHeight: 32
        selectByMouse: true
        Binding {
            target: box
            property: "text"
            value: String(box.number)
            when: !box.activeFocus
        }
        onEditingFinished: {
            var n = Number(text);
            if (Number.isFinite(n))
                acceptedNumber(Math.min(maximum, Math.max(minimum, integral ? Math.round(n) : n)));
            focus = false;
        }
    }
    contentItem: ColumnLayout {
        spacing: 10
        RowLayout {
            Layout.fillWidth: true
            Text {
                text: panel.page
                font.pixelSize: 20
                font.weight: Font.DemiBold
                color: StudioTheme.text
            }
            Item {
                Layout.fillWidth: true
            }
            Tool {
                glyph: 'close'
                quiet: true
                hint: 'Close'
                onClicked: panel.close()
            }
        }
        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: StudioTheme.line
        }
        ScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ColumnLayout {
                id: body
                width: scroll.availableWidth
                spacing: 6
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: panel.page === "Output"
                    Section {
                        text: "PLAYBACK DEVICE"
                    }
                    Choice {
                        id: outChoice
                        model: studio.devices
                        textRole: "name"
                        valueRole: "id"
                        currentIndex: {
                            var items = studio.devices || [];
                            for (var i = 0; i < items.length; i++)
                                if (String(items[i].id) === panel.deviceChoice)
                                    return i;
                            return -1;
                        }
                        displayText: currentIndex < 0 ? "Choose output" : currentText
                        onActivated: panel.loadOutput(String(currentValue))
                    }
                    Toggle {
                        text: "Use the shared OS mixer"
                        checked: panel.sharedChoice
                        onClicked: panel.sharedChoice = checked
                    }
                    Detail {
                        text: panel.sharedChoice ? "Playback follows the system mixer format." : "Request exclusive output at the negotiated stream rate."
                    }
                    Section {
                        text: "DEVICE FORMAT AND TIMING"
                    }
                    RowLayout {
                        Detail {
                            text: "Output bit depth"
                        }
                        Choice {
                            Layout.maximumWidth: 136
                            enabled: !panel.sharedChoice
                            model: ["Automatic", "16 bit", "24 bit", "32 bit"]
                            currentIndex: Math.max(0, [0, 16, 24, 32].indexOf(panel.bitChoice))
                            onActivated: panel.bitChoice = [0, 16, 24, 32][currentIndex]
                        }
                    }
                    RowLayout {
                        Detail {
                            text: "Target latency"
                        }
                        Choice {
                            Layout.maximumWidth: 136
                            model: ["20 ms", "30 ms", "50 ms", "80 ms"]
                            currentIndex: Math.max(0, [20, 30, 50, 80].indexOf(panel.latencyChoice))
                            onActivated: panel.latencyChoice = [20, 30, 50, 80][currentIndex]
                        }
                    }
                    RowLayout {
                        Detail {
                            text: "Device period"
                        }
                        Choice {
                            Layout.maximumWidth: 136
                            model: ["Auto", "2", "5", "10", "20"]
                            currentIndex: Math.max(0, model.indexOf(panel.periodChoice))
                            displayText: currentText === "Auto" ? currentText : currentText + " ms"
                            onActivated: panel.periodChoice = currentText
                        }
                    }
                    RowLayout {
                        Detail {
                            text: "Hold after playback (s)"
                        }
                        BoxNumber {
                            Layout.maximumWidth: 136
                            number: panel.holdChoice
                            minimum: 0
                            maximum: 600
                            integral: true
                            onAcceptedNumber: function (n) {
                                panel.holdChoice = n;
                            }
                        }
                    }
                    RowLayout {
                        Detail {
                            text: "Device preset memory"
                        }
                        Choice {
                            Layout.maximumWidth: 136
                            model: ["Ask", "Remember", "Never"]
                            currentIndex: Math.max(0, model.indexOf(panel.memoryChoice))
                            onActivated: panel.memoryChoice = currentText
                        }
                    }
                    Toggle {
                        text: "Show transport diagnostics"
                        checked: panel.diagnosticsChoice
                        onClicked: panel.diagnosticsChoice = checked
                    }
                    RowLayout {
                        Tool {
                            text: "Apply output"
                            strong: true
                            enabled: panel.deviceChoice.length > 0
                            onClicked: panel.host.act('configureDevice', {
                                device: panel.deviceChoice,
                                shared: panel.sharedChoice,
                                bits: panel.bitChoice,
                                latencyMs: panel.latencyChoice,
                                holdSeconds: panel.holdChoice,
                                period: panel.periodChoice,
                                presetMemory: panel.memoryChoice,
                                diagnostics: panel.diagnosticsChoice
                            })
                        }
                        Tool {
                            text: "Revert"
                            onClicked: panel.resetOutput()
                        }
                    }
                    Section {
                        text: "VOLUME KEYS"
                    }
                    Toggle {
                        text: "Control YogiEQ with system volume keys"
                        checked: !!panel.s.volumeKeys
                        onClicked: panel.host.setValue('volumeKeys', checked)
                    }
                    RowLayout {
                        Detail {
                            text: "Step size (dB)"
                        }
                        BoxNumber {
                            Layout.maximumWidth: 80
                            number: panel.s.volumeStep || .5
                            minimum: .1
                            maximum: 12
                            onAcceptedNumber: function (n) {
                                panel.host.setValue('volumeStep', n);
                            }
                        }
                    }
                    Detail {
                        visible: !!panel.s.volumeKeyStatus
                        text: panel.s.volumeKeyStatus || ""
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: panel.page === "Convolution"
                    enabled: !panel.s.locked
                    Section {
                        text: "IMPULSE RESPONSE"
                    }
                    Detail {
                        text: panel.s.irName || "Choose a WAV impulse response or a ZIP containing a set of sample rates."
                    }
                    Detail {
                        visible: !!panel.s.irInfo
                        text: panel.s.irInfo || ""
                    }
                    RowLayout {
                        Tool {
                            text: "Load IR…"
                            glyph: "folder"
                            onClicked: panel.browse("loadIr")
                        }
                        Tool {
                            text: "Unload"
                            enabled: !!panel.s.irName
                            onClicked: panel.host.act("unloadIr")
                        }
                    }
                    Toggle {
                        text: "Enable convolution"
                        checked: !!panel.s.convolution
                        enabled: !!panel.s.irName
                        onClicked: panel.host.setValue("convolution", checked)
                    }
                    Toggle {
                        text: "Swap left and right"
                        checked: !!panel.s.irSwap
                        enabled: !!panel.s.irName
                        onClicked: panel.host.setValue("irSwap", checked)
                    }
                    Toggle {
                        text: "Extend highs and lows when resampling"
                        checked: panel.s.irExtend !== false
                        onClicked: panel.host.setValue("irExtend", checked)
                    }
                    Toggle {
                        text: "Allow impulse responses above 65,536 taps"
                        checked: !!panel.s.irLong
                        onClicked: panel.host.setValue("irLong", checked)
                    }
                    DropArea {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 65
                        onDropped: function (d) {
                            if (d.hasUrls && d.urls.length) {
                                panel.host.act('loadIr', d.urls[0].toString());
                                d.acceptProposedAction();
                            }
                        }
                        Rectangle {
                            anchors.fill: parent
                            color: parent.containsDrag ? "#38392d" : "#171c20"
                            radius: 5
                            border.color: StudioTheme.line
                            Text {
                                anchors.centerIn: parent
                                text: "Drop a WAV or ZIP here"
                                font.pixelSize: 12
                                color: StudioTheme.secondary
                            }
                        }
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: panel.page === "Upsampling"
                    enabled: !panel.s.locked
                    Section {
                        text: "RECONSTRUCTION FILTER"
                    }
                    Choice {
                        model: ["Off", "Low delay", "Reconstruction", "HQ", "Performance", "Ultra"]
                        currentIndex: Math.max(0, model.indexOf(panel.s.upsampleTier || 'Off'))
                        onActivated: panel.host.setValue('upsampleTier', currentText)
                    }
                    Section {
                        text: "OUTPUT RATE"
                    }
                    Choice {
                        property var rates: [88200, 96000, 176400, 192000, 352800, 384000, 705600, 768000]
                        model: ["88.2 kHz", "96 kHz", "176.4 kHz", "192 kHz", "352.8 kHz", "384 kHz", "705.6 kHz", "768 kHz"]
                        currentIndex: Math.max(0, rates.indexOf(Number(panel.s.upsampleRate || 0)))
                        onActivated: panel.host.setValue("upsampleRate", rates[currentIndex])
                    }
                    Detail {
                        visible: !!panel.s.upsamplingInfo
                        text: panel.s.upsamplingInfo || ""
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: panel.page === "Compare"
                    enabled: !panel.s.locked
                    Section {
                        text: "REFERENCE"
                    }
                    Choice {
                        model: ["No EQ"].concat(studio.presets || [])
                        currentIndex: Math.max(0, model.indexOf(panel.s.comparePreset || 'No EQ'))
                        onActivated: panel.host.setValue('comparePreset', currentText)
                    }
                    Toggle {
                        text: "Match A-weighted loudness"
                        checked: !!panel.s.match
                        onClicked: panel.host.setValue('match', checked)
                    }
                    RowLayout {
                        Detail {
                            text: "Manual offset (dB)"
                        }
                        BoxNumber {
                            Layout.maximumWidth: 90
                            number: panel.s.matchOffset || 0
                            minimum: -24
                            maximum: 24
                            onAcceptedNumber: function (n) {
                                panel.host.setValue('matchOffset', n);
                            }
                        }
                    }
                    Detail {
                        visible: !!panel.s.comparisonInfo
                        text: panel.s.comparisonInfo || ""
                    }
                    Tool {
                        text: "Hold to compare"
                        active: !!panel.s.compareHeld
                        enabled: !panel.s.bypass
                        onPressed: panel.host.setValue("compareHeld", true)
                        onReleased: panel.host.setValue("compareHeld", false)
                        onCanceled: panel.host.setValue("compareHeld", false)
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: panel.page === "Tilt"
                    enabled: !panel.s.locked
                    NumberControl {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: 100
                        title: "Slope"
                        value: panel.s.tiltDbOct || 0
                        minimum: -3
                        maximum: 3
                        step: .01
                        decimals: 2
                        unit: "dB/oct"
                        onEdited: function (n) {
                            panel.host.setValue("tiltDbOct", n);
                        }
                        onBegan: panel.host.act("beginGesture")
                        onEnded: panel.host.act("endGesture")
                    }
                    Toggle {
                        text: "Exclude midrange"
                        checked: !!panel.s.excludeMidrange
                        onClicked: panel.host.setValue('excludeMidrange', checked)
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: panel.page === "Levels"
                    RowLayout {
                        Layout.fillWidth: true
                        NumberControl {
                            Layout.fillWidth: true
                            enabled: !panel.s.locked
                            title: "Trim"
                            value: panel.s.trimDb || 0
                            minimum: -60
                            maximum: 24
                            unit: "dB"
                            onEdited: function (n) {
                                panel.host.setValue("trimDb", n);
                            }
                            onBegan: panel.host.act("beginGesture")
                            onEnded: panel.host.act("endGesture")
                        }
                        NumberControl {
                            Layout.fillWidth: true
                            enabled: !panel.s.locked
                            title: "Balance"
                            value: panel.s.balance || 0
                            minimum: -1
                            maximum: 1
                            step: .01
                            decimals: 2
                            onEdited: function (n) {
                                panel.host.setValue("balance", n);
                            }
                            onBegan: panel.host.act("beginGesture")
                            onEnded: panel.host.act("endGesture")
                        }
                    }
                    Toggle {
                        text: "Automatic headroom"
                        enabled: !panel.s.locked
                        checked: !!panel.s.ahr
                        onClicked: panel.host.setValue('ahr', checked)
                    }
                    Detail {
                        visible: panel.s.ahrReductionDb !== undefined
                        text: "Headroom reduction   " + Number(panel.s.ahrReductionDb || 0).toFixed(2) + " dB"
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: panel.page === "Tone generator"
                    enabled: !panel.s.locked && !panel.s.bypass
                    RowLayout {
                        Tool {
                            text: panel.s.tone ? "Stop tone" : "Play tone"
                            glyph: "tone"
                            active: !!panel.s.tone
                            onClicked: panel.host.setValue("tone", !panel.s.tone)
                        }
                        Item {
                            Layout.fillWidth: true
                        }
                        Choice {
                            Layout.maximumWidth: 120
                            model: ["Left", "Both", "Right"]
                            currentIndex: Math.max(0, model.indexOf(panel.s.toneChannel || 'Both'))
                            onActivated: panel.host.setValue('toneChannel', currentText)
                        }
                    }
                    RowLayout {
                        NumberControl {
                            Layout.fillWidth: true
                            title: "Frequency"
                            value: panel.s.toneFrequency || 1000
                            minimum: 20
                            maximum: 20000
                            step: 1
                            initial: 1000
                            unit: "Hz"
                            logarithmic: true
                            onEdited: function (n) {
                                panel.host.setValue("toneFrequency", n);
                            }
                            onBegan: panel.host.act("beginGesture")
                            onEnded: panel.host.act("endGesture")
                        }
                        NumberControl {
                            Layout.fillWidth: true
                            title: "Level"
                            value: panel.s.toneLevel === undefined ? -20 : panel.s.toneLevel
                            minimum: -90
                            maximum: 0
                            initial: -20
                            unit: "dB"
                            onEdited: function (n) {
                                panel.host.setValue("toneLevel", n);
                            }
                            onBegan: panel.host.act("beginGesture")
                            onEnded: panel.host.act("endGesture")
                        }
                    }
                    RowLayout {
                        Choice {
                            model: ["Sine", "Pink noise"]
                            currentIndex: Math.max(0, model.indexOf(panel.s.toneWave || 'Sine'))
                            onActivated: panel.host.setValue('toneWave', currentText)
                        }
                        Choice {
                            model: ["Full", "1 octave", "1/3 octave"]
                            currentIndex: Math.max(0, model.indexOf(panel.s.toneBandwidth || 'Full'))
                            onActivated: panel.host.setValue('toneBandwidth', currentText)
                        }
                    }
                    Section {
                        text: "CORRECT AT CURRENT FREQUENCY"
                    }
                    RowLayout {
                        Tool {
                            Layout.fillWidth: true
                            text: "I hear a peak"
                            onClicked: panel.host.act("tonePeak")
                        }
                        Tool {
                            Layout.fillWidth: true
                            text: "I hear a dip"
                            onClicked: panel.host.act("toneDip")
                        }
                    }
                }
                ColumnLayout {
                    id: fit
                    Layout.fillWidth: true
                    visible: panel.page === "AutoEQ"
                    enabled: !panel.s.locked
                    property string mode: modeChoice.currentText
                    property var args: ({
                            mode: mode,
                            minimum: low.number,
                            maximum: high.number,
                            maxBoost: boost.number,
                            maxBands: count.number
                        })
                    Section {
                        text: "CORRECTION MODE"
                    }
                    Choice {
                        id: modeChoice
                        model: ["Traditional", "Precise"]
                    }
                    Detail {
                        text: fit.mode === "Traditional" ? "Fit editable parametric bands." : "Generate a convolution impulse response."
                    }
                    Section {
                        text: "CORRECTION RANGE"
                    }
                    RowLayout {
                        Detail {
                            text: "From (Hz)"
                        }
                        BoxNumber {
                            id: low
                            number: 20
                            minimum: 20
                            maximum: 19999
                            integral: true
                            onAcceptedNumber: function (n) {
                                number = n;
                            }
                        }
                    }
                    RowLayout {
                        Detail {
                            text: "Through (Hz)"
                        }
                        BoxNumber {
                            id: high
                            number: 1000
                            minimum: 21
                            maximum: 20000
                            integral: true
                            onAcceptedNumber: function (n) {
                                number = n;
                            }
                        }
                    }
                    RowLayout {
                        Detail {
                            text: "Maximum boost (dB)"
                        }
                        BoxNumber {
                            id: boost
                            number: 6
                            minimum: 0
                            maximum: 24
                            onAcceptedNumber: function (n) {
                                number = n;
                            }
                        }
                    }
                    RowLayout {
                        visible: fit.mode === 'Traditional'
                        Detail {
                            text: "Band limit"
                        }
                        BoxNumber {
                            id: count
                            number: 8
                            minimum: 1
                            maximum: 32
                            integral: true
                            onAcceptedNumber: function (n) {
                                number = n;
                            }
                        }
                    }
                    RowLayout {
                        Tool {
                            text: "Preview fit"
                            enabled: !!panel.s.measurementName && high.number > low.number
                            onClicked: panel.host.act('previewAutoEq', fit.args)
                        }
                        Tool {
                            text: "Apply fit"
                            strong: true
                            enabled: !!panel.s.measurementName && high.number > low.number
                            onClicked: panel.host.act('autoEq', fit.args)
                        }
                    }
                    Detail {
                        visible: !panel.s.measurementName || !!panel.s.fitInfo
                        text: panel.s.measurementName ? (panel.s.fitInfo || "") : "Import or select a measurement to fit a correction."
                    }
                    Tool {
                        text: "Personalize by ear"
                        glyph: "tone"
                        quiet: true
                        onClicked: panel.selectPage('Tone generator')
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: panel.page === "Display"
                    Toggle {
                        text: "Show headphone curve"
                        checked: panel.s.displayMeasured !== false
                        onClicked: panel.host.setValue('displayMeasured', checked)
                    }
                    Toggle {
                        text: "Show original response"
                        checked: !!panel.s.displayOriginal
                        onClicked: panel.host.setValue('displayOriginal', checked)
                    }
                    Toggle {
                        text: "Show preference bounds"
                        checked: panel.s.displayBounds !== false
                        onClicked: panel.host.setValue('displayBounds', checked)
                    }
                    RowLayout {
                        Detail {
                            text: "Vertical offset (dB)"
                        }
                        BoxNumber {
                            Layout.maximumWidth: 85
                            number: panel.s.curveOffset || 0
                            minimum: -30
                            maximum: 30
                            onAcceptedNumber: function (n) {
                                panel.host.setValue("curveOffset", n);
                            }
                        }
                    }
                }
            }
        }
    }
    onClosed: if (s.compareHeld)
        host.setValue("compareHeld", false)
}
