pragma Singleton
import QtQuick

QtObject {
    readonly property color background: "#101317"
    readonly property color surface: "#181d22"
    readonly property color raised: "#22282f"
    readonly property color line: "#343c44"
    readonly property color text: "#ecede9"
    readonly property color secondary: "#a3adb4"
    readonly property color muted: "#7e8a92"
    readonly property color gold: "#f0c766"
    readonly property color teal: "#82d6bd"
    readonly property color danger: "#ff867e"
    readonly property var colors: ["#c6a4fa", "#77dfce", "#ff9f87", "#93b8f7", "#d9cd82", "#cf9fba"]
    function bandColor(i) {
        return colors[((i % colors.length) + colors.length) % colors.length];
    }
    function hz(value) {
        var v = Number(value);
        return v >= 1000 ? (v / 1000).toFixed(v >= 10000 ? 1 : 2) + " kHz" : Math.round(v) + " Hz";
    }
    function db(value) {
        return (value > 0 ? "+" : "") + Number(value).toFixed(1);
    }
}
