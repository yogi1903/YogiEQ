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
    flags: Qt.Window | Qt.FramelessWindowHint | (pinned ? Qt.WindowStaysOnTopHint : 0)
    property bool pinned: false
    property bool dimmed: false
    property bool showBands: true
    readonly property real density: Math.min(1, Math.max(.67, width / 1326))
    readonly property var graphViewport: graph
    readonly property bool toneOpen: bottomRack.toneOpen
    function toggleMaximized() {
        if (visibility === Window.Maximized)
            showNormal();
        else
            showMaximized();
    }
    function openMeasurements() {
        measure.show("Search", targetGroup);
    }
    function editMeasurement() {
        measure.editAttached();
    }
    function shortLabel(value, count) {
        return value.length > count ? value.slice(0, count - 1) + "…" : value;
    }
    color: "transparent"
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
            radius: height / 2
            gradient: Gradient {
                GradientStop {
                    position: 0
                    color: hdr.hovered ? "#333c47" : "#252b35"
                }
                GradientStop {
                    position: 1
                    color: hdr.hovered ? "#29313b" : "#191e27"
                }
            }
            border.color: hdr.visualFocus ? StudioTheme.gold : "#252b34"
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
                color: StudioTheme.gold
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
                color: tag.onAir ? "#e7bc49" : "#70c58a"
            }
            FooterText {
                text: tag.label
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: win.visibility === Window.Maximized ? 0 : 8
        color: "#0e1319"
        border.width: 1
        border.color: "#323943"
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 1
        spacing: 0
        Item {
            id: chrome
            Layout.fillWidth: true
            Layout.preferredHeight: 44
            MouseArea {
                anchors.fill: parent
                onPressed: function (mouse) {
                    if (mouse.button === Qt.LeftButton)
                        win.startSystemMove();
                }
                onDoubleClicked: win.toggleMaximized()
            }
            RowLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: 10
                anchors.rightMargin: 1
                anchors.topMargin: 3
                height: 30
                spacing: Math.round(8 * win.density)
                Item {
                    Layout.preferredWidth: 211 * win.density
                    Layout.fillHeight: true
                    Image {
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        width: 183 * win.density
                        height: 30 * win.density
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                        Accessible.role: Accessible.StaticText
                        Accessible.name: "GraphWorks EQ"
                        source: "data:image/png;base64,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"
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
                Row {
                    Tool {
                        glyph: "minus"
                        quiet: true
                        implicitWidth: Math.round(39 * win.density)
                        hint: "Minimize"
                        onClicked: win.showMinimized()
                    }
                    Tool {
                        glyph: win.visibility === Window.Maximized ? "restore" : "maximize"
                        quiet: true
                        implicitWidth: Math.round(39 * win.density)
                        hint: "Maximize or restore"
                        onClicked: win.toggleMaximized()
                    }
                    Tool {
                        glyph: "close"
                        quiet: true
                        implicitWidth: Math.round(39 * win.density)
                        hint: "Close"
                        onClicked: win.close()
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                ResponseGraph {
                    id: graph
                    host: win
                    anchors.fill: parent
                    anchors.leftMargin: 9
                    anchors.rightMargin: 10
                    anchors.topMargin: 1
                    anchors.bottomMargin: 11
                }
            }
            Rectangle {
                visible: win.showBands
                width: 1
                Layout.fillHeight: true
                color: "#343b44"
            }
            BandList {
                host: win
                visible: win.showBands
                Layout.preferredWidth: Math.max(234, win.width * .21 - 1)
                Layout.fillHeight: true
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
    Repeater {
        model: [Qt.TopEdge, Qt.BottomEdge, Qt.LeftEdge, Qt.RightEdge, Qt.TopEdge | Qt.LeftEdge, Qt.TopEdge | Qt.RightEdge, Qt.BottomEdge | Qt.LeftEdge, Qt.BottomEdge | Qt.RightEdge]
        delegate: MouseArea {
            required property int modelData
            property bool horizontalEdge: !!(modelData & (Qt.LeftEdge | Qt.RightEdge))
            property bool verticalEdge: !!(modelData & (Qt.TopEdge | Qt.BottomEdge))
            x: modelData & Qt.RightEdge ? win.width - width : 0
            y: modelData & Qt.BottomEdge ? win.height - height : 0
            width: horizontalEdge ? (verticalEdge ? 8 : 4) : win.width
            height: verticalEdge ? (horizontalEdge ? 8 : 4) : win.height
            z: 10
            enabled: win.visibility !== Window.Maximized && win.visibility !== Window.FullScreen
            cursorShape: horizontalEdge && verticalEdge ? (modelData === (Qt.TopEdge | Qt.LeftEdge) || modelData === (Qt.BottomEdge | Qt.RightEdge) ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor) : horizontalEdge ? Qt.SizeHorCursor : Qt.SizeVerCursor
            onPressed: win.startSystemResize(modelData)
        }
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
                    color: keepChoice.checked ? StudioTheme.gold : "#0e141c"
                    border.color: keepChoice.visualFocus ? StudioTheme.text : keepChoice.checked ? StudioTheme.gold : "#515a65"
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
        question: (suggestion.name || "A new output device") + " connected, change GraphWorks EQ output to it?"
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
