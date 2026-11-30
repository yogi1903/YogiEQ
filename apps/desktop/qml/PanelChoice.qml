import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ComboBox {
    id: control
    implicitHeight: 28
    implicitWidth: 130
    font.pixelSize: 12
    leftPadding: 12
    rightPadding: 26
    contentItem: Text {
        text: control.displayText
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        font: control.font
        color: "#e5e9ef"
    }
    indicator: Glyph {
        x: control.width - width - 10
        anchors.verticalCenter: parent.verticalCenter
        width: 13
        height: 13
        symbol: "down"
        ink: "#b0b7c1"
    }
    background: Rectangle {
        radius: height / 2
        gradient: Gradient {
            GradientStop {
                position: 0
                color: "#242c37"
            }
            GradientStop {
                position: 1
                color: "#171c25"
            }
        }
        border.color: control.visualFocus ? "#c6a84b" : "#262d35"
    }
    popup: Popup {
        y: control.height + 2
        width: control.width
        padding: 3
        implicitHeight: Math.min(270, choices.contentHeight + 6)
        background: Rectangle {
            color: "#1a202a"
            border.color: "#3a424e"
            radius: 6
        }
        contentItem: ListView {
            id: choices
            clip: true
            model: control.popup.visible ? control.delegateModel : null
            currentIndex: control.highlightedIndex
            ScrollBar.vertical: ScrollBar {}
        }
    }
    delegate: ItemDelegate {
        required property int index
        width: control.width - 6
        implicitHeight: 26
        highlighted: index === control.highlightedIndex
        background: Rectangle {
            radius: 5
            color: parent.highlighted ? "#303844" : "transparent"
        }
        contentItem: Text {
            text: control.textAt(index)
            font.pixelSize: 12
            color: index === control.currentIndex ? StudioTheme.accent : "#dce1e8"
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
    }
}
