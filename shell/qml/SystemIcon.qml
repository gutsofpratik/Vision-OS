import QtQuick
import GlassShell
// Glass system glyph: drawn, never a unicode character. One 24-unit
// grid, 2.0 stroke (1.33px at 16px optical), round caps/joins, tinted
// by `color` so dark/light/blue-ON all work. Geometry mirrors
// assets/system-icons/svg/*.svg (manifest maps each name to its
// MacTahoe symbolic equivalent for theme-level status icons).
// Default size 16; hit areas are the parent's job (28x22 menu bar).
Canvas {
    id: root
    property string name: "search"
    property color color: Theme.text
    // Battery fill level 0-100; -1 = unknown (drawn ~70% as before).
    property int level: -1
    property real strokeWidth: 2.0
    width: 16; height: 16
    antialiasing: true
    onNameChanged: requestPaint()
    onColorChanged: requestPaint()
    onLevelChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    onPaint: {
        var ctx = getContext("2d")
        ctx.reset()
        var s = Math.min(width, height) / 24
        ctx.scale(s, s)
        ctx.strokeStyle = root.color
        ctx.fillStyle = root.color
        ctx.lineWidth = root.strokeWidth
        ctx.lineCap = "round"
        ctx.lineJoin = "round"
        function L(x1, y1, x2, y2) { ctx.beginPath(); ctx.moveTo(x1, y1); ctx.lineTo(x2, y2); ctx.stroke() }
        function P(pts, close) { ctx.beginPath(); ctx.moveTo(pts[0], pts[1]);
            for (var i = 2; i < pts.length; i += 2) ctx.lineTo(pts[i], pts[i + 1]);
            if (close) ctx.closePath(); ctx.stroke() }
        function C(cx, cy, r) { ctx.beginPath(); ctx.arc(cx, cy, r, 0, Math.PI * 2); ctx.stroke() }
        function D(cx, cy, r) { ctx.beginPath(); ctx.arc(cx, cy, r, 0, Math.PI * 2); ctx.fill() }
        function A(cx, cy, r, a1, a2) { ctx.beginPath(); ctx.arc(cx, cy, r, a1, a2); ctx.stroke() }
        function RR(x, y, w, h, r) { ctx.beginPath();
            ctx.moveTo(x + r, y); ctx.lineTo(x + w - r, y); ctx.arcTo(x + w, y, x + w, y + r, r);
            ctx.lineTo(x + w, y + h - r); ctx.arcTo(x + w, y + h, x + w - r, y + h, r);
            ctx.lineTo(x + r, y + h); ctx.arcTo(x, y + h, x, y + h - r, r);
            ctx.lineTo(x, y + r); ctx.arcTo(x, y, x + r, y, r); ctx.closePath(); ctx.stroke() }
        var n = root.name
        if (n === "search") { C(11, 11, 6.5); L(15.8, 15.8, 20.5, 20.5) }
        else if (n === "mic") { RR(9, 3, 6, 11, 3);
            A(12, 11, 6.5, 0, Math.PI); L(12, 17.5, 12, 21); L(8.5, 21, 15.5, 21) }
        else if (n === "control-centre") { RR(3, 6, 18, 4.6, 2.3); D(16, 8.3, 1.7);
            RR(3, 13.4, 18, 4.6, 2.3); D(8, 15.7, 1.7) }
        else if (n === "widgets") { RR(3.5, 3.5, 7.5, 7.5, 2.2); RR(13, 3.5, 7.5, 7.5, 2.2);
            RR(3.5, 13, 7.5, 7.5, 2.2); RR(13, 13, 7.5, 7.5, 2.2) }
        else if (n === "wifi") { A(12, 15.5, 9.5, Math.PI * 1.22, Math.PI * 1.78);
            A(12, 15.5, 6.2, Math.PI * 1.22, Math.PI * 1.78);
            A(12, 15.5, 3.1, Math.PI * 1.22, Math.PI * 1.78); D(12, 19.4, 1.15) }
        else if (n === "wifi-off") { A(12, 15.5, 9.5, Math.PI * 1.35, Math.PI * 1.78);
            A(12, 15.5, 6.2, Math.PI * 1.45, Math.PI * 1.78); D(12, 19.4, 1.15); L(4, 4, 20, 20) }
        else if (n === "bluetooth") { P([7, 8.5, 16.5, 17, 12, 21, 12, 3, 16.5, 7, 7, 15.5]) }
        else if (n === "battery" || n === "battery-charging") { RR(2.5, 8, 17, 8.5, 2.6); L(21.8, 11, 21.8, 13.5);
            if (n === "battery") { ctx.beginPath()
                var fw = root.level >= 0
                    ? 12.8 * Math.max(0, Math.min(100, root.level)) / 100 : 10.5
                if (fw > 0.4) { ctx.rect(4.6, 10.1, fw, 4.3); ctx.fill() } }
            else P([12.6, 9.6, 10, 12.7, 12.2, 12.7, 11.2, 15.4, 14.4, 12, 12.1, 12], true) }
        else if (n === "sound" || n === "sound-mute") { P([4, 9.5, 4, 14.5, 7.5, 14.5, 12.5, 19, 12.5, 5, 7.5, 9.5], true);
            if (n === "sound") { A(13.5, 12, 3.6, -0.9, 0.9); A(13.5, 12, 6.4, -0.9, 0.9) }
            else { L(15.5, 9.8, 20.5, 14.2); L(20.5, 9.8, 15.5, 14.2) } }
        else if (n === "brightness" || n === "sun") { C(12, 12, n === "sun" ? 4 : 3.6);
            var rays = [[12,3,12,5.2],[12,18.8,12,21],[3,12,5.2,12],[18.8,12,21,12],
                        [5.6,5.6,7.2,7.2],[16.8,16.8,18.4,18.4],[18.4,5.6,16.8,7.2],[7.2,16.8,5.6,18.4]]
            for (var i = 0; i < rays.length; i++) L(rays[i][0], rays[i][1], rays[i][2], rays[i][3]) }
        else if (n === "focus") { ctx.beginPath();
            ctx.arc(11.5, 12.5, 8, Math.PI * 0.62, Math.PI * 1.72);
            ctx.arc(15.5, 8.5, 6.6, Math.PI * 1.35, Math.PI * 0.55, true); ctx.stroke() }
        else if (n === "lock") { RR(5, 10.5, 14, 9.5, 2.4);
            A(12, 10.5, 3.8, Math.PI, Math.PI * 2); L(8.2, 10.5, 8.2, 8); L(15.8, 10.5, 15.8, 8); D(12, 15.2, 1.25) }
        else if (n === "bell" || n === "bell-off") { P([6, 16.5, 6, 11.5]); A(12, 11.5, 6, Math.PI, Math.PI * 2);
            P([18, 11.5, 18, 16.5, 19.6, 19.5, 4.4, 19.5, 6, 16.5]); A(12, 19.5, 2.2, 0, Math.PI);
            if (n === "bell-off") L(4, 4, 20, 20) }
        else if (n === "gear") { C(12, 12, 6.4); C(12, 12, 2.6);
            var g = [[12,3.4,12,5.6],[12,18.4,12,20.6],[3.4,12,5.6,12],[18.4,12,20.6,12],
                     [5.9,5.9,7.5,7.5],[16.5,16.5,18.1,18.1],[18.1,5.9,16.5,7.5],[7.5,16.5,5.9,18.1]]
            for (var j = 0; j < g.length; j++) L(g[j][0], g[j][1], g[j][2], g[j][3]) }
        else if (n === "check") { P([4.5, 12.8, 9.5, 17.8, 19.5, 6.8]) }
        else if (n === "undo") { ctx.beginPath(); ctx.moveTo(7.5, 7);
            ctx.quadraticCurveTo(17, 5.5, 18.5, 12);
            ctx.quadraticCurveTo(19.5, 18.5, 12, 19.5); ctx.stroke();
            P([4.2, 4.2, 4.6, 9.8, 10, 7.6]) }
        else if (n === "redo") { ctx.beginPath(); ctx.moveTo(16.5, 7);
            ctx.quadraticCurveTo(7, 5.5, 5.5, 12);
            ctx.quadraticCurveTo(4.5, 18.5, 12, 19.5); ctx.stroke();
            P([19.8, 4.2, 19.4, 9.8, 14, 7.6]) }
        else if (n === "x") { L(6, 6, 18, 18); L(18, 6, 6, 18) }
        else if (n === "plus") { L(12, 5, 12, 19); L(5, 12, 19, 12) }
        else if (n === "minus") { L(5, 12, 19, 12) }
        else if (n === "chevron-right") { P([9, 5, 16, 12, 9, 19]) }
        else if (n === "chevron-down") { P([5, 9, 12, 16, 19, 9]) }
        else if (n === "chevron-left") { P([15, 5, 8, 12, 15, 19]) }
        else if (n === "more") { D(5, 12, 1.25); D(12, 12, 1.25); D(19, 12, 1.25) }
        else if (n === "expand") { P([9, 4, 4.5, 4, 4, 9]); P([15, 4, 19.5, 4, 20, 9]);
            P([20, 15, 19.5, 20, 15, 20]); P([9, 20, 4.5, 20, 4, 15]) }
        else if (n === "trash") { L(4.5, 6.5, 19.5, 6.5); P([9.5, 6, 9.5, 4.2, 14.5, 4.2, 14.5, 6]);
            P([6.5, 6.5, 7.4, 19.5, 9.4, 21.3, 14.6, 21.3, 16.6, 19.5, 17.5, 6.5]);
            L(10, 10.5, 10, 17); L(14, 10.5, 14, 17) }
        else if (n === "download") { L(12, 4, 12, 14.5); P([7.8, 10.8, 12, 15, 16.2, 10.8]);
            P([4.5, 17.5, 4.5, 19.2, 6.5, 21.2, 17.5, 21.2, 19.5, 19.2, 19.5, 17.5]) }
        else if (n === "folder") { P([3.5, 19.5, 3.5, 6.5, 5.5, 4.5, 9.5, 4.5, 11.7, 7.1, 18.5, 7.1, 20.5, 9.1, 20.5, 19.5], true) }
        else if (n === "clock") { C(12, 12, 8.5); P([12, 7.5, 12, 12, 15.2, 14]) }
        else if (n === "star") { P([12, 3.8, 14.5, 9, 20.2, 9.8, 16.1, 13.8, 17.1, 19.4, 12, 16.7, 6.9, 19.4, 7.9, 13.8, 3.8, 9.8, 9.5, 9], true) }
        else if (n === "edit") { P([15.8, 4.8, 19.2, 8.2, 8.5, 18.9, 4, 20, 5.1, 15.5], true) }
        else if (n === "eye") { ctx.beginPath(); ctx.moveTo(3, 12);
            ctx.quadraticCurveTo(7.5, 6, 12, 6); ctx.quadraticCurveTo(16.5, 6, 21, 12);
            ctx.quadraticCurveTo(16.5, 18, 12, 18); ctx.quadraticCurveTo(7.5, 18, 3, 12); ctx.stroke(); C(12, 12, 2.8) }
        else if (n === "capslock") { // up arrow over a bar (the ⇪ key glyph)
            P([12, 3.5, 18.5, 10.5, 14.8, 10.5, 14.8, 16.5, 9.2, 16.5, 9.2, 10.5, 5.5, 10.5], true);
            L(6, 20.5, 18, 20.5) }
        else if (n === "warning") { P([12, 4, 21, 19.5, 3, 19.5], true); L(12, 10, 12, 14.2); D(12, 17, 0.9) }
        else if (n === "info") { C(12, 12, 8.5); L(12, 11, 12, 16.2); D(12, 7.6, 0.9) }
        else if (n === "music") { // eighth note (Now Playing)
            L(9, 18.5, 9, 5.5); L(17, 16.5, 17, 3.5); L(9, 5.5, 17, 3.5);
            C(6.8, 18.5, 2.4); C(14.8, 16.5, 2.4) }
        else if (n === "accessibility") { // figure, arms out
            D(12, 4.6, 1.9); L(5, 9.5, 19, 9.5); L(12, 9.5, 12, 14.5);
            P([12, 14.5, 8.8, 20.5]); P([12, 14.5, 15.2, 20.5]) }
        else if (n === "user") { // head + shoulders (fast user menu)
            C(12, 8.2, 3.6); A(12, 21.5, 7.5, Math.PI * 1.12, Math.PI * 1.88) }
        else if (n === "share") { // nodes + links (Nearby Sharing)
            C(6, 12, 2.6); C(17.5, 5.5, 2.6); C(17.5, 18.5, 2.6)
            L(8.3, 10.8, 15.2, 6.7); L(8.3, 13.2, 15.2, 17.3) }
        else if (n === "stage") { // strip + window (Stage)
            RR(3.5, 5, 5, 14, 1.6); RR(10.5, 7.5, 10, 9, 1.8) }
        else if (n === "mirror") { // two overlapping screens
            RR(3, 6.5, 12.5, 11, 1.8); P([18.5, 6.5, 21, 6.5, 21, 17.5, 18.5, 17.5]) }
        else if (n === "backup") { // circular arrow + clock hand
            A(12, 12, 7.5, -0.4, 4.6); P([19.2, 5.2, 19.6, 9.4, 15.6, 8.2])
            P([12, 8.8, 12, 12, 14.6, 13.6]) }
        else if (n === "undo") { A(13, 12, 6.5, Math.PI * 0.75, Math.PI * 1.9);
            P([5.2, 5.2, 5.6, 10, 10, 8.2]) }
        else if (n === "redo") { A(11, 12, 6.5, Math.PI * 1.1, Math.PI * 0.25, true);
            P([18.8, 5.2, 18.4, 10, 14, 8.2]) }
        else if (n === "display") { // monitor, not brightness sun
            RR(3, 5, 18, 12, 1.8); L(12, 17, 12, 20.2); L(8, 20.8, 16, 20.8) }
        else if (n === "nearby") { // broadcast arcs from a point
            D(12, 15.5, 1.4); A(12, 15.5, 5, Math.PI * 1.15, Math.PI * 1.85);
            A(12, 15.5, 8.6, Math.PI * 1.15, Math.PI * 1.85) }
        else if (n === "vpn") { // shield + keyhole
            P([12, 3.5, 19, 6, 19, 12, 12, 20.5, 5, 12, 5, 6], true);
            C(12, 10.5, 2.2); L(12, 12.4, 12, 15.5) }
        else if (n === "calculator") { RR(6, 3.5, 12, 17, 2);
            L(8.8, 7.5, 15.2, 7.5); D(9.2, 11.5, 0.9); D(12, 11.5, 0.9);
            D(14.8, 11.5, 0.9); D(9.2, 15, 0.9); D(12, 15, 0.9);
            D(14.8, 15, 0.9); D(9.2, 18.2, 0.9); D(12, 18.2, 0.9);
            D(14.8, 18.2, 0.9) }
        else if (n === "cloud") { A(9, 16.5, 4.2, Math.PI * 0.5, Math.PI * 1.5);
            A(13.5, 11.5, 4.6, Math.PI * 0.95, Math.PI * 1.95);
            L(17.8, 13.8, 17.8, 16.5); L(9, 20.7, 17.8, 20.7) }
        else if (n === "rain") { A(9, 13.5, 4, Math.PI * 0.5, Math.PI * 1.5);
            A(13.5, 9, 4.4, Math.PI * 0.95, Math.PI * 1.95);
            L(17.6, 11.4, 17.6, 13.5); L(9, 17.5, 17.6, 17.5);
            L(8.5, 19.8, 7.8, 21.8); L(12.5, 19.8, 11.8, 21.8);
            L(16.5, 19.8, 15.8, 21.8) }
        else if (n === "snow") { L(12, 4, 12, 20); L(5.5, 8, 18.5, 16);
            L(18.5, 8, 5.5, 16); L(12, 4, 9.8, 6.2); L(12, 4, 14.2, 6.2);
            L(12, 20, 9.8, 17.8); L(12, 20, 14.2, 17.8) }
        else if (n === "storm") { P([13, 3, 6.5, 13.5, 11, 13.5, 9.5, 21, 17.5, 10, 12.8, 10], true) }
        else if (n === "globe") { C(12, 12, 8.5);
            ctx.beginPath(); ctx.ellipse(12, 12, 3.8, 8.5, 0, 0, Math.PI * 2); ctx.stroke();
            L(3.8, 9.5, 20.2, 9.5); L(3.8, 14.5, 20.2, 14.5) }
        else { // unknown name: loud in dev, warning glyph on screen
            console.warn("SystemIcon: unknown name", n)
            P([12, 4, 21, 19.5, 3, 19.5], true); L(12, 10, 12, 14.2); D(12, 17, 0.9) }
    }
}
