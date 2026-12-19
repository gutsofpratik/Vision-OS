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
        model: [{ c: "#ff5f57", g: "×", name: qsTr("Close") },
                { c: "#febc2e", g: "−", name: qsTr("Minimise") },
                { c: "#28c840", g: "", name: qsTr("Maximise") }]
        delegate: Rectangle {
            id: dot
            required property var modelData
            required property int index
            // Fields cached once: colour/glyph/name bindings used
            // to re-walk modelData on every window-active flip.
            readonly property string _c: dot.modelData.c
            readonly property string _g: dot.modelData.g
            readonly property string _name: dot.modelData.name
            readonly property bool dotEnabled: dot.index !== 2 || root.zoomEnabled
            // Shared live gate: glyph/colour each re-ran
            // windowActive && dotEnabled per hover/active flip.
            readonly property bool _live: root.windowActive
                                          && dot.dotEnabled
            readonly property bool _glyphOn: (root.clusterHover
                        || dot.activeFocus) && dot._live
            width: 12; height: 12; radius: 6
            color: dot._live ? dot._c : Theme.off
            // No ring: video discs are saturated and clean-edged.
            border.width: 0
            scale: area.pressed && dot.dotEnabled && !Theme.reduceMotion ? 0.88 : 1
            Behavior on scale { enabled: !Theme.reduceMotion
                NumberAnimation { duration: 80
                easing.type: Easing.OutCubic } }
            activeFocusOnTab: dot.dotEnabled
            Keys.onPressed: event => {
                if (!dot.dotEnabled) return
                if (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                        || event.key === Qt.Key_Enter) {
                    root.activate(dot.index); event.accepted = true
                }
            }
            // Focus ring + glyph direct, visible gated: the
            // Loaders destroyed/recreated both on every cluster
            // hover enter/leave and focus flip, per disc.
            Rectangle { anchors.fill: parent; anchors.margins: -3
                        visible: dot.activeFocus && dot.dotEnabled
                                 && Theme.keyboardNavigation
                        radius: 9; color: "transparent"
                        border.width: 2; border.color: Theme.focusRing }
            Text { anchors.centerIn: parent
                   visible: dot._glyphOn && dot.index !== 2
                   text: dot._glyphOn ? dot._g : ""
                   color: Qt.rgba(0, 0, 0, 0.55)
                   font.family: Theme.font; font.pixelSize: 9
                   font.bold: true }
            // Green is expand, not "+": drawn corner brackets,
            // same glyph and ink as the fullscreen disc.
            GlassIcon { anchors.centerIn: parent; width: 8; height: 8
                        visible: dot._glyphOn && dot.index === 2
                        name: dot._glyphOn && dot.index === 2
                              ? "expand" : ""
                        color: Qt.rgba(0, 0, 0, 0.55) }
            MouseArea { id: area; anchors.fill: parent
                anchors.leftMargin: -4; anchors.rightMargin: -4
                anchors.topMargin: -8; anchors.bottomMargin: -8
                // 20x28 hit cell around the 12px disc (mac cluster
                // cells); the 8px gaps between discs are not dead.
                // no hoverEnabled: cluster HoverHandler owns hover
                enabled: dot.dotEnabled
                cursorShape: Qt.ArrowCursor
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
            Accessible.name: dot._name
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
        readonly property bool _live: root.windowActive
                                      && root.fullScreenEnabled
        readonly property bool _glyphOn: (root.clusterHover
                    || fsDot.activeFocus) && fsDot._live
        width: 12; height: 12; radius: 6
        color: fsDot._live ? "#0a84ff" : Theme.off // locked blue, never the app accent
        border.width: 0
        scale: fsArea.pressed && root.fullScreenEnabled
               && !Theme.reduceMotion ? 0.88 : 1
        Behavior on scale { enabled: !Theme.reduceMotion
            NumberAnimation { duration: 80
            easing.type: Easing.OutCubic } }
        activeFocusOnTab: root.showFullScreenDisc && root.fullScreenEnabled
        Keys.onPressed: event => {
            if (!root.fullScreenEnabled) return
            if (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                    || event.key === Qt.Key_Enter) {
                root.fullScreenClicked()
                if (root.win) root.win.toggleFullScreen()
                event.accepted = true
            }
        }
        Rectangle { anchors.fill: parent; anchors.margins: -3
                    visible: fsDot.activeFocus && root.fullScreenEnabled
                             && Theme.keyboardNavigation
                    radius: 9; color: "transparent"
                    border.width: 2; border.color: Theme.focusRing }
        // Expand glyph: shared cached SVG (white = shader-free),
        // direct + name gated -- the Loader rebuilt the icon tree
        // on every cluster hover enter/leave.
        GlassIcon {
            anchors.centerIn: parent; width: 8; height: 8
            visible: fsDot._glyphOn
            name: fsDot._glyphOn ? "expand" : ""
            color: Qt.rgba(0, 0, 0, 0.55) }
        MouseArea { id: fsArea; anchors.fill: parent
            anchors.leftMargin: -4; anchors.rightMargin: -4
            anchors.topMargin: -8; anchors.bottomMargin: -8
            // 20x28 hit cell, same as the other discs.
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
