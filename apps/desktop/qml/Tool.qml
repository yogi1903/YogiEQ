import QtQuick
import QtQuick.Controls

AbstractButton {
    id: btn
    property string glyph
    property string hint: ""
    property bool active: false
    property bool strong: false
    property bool quiet: false
    property color accent: StudioTheme.gold
    property int pad: text ? 10 : 7
    implicitHeight: 31
    implicitWidth: Math.max(30, body.implicitWidth + pad * 2)
    hoverEnabled: true
    opacity: enabled ? 1 : 0.38
    Accessible.name: text || hint
    ToolTip.visible: hovered && hint.length > 0
    ToolTip.text: hint
    ToolTip.delay: 550
    background: Rectangle {
        radius: 5
        color: btn.strong ? (btn.down ? Qt.darker(btn.accent, 1.15) : btn.accent) : btn.active ? Qt.rgba(btn.accent.r, btn.accent.g, btn.accent.b, 0.13) : btn.down || btn.hovered ? StudioTheme.raised : btn.quiet ? "transparent" : "#20262c"
        border.color: btn.visualFocus ? StudioTheme.text : btn.active || btn.strong ? btn.accent : btn.quiet ? "transparent" : StudioTheme.line
    }
    contentItem: Item {
        implicitWidth: body.implicitWidth
        Row {
            id: body
            anchors.centerIn: parent
            spacing: btn.glyph && btn.text ? 7 : 0
            Glyph {
                anchors.verticalCenter: parent.verticalCenter
                visible: !!btn.glyph
                symbol: btn.glyph
                width: visible ? 16 : 0
                height: 16
                ink: btn.strong ? StudioTheme.background : btn.active ? btn.accent : StudioTheme.secondary
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                visible: !!btn.text
                text: btn.text
                color: btn.strong ? StudioTheme.background : btn.active ? btn.accent : StudioTheme.text
                font.pixelSize: 12
                font.weight: Font.DemiBold
            }
        }
    }
}
