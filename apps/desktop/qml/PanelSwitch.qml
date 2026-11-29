import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

AbstractButton {
    id: toggle
    property bool trailing: false
    checkable: true
    hoverEnabled: true
    implicitHeight: trailing ? 33 : 25
    implicitWidth: caption.implicitWidth + (trailing ? 56 : 35)
    opacity: enabled ? 1 : .4
    Accessible.name: text
    background: Rectangle {
        visible: toggle.trailing || toggle.visualFocus
        color: toggle.trailing ? "#1c232d" : "transparent"
        radius: height / 2
        border.color: toggle.visualFocus ? StudioTheme.accent : "#262e39"
    }
    contentItem: Item {
        Rectangle {
            width: 27
            height: 15
            x: toggle.trailing ? parent.width - width - 9 : 0
            anchors.verticalCenter: parent.verticalCenter
            radius: 8
            color: toggle.checked ? StudioTheme.accent : "#0a0e13"
            Rectangle {
                x: toggle.checked ? parent.width - width - 2 : 2
                anchors.verticalCenter: parent.verticalCenter
                width: 11
                height: 11
                radius: 6
                color: toggle.checked ? StudioTheme.background : "#2a313b"
            }
        }
        Text {
            id: caption
            anchors.verticalCenter: parent.verticalCenter
            x: toggle.trailing ? 12 : 35
            width: Math.max(0, parent.width - (toggle.trailing ? 56 : 35))
            text: toggle.text
            font.pixelSize: 12
            color: "#dce2ea"
            font.weight: Font.Medium
            wrapMode: Text.WordWrap
        }
    }
}
