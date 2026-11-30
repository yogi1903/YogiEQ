import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Button {
    id: control
    property string iconName
    property string hint: text
    property color face: "#1e252f"
    property color edge: "#282e39"
    property color ink: "#e7eaf0"
    property color indicatorInk: "#39424b"
    property bool dotted: false
    property bool trailingArrow: false
    property bool arrowUp: false
    property bool round: false
    property int rounding: 8
    property int labelSize: 12
    property real tracking: 0
    property int iconSize: 14
    property bool alignLeft: false
    implicitWidth: 40
    implicitHeight: 29
    padding: 0
    hoverEnabled: true
    opacity: enabled ? 1 : .43
    Accessible.name: hint
    font.pixelSize: labelSize
    ToolTip.visible: hovered && hint.length > 0
    ToolTip.text: hint
    ToolTip.delay: 550
    background: Rectangle {
        radius: control.round ? height / 2 : control.rounding
        antialiasing: true
        border.width: 1
        border.color: control.visualFocus ? "#efca53" : control.edge
        gradient: Gradient {
            GradientStop { position: 0; color: control.down ? Qt.darker(control.face, 1.21) : Qt.lighter(control.face, control.hovered ? 1.32 : 1.18) }
            GradientStop { position: 1; color: control.down ? Qt.darker(control.face, 1.12) : Qt.darker(control.face, 1.04) }
        }
    }
    contentItem: Item {
        RowLayout {
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: control.alignLeft ? parent.left : undefined
            anchors.horizontalCenter: control.alignLeft ? undefined : parent.horizontalCenter
            anchors.leftMargin: control.alignLeft ? 13 : 0
            spacing: 6
            Rectangle {
                visible: control.dotted
                width: 7; height: 7; radius: 4
                color: control.indicatorInk
            }
            Glyph {
                visible: !!control.iconName
                Layout.preferredWidth: control.iconSize
                Layout.preferredHeight: control.iconSize
                symbol: control.iconName
                ink: control.ink
            }
            Text {
                visible: !!control.text
                text: control.text
                color: control.ink
                font.pixelSize: control.labelSize
                font.weight: Font.DemiBold
                font.letterSpacing: control.tracking
            }
            Glyph {
                visible: control.trailingArrow
                Layout.preferredWidth: 13
                Layout.preferredHeight: 13
                symbol: "down"
                rotation: control.arrowUp ? 180 : 0
                ink: control.ink
            }
        }
    }
}
