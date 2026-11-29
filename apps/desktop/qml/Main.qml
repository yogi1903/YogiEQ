import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
import QtQml.Models

ApplicationWindow {
    id: win
    title: "YogiEQ"
    width: 1320
    height: 800
    minimumWidth: 1020
    minimumHeight: 650
    visible: true
    color: StudioTheme.background
    font.family: Qt.platform.os === "windows" ? "Segoe UI" : "Roboto"
    font.pixelSize: 13
    palette.window: StudioTheme.surface
    palette.windowText: StudioTheme.text
    palette.base: StudioTheme.background
    palette.alternateBase: StudioTheme.surface
    palette.text: StudioTheme.text
    palette.button: StudioTheme.raised
    palette.buttonText: StudioTheme.text
    palette.highlight: StudioTheme.gold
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
    function openPage(name) {
        side.selectPage(name);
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
    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 61
            color: "#161b20"
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 18
                anchors.rightMargin: 16
                spacing: 9
                Rectangle {
                    width: 29
                    height: 29
                    radius: 6
                    color: StudioTheme.gold
                    Glyph {
                        anchors.fill: parent
                        anchors.margins: 4
                        symbol: "logo"
                        ink: StudioTheme.background
                    }
                }
                Text {
                    text: "YogiEQ"
                    font.pixelSize: 22
                    font.weight: Font.DemiBold
                    font.letterSpacing: -.9
                    color: StudioTheme.text
                }
                Rectangle {
                    width: 1
                    height: 24
                    color: StudioTheme.line
                    Layout.leftMargin: 8
                    Layout.rightMargin: 8
                }
                Tool {
                    text: {
                        var label = win.s.deviceName || "";
                        if (!label) {
                            var devices = studio.devices || [];
                            for (var i = 0; i < devices.length; i++)
                                if (String(devices[i].id) === String(win.s.device)) {
                                    label = devices[i].name;
                                    break;
                                }
                        }
                        label = label || "Output device";
                        return label.length > 24 ? label.slice(0, 23) + "…" : label;
                    }
                    glyph: "audio"
                    hint: "Select output device"
                    onClicked: win.openPage("Output")
                }
                Tool {
                    id: presetButton
                    text: (win.s.presetName || "Blank") + (win.s.dirty ? "  •" : "") + "  ▾"
                    glyph: "folder"
                    hint: "Local presets"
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
                Item {
                    Layout.fillWidth: true
                }
                Tool {
                    text: "Measurements"
                    glyph: "search"
                    enabled: !win.s.locked
                    onClicked: measure.show('Search')
                }
                Tool {
                    glyph: "target"
                    text: win.s.target && win.s.target !== 'None' ? String(win.s.target).slice(0, 17) : "Target"
                    hint: "Choose or import target"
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
                            text: "Import target…"
                            onTriggered: targetImport.open()
                        }
                    }
                }
                Tool {
                    text: "AutoEQ"
                    active: true
                    enabled: !win.s.locked
                    onClicked: win.openPage("AutoEQ")
                }
                Rectangle {
                    width: 1
                    height: 22
                    color: StudioTheme.line
                    Layout.leftMargin: 4
                    Layout.rightMargin: 4
                }
                Tool {
                    glyph: "lock"
                    quiet: true
                    active: !!win.s.locked
                    hint: win.s.locked ? "Unlock EQ and DSP" : "Lock EQ and DSP"
                    onClicked: win.setValue('locked', !win.s.locked)
                }
                Tool {
                    glyph: "settings"
                    quiet: true
                    hint: "Output settings"
                    onClicked: win.openPage("Output")
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: StudioTheme.line
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0
            BandList {
                host: win
                Layout.preferredWidth: Math.min(265, Math.max(225, win.width * .195))
                Layout.fillHeight: true
            }
            Rectangle {
                Layout.fillHeight: true
                width: 1
                color: StudioTheme.line
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 52
                    color: "#13181d"
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 18
                        anchors.rightMargin: 14
                        spacing: 6
                        Text {
                            text: "Frequency response"
                            color: StudioTheme.text
                            font.pixelSize: 17
                            font.weight: Font.DemiBold
                        }
                        Item {
                            Layout.fillWidth: true
                        }
                        Repeater {
                            model: [
                                {
                                    label: "EQ",
                                    color: StudioTheme.gold,
                                    shown: true
                                },
                                {
                                    label: "Original",
                                    color: "#ada1d0",
                                    shown: !!win.s.measurementName && !!win.s.displayOriginal
                                },
                                {
                                    label: "Corrected",
                                    color: "#8fd7c0",
                                    shown: !!win.s.measurementName && win.s.displayMeasured !== false
                                },
                                {
                                    label: "Target",
                                    color: "#a6bbd6",
                                    shown: !!win.s.target && win.s.target !== "None"
                                },
                                {
                                    label: "Fit",
                                    color: "#c5b0ea",
                                    shown: graph.lines[8] && graph.lines[8].length > 0
                                }
                            ]
                            delegate: RowLayout {
                                required property var modelData
                                visible: !!modelData.shown
                                spacing: 4
                                Rectangle {
                                    width: 13
                                    height: 2
                                    color: modelData.color
                                }
                                Text {
                                    text: modelData.label
                                    color: StudioTheme.secondary
                                    font.pixelSize: 11
                                }
                            }
                        }
                        Tool {
                            glyph: "minus"
                            quiet: true
                            hint: "Zoom out"
                            onClicked: graph.zoom(false)
                        }
                        Text {
                            text: "±" + graph.span + " dB"
                            color: StudioTheme.secondary
                            font.pixelSize: 11
                        }
                        Tool {
                            glyph: "plus"
                            quiet: true
                            hint: "Zoom in"
                            onClicked: graph.zoom(true)
                        }
                        Tool {
                            glyph: "settings"
                            quiet: true
                            hint: "Graph overlays"
                            onClicked: win.openPage("Display")
                        }
                    }
                }
                Rectangle {
                    visible: !!win.s.measurementName
                    Layout.fillWidth: true
                    Layout.preferredHeight: 32
                    color: "#171d22"
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 18
                        anchors.rightMargin: 12
                        spacing: 8
                        Rectangle {
                            width: 6
                            height: 6
                            radius: 3
                            color: StudioTheme.teal
                        }
                        Text {
                            Layout.fillWidth: true
                            text: [win.s.measurementName, (win.s.measurement || {}).rig, (win.s.measurement || {}).compensationStatus].filter(Boolean).join("  ·  ")
                            elide: Text.ElideRight
                            color: StudioTheme.secondary
                            font.pixelSize: 11
                        }
                        Tool {
                            text: "Rig"
                            quiet: true
                            hint: "Edit measurement options"
                            enabled: !win.s.locked
                            implicitHeight: 25
                            onClicked: measure.editAttached()
                        }
                        Tool {
                            text: "Overlays"
                            quiet: true
                            implicitHeight: 25
                            onClicked: win.openPage("Display")
                        }
                        Tool {
                            glyph: "close"
                            quiet: true
                            hint: "Remove measurement"
                            enabled: !win.s.locked
                            implicitHeight: 23
                            onClicked: win.act("removeMeasurement")
                        }
                    }
                }
                ResponseGraph {
                    id: graph
                    host: win
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: StudioTheme.line
        }
        BottomStrip {
            host: win
            Layout.fillWidth: true
            Layout.preferredHeight: 88
        }
        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: StudioTheme.line
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 30
            color: "#12171b"
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 17
                anchors.rightMargin: 16
                spacing: 8
                Rectangle {
                    width: 6
                    height: 6
                    radius: 3
                    color: win.s.clipping ? StudioTheme.danger : win.s.streamInfo ? StudioTheme.teal : StudioTheme.muted
                }
                Text {
                    Layout.fillWidth: true
                    text: studio.status || "Waiting for audio"
                    color: StudioTheme.secondary
                    font.pixelSize: 11
                    elide: Text.ElideRight
                }
                Text {
                    visible: !!win.s.diagnostics && !!win.s.diagnosticsInfo
                    text: win.s.diagnosticsInfo || ""
                    color: StudioTheme.secondary
                    font.pixelSize: 10
                }
                Text {
                    visible: !!win.s.streamInfo
                    text: win.s.streamInfo ? "IN   " + win.s.streamInfo : ""
                    color: StudioTheme.secondary
                    font.pixelSize: 10
                }
                Text {
                    visible: !!win.s.outputInfo
                    text: win.s.outputInfo ? "OUT   " + win.s.outputInfo : ""
                    color: StudioTheme.secondary
                    font.pixelSize: 10
                }
                Rectangle {
                    width: 1
                    height: 13
                    color: StudioTheme.line
                }
                Text {
                    text: win.s.clipping ? "CLIP" : "PEAK"
                    font.pixelSize: 9
                    font.letterSpacing: 1
                    color: win.s.clipping ? StudioTheme.danger : StudioTheme.muted
                }
                Rectangle {
                    width: 82
                    height: 4
                    radius: 2
                    color: StudioTheme.line
                    Rectangle {
                        height: parent.height
                        radius: 2
                        width: parent.width * Math.min(1, Math.max(0, (Number(win.s.peakDb === undefined ? -100 : win.s.peakDb) + 60) / 60))
                        color: win.s.clipping ? StudioTheme.danger : StudioTheme.teal
                    }
                }
                Text {
                    text: win.s.peakDb === undefined || win.s.peakDb <= -99 ? "−∞ dBFS" : Number(win.s.peakDb).toFixed(1) + " dBFS"
                    font.pixelSize: 10
                    color: win.s.clipping ? StudioTheme.danger : StudioTheme.secondary
                }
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
            border.color: StudioTheme.gold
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
    Dialog {
        id: plug
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: 360
        title: "Switch output device?"
        modal: true
        standardButtons: Dialog.Yes | Dialog.No
        property var suggestion: win.s.suggestedDevice || ({})
        property bool remember: false
        onOpened: remember = false
        onSuggestionChanged: if (suggestion.id && !opened)
            open()
        contentItem: ColumnLayout {
            Label {
                text: (plug.suggestion.name || "A new device") + " is available."
            }
            CheckBox {
                text: "Remember my choice"
                checked: plug.remember
                onClicked: plug.remember = checked
            }
        }
        onAccepted: {
            win.act('configureDevice', {
                device: plug.suggestion.id,
                shared: !!win.s.shared,
                remember: plug.remember
            });
            win.act('dismissDevice');
        }
        onRejected: win.act('dismissDevice', {
            id: plug.suggestion.id,
            remember: plug.remember
        })
    }
}
