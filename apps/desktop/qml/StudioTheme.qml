pragma Singleton
import QtQuick

QtObject {
    readonly property color background: "#080c10"
    readonly property color surface: "#0e131a"
    readonly property color raised: "#202631"
    readonly property color line: "#2a303b"
    readonly property color text: "#e5e8eb"
    readonly property color secondary: "#a3abb5"
    readonly property color muted: "#747e8c"
    readonly property color gold: "#d6b34a"
    readonly property color teal: "#66a6ae"
    readonly property color danger: "#d95b5e"
    readonly property string mono: Qt.platform.os === "windows" ? "Consolas" : "DejaVu Sans Mono"
    readonly property var colors: ["#bc92e1", "#75daca", "#e8c56c", "#70bce9", "#ed709b", "#bbd674", "#d88a69", "#9daee2", "#70d09b"]
    function bandColor(i) {
        return colors[((i % colors.length) + colors.length) % colors.length];
    }
    function hz(value) {
        var v = Number(value);
        return v >= 1000 ? (v / 1000).toFixed(2) + " kHz" : Math.round(v) + " Hz";
    }
    function db(value) {
        return (value > 0 ? "+" : "") + Number(value).toFixed(1);
    }
}
