import QtQuick

Canvas {
    id: drawing
    property string symbol
    property color ink: StudioTheme.text
    implicitWidth: 18
    implicitHeight: 18
    onSymbolChanged: requestPaint()
    onInkChanged: requestPaint()
    onPaint: {
        var p = getContext("2d");
        p.reset();
        p.scale(width / 24, height / 24);
        p.lineWidth = 1.75;
        p.lineJoin = "round";
        p.lineCap = "round";
        p.strokeStyle = ink;
        p.fillStyle = ink;
        function path(a) {
            p.beginPath();
            p.moveTo(a[0], a[1]);
            for (var n = 2; n < a.length; n += 2)
                p.lineTo(a[n], a[n + 1]);
            p.stroke();
        }
        function circle(x, y, r) {
            p.beginPath();
            p.arc(x, y, r, 0, Math.PI * 2);
            p.stroke();
        }
        switch (symbol) {
        case "list":
            for (var j = 0; j < 3; ++j) {
                p.fillRect(2, 5 + 6 * j, 2.5, 2);
                path([8, 6 + 6 * j, 21, 6 + 6 * j]);
            }
            break;
        case "pinWindow":
            path([3, 4, 21, 4, 21, 16, 3, 16, 3, 4]);
            path([12, 21, 12, 8, 8, 12]);
            path([12, 8, 16, 12]);
            break;
        case "night":
            p.beginPath();
            p.moveTo(19.8, 16);
            p.bezierCurveTo(11, 21, 3, 12, 8.5, 3);
            p.bezierCurveTo(-1, 8, 3, 22, 13, 22);
            p.bezierCurveTo(17, 22, 20, 20, 21.5, 16);
            p.closePath();
            p.fill();
            break;
        case "gear":
            for (var j = 0; j < 8; ++j) {
                var a = j * Math.PI / 4, c = Math.cos(a), s = Math.sin(a);
                path([12 + 7 * c, 12 + 7 * s, 12 + 10 * c, 12 + 10 * s]);
            }
            circle(12, 12, 6.7);
            circle(12, 12, 2.5);
            break;
        case "diagnostics":
            p.strokeRect(6, 7, 12, 13);
            path([8, 7, 8, 4, 10, 3]);
            path([16, 7, 16, 4, 14, 3]);
            for (var j = 0; j < 3; ++j) {
                path([3, 9 + j * 4, 6, 9 + j * 4]);
                path([18, 9 + j * 4, 21, 9 + j * 4]);
            }
            path([12, 9, 12, 17]);
            break;
        case "maximize":
            p.strokeRect(5, 5, 14, 14);
            break;
        case "restore":
            p.strokeRect(4, 8, 12, 12);
            path([8, 7, 8, 4, 20, 4, 20, 15, 17, 15]);
            break;
        case "refresh":
            p.beginPath();
            p.arc(12, 12, 7.6, .3, 5.4);
            p.stroke();
            path([18, 3, 18, 9, 12, 9]);
            break;
        case "eye":
            p.beginPath();
            p.moveTo(2, 12);
            p.bezierCurveTo(8, 3, 16, 3, 22, 12);
            p.bezierCurveTo(16, 21, 8, 21, 2, 12);
            p.stroke();
            circle(12, 12, 3.2);
            break;
        case "waves":
            for (var j = 0; j < 2; j++) {
                p.beginPath();
                p.moveTo(2, 10 + j * 5);
                p.bezierCurveTo(8, 3 + j * 5, 14, 17 + j * 5, 22, 8 + j * 5);
                p.stroke();
            }
            break;
        case "device":
            p.strokeRect(6, 2.5, 12, 19);
            circle(12, 15, 3);
            circle(12, 7, 1);
            break;
        case "import":
            path([6, 3, 14, 3, 19, 8, 19, 21, 6, 21, 6, 3]);
            path([14, 3, 14, 8, 19, 8]);
            path([12, 10, 12, 16, 9.5, 13.5]);
            path([12, 16, 14.5, 13.5]);
            break;
        case "export":
            path([13, 5, 4, 5, 4, 20, 19, 20, 19, 11]);
            path([10, 14, 20, 4, 15, 4]);
            path([20, 4, 20, 9]);
            break;
        case "logo":
            p.lineWidth = 3.4;
            path([2, 15, 6, 15, 9, 6, 13, 19, 16, 10, 19, 13, 22, 13]);
            break;
        case "plus":
            path([5, 12, 19, 12]);
            path([12, 5, 12, 19]);
            break;
        case "minus":
            path([5, 12, 19, 12]);
            break;
        case "down":
            path([6, 9, 12, 15, 18, 9]);
            break;
        case "close":
            path([6, 6, 18, 18]);
            path([18, 6, 6, 18]);
            break;
        case "sort":
            path([6, 19, 6, 5, 3, 8]);
            path([6, 5, 9, 8]);
            path([17, 5, 17, 19, 14, 16]);
            path([17, 19, 20, 16]);
            break;
        case "undo":
            path([8, 5, 3, 10, 8, 15]);
            p.beginPath();
            p.moveTo(4, 10);
            p.lineTo(13, 10);
            p.bezierCurveTo(22, 10, 22, 19, 14, 19);
            p.stroke();
            break;
        case "redo":
            path([16, 5, 21, 10, 16, 15]);
            p.beginPath();
            p.moveTo(20, 10);
            p.lineTo(11, 10);
            p.bezierCurveTo(2, 10, 2, 19, 10, 19);
            p.stroke();
            break;
        case "trash":
            path([4, 6, 20, 6]);
            path([8, 6, 8, 3, 16, 3, 16, 6]);
            path([6, 8, 7, 20, 17, 20, 18, 8]);
            path([10, 10, 10, 16]);
            path([14, 10, 14, 16]);
            break;
        case "lock":
            p.strokeRect(5, 10, 14, 11);
            p.beginPath();
            p.arc(12, 10, 4, Math.PI, Math.PI * 2);
            p.stroke();
            path([12, 14, 12, 17]);
            break;
        case "menu":
            for (var k = 0; k < 3; k++) {
                p.beginPath();
                p.arc(5 + k * 7, 12, 1.6, 0, Math.PI * 2);
                p.fill();
            }
            break;
        case "power":
            p.beginPath();
            p.arc(12, 13, 8, -1.01, Math.PI * 2 - 2.14);
            p.stroke();
            path([12, 2, 12, 12]);
            break;
        case "peq":
            p.beginPath();
            p.moveTo(1, 16);
            p.bezierCurveTo(7, 16, 8, 5, 12, 5);
            p.bezierCurveTo(16, 5, 17, 16, 23, 16);
            p.stroke();
            break;
        case "low":
            path([2, 6, 7, 6, 14, 16, 22, 16]);
            break;
        case "high":
            path([2, 16, 9, 16, 16, 6, 22, 6]);
            break;
        case "search":
            circle(10, 10, 6.4);
            path([15, 15, 21, 21]);
            break;
        case "settings":
            path([2, 7, 10, 7]);
            circle(13, 7, 3);
            path([16, 7, 22, 7]);
            path([2, 17, 6, 17]);
            circle(9, 17, 3);
            path([12, 17, 22, 17]);
            break;
        case "audio":
            path([3, 10, 7, 10, 13, 5, 13, 19, 7, 14, 3, 14, 3, 10]);
            p.beginPath();
            p.arc(13, 12, 6, -0.9, 0.9);
            p.stroke();
            break;
        case "target":
            circle(12, 12, 8);
            circle(12, 12, 3);
            break;
        case "folder":
            path([3, 6, 10, 6, 12, 9, 21, 9, 21, 19, 3, 19, 3, 6]);
            break;
        case "tone":
            p.beginPath();
            p.moveTo(1, 13);
            p.bezierCurveTo(4, 13, 4, 4, 8, 4);
            p.bezierCurveTo(12, 4, 12, 20, 16, 20);
            p.bezierCurveTo(20, 20, 20, 11, 23, 11);
            p.stroke();
            break;
        case "chain":
            path([8, 14, 16, 6]);
            circle(7, 16, 4);
            circle(17, 6, 4);
            break;
        case "check":
            path([3, 12, 9, 18, 21, 5]);
            break;
        case "bars":
            path([4, 17, 4, 12]);
            path([9, 17, 9, 7]);
            path([14, 17, 14, 10]);
            path([19, 17, 19, 4]);
            break;
        case "save":
            path([4, 4, 17, 4, 20, 7, 20, 20, 4, 20, 4, 4]);
            path([8, 4, 8, 10, 16, 10, 16, 4]);
            path([8, 20, 8, 14, 16, 14, 16, 20]);
            break;
        case "more":
            path([4, 7, 20, 7]);
            path([4, 12, 20, 12]);
            path([4, 17, 20, 17]);
            break;
        default:
            circle(12, 12, 7);
        }
    }
}
