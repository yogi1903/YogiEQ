import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: seg
    property var choices: []
    property string value: ""
    property bool subtle: false
    signal chosen(string value)
    implicitHeight: 31
    radius: height / 2
    color: "#090c11"
    border.color: "#151b21"
    opacity: enabled ? 1 : .45
    RowLayout {
        anchors.fill: parent
        anchors.margins: 3
        spacing: 0
        Repeater {
            model: seg.choices
            delegate: AbstractButton {
                id: option
                required property string modelData
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1
                hoverEnabled: true
                checked: modelData === seg.value
                Accessible.name: modelData
                onClicked: seg.chosen(modelData)
                background: Rectangle {
                    radius: height / 2
                    color: option.checked ? (seg.subtle ? "#2d3350" : StudioTheme.accent) : option.hovered ? "#222a33" : "transparent"
                    border.color: option.visualFocus ? "#e9d37d" : option.checked && seg.subtle ? "#776533" : "transparent"
                }
                contentItem: Text {
                    text: option.modelData
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    font.pixelSize: 12
                    font.weight: option.checked ? Font.DemiBold : Font.Normal
                    color: option.checked ? (seg.subtle ? "#ead9a5" : "#101316") : "#abb1bc"
                }
            }
        }
    }
}
