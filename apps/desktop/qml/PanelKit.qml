import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    component Caption: Text {
        color: "#a2abb8"
        font.pixelSize: 10
        font.letterSpacing: 1.3
        font.weight: Font.DemiBold
        font.capitalization: Font.AllUppercase
        verticalAlignment: Text.AlignVCenter
    }
    component TextLabel: Text {
        color: "#dce1e8"
        font.pixelSize: 12
        wrapMode: Text.WordWrap
        verticalAlignment: Text.AlignVCenter
    }
    component Button: PanelButton {}
    component Segments: PanelSegments {}
    component Choice: PanelChoice {}
    component Switch: PanelSwitch {}
    component Field: PanelField {}
}
