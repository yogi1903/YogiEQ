import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: strip
    required property var host
    property Item graphItem
    property bool tonePanelVisible: false
    readonly property bool toneOpen: tonePanelVisible
    property string previousTier: "Low delay"
    readonly property var s: host.s
    readonly property bool locked: !!s.locked
    readonly property bool upsampling: !!s.upsampleTier && s.upsampleTier !== "Off"
    readonly property real rackScale: Math.min(1, width / 1326)
    readonly property color gold: "#dbb238"
    readonly property color cyan: "#60a5ac"
    implicitHeight: Math.round(133 * rackScale)
    function toggleTonePanel() {
        tonePanelVisible = !tonePanelVisible
        if (!tonePanelVisible && s.tone) host.setValue("tone",false)
    }
    function displayModule(name, trigger) { host.openPage(name,trigger) }
    function switchUpsampling() {
        if (upsampling) {
            previousTier = s.upsampleTier
            host.setValue("upsampleTier","Off")
        } else host.setValue("upsampleTier",previousTier)
    }
    function beginEdit() { host.act("beginGesture") }
    function endEdit() { host.act("endGesture") }
    function dbText(n) { return Number(n || 0).toFixed(1) + " dB" }

    component Caption: Text {
        color: "#a7b3c0"
        font.pixelSize: 9
        font.weight: Font.DemiBold
        font.letterSpacing: 1.3
    }
    component Digital: Text {
        color: "#e5e9ed"
        font.family: "monospace"
        font.pixelSize: 11
        font.weight: Font.DemiBold
        verticalAlignment: Text.AlignVCenter
    }
    component Module: Rectangle {
        property string title
        property color titleInk: "#8493a1"
        implicitHeight: 98
        radius: 13
        color: "#11151d"
        border.width: 1
        border.color: "#171d27"
        Caption {
            x: 17; y: -6
            leftPadding: 4
            rightPadding: 4
            text: parent.title
            color: parent.titleInk
            font.letterSpacing: 1.6
            Rectangle {
                anchors.fill: parent
                anchors.topMargin: 3
                anchors.bottomMargin: 2
                color: "#191e29"
                z: -1
            }
        }
    }
    Item {
        width: strip.width / Math.max(.1, strip.rackScale)
        height: 129
        transformOrigin: Item.TopLeft
        scale: strip.rackScale
        Rectangle {
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            anchors.topMargin: 1
            anchors.bottomMargin: 4
            radius: 11
            border.color: "#1d2430"
            gradient: Gradient {
                GradientStop { position: 0; color: "#1b202b" }
                GradientStop { position: 1; color: "#171c26" }
            }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 17
                anchors.rightMargin: 13
                spacing: 10
                Module {
                    id: editModule
                    title: "EDIT"
                    Layout.preferredWidth: 140
                    Layout.preferredHeight: 98
                    Rectangle {
                        x: 15; y: 16; width: 108; height: 31; radius: 15
                        color: "#090c10"
                        Row {
                            anchors.centerIn: parent
                            Repeater {
                                model: ["Left", "Both", "Right"]
                                RackButton {
                                    required property string modelData
                                    readonly property bool selected: (strip.s.editChannel || "Both") === modelData
                                    width: modelData === "Both" ? 53 : 25
                                    height: 26
                                    round: true
                                    text: modelData === "Both" ? "Linked" : modelData[0]
                                    hint: "Edit " + modelData.toLowerCase() + " channels"
                                    enabled: !strip.locked
                                    face: selected ? strip.gold : "#090c10"
                                    edge: selected ? "#c9a736" : "#090c10"
                                    ink: selected ? "#17150c" : "#a9b3bf"
                                    onClicked: strip.host.setValue("editChannel",modelData)
                                }
                            }
                        }
                    }
                    Row {
                        x: 18; y: 56; spacing: 8
                        Repeater {
                            model: ["undo","redo","trash"]
                            RackButton {
                                required property string modelData
                                width: 28; height: 28
                                round: true
                                iconName: modelData
                                hint: modelData === "trash" ? "Reset EQ" : modelData === "undo" ? "Undo" : "Redo"
                                enabled: !strip.locked && (modelData === "undo" ? !!strip.s.canUndo : modelData === "redo" ? !!strip.s.canRedo : true)
                                onClicked: modelData === "trash" ? strip.host.confirmReset() : strip.host.act(modelData)
                            }
                        }
                    }
                }
                Module {
                    id: chainModule
                    title: "CHAIN"
                    Layout.preferredWidth: 194
                    Layout.preferredHeight: 98
                    border.color: "#4b4430"
                    RackButton {
                        id: upOptions
                        x: 14; y: 12; width: 111; height: 29
                        round: true
                        text: "Upsampling"
                        arrowUp: true
                        trailingArrow: true
                        hint: "Upsampling filter and output rate"
                        onClicked: strip.displayModule("Upsampling",this)
                    }
                    RackButton {
                        x: 132; y: 18; width: 31; height: 17
                        round: true
                        face: strip.upsampling ? "#7f682a" : "#080b10"
                        edge: strip.upsampling ? strip.gold : "#151b24"
                        enabled: !strip.locked
                        hint: strip.upsampling ? "Disable upsampling" : "Enable upsampling"
                        onClicked: strip.switchUpsampling()
                        Rectangle {
                            width: 12; height: 12; radius: 6
                            x: strip.upsampling ? parent.width - width - 3 : 3
                            anchors.verticalCenter: parent.verticalCenter
                            color: strip.upsampling ? strip.gold : "#222934"
                        }
                    }
                    RackButton {
                        id: impulse
                        x: 14; y: 49; width: 165; height: 36
                        text: "CONVOLUTION"
                        labelSize: 9
                        tracking: 1.1
                        iconName: "import"
                        iconSize: 13
                        trailingArrow: true
                        face: strip.s.convolution ? "#332d1c" : "#1c1e1f"
                        edge: "transparent"
                        ink: "#ddbc5e"
                        hint: "Convolution settings. Drop a WAV or ZIP impulse here."
                        onClicked: strip.displayModule("Convolution",this)
                        Canvas {
                            anchors.fill: parent
                            onPaint: {
                                var p=getContext("2d")
                                p.reset()
                                p.strokeStyle="#9e8031"
                                p.lineWidth=1.2
                                p.setLineDash([3,2])
                                p.beginPath()
                                p.roundedRect(.75,.75,width-1.5,height-1.5,7,7)
                                p.stroke()
                            }
                        }
                        DropArea {
                            anchors.fill: parent
                            enabled: !strip.locked
                            onDropped: function(drop) {
                                if (drop.hasUrls && drop.urls.length) {
                                    strip.host.act("loadIr",String(drop.urls[0]))
                                    drop.acceptProposedAction()
                                }
                            }
                        }
                    }
                }
                Module {
                    id: compareModule
                    title: "COMPARE"
                    titleInk: "#c2a4dd"
                    Layout.preferredWidth: 235
                    Layout.preferredHeight: 98
                    border.color: "#343445"
                    color: "#1f2230"
                    RackButton {
                        id: compare
                        objectName: "holdCompare"
                        x: 13; y: 12; width: 52; height: 29
                        text: "A/B"
                        hint: "Hold to audition reference"
                        face: strip.s.compareHeld ? "#947831" : "#1e2530"
                        ink: strip.s.compareHeld ? "#fff4b9" : "#e7eaf0"
                        edge: strip.s.compareHeld ? strip.gold : "#232936"
                        enabled: !strip.locked && !strip.s.bypass
                        onPressed: strip.host.setValue("compareHeld",true)
                        onReleased: strip.host.setValue("compareHeld",false)
                        onCanceled: strip.host.setValue("compareHeld",false)
                        onActiveFocusChanged: if (!activeFocus && strip.s.compareHeld) strip.host.setValue("compareHeld",false)
                    }
                    RackButton {
                        id: referenceMenu
                        x: 71; y: 12; width: 151; height: 29
                        hint: "Reference preset"
                        onClicked: strip.displayModule("Compare",this)
                        contentItem: Item {
                            Text {
                                x: 8; width: parent.width-30
                                anchors.verticalCenter: parent.verticalCenter
                                color: "#e1e7ed"; font.pixelSize: 12
                                text: strip.s.comparePreset || "No EQ"
                                elide: Text.ElideRight
                            }
                            Glyph {
                                width: 14; height: 14; x: parent.width-24
                                anchors.verticalCenter: parent.verticalCenter
                                symbol: "down"; ink: "#bfcbd1"
                            }
                        }
                    }
                    RackButton {
                        id: match
                        x: 13; y: 53; width: 77; height: 29
                        round: true; dotted: true
                        text: "Match"
                        hint: "Automatically match A-weighted levels"
                        enabled: !strip.locked
                        face: strip.s.match ? "#332d21" : "#080c11"
                        edge: strip.s.match ? "#b5973d" : "#202631"
                        ink: strip.s.match ? "#e2c365" : "#aab3bd"
                        indicatorInk: strip.s.match ? strip.gold : "#3b414a"
                        onClicked: strip.host.setValue("match",!strip.s.match)
                    }
                    Digital {
                        x: 95; y: 52; width: 45; height: 31
                        text: strip.dbText(strip.s.matchDb === undefined ? strip.s.matchOffset : strip.s.matchDb)
                    }
                    RackKnob {
                        x: 143; y: 51; width: 32; height: width
                        value: Number(strip.s.matchOffset || 0)
                        minimum: -24; maximum: 24; step: .1
                        label: "Perceptual match offset " + strip.dbText(value)
                        enabled: !strip.locked
                        onBegan: strip.beginEdit()
                        onEnded: strip.endEdit()
                        onEdited: function(v) { strip.host.setValue("matchOffset",v) }
                    }
                    RackButton {
                        x: 183; y: 55; width: 24; height: 24
                        round: true
                        iconName: "refresh"
                        hint: "Reset manual match offset"
                        enabled: !strip.locked
                        onClicked: strip.host.setValue("matchOffset",0)
                    }
                }
                Module {
                    id: levels
                    Layout.fillWidth: true
                    Layout.minimumWidth: 350
                    Layout.preferredHeight: 98
                    title: "LEVELS"
                    Caption { x: 14; y: 8; width: 67; horizontalAlignment: Text.AlignHCenter; text: "TRIM" }
                    RackKnob {
                        x: 24; y: 22; width: 47; height: width
                        value: Number(strip.s.trimDb || 0)
                        minimum: -48; maximum: 24; step: .5; dragRange: 40
                        label: "Trim " + strip.dbText(value)
                        enabled: !strip.locked
                        onBegan: strip.beginEdit()
                        onEnded: strip.endEdit()
                        onEdited: function(v) { strip.host.setValue("trimDb",v) }
                    }
                    Rectangle {
                        x: 13; y: 73; width: 68; height: 18; radius: 9
                        color: "#070b10"
                        TextInput {
                            id: trimEntry
                            anchors.fill: parent
                            color: "#e6e9ee"
                            font.family: "monospace"; font.pixelSize: 11
                            horizontalAlignment: TextInput.AlignHCenter
                            verticalAlignment: TextInput.AlignVCenter
                            enabled: !strip.locked
                            selectByMouse: true
                            Accessible.name: "Trim in decibels"
                            onEditingFinished: {
                                var n=parseFloat(text)
                                if (isFinite(n)) strip.host.setValue("trimDb",n)
                                focus=false
                            }
                            Binding on text {
                                when: !trimEntry.activeFocus
                                value: strip.dbText(strip.s.trimDb)
                            }
                        }
                    }
                    Caption { id: volCaption; x: 91; anchors.verticalCenter: parent.verticalCenter; text: "VOLUME" }
                    Item {
                        id: volume
                        objectName: "masterVolume"
                        x: 146; width: levels.width-x-123; height: 29
                        anchors.verticalCenter: parent.verticalCenter
                        activeFocusOnTab: true
                        Accessible.role: Accessible.Slider
                        Accessible.name: "Master volume"
                        readonly property real db: strip.s.volumeDb === undefined ? 0 : Number(strip.s.volumeDb)
                        readonly property real position: Math.pow(Math.max(0,Math.min(1,(db+90)/90)),2.8)
                        function edit(n) { strip.host.setValue("volumeDb",Math.round(Math.max(-90,Math.min(0,n))*10)/10) }
                        Keys.onLeftPressed: function(e){edit(db - ((e.modifiers & Qt.ShiftModifier) ? .1 : .5))}
                        Keys.onRightPressed: function(e){edit(db + ((e.modifiers & Qt.ShiftModifier) ? .1 : .5))}
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width; height: 12; radius: 6
                            color: "#080b10"; border.color: "#141a23"
                            Rectangle {
                                x: 5; width: (parent.width-10)*volume.position
                                height: 3; radius: 1.5
                                anchors.verticalCenter: parent.verticalCenter
                                color: "#a0842c"
                            }
                        }
                        Row {
                            x: 3; y: 23; width: parent.width-6; height: 3
                            spacing: (width-7)/6
                            Repeater { model: 7; Rectangle { width: 1; height: 3; color: "#39404a" } }
                        }
                        Rectangle {
                            x: (parent.width-15)*volume.position-2
                            anchors.verticalCenter: parent.verticalCenter
                            width: 20; height: width; radius: width/2
                            color: "#514733"
                            border.color: volume.activeFocus ? "#f6cf54" : "#39362c"
                            Rectangle {
                                anchors.centerIn: parent; width: 13; height: 13; radius: 7
                                color: "#ecd68d"
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            property real previous
                            property real dbFine
                            function adjust(px,mod) {
                                if (mod & Qt.ShiftModifier)
                                    dbFine=Math.min(0,Math.max(-90,dbFine+(px-previous)/width*9))
                                else
                                    dbFine=90*Math.pow(Math.min(1,Math.max(0,px/width)),1/2.8)-90
                                previous=px
                                volume.edit(dbFine)
                            }
                            onPressed: function(e) {
                                volume.forceActiveFocus();strip.beginEdit();previous=e.x;dbFine=volume.db
                                if (!(e.modifiers & Qt.ShiftModifier)) adjust(e.x,e.modifiers)
                            }
                            onPositionChanged: function(e) {if (pressed) adjust(e.x,e.modifiers)}
                            onReleased: strip.endEdit()
                            onCanceled: strip.endEdit()
                            onDoubleClicked: volume.edit(0)
                            onWheel: function(e) {
                                volume.edit(volume.db+Math.sign(e.angleDelta.y)*((e.modifiers & Qt.ShiftModifier) ? .1 : .5))
                                e.accepted=true
                            }
                        }
                    }
                    Digital { x: volume.x+volume.width+8; anchors.verticalCenter: parent.verticalCenter; text: strip.dbText(volume.db) }
                    Caption { x: levels.width-52; y: 24; width: 40; horizontalAlignment: Text.AlignHCenter; text: "BAL" }
                    RackKnob {
                        x: levels.width-49; y: 39; width: 34; height: width
                        minimum: -1; maximum: 1; step: .02
                        color: "#c4cbd4"
                        enabled: !strip.locked
                        value: Number(strip.s.balance || 0)
                        label: "Stereo balance " + Math.round(value*100) + "%"
                        onBegan: strip.beginEdit()
                        onEnded: strip.endEdit()
                        onEdited: function(v){strip.host.setValue("balance",v)}
                    }
                }
                Item {
                    Layout.preferredWidth: 145; Layout.preferredHeight: 98
                    RackButton {
                        x: 0; y: 9; width: 36; height: width; round: true
                        face: strip.tonePanelVisible || strip.s.tone ? "#83c6cd" : strip.cyan
                        edge: "#75b3b9"; ink: "#112629"
                        iconName: "search"; iconSize: 20
                        hint: "By-ear tone generator"
                        enabled: !strip.locked
                        onClicked: strip.toggleTonePanel()
                        Glyph {
                            x: 10; y: 11; width: 11; height: 11
                            symbol: "tone"; ink: "#10292d"
                        }
                    }
                    RackButton {
                        x: 0; y: 53; width: 36; height: width; round: true
                        text: "AHR"; labelSize: 9
                        face: strip.s.ahr ? strip.gold : "#202630"
                        edge: strip.s.ahr ? "#d6b642" : "#222935"
                        ink: strip.s.ahr ? "#1a1710" : "#acb5c2"
                        enabled: !strip.locked
                        hint: "Automatic headroom"
                        onClicked: strip.host.setValue("ahr",!strip.s.ahr)
                    }
                    Repeater {
                        model: ["mute","bypass"]
                        RackButton {
                            required property string modelData
                            readonly property bool selected: !!strip.s[modelData]
                            x: 45; y: modelData === "mute" ? 9 : 53
                            width: 96; height: 36
                            round: true; dotted: true
                            text: modelData.toUpperCase(); labelSize: 11; tracking: 1
                            ink: selected ? "#ead094" : "#b1b9c5"
                            indicatorInk: selected ? strip.gold : "#393f49"
                            face: selected ? "#322a1c" : "#080c11"
                            edge: selected ? "#9d823d" : "#141a21"
                            hint: modelData === "mute" ? "Mute output" : "Bypass all DSP"
                            enabled: modelData === "mute" || !strip.locked
                            onClicked: strip.host.setValue(modelData,!selected)
                        }
                    }
                }
            }
        }
    }
    ToneBar {
        id: inlineTone
        objectName: "inlineTone"
        parent: strip.graphItem || strip
        z: 15
        visible: strip.tonePanelVisible
        host: strip.host
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: strip.graphItem ? parent.bottom : parent.top
        anchors.leftMargin: 9
        anchors.rightMargin: 9
        anchors.bottomMargin: 30
        height: implicitHeight
        onDismiss: strip.toggleTonePanel()
    }
}
