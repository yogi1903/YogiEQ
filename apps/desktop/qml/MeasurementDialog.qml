import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: dlg
    required property var host
    readonly property var s: host.s
    property string tab: "Search"
    property string url: ""
    property string calibration: ""
    property string kind: "Headphone"
    property string rig: "B&K 5128"
    property string smooth: "Auto"
    property int normalization: 1000
    signal chooseCalibration
    signal chooseFile
    width: Math.min(590, parent.width - 30)
    height: Math.min(495, parent.height - 60)
    x: (parent.width - width) / 2
    y: (parent.height - height) / 2
    modal: true
    focus: true
    padding: 20
    background: Rectangle {
        color: StudioTheme.surface
        radius: 8
        border.color: StudioTheme.line
    }
    Overlay.modal: Rectangle {
        color: "#88070809"
    }
    function show(name) {
        tab = name || "Search";
        if (tab === "Sources")
            sourceEditor.text = s.sourcesJson || "[]";
        open();
    }
    function selectedFile(value) {
        url = String(value);
        tab = "Import file";
    }
    function editAttached() {
        var m = s.measurement || {};
        calibration = m.calibrationPath || "";
        kind = (String(m.form || '').toLowerCase().indexOf('in-ear') >= 0 || String(m.form || '').toUpperCase() === 'IEM') ? 'IEM' : 'Headphone';
        rig = m.rig || "Don't compensate";
        normalization = Number(m.normalizeHz || 1000);
        smooth = !m.smoothingKnown && !m.smoothingOctaves ? "Auto" : m.smoothingOctaves > 0 ? "On" : "Off";
        tab = "Attached measurement";
        open();
    }
    contentItem: ColumnLayout {
        spacing: 11
        RowLayout {
            Layout.fillWidth: true
            Text {
                text: "Measurements"
                color: StudioTheme.text
                font.pixelSize: 22
                font.weight: Font.DemiBold
            }
            Item {
                Layout.fillWidth: true
            }
            Tool {
                glyph: "close"
                quiet: true
                hint: "Close measurements"
                onClicked: dlg.close()
            }
        }
        RowLayout {
            Repeater {
                model: ["Search", "Import file", "Sources"]
                delegate: Tool {
                    required property string modelData
                    text: modelData
                    active: dlg.tab === modelData
                    onClicked: dlg.show(modelData)
                }
            }
            Item {
                Layout.fillWidth: true
            }
        }
        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: StudioTheme.line
        }
        ColumnLayout {
            visible: dlg.tab === "Search"
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 8
            TextField {
                id: query
                Layout.fillWidth: true
                placeholderText: "Search headphone or IEM models"
                selectByMouse: true
                Accessible.name: "Measurement search"
                onTextChanged: studio.search(text.trim())
            }
            ListView {
                id: results
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 3
                model: studio.searchResults
                ScrollBar.vertical: ScrollBar {}
                delegate: ItemDelegate {
                    id: entry
                    required property var modelData
                    required property int index
                    width: results.width
                    readonly property bool firstInModel: index === 0 || (studio.searchResults[index - 1] || {}).model !== modelData.model
                    implicitHeight: firstInModel ? 55 : 36
                    contentItem: Column {
                        spacing: 4
                        Text {
                            width: parent.width
                            visible: entry.firstInModel
                            text: entry.modelData.model || entry.modelData.name || ""
                            color: StudioTheme.text
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        Text {
                            width: parent.width
                            text: [entry.modelData.variant, entry.modelData.source, entry.modelData.rig, entry.modelData.formFactor || entry.modelData.form || entry.modelData.type].filter(Boolean).join("   ·   ")
                            font.pixelSize: 11
                            color: StudioTheme.secondary
                            elide: Text.ElideRight
                        }
                    }
                    onClicked: {
                        dlg.host.act("selectMeasurement", index);
                        dlg.close();
                    }
                }
                Text {
                    visible: results.count === 0
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.topMargin: 10
                    wrapMode: Text.WordWrap
                    color: StudioTheme.secondary
                    font.pixelSize: 13
                    text: query.text.trim().length ? "No matching measurements yet." : "Search the enabled public sources, or import a local measurement."
                }
            }
        }
        ColumnLayout {
            visible: dlg.tab === "Import file" || dlg.tab === "Attached measurement"
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 8
            RowLayout {
                Layout.fillWidth: true
                visible: dlg.tab === "Import file"
                Tool {
                    glyph: "folder"
                    text: "Choose file…"
                    onClicked: dlg.chooseFile()
                }
                Text {
                    Layout.fillWidth: true
                    color: StudioTheme.secondary
                    font.pixelSize: 12
                    elide: Text.ElideMiddle
                    text: dlg.url ? decodeURIComponent(dlg.url.split("/").pop()) : "No file selected"
                }
            }
            Text {
                Layout.fillWidth: true
                visible: dlg.tab === "Attached measurement"
                text: dlg.s.measurementName || ""
                color: StudioTheme.text
                font.pixelSize: 14
                elide: Text.ElideMiddle
            }
            LabelSmall {
                text: "FORM FACTOR"
            }
            RowLayout {
                Repeater {
                    model: ["Headphone", "IEM"]
                    delegate: Tool {
                        required property string modelData
                        text: modelData
                        active: dlg.kind === modelData
                        onClicked: dlg.kind = modelData
                    }
                }
            }
            LabelSmall {
                text: "MEASUREMENT RIG"
            }
            ComboBox {
                Layout.fillWidth: true
                model: ["B&K 5128", "GRAS 43AG-7", "GRAS 43AG-4", "B&K 4128", "Clone KB50xx + 711", "Clone KB006x + 711", "IEC 711", "HMS II.3", "Don't compensate"]
                currentIndex: Math.max(0, model.indexOf(dlg.rig))
                onActivated: dlg.rig = currentText
            }
            RowLayout {
                Layout.fillWidth: true
                visible: dlg.rig !== "Don't compensate"
                Tool {
                    text: "Calibration file…"
                    glyph: "folder"
                    hint: "Use a local rig calibration curve"
                    onClicked: dlg.chooseCalibration()
                }
                Text {
                    Layout.fillWidth: true
                    text: dlg.calibration ? decodeURIComponent(dlg.calibration.split("/").pop()) : "Use built-in calibration"
                    elide: Text.ElideMiddle
                    color: StudioTheme.secondary
                    font.pixelSize: 11
                }
                Tool {
                    visible: !!dlg.calibration
                    glyph: "close"
                    quiet: true
                    hint: "Use built-in calibration"
                    onClicked: dlg.calibration = ""
                }
            }
            RowLayout {
                ColumnLayout {
                    Layout.fillWidth: true
                    LabelSmall {
                        text: "SMOOTHING"
                    }
                    ComboBox {
                        Layout.fillWidth: true
                        model: ["Auto", "On", "Off"]
                        currentIndex: Math.max(0, model.indexOf(dlg.smooth))
                        onActivated: dlg.smooth = currentText
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    LabelSmall {
                        text: "NORMALIZE AT"
                    }
                    ComboBox {
                        Layout.fillWidth: true
                        model: ["500 Hz", "1 kHz"]
                        currentIndex: dlg.normalization === 500 ? 0 : 1
                        onActivated: dlg.normalization = currentIndex === 0 ? 500 : 1000
                    }
                }
            }
            Item {
                Layout.fillHeight: true
            }
            Tool {
                Layout.alignment: Qt.AlignRight
                text: dlg.tab === "Attached measurement" ? "Apply options" : "Import measurement"
                strong: true
                enabled: (dlg.tab === "Attached measurement" || !!dlg.url) && !dlg.s.locked
                onClicked: {
                    var options = {
                        url: dlg.url,
                        type: dlg.kind,
                        rig: dlg.rig,
                        smoothing: dlg.smooth,
                        normalization: dlg.normalization
                    };
                    if (dlg.calibration && dlg.rig !== "Don't compensate")
                        options.calibrationPath = dlg.calibration;
                    else
                        options.useBuiltInCalibration = true;
                    dlg.host.act(dlg.tab === "Attached measurement" ? "prepareMeasurement" : "importMeasurement", options);
                    dlg.close();
                }
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: dlg.tab === "Sources"
            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: StudioTheme.secondary
                font.pixelSize: 12
                text: "Local source registry. Enable measurers or add a Squiglink site or GitHub repository."
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                TextArea {
                    id: sourceEditor
                    selectByMouse: true
                    font.pixelSize: 12
                    font.family: Qt.platform.os === "windows" ? "Consolas" : "monospace"
                    wrapMode: TextEdit.WrapAnywhere
                }
            }
            RowLayout {
                Layout.fillWidth: true
                TextField {
                    id: token
                    Layout.fillWidth: true
                    placeholderText: "Optional GitHub token for this session"
                    echoMode: TextInput.Password
                    selectByMouse: true
                }
                Tool {
                    text: "Use token"
                    enabled: token.text.length > 0
                    onClicked: {
                        dlg.host.act('setGitHubToken', token.text);
                        token.clear();
                    }
                }
            }
            Text {
                id: sourceError
                Layout.fillWidth: true
                color: StudioTheme.danger
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                visible: text.length > 0
            }
            Tool {
                text: "Save sources"
                strong: true
                Layout.alignment: Qt.AlignRight
                onClicked: {
                    try {
                        JSON.parse(sourceEditor.text);
                        sourceError.text = "";
                        dlg.host.act("saveSources", sourceEditor.text);
                    } catch (e) {
                        sourceError.text = "Check the JSON syntax. " + e.message;
                    }
                }
            }
        }
    }
}
