pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
// Window controls, macOS-first placement (top-left): close / minimise /
// maximise discs + ONE fullscreen disc after green (Pratik Dec 18), all
// 12px on one centre line, 8px spacing. Glyphs appear when hovering the
// whole cluster (one HoverHandler, so moving disc-to-disc never
// flickers); discs grey out when the window is inactive. Green =
// maximise to work area (exact-rect restore in GlassWindow); long-press
// or Option-click green opens Fill / Full Screen / Zoom menu; the
// fullscreen disc = true fullscreen hiding menu bar + Dock, Esc/F11/
// click again exits.
// Fixed-size utility windows (Calculator) set zoomEnabled /
// fullScreenEnabled false: those discs stay in place, greyed, inert —
// the cluster never shifts. showFullScreenDisc hides the 4th disc only
// where a surface truly has no fullscreen (never the default).
// Team7 polish8 compat: discs perform the window action themselves
// (closeWindow/minimiseWindow/toggleMaximised -- i.e. WITH motion)
// by default, autoWindowActions:true, and then do NOT emit the
// clicked signals: every existing app handler is boilerplate
// win.close()/win.showMinimized()/showMaximized() which would undo
// the motion / double-toggle zoom. An app with real custom logic
// sets autoWindowActions:false and handles the signals itself.
// zoom/fullScreenEnabled now derive from win.resizable, so a
// fixed-size window greys those discs with zero per-app wiring
// (explicit bindings, e.g. Calculator's, still win).
// Original discs/glyphs, no Apple/Microsoft assets.
Row {
    id: root
    signal closeClicked(); signal minimiseClicked(); signal zoomClicked()
    signal fullScreenClicked()
    property var win: Window.window // GlassWindow (dynamic API)
    property bool autoWindowActions: true
    property bool zoomEnabled: !root.win || root.win.resizable !== false
    property bool fullScreenEnabled: !root.win
                                     || root.win.resizable !== false
    function activate(index) {
        if (root.autoWindowActions && root.win) {
            if (index === 0) root.win.closeWindow()
            else if (index === 1) root.win.minimiseWindow()
            else root.win.toggleMaximised()
            return
        }
        if (index === 0) root.closeClicked()
        else if (index === 1) root.minimiseClicked()
        else root.zoomClicked()
    }
    property bool showFullScreenDisc: true
    readonly property bool windowActive: !root.win || root.win.active
    readonly property bool clusterHover: clusterHoverHandler.hovered
    spacing: 8

    HoverHandler { id: clusterHoverHandler }

    Loader {
        id: zoomLoader
        visible: false // menu reparents to window; keep Row spacing clean
        active: false
        sourceComponent: GlassContextMenu {
        model: [
            { label: qsTr("Fill"), id: "fill" },
            { label: qsTr("Full Screen"), id: "fullscreen", shortcut: "F11" },
            { label: qsTr("Zoom"), id: "zoom" }
        ]
        onTriggered: (index, id) => {
            if (!root.win) return
            if (id === "fill") root.win.fillWorkArea()
            else if (id === "fullscreen") root.win.fullScreen()
            else root.win.zoomWindow()
        }
        }
    }
    function openZoomMenu() {
        // GlassContextMenu fills its parent and takes window coords, so
        // it cannot stay a Row child (it filled the 72px cluster and
        // clamped against that). Reparent to the window content item.
        if (!zoomLoader.item) zoomLoader.active = true
        const menu = zoomLoader.item
        if (!menu) return
        if (root.win && root.win.contentItem)
            menu.parent = root.win.contentItem
        const p = root.mapToItem(null, 40, 20)
        menu.openAt(p.x, p.y)
    }

    Repeater {
        model: [{ c: "#e5484d", g: "×", name: qsTr("Close") },
                { c: "#e8b93e", g: "−", name: qsTr("Minimise") },
                { c: "#46b96a", g: "+", name: qsTr("Maximise") }]
        delegate: Rectangle {
            id: dot
            required property var modelData
            required property int index
            readonly property bool dotEnabled: dot.index !== 2 || root.zoomEnabled
            width: 12; height: 12; radius: 6
            color: root.windowActive && dot.dotEnabled ? dot.modelData.c : Theme.off
            border.color: Theme.hairline; border.width: 1
            scale: area.pressed && dot.dotEnabled && !Theme.reduceMotion ? 0.88 : 1
            Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
            Behavior on scale { NumberAnimation {
                duration: Theme.reduceMotion ? 0 : 80
                easing.type: Easing.OutCubic } }
            activeFocusOnTab: dot.dotEnabled
            Keys.onSpacePressed: if (dot.dotEnabled) root.activate(dot.index)
            Keys.onReturnPressed: if (dot.dotEnabled) root.activate(dot.index)
            Keys.onEnterPressed: if (dot.dotEnabled) root.activate(dot.index)
            Loader { anchors.fill: parent; anchors.margins: -3
                        active: dot.activeFocus && dot.dotEnabled
                        sourceComponent: Rectangle { radius: 9
                        color: "transparent"; border.width: 2
                        border.color: Theme.accent } }
            // Glyph text built only on cluster hover / focus.
            Loader { anchors.centerIn: parent
                   active: (root.clusterHover || dot.activeFocus)
                            && root.windowActive && dot.dotEnabled
                   sourceComponent: Text { text: dot.modelData.g
                   color: Qt.rgba(0, 0, 0, 0.55)
                   font.family: Theme.font; font.pixelSize: 9; font.bold: true } }
            MouseArea { id: area; anchors.fill: parent; hoverEnabled: true
                enabled: dot.dotEnabled
                property bool menuOpened: false
                onPressed: menuOpened = false
                onPressAndHold: if (dot.index === 2) {
                                    menuOpened = true; root.openZoomMenu() }
                onClicked: mouse => {
                    if (menuOpened) { menuOpened = false; return }
                    if (dot.index === 2 && (mouse.modifiers & Qt.AltModifier)) {
                        root.openZoomMenu(); return
                    }
                    root.activate(dot.index)
                } }
            Accessible.role: Accessible.Button
            Accessible.focusable: dot.dotEnabled
            Accessible.name: dot.modelData.name
            Accessible.onPressAction: if (dot.dotEnabled)
                root.activate(dot.index)
        }
    }
    // Fullscreen disc: drawn expand glyph (four corner brackets), not a
    // font character, so it renders identically on every system. Glyph
    // follows the same hover rule as the other discs; the blue disc
    // itself is the always-visible affordance.
    // Loader-built: surfaces with no fullscreen disc carry none of
    // its Rectangle/MouseArea/Canvas-loader tree at all. Invisible
    // Loader = Row skips it (no spacing), same as the old disc.
    Loader {
        active: root.showFullScreenDisc
        visible: active
        width: 12; height: 12
        sourceComponent: Rectangle {
        id: fsDot
        width: 12; height: 12; radius: 6
        color: root.windowActive && root.fullScreenEnabled
               ? Theme.accent : Theme.off
        border.color: Theme.hairline; border.width: 1
        scale: fsArea.pressed && root.fullScreenEnabled
               && !Theme.reduceMotion ? 0.88 : 1
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
        Behavior on scale { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : 80
            easing.type: Easing.OutCubic } }
        activeFocusOnTab: root.showFullScreenDisc && root.fullScreenEnabled
        Keys.onSpacePressed: if (root.fullScreenEnabled) {
            root.fullScreenClicked(); if (root.win) root.win.toggleFullScreen() }
        Keys.onReturnPressed: if (root.fullScreenEnabled) {
            root.fullScreenClicked(); if (root.win) root.win.toggleFullScreen() }
        Keys.onEnterPressed: if (root.fullScreenEnabled) {
            root.fullScreenClicked(); if (root.win) root.win.toggleFullScreen() }
        Loader { anchors.fill: parent; anchors.margins: -3
                    active: fsDot.activeFocus && root.fullScreenEnabled
                    sourceComponent: Rectangle { radius: 9
                    color: "transparent"; border.width: 2
                    border.color: Theme.accent } }
        // Expand glyph Canvas (own FBO) built only on hover/focus.
        Loader {
            anchors.centerIn: parent; width: 8; height: 8
            active: (root.clusterHover || fsDot.activeFocus)
                     && root.windowActive
                     && root.fullScreenEnabled
            sourceComponent: Canvas {
            anchors.fill: parent
            Component.onCompleted: requestPaint()
            onPaint: {
                const ctx = getContext("2d")
                ctx.strokeStyle = "white"; ctx.lineWidth = 1.4
                ctx.lineCap = "round"
                const a = 1, b = 7, l = 2.6
                ctx.beginPath()
                ctx.moveTo(a, a + l); ctx.lineTo(a, a); ctx.lineTo(a + l, a)
                ctx.moveTo(b - l, a); ctx.lineTo(b, a); ctx.lineTo(b, a + l)
                ctx.moveTo(b, b - l); ctx.lineTo(b, b); ctx.lineTo(b - l, b)
                ctx.moveTo(a + l, b); ctx.lineTo(a, b); ctx.lineTo(a, b - l)
                ctx.stroke()
            }
            }
        }
        MouseArea { id: fsArea; anchors.fill: parent; hoverEnabled: true
            enabled: root.fullScreenEnabled
            onClicked: {
                root.fullScreenClicked()
                if (root.win) root.win.toggleFullScreen()
            } }
        Accessible.role: Accessible.Button
        Accessible.focusable: root.fullScreenEnabled
        Accessible.name: qsTr("Full Screen")
        Accessible.onPressAction: if (root.fullScreenEnabled) {
            root.fullScreenClicked()
            if (root.win) root.win.toggleFullScreen()
        }
        }
    }
}
