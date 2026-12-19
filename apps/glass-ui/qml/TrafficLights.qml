pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
// Window controls, macOS-first placement (top-left): close / minimise /
// maximise discs only (3, Pratik Dec 19 -- no 4th blue disc), all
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
        if (!Number.isInteger(index) || index < 0 || index > 2)
            return // any other index used to toggle maximise
        if (index === 2 && !root.zoomEnabled)
            return // inert disc, every entry path (keys/a11y too)
        if (root.autoWindowActions && root.win
                && typeof root.win.closeWindow === "function") {
            // Plain (non-Glass) Window has none of these:
            // calling them threw and the disc did nothing.
            if (index === 0) root.win.closeWindow()
            else if (index === 1) root.win.minimiseWindow()
            else root.win.toggleMaximised()
            return
        }
        if (index === 0) root.closeClicked()
        else if (index === 1) root.minimiseClicked()
        else root.zoomClicked()
    }
    property bool showFullScreenDisc: false // ignored: exactly 3 discs (Pratik Dec 19); fullscreen via green menu/F11
    readonly property bool windowActive: !root.win || root.win.active
    readonly property bool clusterHover: clusterHoverHandler.hovered
    spacing: 8
    // Shared tooltip (Dock pattern): one pill for the cluster,
    // 450 ms settle on hover, same on keyboard focus; once shown
    // it follows disc-to-disc instantly. Parented to root.parent
    // (below) so the Row never lays it out / shifts the discs.
    property string _tipText: ""
    property real _tipCentre: 0
    property bool _tipShown: false
    function _showTip(name, centre) {
        root._tipText = name; root._tipCentre = centre
        if (!root._tipShown) tipTimer.restart()
    }
    function _hideTip(name) {
        if (root._tipText !== name) return
        root._tipText = ""; root._tipShown = false; tipTimer.stop()
    }
    Timer { id: tipTimer; interval: 450
            onTriggered: if (root._tipText !== "")
                             root._tipShown = true }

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
    // Fullscreen disc follows the same auto contract as the
    // other discs: auto = act, don't emit; custom = emit only.
    // It used to do BOTH, so a custom handler toggled twice.
    function activateFullScreen() {
        if (!root.fullScreenEnabled) return
        if (root.autoWindowActions && root.win)
            root.win.toggleFullScreen()
        else
            root.fullScreenClicked()
    }
    function openZoomMenu() {
        // GlassContextMenu fills its parent and takes window coords, so
        // it cannot stay a Row child (it filled the 72px cluster and
        // clamped against that). Reparent to the window content item.
        if (!zoomLoader.item) zoomLoader.active = true
        const menu = zoomLoader.item
        if (!menu) return
        // Menu honours the disc flags: Full Screen stayed live
        // in the menu when fullScreenEnabled was false.
        menu.model = [
            { label: qsTr("Fill"), id: "fill",
              enabled: root.zoomEnabled },
            { label: qsTr("Full Screen"), id: "fullscreen",
              shortcut: "F11", enabled: root.fullScreenEnabled },
            { label: qsTr("Zoom"), id: "zoom",
              enabled: root.zoomEnabled }
        ]
        if (root.win && root.win.contentItem)
            menu.parent = root.win.contentItem
        const p = root.mapToItem(null, 40, 20)
        menu.openAt(p.x, p.y)
    }

    Repeater {
        // Drawn MacTahoe symbolic glyphs, not unicode text (×/−/+
        // rendered per-font, off-centre at 9px).
        model: [{ c: "#ff5f57", g: "x", name: qsTr("Close") },
                { c: "#febc2e", g: "minus", name: qsTr("Minimise") },
                { c: "#28c840", g: "expand", name: qsTr("Maximise") }]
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
                        || (dot.activeFocus && Theme.keyboardFocus))
                        && dot._live
            width: 12; height: 12; radius: 6
            color: dot._live ? dot._c : Theme.off
            // No ring: video discs are saturated and clean-edged.
            border.width: 0
            scale: area.pressed && dot.dotEnabled && !Theme.reduceMotion ? 0.88 : 1
            Behavior on scale { enabled: !Theme.reduceMotion
                NumberAnimation { duration: Theme.pressMs
                easing.type: Easing.OutCubic } }
            activeFocusOnTab: dot.dotEnabled
            // HoverHandler (not MouseArea hover): fires even for
            // the greyed zoom disc, so its name is still learnable.
            HoverHandler {
                onHoveredChanged: hovered
                    ? root._showTip(dot._name, dot.x + 6)
                    : root._hideTip(dot._name) }
            onActiveFocusChanged: dot.activeFocus && Theme.keyboardFocus
                ? root._showTip(dot._name, dot.x + 6)
                : root._hideTip(dot._name)
            Keys.onPressed: event => {
                Theme.keyboardFocus = true
                if (!dot.dotEnabled || event.isAutoRepeat) return
                if (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                        || event.key === Qt.Key_Enter) {
                    root.activate(dot.index); event.accepted = true
                }
            }
            // Focus ring + glyph direct, visible gated: the
            // Loaders destroyed/recreated both on every cluster
            // hover enter/leave and focus flip, per disc.
            Rectangle { x: -Theme.focusRingOffset
                        y: -Theme.focusRingOffset
                        width: 12 + Theme.focusRingOffset * 2
                        height: width
                        visible: dot.activeFocus && dot.dotEnabled
                                 && Theme.keyboardFocus
                        radius: width / 2; color: "transparent"
                        border.width: Theme.focusRingWidth
                        border.color: Theme.focusRing }
            GlassIcon { x: 2; y: 2; width: 8; height: 8
                   visible: dot._glyphOn
                   name: dot._glyphOn ? dot._g : ""
                   color: Qt.rgba(0, 0, 0, 0.55) }
            MouseArea { id: area; x: -4; y: -8; width: 20; height: 28 // 20x28 hit cell around the 12px disc; gaps are not dead
                enabled: dot.dotEnabled
                property bool menuOpened: false
                onPressed: { Theme.keyboardFocus = false; menuOpened = false }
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
        id: fsLoader
        active: false // exactly 3 discs (Pratik Dec 19): never render a 4th
        visible: false
        width: 12; height: 12
        sourceComponent: Rectangle {
        id: fsDot
        readonly property bool _live: root.windowActive
                                      && root.fullScreenEnabled
        readonly property bool _glyphOn: (root.clusterHover
                    || (fsDot.activeFocus && Theme.keyboardFocus))
                    && fsDot._live
        width: 12; height: 12; radius: 6
        color: fsDot._live ? "#0a84ff" : Theme.off // blue if ever re-enabled, never the app accent
        border.width: 0
        scale: fsArea.pressed && root.fullScreenEnabled
               && !Theme.reduceMotion ? 0.88 : 1
        Behavior on scale { enabled: !Theme.reduceMotion
            NumberAnimation { duration: Theme.pressMs
            easing.type: Easing.OutCubic } }
        activeFocusOnTab: root.showFullScreenDisc && root.fullScreenEnabled
        HoverHandler {
            onHoveredChanged: hovered
                ? root._showTip(qsTr("Full Screen"), fsLoader.x + 6)
                : root._hideTip(qsTr("Full Screen")) }
        onActiveFocusChanged: fsDot.activeFocus && Theme.keyboardFocus
            ? root._showTip(qsTr("Full Screen"), fsLoader.x + 6)
            : root._hideTip(qsTr("Full Screen"))
        Keys.onPressed: event => {
            Theme.keyboardFocus = true
            if (!root.fullScreenEnabled || event.isAutoRepeat) return
            if (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                    || event.key === Qt.Key_Enter) {
                root.activateFullScreen()
                event.accepted = true
            }
        }
        Rectangle { x: -Theme.focusRingOffset
                    y: -Theme.focusRingOffset
                    width: 12 + Theme.focusRingOffset * 2
                    height: width
                    visible: fsDot.activeFocus && root.fullScreenEnabled
                             && Theme.keyboardFocus
                    radius: width / 2; color: "transparent"
                    border.width: Theme.focusRingWidth
                    border.color: Theme.focusRing }
        // Expand glyph: shared cached SVG (white = shader-free),
        // direct + name gated -- the Loader rebuilt the icon tree
        // on every cluster hover enter/leave.
        GlassIcon {
            x: 2; y: 2; width: 8; height: 8 // centred in the 12px disc
            visible: fsDot._glyphOn
            name: fsDot._glyphOn ? "expand" : ""
            // accentInk: white vanished on pale accents.
            color: Theme.accentInk }
        MouseArea { id: fsArea; x: -4; y: -8; width: 20; height: 28 // 20x28 hit cell, same as the other discs
            enabled: root.fullScreenEnabled
            onPressed: Theme.keyboardFocus = false
            onClicked: root.activateFullScreen() }
        Accessible.role: Accessible.Button
        Accessible.focusable: root.fullScreenEnabled
        Accessible.name: qsTr("Full Screen")
        Accessible.onPressAction: if (root.fullScreenEnabled)
                                      root.activateFullScreen()
        }
    }
    Rectangle { id: tip; parent: root.parent; z: 999
        visible: opacity > 0.01
        opacity: root._tipShown ? 1 : 0
        Behavior on opacity { NumberAnimation {
            duration: Theme.fadeMs } }
        width: tipText.implicitWidth + 20
        height: Theme.tooltipH; radius: Theme.tooltipH / 2
        // Clamp both ends: a cluster near the right edge (or a
        // long localised name) pushed the pill off-window.
        x: root.x + Math.max(-2, Math.min(
            root._tipCentre - width / 2,
            (root.parent ? root.parent.width : root.width)
                - root.x - width + 2))
        y: root.y + root.height + 6
        color: Theme.panelColor
        border.color: Theme.hairline; border.width: 1
        Text { id: tipText; anchors.centerIn: parent
               text: root._tipText // carried: clamp measures it
               color: Theme.text; font.family: Theme.font
               font.pixelSize: Theme.callout } }
}
