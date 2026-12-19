import QtQuick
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
    property real strokeWidth: 2.0
    width: 16; height: 16
    antialiasing: true
    // Repaint only when on screen: hidden icons (menus, inactive
    // panes) were repainting their Canvas on every theme/hover tick.
    renderStrategy: Canvas.Cooperative
    property bool _paintQueued: false
    function _repaint() {
        // Coalesce bursts (theme + hover colour + size in one frame)
        // into a single Canvas repaint next frame.
        if (_paintQueued || !visible || width <= 0 || height <= 0) return
        _paintQueued = true
        Qt.callLater(function() {
            _paintQueued = false
            if (visible && width > 0 && height > 0) requestPaint()
        })
    }
    onNameChanged: _repaint()
    onColorChanged: _repaint()
    onStrokeWidthChanged: _repaint()
    onWidthChanged: _repaint()
    onHeightChanged: _repaint()
    onVisibleChanged: _repaint()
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
            if (n === "battery") { ctx.beginPath(); ctx.rect(4.6, 10.1, 10.5, 4.3); ctx.fill() }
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
        else if (n === "warning") { P([12, 4, 21, 19.5, 3, 19.5], true); L(12, 10, 12, 14.2); D(12, 17, 0.9) }
        else if (n === "info") { C(12, 12, 8.5); L(12, 11, 12, 16.2); D(12, 7.6, 0.9) }
        else if (n === "grid") { RR(3.5,3.5,7.5,7.5,2); RR(13,3.5,7.5,7.5,2); RR(3.5,13,7.5,7.5,2); RR(13,13,7.5,7.5,2) }
        else if (n === "list") { L(8,6,20,6); L(8,12,20,12); L(8,18,20,18); D(4.5,6,1.1); D(4.5,12,1.1); D(4.5,18,1.1) }
        else if (n === "columns") { RR(3.5,4,17,16,2.5); L(9.2,4,9.2,20); L(14.8,4,14.8,20) }
        else if (n === "gallery") { RR(3.5,5,17,14,2.5); C(8.5,10,1.6); P([4,17.5,9.5,12.5,13,15.5,15.5,13,20,17.5]) }
        else if (n === "image") { RR(3.5,5,17,14,2.5); C(8.5,10,1.6); P([4,17.5,9.5,12.5,13,15.5,15.5,13,20,17.5]) }
        else if (n === "sort") { L(7,5,7,16); P([4,13.5,7,17,10,13.5]); L(17,19,17,8); P([14,10.5,17,7,20,10.5]) }
        else if (n === "sidebar") { RR(3.5,4.5,17,15,2.5); L(9,4.5,9,19.5) }
        else if (n === "share") { P([12,14,12,3.5]); P([8,7,12,3.5,16,7]); P([5,11,5,19,7,21,17,21,19,19,19,11]) }
        else if (n === "play") { P([8,5.5,19,12,8,18.5], true) }
        else if (n === "pause") { L(8.5,5.5,8.5,18.5); L(15.5,5.5,15.5,18.5) }
        else if (n === "calendar") { RR(3.5,5,17,15.5,2.5); L(3.5,9.5,20.5,9.5); L(8,3.5,8,7); L(16,3.5,16,7) }
        else if (n === "music") { P([9,18.5,9,6,19,4,19,16]); C(6.5,18.5,2.6); C(16.5,16,2.6) }
        else if (n === "home") { P([4,11,12,4,20,11]); P([6.5,9.5,6.5,20,17.5,20,17.5,9.5]) }
        else if (n === "file") { P([6,3.5,14,3.5,18,7.5,18,20.5,6,20.5], true); P([14,3.5,14,7.5,18,7.5]) }
        else if (n === "camera") { RR(3,8,18,11.5,2.5); P([8.5,8,10,5,14,5,15.5,8]); C(12,13.7,3.4) }
        else if (n === "refresh") { A(12,12,7.5,-0.6,4.4); P([19,4.5,19.5,8.5,15.5,8]) }
        else if (n === "globe") { C(12,12,8.5); L(3.5,12,20.5,12); A(12,12,4,0,Math.PI*2) }
        else if (n === "users") { C(9,9,3.4); P([3.5,19.5,5,15,9,14,13,15,14.5,19.5]); A(16.5,9.5,3,-1.2,1.2) }
        else if (n === "display") { RR(3.5,5,17,11.5,2); L(12,16.5,12,20); L(8,20.5,16,20.5) }
        else if (n === "copy") { RR(8.5,8.5,11,11,2); P([15.5,8.5,15.5,6,13.5,4,6,4,4.5,5.5,4.5,15.5]) }
        else if (n === "archive") { RR(3.5,5,17,4.5,1.5); P([5,9.5,5,19,7,20.5,17,20.5,19,19,19,9.5]); L(10,13.5,14,13.5) }
        else if (n === "disk") { RR(3.5,7,17,10,2.5); C(12,12,2.8); D(17.8,15.2,0.9) }
        else if (n === "terminal") { RR(3.5,4.5,17,15,2.5); P([7,9,10.5,12,7,15]); L(12.5,15.5,16.5,15.5) }
        else if (n === "note") { RR(5,3.5,14,17,2); L(8.5,8.5,15.5,8.5); L(8.5,12,15.5,12); L(8.5,15.5,13,15.5) }
        else if (n === "translate") { C(12,12,8.5); L(7,9,12,9); P([14,17.5,17,10.5,20,17.5]); L(15.2,15,18.8,15) }
        else if (n === "weather") { C(8.5,8.5,3.2); P([7,19.5,7,16.5,10,14.5,14,14.5,17,16,19.5,17.5,19.5,19.5], true) }
        else if (n === "store") { P([5,8,6.5,20,8.5,21,15.5,21,17.5,20,19,8]); P([8.5,10.5,8.5,7,12,4,15.5,7,15.5,10.5]) }
        else if (n === "calculator") { RR(5.5,3.5,13,17,2.5); L(8.5,8,15.5,8); D(8.8,12,0.9); D(12,12,0.9); D(15.2,12,0.9); D(8.8,15.8,0.9); D(12,15.8,0.9); D(15.2,15.8,0.9) }
        else if (n === "screenshot") { P([4,8,4,4.5,8,4]); P([16,4,20,4.5,20,8]); P([20,16,20,19.5,16,20]); P([8,20,4,19.5,4,16]); C(12,12,3) }
        else if (n === "monitor") { P([3.5,15,7,15,9.5,7,13,18,15.5,12,20.5,12]) }
        else if (n === "appearance") { C(12,12,8.5); ctx.beginPath(); ctx.arc(12,12,8.5,-Math.PI/2,Math.PI/2); ctx.closePath(); ctx.fill() }
        else if (n === "accessibility") { C(12,5,1.8); P([5,9.5,19,9.5]); L(12,9.5,12,14); P([12,14,8.5,20]); P([12,14,15.5,20]) }
        else if (n === "privacy") { P([12,3.5,19,6,19,12,16.5,17.5,12,20.5,7.5,17.5,5,12,5,6], true); P([9,12,11.2,14.2,15,10]) }
        else if (n === "keyboard") { RR(3,7,18,10.5,2); D(7,11,0.8); D(11,11,0.8); D(15,11,0.8); L(8,14.8,16,14.8) }
        else if (n === "mouse") { RR(7.5,3.5,9,17,4.5); L(12,7,12,10.5) }
        else if (n === "printer") { P([7,8,7,4,17,4,17,8]); RR(3.5,8,17,8,2); RR(7,13.5,10,6.5,1) }
        else if (n === "heart") { P([12,20,5,13.5,4,9.5,6,6,9,6,12,8.5,15,6,18,6,20,9.5,19,13.5], true) }
        else if (n === "radio") { C(12,12,2.6); A(12,12,6.5,-2.4,-0.7); A(12,12,6.5,0.7,2.4); D(12,12,1) }
        else if (n === "shuffle") { P([4,7,9,7,15,17,20,17]); P([17,14.5,20,17,17,19.5]); P([4,17,9,17,15,7,20,7]); P([17,4.5,20,7,17,9.5]) }
        else if (n === "repeat") { P([17,7,7,7,5,9,5,13]); P([14.5,4.5,17,7,14.5,9.5]); P([7,17,17,17,19,15,19,11]); P([9.5,14.5,7,17,9.5,19.5]) }
        else if (n === "queue") { L(4,7,14,7); L(4,12,14,12); L(4,17,10,17); P([15,14,20,17,15,20], true) }
        else if (n === "lyrics") { L(5,6,19,6); L(5,10.5,16,10.5); L(5,15,19,15); L(5,19.5,13,19.5) }
        else if (n === "next") { P([6,6,15,12,6,18], true); L(18,6,18,18) }
        else if (n === "prev") { P([18,6,9,12,18,18], true); L(6,6,6,18) }
        else if (n === "tag") { P([4,4,11,4,20,13,13,20,4,11], true); D(8,8,1.2) }
        else if (n === "undo") { A(13, 13, 6.5, Math.PI * 0.9, Math.PI * 2.05); P([6.5, 6, 6.8, 10, 10.5, 8.8]) }
        else if (n === "redo") { A(11, 13, 6.5, Math.PI * 0.95, Math.PI * 2.1, true); P([17.5, 6, 17.2, 10, 13.5, 8.8]) }
        else if (n === "save") { P([5, 4, 16, 4, 19, 7, 19, 20, 5, 20], true); RR(8, 4, 7.5, 5.5, 1); RR(8, 13.5, 8, 6.5, 1) }
        else if (n === "cloud") { P([7, 19, 7, 16.5, 9.5, 14, 12.5, 14.5, 15, 12.8, 18.5, 14.8, 19.5, 17, 18, 19], true); A(12.5, 11.5, 4.2, Math.PI, Math.PI * 2) }
        else if (n === "people") { C(9, 9, 3.4); P([3.5, 19.5, 5, 15, 9, 14, 13, 15, 14.5, 19.5]); C(16.8, 10, 2.7); P([15.5, 14.3, 18.5, 15, 20, 18.5]) }
        else if (n === "duplicates" || n === "copy-stack") { RR(8.5, 8.5, 11, 11, 2); RR(4.5, 4.5, 11, 11, 2) }
        else if (n === "import") { L(12, 3.5, 12, 13); P([8, 9.5, 12, 13.5, 16, 9.5]); P([4.5, 16, 4.5, 19.2, 6.5, 21, 17.5, 21, 19.5, 19.2, 19.5, 16]) }
        else if (n === "drag") { D(9, 6.5, 1.1); D(15, 6.5, 1.1); D(9, 12, 1.1); D(15, 12, 1.1); D(9, 17.5, 1.1); D(15, 17.5, 1.1) }
        else if (n === "split-right") { RR(3.5, 4.5, 17, 15, 2.5); L(12, 4.5, 12, 19.5); P([15, 9.5, 18, 12, 15, 14.5]) }
        else if (n === "split-below") { RR(3.5, 4.5, 17, 15, 2.5); L(3.5, 12, 20.5, 12); P([9.5, 15, 12, 18, 14.5, 15]) }
        else { console.warn("GlassIcon: unknown icon name", n)
               P([12, 4, 21, 19.5, 3, 19.5], true); L(12, 10, 12, 14.2); D(12, 17, 0.9) }
    }
}
