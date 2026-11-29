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
