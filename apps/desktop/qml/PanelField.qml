import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TextField {
    id: field
    implicitHeight: 27
    implicitWidth: 84
    leftPadding: 8
    rightPadding: 8
    selectByMouse: true
    font.pixelSize: 12
    color: "#edf0f7"
    placeholderTextColor: "#8b939e"
    background: Rectangle {
        radius: 6
        color: "#0a0d12"
        border.color: field.activeFocus ? StudioTheme.accent : "#454c57"
    }
}
