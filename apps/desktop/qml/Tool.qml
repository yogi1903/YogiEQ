import QtQuick
import QtQuick.Controls

AbstractButton {
    id: btn
    property string glyph
    property string hint: ""
    property bool active: false
    property bool strong: false
    property bool quiet: false
    property color accent: StudioTheme.accent
    property color glyphInk: active || strong ? "#13171c" : StudioTheme.secondary
    property int pad: text ? 10 : 6
    property int glyphSize: 15
    property int textSize: 12
    implicitHeight: 28
    implicitWidth: Math.max(implicitHeight, body.implicitWidth + pad * 2)
    hoverEnabled: true
    opacity: enabled ? 1 : .38
    Accessible.name: hint || text
    ToolTip.visible: hovered && hint.length > 0
    ToolTip.text: hint
    ToolTip.delay: 500
    background: Rectangle {
        radius: height / 2
        gradient: Gradient {
            GradientStop {
                position: 0
                color: btn.strong || btn.active ? Qt.lighter(btn.accent, 1.09) : btn.hovered ? "#343d48" : btn.quiet ? "transparent" : "#242a35"
            }
            GradientStop {
                position: 1
                color: btn.strong || btn.active ? Qt.darker(btn.accent, btn.down ? 1.35 : 1.08) : btn.hovered ? "#242b36" : btn.quiet ? "transparent" : "#171c24"
            }
        }
        border.color: btn.visualFocus ? StudioTheme.accent : btn.active || btn.strong ? "#39807816" : btn.quiet ? "transparent" : "#222932"
    }
    contentItem: Item {
        implicitWidth: body.implicitWidth
        Row {
            id: body
            anchors.centerIn: parent
            spacing: btn.glyph && btn.text ? 6 : 0
            Glyph {
                anchors.verticalCenter: parent.verticalCenter
                visible: !!btn.glyph
                symbol: btn.glyph
                width: visible ? btn.glyphSize : 0
                height: btn.glyphSize
                ink: btn.glyphInk
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                visible: !!btn.text
                text: btn.text
                color: btn.strong || btn.active ? "#15181b" : StudioTheme.text
                font.pixelSize: btn.textSize
                font.weight: Font.Medium
            }
        }
    }
}
