import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: pane
    required property var host
    property bool general: false
    readonly property var s: host.s
    property string chosen: ""
    readonly property bool systemMixerOnly: Qt.platform.os === "linux" && chosen === "default"
    property bool shared: false
    property int bits: 0
    property int latency: 30
    property int hold: 0
    property string period: "Auto"
    property string memory: "Ask"
    property bool diagnostics: false
    property bool shortcutsVisible: false
    readonly property real volumeStep: Number(s.volumeStep || .5)
    property real lastCustomStep: .5
    signal navigate(string page)
    function load(id) {
        chosen = id;
        var options = (s.deviceOptions || {})[id] || {};
        shared = systemMixerOnly || (options.shared === undefined ? (id === s.device && !!s.shared) : !!options.shared);
        bits = systemMixerOnly ? 0 : Number(options.bits === undefined ? (s.bits || 0) : options.bits);
        latency = Number(options.latencyMs || s.latencyMs || 30);
        hold = Number(options.holdSeconds === undefined ? (s.holdSeconds || 0) : options.holdSeconds);
        period = String(options.period || s.period || "Auto");
        memory = String(options.presetMemory || s.presetMemory || "Ask");
        diagnostics = !!(options.diagnostics === undefined ? s.diagnostics : options.diagnostics);
    }
    component Section: PanelKit.Caption {
        Layout.topMargin: 12
        Layout.fillWidth: true
    }
    component Note: PanelKit.TextLabel {
        Layout.fillWidth: true
        color: "#979fac"
    }
    component NavigationRow: Rectangle {
        id: nav
        required property string label
        property bool arrow: false
        signal activated
        Layout.fillWidth: true
        implicitHeight: 34
        radius: height / 2
        activeFocusOnTab: true
        gradient: Gradient {
            GradientStop {
                position: 0
                color: click.containsMouse ? "#2a333e" : "#232b35"
            }
            GradientStop {
                position: 1
                color: "#171d26"
            }
        }
        border.color: activeFocus ? StudioTheme.accent : "#2a3039"
        Accessible.role: Accessible.Button
        Accessible.name: label
        Accessible.onPressAction: activated()
        Keys.onSpacePressed: activated()
        Keys.onReturnPressed: activated()
        PanelKit.TextLabel {
            anchors.left: parent.left
            anchors.leftMargin: 13
            anchors.verticalCenter: parent.verticalCenter
            text: nav.label
            font.weight: Font.DemiBold
        }
        PanelKit.TextLabel {
            anchors.right: parent.right
            anchors.rightMargin: 13
            anchors.verticalCenter: parent.verticalCenter
            visible: nav.arrow
            color: "#828b97"
            text: "→"
        }
        MouseArea {
            id: click
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: nav.activated()
        }
    }
    ScrollView {
        id: scroller
        anchors.fill: parent
        anchors.bottomMargin: pane.general ? 0 : actions.height + 12
        clip: true
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ColumnLayout {
            width: scroller.availableWidth
            spacing: 9
            ColumnLayout {
                Layout.fillWidth: true
                visible: !pane.general
                spacing: 9
                Section {
                    text: "Device"
                }
                RowLayout {
                    Layout.fillWidth: true
                    Note {
                        text: "Output device"
                    }
                    PanelKit.Choice {
                        Layout.preferredWidth: Math.min(184, pane.width * .53)
                        model: studio.devices
                        textRole: "name"
                        valueRole: "id"
                        currentIndex: {
                            var devs = studio.devices || [];
                            for (var i = 0; i < devs.length; i++)
                                if (String(devs[i].id) === pane.chosen)
                                    return i;
                            return -1;
                        }
                        displayText: currentIndex < 0 ? "Choose output…" : currentText
                        onActivated: pane.load(String(currentValue))
                    }
                }
                Note {
                    text: "Preset for this device: " + (((pane.s.deviceOptions || {})[pane.chosen] || {}).preset || pane.s.presetName || "Blank")
                }
                PanelKit.Switch {
                    Layout.fillWidth: true
                    trailing: true
                    text: Qt.platform.os === "windows" ? "Windows Mixer Output" : "System Mixer Output"
                    checked: pane.shared
                    enabled: !pane.systemMixerOnly
                    onClicked: pane.shared = checked
                }
                Section {
                    text: "Output bit depth"
                }
                PanelKit.Segments {
                    Layout.fillWidth: true
                    subtle: true
                    enabled: !pane.shared
                    choices: ["Auto", "16-bit", "24-bit", "32-bit"]
                    value: pane.bits ? pane.bits + "-bit" : "Auto"
                    onChosen: function (v) {
                        pane.bits = parseInt(v) || 0;
                    }
                }
                Note {
                    visible: pane.shared
                    text: "Set by the system mixer."
                }
                Section {
                    text: "Engine timing"
                }
                Note {
                    text: "Target latency"
                }
                PanelKit.Segments {
                    Layout.fillWidth: true
                    subtle: true
                    choices: ["20 ms", "30 ms", "50 ms", "80 ms"]
                    value: pane.latency + " ms"
                    onChosen: function (v) {
                        pane.latency = parseInt(v);
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Note {
                        text: "Device period"
                    }
                    PanelKit.Choice {
                        model: ["Auto", "2", "5", "10", "20"]
                        currentIndex: Math.max(0, model.indexOf(pane.period))
                        displayText: currentText === "Auto" ? currentText : currentText + " ms"
                        onActivated: pane.period = currentText
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Note {
                        text: "Hold device after playback (seconds)"
                    }
                    PanelKit.Field {
                        Layout.preferredWidth: 64
                        text: String(pane.hold)
                        validator: IntValidator {
                            bottom: 0
                            top: 600
                        }
                        onEditingFinished: {
                            if (acceptableInput)
                                pane.hold = Number(text);
                            text = String(pane.hold);
                        }
                    }
                }
                Section {
                    text: "Device behavior"
                }
                RowLayout {
                    Layout.fillWidth: true
                    Note {
                        text: "Device preset memory"
                    }
                    PanelKit.Choice {
                        model: ["Ask", "Remember", "Never"]
                        currentIndex: Math.max(0, model.indexOf(pane.memory))
                        onActivated: pane.memory = currentText
                    }
                }
                PanelKit.Button {
                    objectName: "forgetDeviceChoices"
                    readonly property int remembered: Number(pane.s.rememberedDeviceCount || 0)
                    text: "Forget remembered device choices (" + remembered + ")"
                    enabled: remembered > 0
                    onClicked: {
                        pane.host.act("forgetDeviceChoices");
                        pane.memory = "Ask";
                    }
                }
                Section {
                    text: "Diagnostics"
                }
                PanelKit.Switch {
                    objectName: "recordDiagnostics"
                    Layout.fillWidth: true
                    trailing: true
                    text: "Record audio for troubleshooting"
                    checked: !!pane.s.recordAudio
                    onClicked: pane.host.setValue("recordAudio", checked)
                }
                Note {
                    text: pane.s.recordingDirectory ? "Input and output recordings are saved in " + pane.s.recordingDirectory : "Save a local copy of the incoming and outgoing audio."
                    wrapMode: Text.WrapAnywhere
                }
                Note {
                    visible: !!pane.s.recordingStatus && (pane.s.recordAudio || pane.s.recordingState === "Error" || pane.s.recordingState === "Stopped")
                    text: pane.s.recordingStatus || ""
                }
                PanelKit.Switch {
                    Layout.fillWidth: true
                    trailing: true
                    text: "Show diagnostics in the status bar"
                    checked: pane.diagnostics
                    onClicked: pane.diagnostics = checked
                }
                Note {
                    text: "Stream format and exclusivity for troubleshooting."
                }
                PanelKit.Button {
                    text: "Settings…"
                    onClicked: pane.navigate("Settings")
                }
            }
            ColumnLayout {
                visible: pane.general && !pane.shortcutsVisible
                Layout.fillWidth: true
                spacing: 7
                Repeater {
                    model: ["Output", "Upsampling", "Convolution"]
                    delegate: NavigationRow {
                        required property string modelData
                        label: modelData
                        arrow: true
                        onActivated: pane.navigate(modelData)
                    }
                }
                Section {
                    text: "Startup"
                    visible: !!pane.s.startupSupported
                }
                PanelKit.Switch {
                    objectName: "startAtLoginSwitch"
                    visible: !!pane.s.startupSupported
                    Layout.fillWidth: true
                    trailing: true
                    text: "Start YogiEQ when I sign in"
                    checked: !!pane.s.startAtLogin
                    onClicked: pane.host.setValue("startAtLogin", checked)
                }
                PanelKit.Switch {
                    objectName: "startInTraySwitch"
                    visible: !!pane.s.startupSupported && !!pane.s.traySupported
                    Layout.fillWidth: true
                    trailing: true
                    text: "Start in the tray"
                    checked: !!pane.s.startInTray
                    onClicked: pane.host.setValue("startInTray", checked)
                }
                Note {
                    visible: !!pane.s.startupSupported && !!pane.s.traySupported
                    text: "Applies only when YogiEQ starts at sign-in."
                }
                Note {
                    visible: startupPolicy.visible
                    text: "Default output device at start"
                }
                Rectangle {
                    id: startupPolicy
                    objectName: "startupOutputPolicy"
                    visible: !!pane.s.startupSupported && pane.s.startupDevicePolicy !== undefined
                    Layout.fillWidth: true
                    implicitHeight: 31
                    radius: height / 2
                    color: "#090c11"
                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 3
                        spacing: 0
                        Repeater {
                            model: ["Ask each time", "Always, without asking", "Never"]
                            delegate: PanelKit.Button {
                                required property string modelData
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.preferredWidth: implicitWidth
                                padding: 8
                                text: modelData
                                accent: String(pane.s.startupDevicePolicy || "Ask each time") === modelData
                                onClicked: pane.host.setValue("startupDevicePolicy", modelData)
                            }
                        }
                    }
                }
                Section {
                    text: "Volume keys"
                }
                PanelKit.Switch {
                    Layout.fillWidth: true
                    trailing: true
                    text: "Use the volume keys for YogiEQ’s volume"
                    checked: !!pane.s.volumeKeys
                    onClicked: pane.host.setValue("volumeKeys", checked)
                }
                Note {
                    text: "Volume key step"
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    PanelKit.Segments {
                        Layout.fillWidth: true
                        subtle: true
                        choices: ["1 dB", "3 dB", "Custom"]
                        value: pane.volumeStep === 1 ? "1 dB" : pane.volumeStep === 3 ? "3 dB" : "Custom"
                        onChosen: function (v) {
                            if (pane.volumeStep !== 1 && pane.volumeStep !== 3)
                                pane.lastCustomStep = pane.volumeStep;
                            pane.host.setValue("volumeStep", v === "1 dB" ? 1 : v === "3 dB" ? 3 : pane.lastCustomStep);
                            if (v === "Custom")
                                Qt.callLater(function () {
                                    customStep.forceActiveFocus();
                                    customStep.selectAll();
                                });
                        }
                    }
                    PanelKit.Field {
                        id: customStep
                        objectName: "customVolumeStep"
                        visible: pane.volumeStep !== 1 && pane.volumeStep !== 3
                        Layout.preferredWidth: 61
                        horizontalAlignment: Text.AlignHCenter
                        Accessible.name: "Custom volume key step in decibels"
                        Binding {
                            target: customStep
                            property: "text"
                            when: !customStep.activeFocus
                            value: pane.volumeStep.toLocaleString(Qt.locale(), 'f', 1) + " dB"
                        }
                        onActiveFocusChanged: if (activeFocus) {
                            text = pane.volumeStep.toLocaleString(Qt.locale(), 'f', 1);
                            selectAll();
                        }
                        validator: DoubleValidator {
                            bottom: .1
                            top: 12
                            decimals: 1
                        }
                        onEditingFinished: {
                            if (acceptableInput) {
                                var number = Number.fromLocaleString(Qt.locale(), text);
                                if (Number.isFinite(number))
                                    pane.host.setValue("volumeStep", number);
                            }
                            focus = false;
                        }
                    }
                }
                Note {
                    text: "Hold Shift while adjusting volume for finer steps."
                }
                Note {
                    visible: !!pane.s.volumeKeyStatus
                    text: pane.s.volumeKeyStatus || ""
                }
                Section {
                    text: "App"
                }
                NavigationRow {
                    objectName: "keyboardShortcutHelp"
                    label: "Keyboard shortcuts"
                    onActivated: pane.shortcutsVisible = true
                }
                Note {
                    text: Qt.application.name + (Qt.application.version ? " " + Qt.application.version : "")
                }
                NavigationRow {
                    objectName: "quitApplication"
                    label: "Quit YogiEQ"
                    onActivated: Qt.quit()
                }
            }
            ColumnLayout {
                visible: pane.general && pane.shortcutsVisible
                Layout.fillWidth: true
                spacing: 10
                NavigationRow {
                    label: "Back to Settings"
                    onActivated: pane.shortcutsVisible = false
                }
                Section {
                    text: "Editing"
                }
                Repeater {
                    model: [
                        {
                            action: "Undo",
                            keys: undoKey.nativeText
                        },
                        {
                            action: "Redo",
                            keys: redoKey.nativeText
                        },
                        {
                            action: "Save preset",
                            keys: saveKey.nativeText
                        },
                        {
                            action: "Adjust focused control",
                            keys: "← / →"
                        },
                        {
                            action: "Fine adjustment",
                            keys: "Shift + ← / →"
                        },
                        {
                            action: "Close an open panel",
                            keys: escapeKey.nativeText
                        }
                    ]
                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        PanelKit.TextLabel {
                            Layout.fillWidth: true
                            text: modelData.action
                        }
                        Note {
                            text: modelData.keys
                            horizontalAlignment: Text.AlignRight
                        }
                    }
                }
            }
        }
    }
    Shortcut {
        id: undoKey
        sequence: "Ctrl+Z"
        enabled: false
    }
    Shortcut {
        id: redoKey
        sequence: Qt.platform.os === "windows" ? "Ctrl+Y" : "Ctrl+Shift+Z"
        enabled: false
    }
    Shortcut {
        id: saveKey
        sequence: "Ctrl+S"
        enabled: false
    }
    Shortcut {
        id: escapeKey
        sequence: "Esc"
        enabled: false
    }
    ColumnLayout {
        id: actions
        visible: !pane.general
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        spacing: 10
        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: "#353a44"
        }
        Note {
            text: "Applying restarts the audio output. Playback pauses briefly."
        }
        RowLayout {
            Layout.fillWidth: true
            PanelKit.Button {
                Layout.fillWidth: true
                text: "Apply"
                enabled: !!pane.chosen
                onClicked: pane.host.act("configureDevice", {
                    device: pane.chosen,
                    shared: pane.shared,
                    bits: pane.bits,
                    latencyMs: pane.latency,
                    holdSeconds: pane.hold,
                    period: pane.period,
                    presetMemory: pane.memory,
                    diagnostics: pane.diagnostics
                })
            }
            PanelKit.Button {
                Layout.preferredWidth: 86
                text: "Revert"
                onClicked: pane.load(String(pane.s.device || ""))
            }
        }
    }
}
