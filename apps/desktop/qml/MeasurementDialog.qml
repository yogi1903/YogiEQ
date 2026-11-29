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
    property string smooth: "On"
    property int normalization: 1000
    property Item searchAnchor: null
    property bool advanced: false
    readonly property bool importing: tab === "Import file"
    readonly property bool editing: tab === "Attached measurement"
    readonly property bool formVisible: importing || editing
    readonly property var rigs: ["B&K 5128", "GRAS 43AG-7", "GRAS 43AG-4", "B&K 4128",
                                 "Clone KB50xx + 711", "Clone KB006x + 711", "IEC 711",
                                 "HMS II.3", "Don't compensate"]
    signal chooseCalibration
    signal chooseFile

    parent: Overlay.overlay
    width: Math.min(tab === "Sources" ? 460 : formVisible ? 384 : 408, parent && parent.width > 16 ? parent.width - 16 : 384)
    height: Math.min(parent && parent.height > 16 ? parent.height - 16 : 510, desiredHeight)
    readonly property real desiredHeight: formVisible
        ? topPadding + bottomPadding + header.implicitHeight + formBody.implicitHeight + formFooter.implicitHeight + content.spacing * 2
        : tab === "Sources" ? 394 : 330
    readonly property bool anchoredSearch: tab === "Search" && !!searchAnchor && !!parent
    readonly property point anchorBottom: anchoredSearch ? searchAnchor.mapToItem(parent, 0, searchAnchor.height) : Qt.point(0, 0)
    readonly property point anchorTop: anchoredSearch ? searchAnchor.mapToItem(parent, 0, 0) : Qt.point(0, 0)
    x: !parent ? 0 : anchoredSearch ? Math.max(8, Math.min(parent.width - width - 8, anchorTop.x)) : (parent.width - width) / 2
    y: !parent ? 0 : !anchoredSearch ? (parent.height - height) / 2
        : anchorBottom.y + height + 12 <= parent.height ? anchorBottom.y + 5
        : Math.max(8, Math.min(parent.height - height - 8, anchorTop.y - height - 5))
    topPadding: 13
    leftPadding: 17
    rightPadding: 17
    bottomPadding: 14
    modal: !anchoredSearch
    closePolicy: Popup.CloseOnEscape | (anchoredSearch ? Popup.CloseOnPressOutside : Popup.NoAutoClose)
    focus: true
    background: Rectangle {
        radius: dlg.anchoredSearch ? 10 : 15
        border.color: "#292e37"
        gradient: Gradient {
            GradientStop { position: 0; color: "#1d2530" }
            GradientStop { position: 1; color: "#151a24" }
        }
    }
    Overlay.modal: Rectangle { color: "#8505090d" }

    component FormCaption: PanelKit.Caption {
        font.pixelSize: 9
        font.letterSpacing: 0.65
    }
    component Detail: PanelKit.TextLabel {
        color: "#a7afbc"
        font.pixelSize: 12
    }
    component QuietAction: AbstractButton {
        id: action
        hoverEnabled: true
        implicitHeight: 25
        implicitWidth: label.implicitWidth + 8
        Accessible.name: text
        background: Rectangle {
            radius: 4
            color: action.hovered ? "#252d38" : "transparent"
            border.color: action.visualFocus ? "#d8b547" : "transparent"
        }
        contentItem: Text {
            id: label
            text: action.text
            font.pixelSize: 11
            color: action.hovered ? "#e1e6ec" : "#a6adba"
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    function fileName(path) {
        const plain = String(path).split(/[\\/]/).pop();
        try { return decodeURIComponent(plain); } catch (e) { return plain; }
    }
    function show(name, anchorItem) {
        const next = name || "Search";
        if (anchorItem !== undefined)
            searchAnchor = anchorItem;
        else if (!opened)
            searchAnchor = null;
        if (next === "Sources") {
            sourceEditor.text = s.sourcesJson || "[]";
            sourceError.text = "";
        }
        if (next === "Import file" && tab !== next) {
            url = "";
            calibration = "";
            kind = "Headphone";
            rig = "B&K 5128";
            smooth = "On";
            normalization = 1000;
        }
        advanced = false;
        tab = next;
        open();
        if (next === "Search")
            Qt.callLater(function() { if (dlg.visible && dlg.tab === "Search") query.forceActiveFocus(); });
    }
    function selectedFile(value) {
        if (!importing)
            show("Import file");
        url = String(value);
        if (!opened)
            open();
    }
    function editAttached() {
        const m = s.measurement || {};
        calibration = m.calibrationPath || "";
        kind = /in-ear|iem/i.test(m.form || "") ? "IEM" : "Headphone";
        rig = m.compensate === false || !m.rig || /compensat/i.test(m.rig) ? "Don't compensate" : m.rig;
        normalization = Number(m.normalizeHz || 1000);
        smooth = m.smoothingOctaves !== undefined ? (Number(m.smoothingOctaves) > 0 ? "On" : "Off") : "Auto";
        show("Attached measurement");
    }
    function acceptMeasurement() {
        if ((!editing && !url) || s.locked)
            return;
        const options = {type: kind, rig: rig, smoothing: smooth, normalization: normalization};
        if (importing)
            options.url = url;
        if (calibration && rig !== "Don't compensate")
            options.calibrationPath = calibration;
        else
            options.useBuiltInCalibration = true;
        host.act(editing ? "prepareMeasurement" : "importMeasurement", options);
        close();
    }
    function chooseResult(index) {
        if (index >= 0 && index < results.count && !s.locked) {
            host.act("selectMeasurement", index);
            close();
        }
    }
    onClosed: token.clear()

    contentItem: ColumnLayout {
        id: content
        spacing: 9
        RowLayout {
            id: header
            Layout.fillWidth: true
            spacing: 4
            PanelKit.TextLabel {
                Layout.fillWidth: true
                text: dlg.importing ? "Import measurement" : dlg.editing ? "Measurement options"
                    : dlg.tab === "Sources" ? "Measurement sources" : "Search measurements"
                color: "#e9edf3"
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }
            AbstractButton {
                id: dismiss
                implicitWidth: 23
                implicitHeight: 22
                hoverEnabled: true
                Accessible.name: "Close"
                onClicked: dlg.close()
                background: Rectangle {
                    color: dismiss.hovered ? "#2a3039" : "transparent"
                    border.color: dismiss.visualFocus ? "#ddbe5c" : "transparent"
                    radius: width / 2
                }
                contentItem: Item {
                    Glyph { anchors.centerIn: parent; width: 10; height: 10; symbol: "close"; ink: "#96a1ac" }
                }
            }
        }

        ScrollView {
            id: formScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: dlg.formVisible
            clip: true
            contentWidth: availableWidth
            contentHeight: formBody.implicitHeight
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ColumnLayout {
                id: formBody
                width: formScroll.availableWidth
                spacing: 9
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 7
                    PanelKit.Button {
                        visible: dlg.importing
                        text: "Choose file…"
                        onClicked: dlg.chooseFile()
                    }
                    Detail {
                        Layout.fillWidth: true
                        wrapMode: Text.NoWrap
                        elide: Text.ElideMiddle
                        text: dlg.editing ? dlg.s.measurementName || "Measurement"
                            : dlg.url ? dlg.fileName(dlg.url) : "No file chosen"
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    FormCaption { text: "Type" }
                    PanelKit.Segments {
                        Layout.fillWidth: true
                        choices: ["Headphone", "IEM"]
                        value: dlg.kind
                        onChosen: function(value) { dlg.kind = value; }
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    FormCaption { text: "Measured on" }
                    PanelKit.Choice {
                        Layout.fillWidth: true
                        Accessible.name: "Measurement rig"
                        model: dlg.rigs.indexOf(dlg.rig) >= 0 ? dlg.rigs : dlg.rigs.concat([dlg.rig])
                        currentIndex: model.indexOf(dlg.rig)
                        onActivated: dlg.rig = currentText
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    FormCaption { text: "Apply smoothing (recommended)" }
                    PanelKit.Segments {
                        Layout.fillWidth: true
                        choices: ["Yes", "No"]
                        value: dlg.smooth === "On" ? "Yes" : dlg.smooth === "Off" ? "No" : ""
                        onChosen: function(value) { dlg.smooth = value === "Yes" ? "On" : "Off"; }
                    }
                }
                Detail {
                    Layout.fillWidth: true
                    lineHeightMode: Text.FixedHeight
                    lineHeight: 16
                    text: dlg.rig === "Don't compensate" ? "Shown without compensation, aligned to the preference bounds."
                        : dlg.calibration || (dlg.kind === "Headphone" && (/5128|KB006/i.test(dlg.rig)))
                        ? "Your measurement will be compensated against the chosen rig’s diffuse field HRTF and shown against the preference bounds."
                        : "Add a calibration file in Advanced to compensate this rig, or import the measurement without compensation."
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    visible: dlg.advanced
                    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: "#333b46" }
                    RowLayout {
                        Layout.fillWidth: true
                        FormCaption { Layout.fillWidth: true; text: "Normalize at" }
                        PanelKit.Choice {
                            Accessible.name: "Normalization frequency"
                            model: ["500 Hz", "1 kHz"]
                            currentIndex: dlg.normalization === 500 ? 0 : 1
                            onActivated: dlg.normalization = currentIndex === 0 ? 500 : 1000
                        }
                    }
                    PanelKit.Switch {
                        Layout.fillWidth: true
                        text: "Use smoothing from the file"
                        checked: dlg.smooth === "Auto"
                        onClicked: dlg.smooth = checked ? "Auto" : "On"
                    }
                    RowLayout {
                        visible: dlg.rig !== "Don't compensate"
                        Layout.fillWidth: true
                        PanelKit.Button { text: "Calibration file…"; onClicked: dlg.chooseCalibration() }
                        Detail {
                            Layout.fillWidth: true
                            elide: Text.ElideMiddle
                            wrapMode: Text.NoWrap
                            text: dlg.calibration ? dlg.fileName(dlg.calibration) : "Use built-in calibration"
                        }
                        QuietAction { visible: !!dlg.calibration; text: "Clear"; onClicked: dlg.calibration = "" }
                    }
                }
            }
        }
        RowLayout {
            id: formFooter
            visible: dlg.formVisible
            Layout.fillWidth: true
            spacing: 6
            QuietAction {
                text: dlg.advanced ? "Hide advanced" : "Advanced"
                onClicked: dlg.advanced = !dlg.advanced
            }
            Item { Layout.fillWidth: true }
            PanelKit.Button { text: "Cancel"; onClicked: dlg.close() }
            PanelKit.Button {
                text: dlg.editing ? "Save" : "Import"
                enabled: (dlg.editing || !!dlg.url) && !dlg.s.locked
                accent: enabled
                onClicked: dlg.acceptMeasurement()
            }
        }

        ColumnLayout {
            visible: dlg.tab === "Search"
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 8
            PanelKit.Field {
                id: query
                Layout.fillWidth: true
                placeholderText: "Search headphone or IEM models"
                Accessible.name: "Measurement search"
                onTextChanged: studio.search(text.trim())
                Keys.onDownPressed: if (results.count) { results.currentIndex = 0; results.forceActiveFocus(); }
                onAccepted: dlg.chooseResult(results.currentIndex >= 0 ? results.currentIndex : 0)
            }
            ListView {
                id: results
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: studio.searchResults
                currentIndex: -1
                highlightMoveDuration: 0
                keyNavigationEnabled: true
                activeFocusOnTab: count > 0
                ScrollBar.vertical: ScrollBar {}
                Keys.onReturnPressed: dlg.chooseResult(currentIndex)
                Keys.onEnterPressed: dlg.chooseResult(currentIndex)
                delegate: ItemDelegate {
                    id: entry
                    required property var modelData
                    required property int index
                    readonly property bool firstInModel: index === 0 || (studio.searchResults[index - 1] || {}).model !== modelData.model
                    width: results.width
                    implicitHeight: firstInModel ? 49 : 27
                    hoverEnabled: true
                    enabled: !dlg.s.locked
                    onClicked: dlg.chooseResult(index)
                    background: Rectangle { radius: 5; color: entry.hovered || (results.activeFocus && entry.ListView.isCurrentItem) ? "#2c3440" : "transparent" }
                    contentItem: ColumnLayout {
                        spacing: 1
                        PanelKit.TextLabel {
                            visible: entry.firstInModel
                            Layout.fillWidth: true
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                            wrapMode: Text.NoWrap
                            text: entry.modelData.model || entry.modelData.name || ""
                        }
                        Detail {
                            Layout.fillWidth: true
                            font.pixelSize: 11
                            text: [entry.modelData.variant, entry.modelData.source, entry.modelData.rig, entry.modelData.formFactor || entry.modelData.form || entry.modelData.type].filter(Boolean).join("  ·  ")
                            elide: Text.ElideRight
                            wrapMode: Text.NoWrap
                        }
                    }
                }
                Detail {
                    visible: results.count === 0
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.margins: 5
                    text: query.text.trim().length ? "No matching measurements yet." : "Search by model or import a local measurement file."
                }
            }
            RowLayout {
                Layout.fillWidth: true
                PanelKit.Button { text: "Sources"; onClicked: dlg.show("Sources") }
                Item { Layout.fillWidth: true }
                PanelKit.Button { text: "Import file…"; onClicked: dlg.show("Import file") }
            }
        }

        ColumnLayout {
            visible: dlg.tab === "Sources"
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 7
            Detail {
                Layout.fillWidth: true
                text: "Enable measurers or add a Squiglink site or GitHub repository to your local registry."
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                TextArea {
                    id: sourceEditor
                    Accessible.name: "Local source registry"
                    selectByMouse: true
                    font.pixelSize: 12
                    font.family: StudioTheme.mono
                    wrapMode: TextEdit.WrapAnywhere
                    color: "#e5e9ef"
                    background: Rectangle { radius: 6; color: "#0d1117"; border.color: sourceEditor.activeFocus ? "#d6b64e" : "#3a414c" }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                PanelKit.Field {
                    id: token
                    Layout.fillWidth: true
                    Accessible.name: "Optional GitHub token for this session"
                    placeholderText: "Optional GitHub token for this session"
                    echoMode: TextInput.Password
                }
                PanelKit.Button {
                    text: "Use token"
                    enabled: token.text.length > 0
                    onClicked: { dlg.host.act("setGitHubToken", token.text); token.clear(); }
                }
            }
            Detail {
                id: sourceError
                Layout.fillWidth: true
                color: StudioTheme.danger
                visible: !!text
            }
            RowLayout {
                Layout.fillWidth: true
                PanelKit.Button { text: "Back to search"; onClicked: dlg.show("Search") }
                Item { Layout.fillWidth: true }
                PanelKit.Button {
                    text: "Save sources"
                    accent: true
                    onClicked: {
                        try {
                            if (!Array.isArray(JSON.parse(sourceEditor.text)))
                                throw new Error("The registry must contain an array.");
                            sourceError.text = "";
                            dlg.host.act("saveSources", sourceEditor.text);
                        } catch (e) {
                            sourceError.text = e.message;
                        }
                    }
                }
            }
        }
    }
}
