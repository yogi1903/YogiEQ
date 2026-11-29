import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: pane
    required property var host
    property bool general: false
    readonly property var s: host.s
    property string chosen: ""
    property bool shared: false
    property int bits: 0
    property int latency: 30
    property int hold: 0
    property string period: "Auto"
    property string memory: "Ask"
    property bool diagnostics: false
    function load(id) {
        chosen = id;
        var options = (s.deviceOptions || {})[id] || {};
        shared = options.shared === undefined ? (id === s.device && !!s.shared) : !!options.shared;
        bits = Number(options.bits === undefined ? (s.bits || 0) : options.bits);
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
                Section {
                    text: "Diagnostics"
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
                    text: "Volume keys…"
                    onClicked: pane.general = true
                }
            }
            ColumnLayout {
                visible: pane.general
                Layout.fillWidth: true
                spacing: 10
                Section {
                    text: "Volume keys"
                }
                PanelKit.Switch {
                    Layout.fillWidth: true
                    trailing: true
                    text: "Use the volume keys for YogiEQ volume"
                    checked: !!pane.s.volumeKeys
                    onClicked: pane.host.setValue("volumeKeys", checked)
                }
                RowLayout {
                    Layout.fillWidth: true
                    Note {
                        text: "Volume key step"
                    }
                    PanelKit.Field {
                        Layout.preferredWidth: 68
                        text: String(pane.s.volumeStep || .5)
                        validator: DoubleValidator {
                            bottom: .1
                            top: 12
                        }
                        onEditingFinished: if (acceptableInput)
                            pane.host.setValue("volumeStep", Number(text))
                    }
                    PanelKit.TextLabel {
                        text: "dB"
                    }
                }
                Note {
                    visible: !!pane.s.volumeKeyStatus
                    text: pane.s.volumeKeyStatus || ""
                }
                PanelKit.Button {
                    text: "Output settings…"
                    onClicked: pane.general = false
                }
            }
        }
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
