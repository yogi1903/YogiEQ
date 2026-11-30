import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

AbstractButton {
    id: button
    property bool accent: false
    property bool small: false
    property string glyph: ""
    property string hint: ""
    hoverEnabled: true
    padding: small ? 6 : 12
    implicitWidth: Math.max(small ? 24 : 28, label.implicitWidth + 2 * padding)
    implicitHeight: small ? 24 : 30
    opacity: enabled ? 1 : 0.45
    Accessible.name: text || hint
    ToolTip.visible: hovered && !!hint
    ToolTip.text: hint
    ToolTip.delay: 450
    background: Rectangle {
        radius: height / 2
        gradient: Gradient {
            GradientStop {
                position: 0
                color: button.accent ? (button.hovered ? Qt.lighter(StudioTheme.accent, 1.1) : StudioTheme.accent) : (button.hovered ? "#303947" : "#232b35")
            }
            GradientStop {
                position: 1
                color: button.accent ? "#c9a12e" : "#141922"
            }
        }
        border.color: button.visualFocus ? StudioTheme.accent : button.accent ? StudioTheme.accent : "#262d36"
    }
    contentItem: Item {
        implicitWidth: label.implicitWidth
        Text {
            id: label
            anchors.centerIn: parent
            color: button.accent ? "#141414" : "#e9edf2"
            font.pixelSize: 12
            font.weight: Font.DemiBold
            text: button.text
        }
        Glyph {
            anchors.centerIn: parent
            symbol: button.glyph
            visible: !!button.glyph
            width: 14
            height: 14
            ink: "#cdd3dd"
        }
    }
}
