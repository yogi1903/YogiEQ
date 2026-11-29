import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: strip
    required property var host
    readonly property var s: host.s
    color: StudioTheme.surface
    component Rule: Rectangle {
        Layout.preferredWidth: 1
        Layout.preferredHeight: 53
        color: StudioTheme.line
    }
    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        spacing: 10
        ColumnLayout {
            spacing: 7
            LabelSmall {
                text: "EDIT CHANNEL"
            }
            RowLayout {
                spacing: 2
                Repeater {
                    model: ["Left", "Both", "Right"]
                    delegate: Tool {
                        required property string modelData
                        text: modelData === "Both" ? "Linked" : modelData[0]
                        hint: "Edit " + modelData.toLowerCase() + " channels"
                        pad: 7
                        implicitWidth: modelData === 'Both' ? 49 : 28
                        implicitHeight: 28
                        active: (strip.s.editChannel || "Both") === modelData
                        enabled: !strip.s.locked
                        onClicked: strip.host.setValue('editChannel', modelData)
                    }
                }
            }
        }
        Rule {}
        ColumnLayout {
            spacing: 6
            LabelSmall {
                text: "DSP CHAIN"
            }
            RowLayout {
                spacing: 4
                Tool {
                    text: strip.width > 1200 ? "Convolution" : "IR"
                    glyph: "chain"
                    hint: "Convolution"
                    active: !!strip.s.convolution
                    implicitHeight: 28
                    onClicked: strip.host.openPage("Convolution")
                }
                Tool {
                    text: strip.width > 1200 ? "Upsampling" : "SRC"
                    glyph: "bars"
                    hint: "Upsampling"
                    active: !!strip.s.upsampleTier && strip.s.upsampleTier !== "Off"
                    implicitHeight: 28
                    onClicked: strip.host.openPage("Upsampling")
                }
            }
        }
        Rule {}
        ColumnLayout {
            spacing: 7
            LabelSmall {
                text: "COMPARE"
            }
            RowLayout {
                spacing: 2
                Tool {
                    id: ab
                    objectName: "holdCompare"
                    text: "A/B"
                    hint: "Hold to audition the reference"
                    active: !!strip.s.compareHeld
                    implicitHeight: 28
                    enabled: !strip.s.locked && !strip.s.bypass
                    onPressed: strip.host.setValue("compareHeld", true)
                    onReleased: strip.host.setValue("compareHeld", false)
                    onCanceled: strip.host.setValue("compareHeld", false)
                    onActiveFocusChanged: if (!activeFocus && strip.s.compareHeld)
                        strip.host.setValue("compareHeld", false)
                }
                Tool {
                    glyph: "down"
                    quiet: true
                    hint: "Comparison and level matching"
                    implicitWidth: 25
                    implicitHeight: 28
                    onClicked: strip.host.openPage("Compare")
                }
            }
        }
        Rule {}
        NumberControl {
            Layout.preferredWidth: 64
            enabled: !strip.s.locked
            title: "Tilt"
            value: strip.s.tiltDbOct || 0
            minimum: -3
            maximum: 3
            step: .01
            decimals: 2
            unit: "dB/oct"
            onBegan: strip.host.act("beginGesture")
            onEnded: strip.host.act("endGesture")
            onEdited: function (n) {
                strip.host.setValue("tiltDbOct", n);
            }
        }
        Tool {
            glyph: "down"
            quiet: true
            hint: "Tilt and midrange controls"
            implicitWidth: 20
            onClicked: strip.host.openPage("Tilt")
        }
        Rule {}
        NumberControl {
            Layout.preferredWidth: 52
            title: "Trim"
            value: strip.s.trimDb || 0
            enabled: !strip.s.locked
            minimum: -60
            maximum: 24
            unit: "dB"
            onBegan: strip.host.act("beginGesture")
            onEnded: strip.host.act("endGesture")
            onEdited: function (n) {
                strip.host.setValue("trimDb", n);
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 3
            RowLayout {
                Layout.fillWidth: true
                LabelSmall {
                    text: "MASTER VOLUME"
                }
                Item {
                    Layout.fillWidth: true
                }
                Text {
                    text: Number(strip.s.volumeDb === undefined ? 0 : strip.s.volumeDb).toFixed(1) + " dB"
                    color: StudioTheme.text
                    font.pixelSize: 11
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 5
                Glyph {
                    symbol: "audio"
                    ink: StudioTheme.muted
                    width: 15
                    height: 15
                }
                Item {
                    id: vol
                    Layout.fillWidth: true
                    Layout.preferredHeight: 26
                    Layout.minimumWidth: 62
                    readonly property real val: Math.min(1, Math.max(0, (Number(strip.s.volumeDb === undefined ? 0 : strip.s.volumeDb) + 90) / 90))
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width
                        height: 4
                        radius: 2
                        color: StudioTheme.line
                    }
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width * vol.val
                        height: 4
                        radius: 2
                        color: StudioTheme.gold
                    }
                    Rectangle {
                        x: Math.max(0, (parent.width - width) * vol.val)
                        anchors.verticalCenter: parent.verticalCenter
                        width: 11
                        height: 11
                        radius: 6
                        color: StudioTheme.gold
                    }
                    Accessible.role: Accessible.Slider
                    Accessible.name: "Master volume"
                    activeFocusOnTab: true
                    Keys.onLeftPressed: strip.host.setValue("volumeDb", Math.max(-90, Number(strip.s.volumeDb) - .5))
                    Keys.onRightPressed: strip.host.setValue("volumeDb", Math.min(0, Number(strip.s.volumeDb) + .5))
                    MouseArea {
                        anchors.fill: parent
                        property real prev: 0
                        property real currentDb: 0
                        function adjust(x, mod) {
                            var fine = !!(mod & Qt.ShiftModifier);
                            currentDb = Math.max(-90, Math.min(0, fine ? currentDb + (x - prev) / width * 9 : -90 + Math.max(0, Math.min(1, x / width)) * 90));
                            prev = x;
                            strip.host.setValue("volumeDb", Math.round(currentDb * 10) / 10);
                        }
                        onPressed: function (m) {
                            prev = m.x;
                            currentDb = Number(strip.s.volumeDb || 0);
                            strip.host.act('beginGesture');
                            if (!(m.modifiers & Qt.ShiftModifier))
                                adjust(m.x, m.modifiers);
                        }
                        onPositionChanged: function (m) {
                            if (pressed)
                                adjust(m.x, m.modifiers);
                        }
                        onReleased: strip.host.act('endGesture')
                        onCanceled: strip.host.act('endGesture')
                        onDoubleClicked: strip.host.setValue("volumeDb", 0)
                        onWheel: function (w) {
                            strip.host.setValue('volumeDb', Math.min(0, Math.max(-90, Number(strip.s.volumeDb || 0) + Math.sign(w.angleDelta.y) * ((w.modifiers & Qt.ShiftModifier) ? .1 : .5))));
                            w.accepted = true;
                        }
                    }
                }
                Tool {
                    text: "AHR"
                    implicitWidth: 40
                    implicitHeight: 25
                    active: !!strip.s.ahr
                    hint: "Automatic headroom"
                    enabled: !strip.s.locked
                    onClicked: strip.host.setValue("ahr", !strip.s.ahr)
                }
                Tool {
                    glyph: "settings"
                    quiet: true
                    hint: "Trim, headroom and balance"
                    implicitHeight: 25
                    implicitWidth: 25
                    onClicked: strip.host.openPage("Levels")
                }
            }
        }
        Rule {}
        ColumnLayout {
            spacing: 5
            Tool {
                text: "Mute"
                implicitHeight: 26
                active: !!strip.s.mute
                accent: StudioTheme.danger
                onClicked: strip.host.setValue('mute', !strip.s.mute)
            }
            Tool {
                text: "Bypass"
                implicitHeight: 26
                active: !!strip.s.bypass
                enabled: !strip.s.locked
                onClicked: strip.host.setValue('bypass', !strip.s.bypass)
            }
        }
        Tool {
            glyph: "tone"
            hint: "Tone generator"
            active: !!strip.s.tone
            onClicked: strip.host.openPage("Tone generator")
        }
    }
}
