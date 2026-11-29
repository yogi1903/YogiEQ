import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
import QtQml.Models

ApplicationWindow {
    id: win
    title: "YogiEQ"
    width: 1326
    height: 900
    minimumWidth: 940
    minimumHeight: 550
    visible: true
    flags: Qt.Window | (pinned ? Qt.WindowStaysOnTopHint : 0)
    property bool pinned: false
    property bool dimmed: false
    property bool showBands: true
    readonly property real density: Math.min(1, Math.max(.67, width / 1326))
    readonly property var graphViewport: graph
    readonly property bool toneOpen: bottomRack.toneOpen
    function openMeasurements() {
        measure.show("Search", targetGroup);
    }
    function editMeasurement() {
        measure.editAttached();
    }
    function shortLabel(value, count) {
        return value.length > count ? value.slice(0, count - 1) + "…" : value;
    }
    color: StudioTheme.surface
    font.family: Qt.platform.os === "windows" ? "Segoe UI" : "Roboto"
    font.pixelSize: 13
    palette.window: StudioTheme.surface
    palette.windowText: StudioTheme.text
    palette.base: StudioTheme.background
    palette.alternateBase: StudioTheme.surface
    palette.text: StudioTheme.text
    palette.button: StudioTheme.raised
    palette.buttonText: StudioTheme.text
    palette.highlight: StudioTheme.accent
    palette.highlightedText: StudioTheme.background
    palette.placeholderText: StudioTheme.muted
    readonly property var s: studio.state || ({})
    property string fileAction: ""
    function act(name, value) {
        if (value === undefined)
            studio.command(name);
        else
            studio.command(name, value);
    }
    function setValue(key, value) {
        act('set', {
            key: key,
            value: value
        });
    }
    function showFile(action) {
        fileAction = action;
        if (action === 'exportPreset') {
            exportPreview.open();
            return;
        }
        inputFile.nameFilters = action === 'loadIr' ? ["Impulse responses (*.wav *.WAV *.zip *.ZIP)"] : action === 'importPreset' ? ["EQ presets (*.json *.txt *.peace)", "All files (*)"] : ["Frequency responses (*.txt *.csv *.frd)", "All files (*)"];
        inputFile.title = action === 'loadIr' ? "Load impulse response" : action === 'importPreset' ? "Import preset" : action === 'loadTarget' ? "Import target" : action === "calibrationFile" ? "Choose rig calibration" : "Choose measurement";
        inputFile.open();
    }
    function showBandEditor() {
        graph.showEditor = true;
    }
    function openPage(name, anchorItem) {
        if (name === "Tone generator")
            bottomRack.toggleTonePanel();
        else
            side.selectPage(name, anchorItem);
    }
    function confirmReset() {
        resetDialog.open();
    }
    onActiveChanged: if (!active && s.compareHeld)
        setValue('compareHeld', false)
    Shortcut {
        sequences: [StandardKey.Undo]
        enabled: !win.s.locked
        onActivated: win.act("undo")
    }
    Shortcut {
        sequences: [StandardKey.Redo]
        enabled: !win.s.locked
        onActivated: win.act("redo")
    }
    Shortcut {
        sequences: [StandardKey.Save]
        enabled: !win.s.locked
        onActivated: {
            presetName.text = win.s.presetName || "";
            saveDialog.open();
        }
    }
    component HeaderPill: AbstractButton {
        id: hdr
        property string symbol: ""
        property string hint
        property bool arrow: false
        property bool unsaved: false
        implicitHeight: 28
        leftPadding: 11
        rightPadding: 11
        topPadding: 0
        bottomPadding: 0
        hoverEnabled: true
        Accessible.name: hint || text
        ToolTip.text: hint
        ToolTip.visible: hovered
        ToolTip.delay: 520
        background: Rectangle {
            radius: 6
            gradient: Gradient {
                GradientStop {
                    position: 0
                    color: hdr.hovered ? "#39405b" : "#282e43"
                }
                GradientStop {
                    position: 1
                    color: hdr.hovered ? "#303750" : "#252a3d"
                }
            }
            border.color: hdr.visualFocus ? StudioTheme.accent : "#252b34"
        }
        contentItem: RowLayout {
            spacing: 6
            Glyph {
                visible: !!hdr.symbol
                symbol: hdr.symbol
                implicitWidth: 15
                implicitHeight: 15
            }
            Text {
                Layout.fillWidth: true
                text: hdr.text
                color: StudioTheme.text
                font.pixelSize: 12
                font.weight: Font.Medium
                elide: Text.ElideRight
            }
            Rectangle {
                visible: hdr.unsaved
                width: 5
                height: 5
                radius: 3
                color: StudioTheme.accent
            }
            Tool {
                visible: hdr.unsaved
                glyph: "save"
                glyphSize: 13
                implicitWidth: 21
                implicitHeight: 20
                pad: 2
                quiet: true
                hint: "Save local preset"
                enabled: !win.s.locked
                onClicked: {
                    presetName.text = win.s.presetName || "";
                    saveDialog.open();
                }
            }
            Glyph {
                visible: hdr.arrow
                symbol: "down"
                ink: StudioTheme.secondary
                implicitWidth: 11
                implicitHeight: 11
            }
        }
    }
    component FooterText: Text {
        color: StudioTheme.secondary
        font.family: StudioTheme.mono
        font.weight: Font.DemiBold
        font.pixelSize: 10
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    component FooterPill: Rectangle {
        id: tag
        property string label
        property bool live: false
        property bool onAir: false
        height: 17
        implicitWidth: tagBody.implicitWidth + 15
        radius: 8
        color: "#070b0f"
        border.color: "#10151a"
        Row {
            id: tagBody
            anchors.centerIn: parent
            spacing: 4
            Rectangle {
                visible: tag.live
                anchors.verticalCenter: parent.verticalCenter
                width: 6
                height: 6
                radius: 3
                color: tag.onAir ? StudioTheme.accent : "#70c58a"
            }
            FooterText {
                text: tag.label
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 62
            color: StudioTheme.raised
            RowLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                height: 36
                spacing: Math.round(8 * win.density)
                RowLayout {
                    spacing: 8
                    Layout.rightMargin: 12
                    Rectangle {
                        Layout.preferredWidth: 30
                        Layout.preferredHeight: 30
                        radius: 7
                        color: StudioTheme.accent
                        Row {
                            anchors.centerIn: parent
                            spacing: 3
                            Repeater {
                                model: [9, 17, 12]
                                Rectangle {
                                    required property int modelData
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 3
                                    height: modelData
                                    radius: 1
                                    color: StudioTheme.background
                                }
                            }
                        }
                    }
                    Text {
                        text: "YogiEQ"
                        color: StudioTheme.text
                        font.pixelSize: 19
                        font.weight: Font.Bold
                    }
                }
                HeaderPill {
                    id: outputButton
                    Layout.preferredWidth: 292 * win.density
                    Layout.minimumWidth: 100
                    symbol: "device"
                    arrow: true
                    hint: "Output device and settings"
                    text: {
                        if (s.deviceName)
                            return s.deviceName;
                        var devices = studio.devices || [];
                        for (var i = 0; i < devices.length; ++i)
                            if (String(devices[i].id) === String(s.device))
                                return devices[i].name;
                        return "Choose output device";
                    }
                    onClicked: win.openPage("Output", outputButton)
                }
                HeaderPill {
                    id: presetButton
                    Layout.preferredWidth: 130 * win.density
                    Layout.minimumWidth: 68
                    hint: "Local presets"
                    text: s.presetName || "Blank"
                    unsaved: !!s.dirty
                    onClicked: presetMenu.popup()
                    Menu {
                        id: presetMenu
                        Instantiator {
                            model: studio.presets || []
                            delegate: MenuItem {
                                required property var modelData
                                text: String(modelData)
                                enabled: !win.s.locked
                                onTriggered: {
                                    win.act("loadPreset", text);
                                    graph.showEditor = true;
                                }
                            }
                            onObjectAdded: function (index, object) {
                                presetMenu.insertItem(index, object);
                            }
                            onObjectRemoved: function (index, object) {
                                presetMenu.removeItem(object);
                            }
                        }
                        MenuSeparator {
                            visible: (studio.presets || []).length > 0
                        }
                        MenuItem {
                            text: "Save as…"
                            enabled: !win.s.locked
                            onTriggered: {
                                presetName.text = win.s.presetName || "";
                                saveDialog.open();
                            }
                        }
                        MenuItem {
                            text: "Import preset…"
                            enabled: !win.s.locked
                            onTriggered: win.showFile('importPreset')
                        }
                        MenuItem {
                            text: "Export preset…"
                            onTriggered: win.showFile('exportPreset')
                        }
                        MenuItem {
                            text: "Delete current preset…"
                            enabled: !win.s.locked && (studio.presets || []).indexOf(win.s.presetName) >= 0
                            onTriggered: deleteDialog.open()
                        }
                    }
                }
                Rectangle {
                    id: targetGroup
                    Layout.preferredWidth: 206 * win.density
                    Layout.minimumWidth: 160
                    implicitHeight: 28
                    radius: 14
                    gradient: Gradient {
                        GradientStop {
                            position: 0
                            color: "#252b35"
                        }
                        GradientStop {
                            position: 1
                            color: "#191e27"
                        }
                    }
                    RowLayout {
                        anchors.fill: parent
                        spacing: 1
                        Tool {
                            id: targetButton
                            Layout.fillWidth: true
                            Layout.preferredHeight: 28
                            glyph: "minus"
                            glyphSize: 12
                            pad: 1
                            quiet: true
                            textSize: 11
                            text: win.s.target && win.s.target !== "None" ? win.shortLabel(String(win.s.target), Math.floor(targetGroup.width / 11)) : "Choose a target"
                            hint: "Choose a target or add a measurement"
                            enabled: !win.s.locked
                            onClicked: targetMenu.popup()
                            Menu {
                                id: targetMenu
                                MenuItem {
                                    text: "None"
                                    onTriggered: win.setValue("target", "None")
                                }
                                Instantiator {
                                    model: win.s.targets || []
                                    delegate: MenuItem {
                                        required property var modelData
                                        text: String(modelData)
                                        visible: text !== "None"
                                        onTriggered: win.setValue('target', text)
                                    }
                                    onObjectAdded: function (index, object) {
                                        targetMenu.insertItem(index + 1, object);
                                    }
                                    onObjectRemoved: function (index, object) {
                                        targetMenu.removeItem(object);
                                    }
                                }
                                MenuSeparator {}
                                MenuItem {
                                    text: "Search measurements…"
                                    onTriggered: win.openMeasurements()
                                }
                                MenuItem {
                                    text: "Import measurement…"
                                    onTriggered: measure.show("Import file", targetGroup)
                                }
                                MenuItem {
                                    text: "Import target…"
                                    onTriggered: targetImport.open()
                                }
                            }
                        }
                        Tool {
                            id: autoButton
                            Layout.preferredWidth: Math.max(54, 70 * win.density)
                            Layout.preferredHeight: 28
                            text: "Auto-EQ"
                            textSize: 11
                            quiet: true
                            pad: 2
                            hint: "Fit EQ to a target"
                            enabled: !win.s.locked
                            onClicked: win.openPage("AutoEQ", autoButton)
                        }
                    }
                }
                Tool {
                    id: searchButton
                    glyph: "refresh"
                    hint: "Search or import measurements"
                    enabled: !win.s.locked
                    onClicked: win.openMeasurements()
                }
                Item {
                    Layout.fillWidth: true
                }
                RowLayout {
                    spacing: Math.round(8 * win.density)
                    Tool {
                        glyph: "list"
                        active: win.showBands
                        hint: win.showBands ? "Hide band list" : "Show band list"
                        onClicked: win.showBands = !win.showBands
                    }
                    Tool {
                        glyph: "pinWindow"
                        active: win.pinned
                        hint: "Keep window on top"
                        onClicked: {
                            win.pinned = !win.pinned;
                            win.show();
                        }
                    }
                    Tool {
                        glyph: "night"
                        active: win.dimmed
                        hint: "Dim the interface"
                        onClicked: win.dimmed = !win.dimmed
                    }
                    Tool {
                        glyph: win.s.locked ? "lock" : "power"
                        active: !!win.s.locked
                        accent: "#c25a48"
                        glyphInk: win.s.locked ? "#15181b" : "#b65043"
                        hint: win.s.locked ? "Unlock controls" : "Lock EQ controls"
                        onClicked: win.setValue('locked', !win.s.locked)
                    }
                    Tool {
                        glyph: "diagnostics"
                        hint: "Transport diagnostics"
                        onClicked: diagnostics.open()
                    }
                    Tool {
                        id: options
                        glyph: "gear"
                        hint: "Settings"
                        onClicked: win.openPage("Settings", options)
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0
            BandList {
                host: win
                visible: win.showBands
                Layout.preferredWidth: Math.max(234, win.width * .21)
                Layout.fillHeight: true
            }
            Rectangle {
                visible: win.showBands
                Layout.preferredWidth: 1
                Layout.fillHeight: true
                color: StudioTheme.line
            }
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                ResponseGraph {
                    id: graph
                    host: win
                    anchors.fill: parent
                    anchors.margins: 12
                }
            }
        }
        BottomStrip {
            id: bottomRack
            host: win
            graphItem: graph
            Layout.fillWidth: true
            Layout.preferredHeight: implicitHeight
        }
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 30
            Rectangle {
                anchors.fill: parent
                color: "#0d1218"
            }
            Rectangle {
                anchors.top: parent.top
                width: parent.width
                height: 1
                color: "#353b44"
            }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 11
                anchors.rightMargin: 10
                spacing: 13
                FooterPill {
                    live: true
                    onAir: !!win.s.inputRate
                    label: win.s.clipping ? "CLIPPING" : onAir ? "PROCESSING" : "WAITING FOR AUDIO"
                }
                FooterText {
                    Layout.preferredWidth: Math.max(160, win.width * .548 - 150)
                    text: studio.status && studio.status !== "Waiting for audio" ? studio.status : ""
                    color: "#c2c8cf"
                }
                Row {
                    spacing: 6
                    FooterPill {
                        label: "IN  " + (win.s.streamInfo || "No stream")
                    }
                    FooterPill {
                        visible: !!win.s.ahr
                        label: "HEADROOM " + Number(win.s.headroomDb || 0).toFixed(1) + " dB"
                    }
                    FooterPill {
                        label: "OUT  " + (win.s.outputInfo || "––")
                    }
                }
                Item {
                    Layout.fillWidth: true
                }
                Rectangle {
                    Layout.preferredWidth: Math.max(82, 163 * win.density)
                    height: 12
                    radius: 6
                    color: "#06090d"
                    border.color: "#272d34"
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: 2
                        radius: 5
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop {
                                position: 0
                                color: "#172e26"
                            }
                            GradientStop {
                                position: .77
                                color: "#162b24"
                            }
                            GradientStop {
                                position: .82
                                color: "#35321d"
                            }
                            GradientStop {
                                position: 1
                                color: "#382021"
                            }
                        }
                    }
                    Rectangle {
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.leftMargin: 3
                        radius: 3
                        height: 6
                        width: Math.max(0, (parent.width - 6) * Math.max(0, Math.min(1, (Number(win.s.peakDb === undefined ? -160 : win.s.peakDb) + 60) / 60)))
                        color: win.s.clipping ? StudioTheme.danger : "#75b68b"
                    }
                }
                FooterText {
                    Layout.preferredWidth: 48
                    horizontalAlignment: Text.AlignRight
                    text: win.s.peakDb === undefined || win.s.peakDb <= -99 ? "−inf" : Number(win.s.peakDb).toFixed(1)
                    color: win.s.clipping ? StudioTheme.danger : StudioTheme.text
                }
            }
        }
    }
    Rectangle {
        anchors.fill: parent
        color: "black"
        opacity: win.dimmed ? .23 : 0
        z: 8
    }
    Dialog {
        id: diagnostics
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        width: 358
        title: "Transport diagnostics"
        standardButtons: Dialog.Close
        contentItem: ColumnLayout {
            spacing: 8
            Label {
                Layout.fillWidth: true
                text: studio.status || "Waiting for audio"
                wrapMode: Text.WordWrap
            }
            Label {
                text: "Input    " + (win.s.streamInfo || "No stream")
            }
            Label {
                text: "Output   " + (win.s.outputInfo || "––")
            }
            Label {
                visible: !!win.s.diagnosticsInfo
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: win.s.diagnosticsInfo || ""
            }
        }
    }
    DropArea {
        id: irDrop
        anchors.fill: parent
        z: 3
        property bool valid: false
        onEntered: function (d) {
            valid = !win.s.locked && d.hasUrls && d.urls.length === 1 && /\.(wav|zip)$/i.test(d.urls[0].toString());
            d.accepted = valid;
        }
        onExited: valid = false
        onDropped: function (d) {
            if (valid) {
                win.act("loadIr", d.urls[0].toString());
                d.acceptProposedAction();
            }
            valid = false;
        }
        Rectangle {
            visible: irDrop.valid && irDrop.containsDrag
            anchors.fill: parent
            anchors.margins: 8
            color: "#551e2325"
            border.color: StudioTheme.accent
            border.width: 2
            radius: 7
            Rectangle {
                anchors.centerIn: parent
                width: 220
                height: 48
                radius: 5
                color: StudioTheme.surface
                Text {
                    anchors.centerIn: parent
                    text: "Load impulse response"
                    color: StudioTheme.text
                    font.pixelSize: 16
                }
            }
        }
    }
    Inspector {
        id: side
        host: win
        onBrowse: function (action) {
            win.showFile(action);
        }
    }
    MeasurementDialog {
        id: measure
        host: win
        onChooseFile: win.showFile("measurementFile")
        onChooseCalibration: win.showFile("calibrationFile")
    }
    Dialog {
        id: targetImport
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: 470
        title: "Import target"
        modal: true
        onOpened: {
            targetPath.text = "";
            targetComp.checked = false;
        }
        contentItem: ColumnLayout {
            spacing: 10
            LabelSmall {
                text: "LOCAL FILE OR SQUIGLINK TARGET URL"
            }
            RowLayout {
                Layout.fillWidth: true
                TextField {
                    id: targetPath
                    Layout.fillWidth: true
                    placeholderText: "https://…"
                    selectByMouse: true
                }
                Tool {
                    glyph: "folder"
                    hint: "Choose target file"
                    onClicked: win.showFile("loadTarget")
                }
            }
            CheckBox {
                id: targetComp
                text: "Apply diffuse-field rig compensation"
            }
            ComboBox {
                id: targetRig
                Layout.fillWidth: true
                enabled: targetComp.checked
                model: ["B&K 5128", "GRAS 43AG-7", "GRAS 43AG-4", "IEC 711", "B&K 4128", "HMS II.3"]
            }
            RowLayout {
                Layout.fillWidth: true
                Item {
                    Layout.fillWidth: true
                }
                Tool {
                    text: "Cancel"
                    onClicked: targetImport.close()
                }
                Tool {
                    text: "Import target"
                    strong: true
                    enabled: targetPath.text.trim().length > 0
                    onClicked: {
                        win.act("importTargetUrl", {
                            url: targetPath.text.trim(),
                            rig: targetComp.checked ? targetRig.currentText : "Don't compensate",
                            compensate: targetComp.checked
                        });
                        targetImport.close();
                    }
                }
            }
        }
    }
    Native.FileDialog {
        id: inputFile
        fileMode: Native.FileDialog.OpenFile
        onAccepted: {
            var path = selectedFile.toString();
            if (win.fileAction === "measurementFile")
                measure.selectedFile(path);
            else if (win.fileAction === "calibrationFile")
                measure.calibration = path;
            else if (win.fileAction === "loadTarget")
                targetPath.text = path;
            else
                win.act(win.fileAction, path);
        }
    }
    Dialog {
        id: exportPreview
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(580, parent.width - 40)
        height: 375
        title: "Export preset"
        modal: true
        contentItem: ColumnLayout {
            spacing: 8
            LabelSmall {
                text: "EQUALIZER APO / PEACE"
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                TextArea {
                    text: win.s.apoText || ""
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.NoWrap
                    font.family: Qt.platform.os === "windows" ? "Consolas" : "monospace"
                    font.pixelSize: 12
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Tool {
                    text: "Copy text"
                    enabled: !!win.s.apoText
                    onClicked: win.act("copyApo")
                }
                Item {
                    Layout.fillWidth: true
                }
                Tool {
                    text: "Close"
                    onClicked: exportPreview.close()
                }
                Tool {
                    text: "Save file…"
                    strong: true
                    onClicked: {
                        exportPreview.close();
                        exportFile.open();
                    }
                }
            }
        }
    }
    Native.FileDialog {
        id: exportFile
        title: "Export preset"
        fileMode: Native.FileDialog.SaveFile
        defaultSuffix: selectedNameFilter.index === 1 ? "txt" : "json"
        nameFilters: ["YogiEQ preset (*.json)", "Equalizer APO / Peace text (*.txt)"]
        onAccepted: win.act("exportPreset", selectedFile.toString())
    }
    Dialog {
        id: saveDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: 360
        title: "Save preset"
        modal: true
        standardButtons: Dialog.Save | Dialog.Cancel
        contentItem: TextField {
            id: presetName
            placeholderText: "Preset name"
            selectByMouse: true
            implicitWidth: 280
            onAccepted: if (text.trim())
                saveDialog.accept()
        }
        onOpened: {
            presetName.forceActiveFocus();
            presetName.selectAll();
        }
        onAccepted: if (presetName.text.trim())
            win.act("savePreset", presetName.text.trim())
    }
    Dialog {
        id: resetDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: 360
        title: "Reset EQ and tilt?"
        modal: true
        standardButtons: Dialog.Yes | Dialog.Cancel
        contentItem: Label {
            text: "Remove all bands and reset tilt to zero."
        }
        onAccepted: win.act("reset")
    }
    Dialog {
        id: deleteDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: 360
        title: "Delete preset?"
        modal: true
        standardButtons: Dialog.Yes | Dialog.Cancel
        contentItem: Label {
            text: "Delete “" + (win.s.presetName || "") + "” from local presets?"
        }
        onAccepted: win.act("deletePreset", win.s.presetName)
    }
    Dialog {
        id: devicePreset
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: 365
        title: "Load device preset?"
        modal: true
        standardButtons: Dialog.Yes | Dialog.No
        property string suggestedName: win.s.suggestedPreset || ""
        onSuggestedNameChanged: if (suggestedName && !opened)
            open()
        contentItem: Label {
            text: "Load “" + devicePreset.suggestedName + "” for this output device?"
            wrapMode: Text.WordWrap
        }
        onAccepted: {
            var previousPreset = suggestedName;
            win.act("dismissPreset");
            if (previousPreset)
                win.act("loadPreset", previousPreset);
        }
        onRejected: win.act("dismissPreset")
    }
    component DeviceConfirmation: Dialog {
        id: prompt
        property string question
        property bool offerRemember: false
        property bool remember: false
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(384, parent.width - 32)
        implicitHeight: Math.max(132, body.implicitHeight + 29)
        modal: true
        focus: true
        padding: 16
        topPadding: 14
        bottomPadding: 14
        closePolicy: Popup.CloseOnEscape
        header: null
        footer: null
        Overlay.modal: Rectangle {
            color: "#9703070c"
        }
        background: Rectangle {
            radius: 15
            border.color: "#2c3440"
            gradient: Gradient {
                GradientStop {
                    position: 0
                    color: "#1c2530"
                }
                GradientStop {
                    position: 1
                    color: "#181e29"
                }
            }
        }
        contentItem: ColumnLayout {
            id: body
            spacing: 5
            Text {
                Layout.fillWidth: true
                text: prompt.question
                color: "#edf0f4"
                font.pixelSize: 14
                font.weight: Font.DemiBold
                wrapMode: Text.WordWrap
            }
            CheckBox {
                id: keepChoice
                visible: prompt.offerRemember
                Layout.fillWidth: true
                implicitHeight: 22
                padding: 0
                checked: prompt.remember
                text: "Remember my choice"
                onClicked: prompt.remember = checked
                indicator: Rectangle {
                    width: 14
                    height: 14
                    radius: 4
                    anchors.verticalCenter: parent.verticalCenter
                    color: keepChoice.checked ? StudioTheme.accent : "#0e141c"
                    border.color: keepChoice.visualFocus ? StudioTheme.text : keepChoice.checked ? StudioTheme.accent : "#515a65"
                    Glyph {
                        anchors.centerIn: parent
                        visible: keepChoice.checked
                        width: 11
                        height: 11
                        symbol: "check"
                        ink: "#151a20"
                    }
                }
                contentItem: Text {
                    text: keepChoice.text
                    leftPadding: 22
                    color: StudioTheme.text
                    font.pixelSize: 11
                    font.weight: Font.Medium
                    verticalAlignment: Text.AlignVCenter
                }
            }
            Item {
                Layout.fillHeight: true
                implicitHeight: 1
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 7
                Item {
                    Layout.fillWidth: true
                }
                Tool {
                    id: confirm
                    text: "Yes"
                    strong: true
                    implicitHeight: 29
                    implicitWidth: 44
                    onClicked: prompt.accept()
                }
                Tool {
                    text: "No"
                    implicitHeight: 29
                    implicitWidth: 41
                    onClicked: prompt.reject()
                }
            }
        }
        onOpened: {
            remember = false;
            confirm.forceActiveFocus();
        }
    }
    DeviceConfirmation {
        id: plug
        objectName: "hotPlugConfirmation"
        property var suggestion: win.s.suggestedDevice || ({})
        property string deviceId: String(suggestion.id || "")
        question: (suggestion.name || "A new output device") + " connected. Switch YogiEQ to this output?"
        offerRemember: true
        function sync() {
            if (deviceId && !opened)
                open();
            else if (!deviceId && visible)
                close();
        }
        Component.onCompleted: sync()
        onDeviceIdChanged: if (parent)
            sync()
        onAccepted: {
            var id = deviceId;
            if (id)
                win.act('configureDevice', {
                    device: id,
                    shared: !!win.s.shared,
                    remember: remember
                });
            win.act('dismissDevice');
        }
        onRejected: win.act('dismissDevice', {
            id: deviceId,
            remember: remember
        })
    }
    DeviceConfirmation {
        id: startupDefault
        objectName: "startupDefaultConfirmation"
        property bool requested: !!win.s.askStartupDefault
        question: "Make YogiEQ the default system playback device?"
        function sync() {
            if (requested && !opened)
                open();
            else if (!requested && visible)
                close();
        }
        Component.onCompleted: sync()
        onRequestedChanged: if (parent)
            sync()
        onAccepted: win.act('acceptStartupDefault')
        onRejected: win.act('declineStartupDefault')
    }
}
