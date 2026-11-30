import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: panel
    objectName: "moduleInspector"
    required property var host
    readonly property var s: host.s
    property string page: ""
    property var trigger: null
    property bool moreFit: false
    property bool moreQuality: false
    readonly property bool drawer: page === "Output" || page === "Settings"
    readonly property bool rack: ["Convolution", "Upsampling", "Compare", "Levels", "Tilt"].indexOf(page) >= 0
    readonly property var graph: host.graphViewport || null
    readonly property point corner: graph ? graph.mapToItem(host.contentItem, graph.width, graph.height) : Qt.point(parent.width - 230, parent.height - 104)
    readonly property point anchor: trigger ? trigger.mapToItem(host.contentItem, 0, 0) : Qt.point(rack ? (page === "Compare" ? parent.width * .32 : parent.width * .14) : corner.x, corner.y)
    property bool fitApplied: false
    property bool fitRequested: false
    signal browse(string action)
    parent: Overlay.overlay
    modal: drawer
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    width: Math.min(parent.width - (drawer ? 0 : 12), drawer ? 360 : page === "Convolution" ? 320 : page === "Upsampling" ? 300 : page === "AutoEQ" ? 290 : 252)
    height: drawer ? parent.height : Math.min(parent.height - 42, body.implicitHeight + topPadding + bottomPadding)
    x: drawer ? parent.width - width : page === "AutoEQ" ? Math.max(6, corner.x - width - 12) : Math.min(parent.width - width - 6, Math.max(6, anchor.x))
    y: drawer ? 0 : page === "AutoEQ" ? Math.max(32, corner.y - height - 44) : rack ? Math.max(6, (graph ? corner.y : anchor.y) - height - 4) : Math.min(parent.height - height - 6, Math.max(36, anchor.y + (trigger ? trigger.height : 0) + 4))
    padding: drawer ? 16 : page === "AutoEQ" ? 16 : 19
    Overlay.modal: Rectangle {
        color: "#80020609"
    }
    background: Rectangle {
        radius: panel.drawer ? 9 : panel.page === "AutoEQ" ? 11 : 8
        border.color: panel.rack ? "#3a414c" : "#2e3540"
        gradient: Gradient {
            GradientStop {
                position: 0
                color: panel.rack ? "#151b23" : "#1c2430"
            }
            GradientStop {
                position: 1
                color: panel.rack ? "#131920" : "#161b26"
            }
        }
    }
    function selectPage(name, anchorItem) {
        trigger = anchorItem || null;
        page = name;
        if (drawer) {
            out.general = name === "Settings";
            out.shortcutsVisible = false;
            out.load(String(s.device || ""));
        }
        if (name === "AutoEQ") {
            fitApplied = false;
            fitRequested = false;
            fit.refresh();
        }
        if (name === "Upsampling")
            moreQuality = false;
        open();
    }
    function statusText() {
        var info = String(s.fitInfo || "");
        // The host publishes the calculated residual after each preview or application.
        var m = info.match(/([\d.]+)\s*dB\s*(?:RMS)?/i);
        return m ? "Target adherence " + fit.lo + " Hz–" + formattedHz(fit.hi) + ": " + Number(m[1]).toFixed(1) + " dB" : (info || (s.measurementName ? "Calculating target adherence…" : "Select a measurement to fit a correction."));
    }
    function formattedHz(v) {
        return v >= 1000 ? (v / 1000).toFixed(v === Math.round(v / 1000) * 1000 ? 1 : 2) + " kHz" : Math.round(v) + " Hz";
    }
    component TextRow: PanelKit.TextLabel {
        Layout.fillWidth: true
    }
    component Note: TextRow {
        color: "#a5acb8"
    }
    component Heading: PanelKit.Caption {
        Layout.fillWidth: true
    }
    component Gap: Item {
        Layout.preferredHeight: 8
    }
    component Numeric: PanelKit.Field {
        id: box
        property real number: 0
        property real low: -1000
        property real high: 1000
        property string unit: ""
        property bool hz: false
        property int decimals: 0
        signal edited(real value)
        Layout.preferredWidth: hz ? 85 : unit ? 73 : 52
        horizontalAlignment: Text.AlignHCenter
        font.family: Qt.platform.os === "windows" ? "Consolas" : "monospace"
        font.pixelSize: 11
        Binding {
            target: box
            property: "text"
            when: !box.activeFocus
            value: box.hz ? (box.number >= 1000 ? (box.number / 1000).toFixed(2) + " kHz" : Math.round(box.number) + " Hz") : Number(box.number).toFixed(box.decimals) + (box.unit ? " " + box.unit : "")
        }
        onActiveFocusChanged: if (activeFocus) {
            text = String(number);
            selectAll();
        }
        onEditingFinished: {
            var n = parseFloat(text);
            if (hz && /k/i.test(text))
                n *= 1000;
            if (Number.isFinite(n))
                edited(Math.max(low, Math.min(high, n)));
            focus = false;
        }
    }
    contentItem: Item {
        ColumnLayout {
            anchors.fill: parent
            visible: panel.drawer
            spacing: 12
            RowLayout {
                Layout.fillWidth: true
                TextRow {
                    text: out.shortcutsVisible ? "Keyboard shortcuts" : out.general ? "Settings" : "Output"
                    font.weight: Font.DemiBold
                    font.pixelSize: 15
                }
                PanelKit.Button {
                    glyph: "close"
                    hint: "Close settings"
                    small: true
                    onClicked: panel.close()
                }
            }
            Rectangle {
                Layout.fillWidth: true
                height: 1
                color: "#2a313b"
            }
            OutputPane {
                id: out
                host: panel.host
                onNavigate: function (name) {
                    panel.selectPage(name);
                }
                Layout.fillWidth: true
                Layout.fillHeight: true
            }
        }
        Flickable {
            id: viewport
            anchors.fill: parent
            visible: !panel.drawer
            contentWidth: width
            contentHeight: body.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height + 1
            clip: true
            ColumnLayout {
                id: body
                width: viewport.width
                spacing: 0
                ColumnLayout {
                    id: fit
                    visible: panel.page === "AutoEQ"
                    enabled: !panel.s.locked
                    Layout.fillWidth: true
                    spacing: 9
                    property string mode: "Traditional"
                    property real lo: 20
                    property real hi: 1000
                    property int bands: 10
                    property real boost: 6
                    readonly property var args: ({
                            mode: mode,
                            minimum: lo,
                            maximum: hi,
                            maxBoost: boost,
                            maxBands: bands
                        })
                    function refresh() {
                        panel.fitApplied = false;
                        panel.fitRequested = false;
                        if (panel.s.measurementName && hi > lo && !panel.s.locked)
                            preview.restart();
                    }
                    Timer {
                        id: preview
                        interval: 300
                        onTriggered: if (panel.visible && panel.page === "AutoEQ")
                            panel.host.act("previewAutoEq", fit.args)
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        TextRow {
                            text: "Auto-EQ"
                            font.weight: Font.DemiBold
                            font.pixelSize: 14
                        }
                        PanelKit.Button {
                            small: true
                            glyph: "menu"
                            hint: "Correction range options"
                            onClicked: panel.moreFit = !panel.moreFit
                        }
                        PanelKit.Button {
                            small: true
                            glyph: "close"
                            hint: "Close Auto-EQ"
                            onClicked: panel.close()
                        }
                    }
                    Heading {
                        text: "Mode"
                        Layout.topMargin: 2
                    }
                    PanelKit.Segments {
                        Layout.fillWidth: true
                        choices: ["Precise", "Traditional"]
                        value: fit.mode
                        onChosen: function (v) {
                            fit.mode = v;
                            fit.refresh();
                        }
                    }
                    RowLayout {
                        visible: panel.moreFit
                        Layout.fillWidth: true
                        Heading {
                            text: "Correct from"
                        }
                        Numeric {
                            hz: true
                            number: fit.lo
                            low: 20
                            high: Math.max(20, fit.hi - 1)
                            onEdited: function (n) {
                                fit.lo = Math.round(n);
                                fit.refresh();
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Heading {
                            text: "Correct up to"
                        }
                        Numeric {
                            hz: true
                            number: fit.hi
                            low: fit.lo + 1
                            high: 20000
                            onEdited: function (n) {
                                fit.hi = Math.round(n);
                                fit.refresh();
                            }
                        }
                    }
                    RowLayout {
                        visible: fit.mode === "Traditional"
                        Layout.fillWidth: true
                        Heading {
                            text: "Maximum bands"
                        }
                        Numeric {
                            number: fit.bands
                            low: 1
                            high: 32
                            onEdited: function (n) {
                                fit.bands = Math.round(n);
                                fit.refresh();
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Heading {
                            text: "Maximum boost"
                        }
                        Numeric {
                            number: fit.boost
                            unit: "dB"
                            decimals: 1
                            low: 0
                            high: 24
                            onEdited: function (n) {
                                fit.boost = n;
                                fit.refresh();
                            }
                        }
                    }
                    TextRow {
                        text: panel.statusText()
                        font.family: Qt.platform.os === "windows" ? "Consolas" : "monospace"
                        font.pixelSize: 11
                        Layout.topMargin: 2
                    }
                    PanelKit.Button {
                        Layout.fillWidth: true
                        implicitHeight: 36
                        text: panel.fitApplied ? "Applied" : "Apply"
                        accent: true
                        enabled: !!panel.s.measurementName && fit.hi > fit.lo
                        onClicked: {
                            preview.stop();
                            panel.fitRequested = true;
                            panel.host.act("autoEq", fit.args);
                        }
                    }
                    PanelKit.Button {
                        Layout.fillWidth: true
                        text: "Next: personalize by ear →"
                        enabled: panel.fitApplied || !!panel.s.measurementName
                        onClicked: {
                            panel.close();
                            panel.host.openPage("Tone generator");
                        }
                    }
                }
                ColumnLayout {
                    id: ir
                    visible: panel.page === "Convolution"
                    Layout.fillWidth: true
                    enabled: !panel.s.locked
                    spacing: 8
                    Heading {
                        text: "Impulse response"
                    }
                    TextRow {
                        text: panel.s.irName ? (panel.s.convolution ? "Convolution is running" : "Convolution is paused") : "Nothing loaded."
                    }
                    TextRow {
                        visible: !!panel.s.irName
                        text: panel.s.irName || ""
                        font.weight: Font.DemiBold
                    }
                    TextRow {
                        visible: !!panel.s.irPath
                        text: panel.s.irPath || ""
                        wrapMode: Text.WrapAnywhere
                    }
                    TextRow {
                        visible: !!panel.s.irInfo
                        text: panel.s.irInfo || ""
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        PanelKit.Button {
                            text: "Load…"
                            onClicked: panel.browse("loadIr")
                        }
                        PanelKit.Button {
                            small: true
                            glyph: "close"
                            hint: "Unload impulse response"
                            visible: !!panel.s.irName
                            onClicked: panel.host.act("unloadIr")
                        }
                        Item {
                            Layout.fillWidth: true
                        }
                        PanelKit.Switch {
                            text: "Convolution"
                            enabled: !!panel.s.irName
                            checked: !!panel.s.convolution
                            onClicked: panel.host.setValue("convolution", checked)
                        }
                    }
                    Gap {}
                    Heading {
                        text: "Options"
                    }
                    PanelKit.Switch {
                        Layout.fillWidth: true
                        text: "Swap left and right"
                        enabled: !!panel.s.irName
                        checked: !!panel.s.irSwap
                        onClicked: panel.host.setValue("irSwap", checked)
                    }
                    PanelKit.Switch {
                        Layout.fillWidth: true
                        text: "Extend highs and lows when resampling"
                        checked: panel.s.irExtend !== false
                        onClicked: panel.host.setValue("irExtend", checked)
                    }
                    Note {
                        text: "Only affects impulse responses that had to be resampled. An exact sample-rate match is used as is."
                    }
                    PanelKit.Switch {
                        Layout.fillWidth: true
                        text: "High tap count support (adds latency)"
                        checked: !!panel.s.irLong
                        onClicked: panel.host.setValue("irLong", checked)
                    }
                    Note {
                        text: "Allows impulse responses longer than 65,536 taps."
                    }
                }
                ColumnLayout {
                    visible: panel.page === "Upsampling"
                    Layout.fillWidth: true
                    enabled: !panel.s.locked
                    spacing: 10
                    Heading {
                        text: "Output (this device)"
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Note {
                            text: "Maximum output rate"
                        }
                        PanelKit.Choice {
                            property var rates: [88200, 96000, 176400, 192000, 352800, 384000, 705600, 768000]
                            model: ["88.2 kHz", "96 kHz", "176.4 kHz", "192 kHz", "352.8 kHz", "384 kHz", "705.6 kHz", "DAC maximum"]
                            currentIndex: Math.max(0, rates.indexOf(Number(panel.s.upsampleRate || 768000)))
                            onActivated: panel.host.setValue("upsampleRate", rates[currentIndex])
                        }
                    }
                    Gap {}
                    RowLayout {
                        Layout.fillWidth: true
                        Heading {
                            text: "Quality"
                        }
                        PanelKit.Button {
                            small: true
                            glyph: "menu"
                            hint: "Advanced filter options"
                            onClicked: panel.moreQuality = !panel.moreQuality
                        }
                    }
                    Rectangle {
                        id: qualityTable
                        Layout.fillWidth: true
                        implicitHeight: rows.implicitHeight + 10
                        radius: 6
                        color: "#090d13"
                        border.color: "#39404a"
                        ColumnLayout {
                            id: rows
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 5
                            spacing: 0
                            RowLayout {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 19
                                Heading {
                                    text: "Tier"
                                    font.pixelSize: 9
                                }
                                Heading {
                                    text: "Latency"
                                    horizontalAlignment: Text.AlignRight
                                    font.pixelSize: 9
                                }
                                Heading {
                                    text: "Taps"
                                    horizontalAlignment: Text.AlignRight
                                    font.pixelSize: 9
                                }
                            }
                            Repeater {
                                model: [
                                    {
                                        key: "Low delay",
                                        label: "Low latency",
                                        delay: "<0.1 ms",
                                        taps: "1,088"
                                    },
                                    {
                                        key: "HQ",
                                        label: "HQ",
                                        delay: "~2.5 ms",
                                        taps: "3,776"
                                    },
                                    {
                                        key: "Performance",
                                        label: "Performance",
                                        delay: "~1.4 s",
                                        taps: "2,097,152"
                                    },
                                    {
                                        key: "Ultra",
                                        label: "Ultimate",
                                        delay: "~4.8 s",
                                        taps: "7,340,032"
                                    },
                                    {
                                        key: "Reconstruction",
                                        label: "Linear phase",
                                        delay: "~0.7 ms",
                                        taps: "1,088"
                                    }
                                ]
                                delegate: AbstractButton {
                                    id: qrow
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: 27
                                    hoverEnabled: true
                                    visible: modelData.key !== "Reconstruction" || panel.moreQuality || current
                                    readonly property bool current: panel.s.upsampleTier === modelData.key
                                    Accessible.name: modelData.label + " quality"
                                    onClicked: panel.host.setValue("upsampleTier", modelData.key)
                                    background: Rectangle {
                                        color: qrow.current || qrow.hovered ? "#202631" : "transparent"
                                        Rectangle {
                                            anchors.bottom: parent.bottom
                                            width: parent.width
                                            height: 1
                                            color: "#e0bb48"
                                            visible: qrow.current
                                        }
                                    }
                                    contentItem: RowLayout {
                                        spacing: 3
                                        TextRow {
                                            Layout.leftMargin: 4
                                            text: qrow.modelData.label
                                            font.pixelSize: 11
                                            font.weight: qrow.current ? Font.DemiBold : Font.Normal
                                        }
                                        PanelKit.TextLabel {
                                            text: qrow.modelData.delay
                                            font.pixelSize: 10
                                            horizontalAlignment: Text.AlignRight
                                        }
                                        PanelKit.TextLabel {
                                            Layout.preferredWidth: 64
                                            Layout.rightMargin: 3
                                            text: qrow.modelData.taps
                                            font.pixelSize: 10
                                            horizontalAlignment: Text.AlignRight
                                            font.family: Qt.platform.os === "windows" ? "Consolas" : "monospace"
                                        }
                                    }
                                }
                            }
                        }
                    }
                    Note {
                        visible: panel.moreQuality
                        font.pixelSize: 10
                        text: panel.s.upsamplingInfo || "Approximate filter delay at 768 kHz."
                    }
                    Note {
                        visible: !!panel.s.toneLowDelay
                        text: "The tone generator temporarily uses the low-latency filter at the same output rate."
                    }
                    PanelKit.Button {
                        text: "Turn off"
                        visible: panel.moreQuality && !!panel.s.upsampleTier && panel.s.upsampleTier !== "Off"
                        onClicked: panel.host.setValue("upsampleTier", "Off")
                    }
                }
                ColumnLayout {
                    visible: panel.page === "Compare"
                    Layout.fillWidth: true
                    enabled: !panel.s.locked
                    spacing: 9
                    Heading {
                        text: "Compare against"
                    }
                    Repeater {
                        model: ["No EQ"].concat(studio.presets || [])
                        delegate: PanelKit.Button {
                            required property string modelData
                            Layout.fillWidth: true
                            text: modelData
                            accent: modelData === (panel.s.comparePreset || "No EQ")
                            onClicked: {
                                panel.host.setValue("comparePreset", modelData);
                                panel.close();
                            }
                        }
                    }
                }
                ColumnLayout {
                    visible: panel.page === "Levels" || panel.page === "Tilt" || panel.page === "Display"
                    Layout.fillWidth: true
                    spacing: 8
                    enabled: !panel.s.locked
                    Heading {
                        text: panel.page
                    }
                    RowLayout {
                        visible: panel.page === "Levels"
                        Note {
                            text: "Trim"
                        }
                        Numeric {
                            number: panel.s.trimDb || 0
                            low: -60
                            high: 24
                            decimals: 1
                            unit: "dB"
                            onEdited: function (n) {
                                panel.host.setValue("trimDb", n);
                            }
                        }
                    }
                    RowLayout {
                        visible: panel.page === "Levels"
                        Note {
                            text: "Balance"
                        }
                        Numeric {
                            number: panel.s.balance || 0
                            low: -1
                            high: 1
                            decimals: 2
                            onEdited: function (n) {
                                panel.host.setValue("balance", n);
                            }
                        }
                    }
                    PanelKit.Switch {
                        visible: panel.page === "Levels"
                        text: "Automatic headroom"
                        checked: !!panel.s.ahr
                        onClicked: panel.host.setValue("ahr", checked)
                    }
                    RowLayout {
                        visible: panel.page === "Tilt"
                        Note {
                            text: "Slope (dB/oct)"
                        }
                        Numeric {
                            number: panel.s.tiltDbOct || 0
                            low: -3
                            high: 3
                            decimals: 2
                            onEdited: function (n) {
                                panel.host.setValue("tiltDbOct", n);
                            }
                        }
                    }
                    PanelKit.Switch {
                        visible: panel.page === "Tilt"
                        text: "Exclude midrange"
                        checked: !!panel.s.excludeMidrange
                        onClicked: panel.host.setValue("excludeMidrange", checked)
                    }
                    PanelKit.Switch {
                        visible: panel.page === "Display"
                        text: "Show headphone curve"
                        checked: panel.s.displayMeasured !== false
                        onClicked: panel.host.setValue("displayMeasured", checked)
                    }
                    PanelKit.Switch {
                        visible: panel.page === "Display"
                        text: "Overlay original response"
                        checked: !!panel.s.displayOriginal
                        onClicked: panel.host.setValue("displayOriginal", checked)
                    }
                    PanelKit.Switch {
                        visible: panel.page === "Display"
                        text: "Show preference bounds"
                        checked: panel.s.displayBounds !== false
                        onClicked: panel.host.setValue("displayBounds", checked)
                    }
                    RowLayout {
                        visible: panel.page === "Display"
                        Note {
                            text: "Vertical offset"
                        }
                        Numeric {
                            number: panel.s.curveOffset || 0
                            low: -30
                            high: 30
                            decimals: 1
                            unit: "dB"
                            onEdited: function (n) {
                                panel.host.setValue("curveOffset", n);
                            }
                        }
                    }
                }
            }
        }
        DropArea {
            anchors.fill: parent
            enabled: panel.page === "Convolution" && !panel.s.locked
            onDropped: function (e) {
                if (e.hasUrls && e.urls.length) {
                    panel.host.act("loadIr", e.urls[0].toString());
                    e.acceptProposedAction();
                }
            }
        }
    }
    Connections {
        target: studio
        function onStatusChanged() {
            if (panel.fitRequested && studio.status === "AutoEQ applied") {
                panel.fitRequested = false;
                panel.fitApplied = true;
            }
        }
    }
    onClosed: {
        preview.stop();
        if (s.compareHeld)
            host.setValue("compareHeld", false);
    }
}
