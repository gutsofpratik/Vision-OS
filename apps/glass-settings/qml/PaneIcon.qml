import QtQuick
import GlassUI
// Sidebar icon chip: one drawn glyph on a coloured rounded square,
// same optical size for every pane (Theme sidebarChip tokens).
// Glyphs are drawn locally in white on the coloured chip. Original
// geometry, no unicode, no copied art. Only General/Advanced use
// the gear; every other pane has its own glyph.
Rectangle {
    id: root
    property string pane: ""
    onPaneChanged: glyph.requestPaint()
    width: Theme.sidebarChip; height: Theme.sidebarChip
    radius: Theme.sidebarChipRadius
    readonly property color chip: ({
        "Appearance": "#5e5ce6", "Accessibility": "#0a84ff",
        "Wi-Fi": "#0a84ff", "Bluetooth": "#3a6ff7",
        "Sound": "#e5484d", "Displays": "#2fb457",
        "Network": "#0a84ff", "Energy": "#34c759",
        "Menu Bar": "#636366", "Desktop & Dock": "#48484a",
        "Search": "#5e5ce6", "Wallpaper": "#30b0c7",
        "Users": "#8e8e93", "Privacy": "#30b0c7",
        "General": "#636366", "Notifications": "#e5484d",
        "Focus": "#5e5ce6", "Screen Time": "#30b0c7",
        "Lock Screen": "#48484a", "Internet Accounts": "#0a84ff",
        "Keyboard": "#636366", "Mouse": "#8e8e93",
        "Printers & Scanners": "#48484a", "VPN": "#0a84ff",
        "Family": "#ff9f0a", "Apps": "#5e5ce6",
        "Passwords & Keys": "#48484a", "Trackpad": "#8e8e93",
        "Devices": "#30b0c7", "Security": "#e5484d",
        "Advanced": "#636366"
    })[root.pane] || "#636366"
    gradient: Gradient {
        GradientStop { position: 0; color: Qt.lighter(root.chip, 1.18) }
        GradientStop { position: 1; color: root.chip }
    }
    border.color: Qt.rgba(1, 1, 1, 0.28); border.width: 1
    Rectangle { anchors.top: parent.top; anchors.topMargin: 1
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: 6; anchors.rightMargin: 6
        height: 1; color: Qt.rgba(1, 1, 1, 0.45) }
    Canvas { id: glyph
        anchors.centerIn: parent
        // Token glyph at sidebar size; scales for the hero chip.
        width: root.width * Theme.sidebarGlyph / Theme.sidebarChip
        height: width
        antialiasing: true
        onPaint: {
            var ctx = getContext("2d"); ctx.reset()
            var s = width / 24; ctx.scale(s, s)
            ctx.strokeStyle = "white"; ctx.fillStyle = "white"
            ctx.lineWidth = 2.0; ctx.lineCap = "round"; ctx.lineJoin = "round"
            function L(x1, y1, x2, y2) { ctx.beginPath(); ctx.moveTo(x1, y1); ctx.lineTo(x2, y2); ctx.stroke() }
            function P(pts, close) { ctx.beginPath(); ctx.moveTo(pts[0], pts[1])
                for (var i = 2; i < pts.length; i += 2) ctx.lineTo(pts[i], pts[i + 1])
                if (close) ctx.closePath(); ctx.stroke() }
            function C(cx, cy, r) { ctx.beginPath(); ctx.arc(cx, cy, r, 0, Math.PI * 2); ctx.stroke() }
            function D(cx, cy, r) { ctx.beginPath(); ctx.arc(cx, cy, r, 0, Math.PI * 2); ctx.fill() }
            function A(cx, cy, r, a1, a2) { ctx.beginPath(); ctx.arc(cx, cy, r, a1, a2); ctx.stroke() }
            function RR(x, y, w, h, r) { ctx.beginPath()
                ctx.moveTo(x + r, y); ctx.lineTo(x + w - r, y); ctx.arcTo(x + w, y, x + w, y + r, r)
                ctx.lineTo(x + w, y + h - r); ctx.arcTo(x + w, y + h, x + w - r, y + h, r)
                ctx.lineTo(x + r, y + h); ctx.arcTo(x, y + h, x, y + h - r, r)
                ctx.lineTo(x, y + r); ctx.arcTo(x, y, x + r, y, r); ctx.closePath(); ctx.stroke() }
            var n = root.pane
            if (n === "Appearance") {
                C(12, 12, 8)
                ctx.beginPath(); ctx.arc(12, 12, 6.4, -Math.PI / 2, Math.PI / 2)
                ctx.closePath(); ctx.fill()
            } else if (n === "Accessibility") {
                C(12, 12, 9); D(12, 7.6, 1.7)
                L(7.4, 11.4, 16.6, 11.4); L(12, 11.4, 12, 15.4)
                L(12, 15.4, 9.6, 19.2); L(12, 15.4, 14.4, 19.2)
            } else if (n === "Wi-Fi") {
                A(12, 15.5, 9.5, Math.PI * 1.22, Math.PI * 1.78)
                A(12, 15.5, 6.2, Math.PI * 1.22, Math.PI * 1.78)
                A(12, 15.5, 3.1, Math.PI * 1.22, Math.PI * 1.78); D(12, 19.4, 1.15)
            } else if (n === "Bluetooth") {
                P([7, 8.5, 16.5, 17, 12, 21, 12, 3, 16.5, 7, 7, 15.5])
            } else if (n === "Sound") {
                P([4, 9.5, 4, 14.5, 7.5, 14.5, 12.5, 19, 12.5, 5, 7.5, 9.5], true)
                A(13.5, 12, 3.6, -0.9, 0.9); A(13.5, 12, 6.4, -0.9, 0.9)
            } else if (n === "Network") {
                C(12, 12, 8.5); L(3.5, 12, 20.5, 12)
                ctx.beginPath(); ctx.ellipse(12, 12, 4, 8.5, 0, 0, Math.PI * 2); ctx.stroke()
            } else if (n === "Energy") {
                P([13.5, 3, 6, 13.5, 11, 13.5, 10, 21, 18, 10.5, 12.8, 10.5], true)
            } else if (n === "Menu Bar") {
                RR(3.5, 6, 17, 12, 2.5); L(3.5, 10, 20.5, 10); D(17.5, 8, 0.9)
            } else if (n === "Desktop & Dock") {
                RR(3.5, 4.5, 17, 12, 2.5); RR(6, 18, 12, 3.4, 1.7)
            } else if (n === "Search") {
                C(11, 11, 6.5); L(15.8, 15.8, 20.5, 20.5)
            } else if (n === "Wallpaper") {
                RR(3.5, 5, 17, 14, 2.5); D(8.5, 9.5, 1.6)
                P([4, 17.5, 9.5, 12.5, 13.5, 15.5, 16, 13, 20, 17.5])
            } else if (n === "Displays") {
                RR(3.5, 5, 17, 12, 2); L(9, 20.5, 15, 20.5); L(12, 17, 12, 20.5)
            } else if (n === "Notifications") {
                P([6, 16.5, 6, 11.5]); A(12, 11.5, 6, Math.PI, Math.PI * 2)
                P([18, 11.5, 18, 16.5, 19.6, 19.5, 4.4, 19.5, 6, 16.5])
                A(12, 19.5, 2.2, 0, Math.PI)
            } else if (n === "Focus") {
                ctx.beginPath(); ctx.arc(11.5, 12.5, 8, Math.PI * 0.62, Math.PI * 1.72)
                ctx.arc(15.5, 8.5, 6.6, Math.PI * 1.35, Math.PI * 0.55, true); ctx.stroke()
            } else if (n === "Screen Time") {
                C(12, 12, 8.5); P([12, 7.5, 12, 12, 15.2, 14])
            } else if (n === "Lock Screen") {
                RR(5, 10.5, 14, 9.5, 2.4); A(12, 10.5, 3.8, Math.PI, Math.PI * 2)
                L(8.2, 10.5, 8.2, 8); L(15.8, 10.5, 15.8, 8); D(12, 15.2, 1.25)
            } else if (n === "Internet Accounts") {
                // @ sign, distinct from the Network globe.
                A(12, 12, 8.2, -0.45, Math.PI * 1.62)
                C(12, 12, 3.4); L(15.4, 8.8, 15.4, 14.6)
                A(17.6, 14.6, 2.2, Math.PI, Math.PI * 0.45)
            } else if (n === "Keyboard") {
                RR(2.8, 7, 18.4, 10.5, 2.2)
                for (var kx = 0; kx < 5; ++kx) D(6 + kx * 3, 10.6, 0.8)
                L(7.5, 14.6, 16.5, 14.6)
            } else if (n === "Mouse") {
                RR(7, 3.5, 10, 17, 5); L(12, 6.5, 12, 10)
            } else if (n === "Printers & Scanners") {
                RR(6.5, 3.8, 11, 5, 1); RR(3.8, 9.5, 16.4, 7.5, 2)
                RR(6.8, 14.5, 10.4, 6.2, 1); D(17.4, 12.4, 0.9)
            } else if (n === "Users") {
                C(9.5, 9, 3.4); A(9.5, 20.5, 5.4, Math.PI * 1.08, Math.PI * 1.92)
                C(16.8, 10, 2.7); A(17.4, 20.5, 4.2, Math.PI * 1.25, Math.PI * 1.95)
            } else if (n === "Privacy") {
                ctx.beginPath(); ctx.moveTo(12, 3.5)
                ctx.quadraticCurveTo(17.5, 5.5, 19.5, 5.8)
                ctx.quadraticCurveTo(19.5, 14, 12, 20.5)
                ctx.quadraticCurveTo(4.5, 14, 4.5, 5.8)
                ctx.quadraticCurveTo(6.5, 5.5, 12, 3.5); ctx.stroke()
                P([8.8, 12, 11.2, 14.4, 15.4, 9.6])
            } else if (n === "VPN") {
                // Shield with keyhole (Privacy is shield + check).
                ctx.beginPath(); ctx.moveTo(12, 3.5)
                ctx.quadraticCurveTo(17.5, 5.5, 19.5, 5.8)
                ctx.quadraticCurveTo(19.5, 14, 12, 20.5)
                ctx.quadraticCurveTo(4.5, 14, 4.5, 5.8)
                ctx.quadraticCurveTo(6.5, 5.5, 12, 3.5); ctx.stroke()
                D(12, 10.6, 1.6); L(12, 11.8, 12, 15.2)
            } else if (n === "Family") {
                // Adult + child (Users is two adults).
                C(9, 8.4, 3.2); A(9, 20.5, 5.2, Math.PI * 1.08, Math.PI * 1.92)
                C(16.6, 11.2, 2.4); A(16.6, 20.5, 3.8, Math.PI * 1.18, Math.PI * 1.95)
            } else if (n === "Security") {
                // Fingerprint arcs (Lock Screen is a padlock).
                A(12, 12.5, 2.4, Math.PI * 0.9, Math.PI * 2.15)
                A(12, 12.5, 5.2, Math.PI * 0.85, Math.PI * 2.2)
                A(12, 12.5, 8, Math.PI * 0.8, Math.PI * 2.05)
                L(12, 12.5, 12, 17.5)
            } else if (n === "Passwords & Keys") {
                C(8, 15.5, 4.4); L(11.2, 12.3, 19.5, 4)
                L(16.2, 7.3, 19, 10.1); L(13.8, 9.7, 16, 11.9)
            } else if (n === "Apps") {
                RR(4, 4, 7, 7, 2); RR(13, 4, 7, 7, 2)
                RR(4, 13, 7, 7, 2); RR(13, 13, 7, 7, 2)
            } else if (n === "Devices") {
                RR(3.5, 5, 13, 10, 2); L(7, 19.5, 13, 19.5); L(10, 15, 10, 19.5)
                RR(15.5, 10.5, 5.5, 10, 1.8); D(18.25, 18.2, 0.8)
            } else if (n === "Trackpad") {
                RR(3.5, 6, 17, 12.5, 3); L(3.5, 15.2, 20.5, 15.2)
                D(12, 10.6, 1.3)
            } else {
                // General / Advanced: gear.
                C(12, 12, 6.4); C(12, 12, 2.6)
                var g = [[12,3.4,12,5.6],[12,18.4,12,20.6],[3.4,12,5.6,12],[18.4,12,20.6,12],
                         [5.9,5.9,7.5,7.5],[16.5,16.5,18.1,18.1],[18.1,5.9,16.5,7.5],[7.5,16.5,5.9,18.1]]
                for (var j = 0; j < g.length; j++) L(g[j][0], g[j][1], g[j][2], g[j][3])
            }
        }
    }
}
