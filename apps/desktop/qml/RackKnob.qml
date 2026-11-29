import QtQuick
import QtQuick.Controls

Item {
    id: knob
    property real value: 0
    property real minimum: -1
    property real maximum: 1
    property real resetValue: 0
    property real step: .1
    property real dragRange: maximum - minimum
    property real position: Math.max(-1,Math.min(1,value < 0 ? -value / minimum : value / maximum))
    property color color: "#e3b93e"
    property string label
    signal began()
    signal ended()
    signal edited(real value)
    implicitWidth: 36
    implicitHeight: implicitWidth
    opacity: enabled ? 1 : .43
    activeFocusOnTab: true
    Accessible.role: Accessible.Dial
    Accessible.name: label
    Accessible.description: Number(value).toFixed(2)
    function edit(v) { edited(Math.max(minimum, Math.min(maximum, v))) }
    Keys.onLeftPressed: function(e){edit(value - step * ((e.modifiers & Qt.ShiftModifier) ? .1 : 1))}
    Keys.onRightPressed: function(e){edit(value + step * ((e.modifiers & Qt.ShiftModifier) ? .1 : 1))}
    Rectangle {
        anchors.fill: parent
        radius: width / 2
        gradient: Gradient {
            GradientStop { position: 0; color: "#242d38" }
            GradientStop { position: 1; color: "#141920" }
        }
        border.color: knob.activeFocus ? "#ddbb56" : "#202631"
        border.width: 1
        Rectangle {
            anchors.fill: parent
            anchors.margins: Math.max(2, parent.width * .075)
            radius: width / 2
            color: "#141920"
            Item {
                anchors.fill: parent
                rotation: knob.position * 133
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: parent.height * .035
                    width: Math.max(2, parent.width * .072)
                    height: parent.height * .49
                    radius: 1
                    color: knob.color
                }
                Rectangle {
                    anchors.centerIn: parent
                    height: Math.max(3, parent.width * .14)
                    width: height
                    radius: height / 2
                    color: knob.color
                }
            }
        }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: pressed ? Qt.SizeVerCursor : Qt.PointingHandCursor
        property real previous: 0
        property real accumulator: 0
        onPressed: function(e) {
            knob.forceActiveFocus()
            previous=e.y
            accumulator=knob.value
            knob.began()
        }
        onPositionChanged: function(e) {
            if (!pressed) return
            var span=knob.dragRange * ((e.modifiers & Qt.ShiftModifier) ? .1 : 1)
            accumulator=Math.max(knob.minimum, Math.min(knob.maximum, accumulator + (previous - e.y) / 150 * span))
            previous=e.y
            knob.edit(accumulator)
        }
        onWheel: function(e) {
            knob.edit(knob.value + Math.sign(e.angleDelta.y) * knob.step * ((e.modifiers & Qt.ShiftModifier) ? .1 : 1))
            e.accepted=true
        }
        onReleased: knob.ended()
        onCanceled: knob.ended()
        onDoubleClicked: knob.edit(knob.resetValue)
    }
    ToolTip.visible: area.containsMouse && !area.pressed
    ToolTip.text: label
    ToolTip.delay: 550
}
