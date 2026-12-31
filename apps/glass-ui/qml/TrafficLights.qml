// NO pragma ComponentBehavior: Bound here (GlassWindow/GlassIcon
// trap): on Qt 6.4 a Loader cannot instantiate ANY bound
// sourceComponent -- "Cannot instantiate bound component outside
// its creation context", item stays null. Under Bound the green-disc Fill /
// Full Screen / Zoom menu (long-press/Option-click dead)
// silently never existed. Unbound, Loader captures of root.*
// work and delegates' required modelData/index still bind.
// Accesses stay id-qualified; the captures are what qmllint calls
// unqualified without Bound, so silence only that check.
// qmllint disable unqualified
import QtQuick
import QtQuick.Window
// Window controls, macOS-first placement (top-left): EXACTLY THREE
// discs — close / minimise / maximise (video grammar; there is NO
// fourth/blue fullscreen disc, do not re-add one), all 12px on one
// centre line, 8px spacing. Glyphs appear when hovering the whole
// cluster (one HoverHandler, so moving disc-to-disc never flickers);
// discs grey out when the window is inactive, but cluster hover
// lights them again (mac). Green = maximise to work area
// (exact-rect restore in GlassWindow); long-press, right-click or
// Option-click green opens Fill / Full Screen / Zoom menu — true
// fullscreen (hiding menu bar + Dock) lives there and on F11, never
// on its own disc; Esc/F11 exits.
// Fixed-size utility windows set zoomEnabled / fullScreenEnabled
// false (or win.resizable false derives both): green stays in
// place, greyed, inert-but-absorbing — red/yellow/grey, exactly
// like the video Calculator — and the cluster never shifts.
// showFullScreenDisc is a dead compat no-op kept only so old call
// sites keep loading; it shows nothing.
// Contract (batch1102, Testing1099 F1): autoWindowActions:true
// (default) = discs/menu/Alt perform the GlassWindow action
// themselves (with motion) and do NOT emit clicked signals —
// existing app handlers are boilerplate that would undo the
// motion / double-toggle. autoWindowActions:false = NOTHING here
// touches the window: disc, menu and Alt all emit zoomClicked /
// closeClicked / minimiseClicked and the caller owns the logic.
// A plain-Window host (no GlassWindow methods) falls back to
// close()/showMinimized()/visibility toggle; no window at all
// emits the signal. documentModified shows the mac unsaved dot
// on the close disc. Original discs/glyphs, no Apple assets.
Row {
    id: root
    signal closeClicked(); signal minimiseClicked(); signal zoomClicked()
    property var win: Window.window // GlassWindow (dynamic API)
    property bool autoWindowActions: true
    property bool documentModified: false
    property bool showFullScreenDisc: true // compat: cluster is 3 discs, no 4th to hide
    property bool zoomEnabled: !root.win || root.win.resizable !== false
    property bool fullScreenEnabled: !root.win
                                     || root.win.resizable !== false
    readonly property bool windowActive: !root.win || root.win.active
    readonly property bool clusterHover: clusterHoverHandler.hovered
    readonly property bool isFullScreen: !!root.win
        && root.win.visibility === Window.FullScreen
    readonly property bool isMaximised: !!root.win
        && root.win.visibility === Window.Maximized
    // F4: a copy inside a collapsed/clipped sidebar (width-0 or
    // invisible/disabled ancestor) must not add Tab/AT stops.
    readonly property bool _shown: root._computeShown()
    function _computeShown() {
        if (!root.visible || !root.enabled) return false
        var p = root.parent
        while (p) {
            // Qt already propagates ancestor visibility and enabled state.
            if (p.width !== undefined && p.width <= 1) return false
            if (p.height !== undefined && p.height <= 1) return false
            p = p.parent
        }
        return true
    }
    spacing: 8
    // F9: mac traffic lights stay top-left, close first, even RTL.
    LayoutMirroring.enabled: false
    LayoutMirroring.childrenInherit: false

    property double _lastMs: 0
    property int _lastIndex: -1
    function _emit(index) {
        if (index === 0) root.closeClicked()
        else if (index === 1) root.minimiseClicked()
        else root.zoomClicked()
    }
    function activate(index) {
        if (!root._shown) return
        if (index === 2 && !root.zoomEnabled) return
        const now = Date.now()
        if (index === root._lastIndex && now - root._lastMs < 250)
            return
        root._lastIndex = index; root._lastMs = now
        if (!root.autoWindowActions || !root.win) {
            root._emit(index); return
        }
        const w = root.win
        if (index === 0) {
            if (typeof root.win.closeWindow === "function") w.closeWindow()
            else w.close()
        } else if (index === 1) {
            if (typeof w.minimiseWindow === "function") w.minimiseWindow()
            else w.showMinimized()
        } else {
            if (typeof w.toggleMaximised === "function") w.toggleMaximised()
            else w.visibility = w.visibility === Window.Maximized
                     ? Window.Windowed : Window.Maximized
        }
    }
    function _menuAction(id) {
        if (!root.autoWindowActions) { root.zoomClicked(); return }
        const w = root.win
        if (!w) return
        if (id === "fullscreen") {
            if (root.fullScreenEnabled
                    && typeof w.fullScreen === "function")
                w.fullScreen()
        } else if (id === "zoom") {
            if (root.zoomEnabled
                    && typeof w.zoomWindow === "function")
                w.zoomWindow()
        } else if (id.startsWith("tile-")) {
            if (typeof w.tileWindow !== "function") return
            if (id === "tile-restore") {
                if (w._tileZone !== "") w.tileWindow("restore")
            } else if (root.zoomEnabled) {
                w.tileWindow(id.substring(5))
            }
        }
    }
    readonly property var _tileItems: {
        if (!root.win || typeof root.win._tileSubmenuItems !== "function")
            return []
        return root.win._tileSubmenuItems()
            .filter(i => i.sep || (i.action !== "app:tile-fill"
                                   && i.action !== "app:tile-center"))
            .map(i => i.sep ? { separator: true }
                 : { label: i.label, id: i.action.substring(4),
                     shortcut: i.shortcut || "",
                     checked: i.checked === true,
                     enabled: root.zoomEnabled && i.enabled !== false })
    }
    function _zoomMenuModel() {
        return [
            { label: qsTr("Fill"), id: "tile-fill",
              shortcut: "\u2303\u2325\u2191",
              enabled: root.zoomEnabled && !!root.win },
            { label: qsTr("Centre"), id: "tile-center",
              enabled: root.zoomEnabled && !!root.win },
            { label: root.isFullScreen ? qsTr("Exit Full Screen")
                                       : qsTr("Full Screen"),
              id: "fullscreen", shortcut: "F11",
              enabled: root.fullScreenEnabled && !!root.win },
            { label: qsTr("Zoom"), id: "zoom",
              enabled: root.zoomEnabled && !!root.win },
            { label: qsTr("Tile"), id: "tile",
              enabled: root._tileItems.length > 0,
              submenu: root._tileItems },
            { separator: true },
            { label: qsTr("Return to Previous Position"),
              id: "tile-restore",
              enabled: !!root.win && root.win._tileZone !== "" } ]
    }
    Loader {
        id: zoomLoader
        visible: false
        active: false
        sourceComponent: GlassContextMenu {
            model: root._zoomMenuModel()
            onTriggered: (index, id) => root._menuAction(id)
        }
    }
    function openZoomMenu() {
        if (!root._shown || !root.zoomEnabled) return
        if (!root.autoWindowActions) { root.zoomClicked(); return }
        if (!zoomLoader.item) zoomLoader.active = true
        const menu = zoomLoader.item
        if (!menu) return
        if (root.win && root.win.contentItem)
            menu.parent = root.win.contentItem
        menu.model = root._zoomMenuModel()
        const green = discs.itemAt(2)
        const p = green ? green.mapToItem(null, 6, 20)
                        : root.mapToItem(null, 46, 20)
        menu.openAt(p.x, p.y)
    }
    function _focusDisc(index) {
        for (let i = 0; i < 3; i++) {
            const j = ((index + i) % 3 + 3) % 3
            const d = discs.itemAt(j)
            if (d && d._tabbable) { d.forceActiveFocus(); return }
        }
    }
    HoverHandler { id: clusterHoverHandler; margin: 8 }
    Repeater {
        id: discs
        model: [{ c: "#ff5f57", g: "×", name: qsTr("Close") },
                { c: "#febc2e", g: "−", name: qsTr("Minimise") },
                { c: "#28c840", g: "", name: qsTr("Maximise") }]
        delegate: Rectangle {
            id: dot
            required property var modelData
            required property int index
            readonly property string _c: dot.modelData.c
            readonly property string _g: dot.modelData.g
            readonly property bool dotEnabled: dot.index !== 2
                                               || root.zoomEnabled
            readonly property bool _tabbable: root._shown
                                              && dot.dotEnabled
            readonly property bool _lit: dot.dotEnabled
                && (root.windowActive || root.clusterHover
                    || dot.activeFocus)
            readonly property bool _glyphOn: dot._lit
                && (root.clusterHover || dot.activeFocus)
            readonly property string _name: dot.index === 2
                    && root.isFullScreen ? qsTr("Exit Full Screen")
                : dot.index === 2 && root.isMaximised
                    ? qsTr("Restore") : dot.modelData.name
            width: 12; height: 12; radius: 6
            color: dot._lit ? dot._c : Theme.trafficOff
            border.width: 1
            border.color: dot._lit ? Theme.rimBottom : Theme.hairline
            scale: area.pressed && area.containsMouse
                   && dot.dotEnabled && !Theme.reduceMotion ? 0.88 : 1
            Behavior on scale { enabled: !Theme.reduceMotion
                NumberAnimation { duration: 80
                easing.type: Easing.OutCubic } }
            activeFocusOnTab: dot._tabbable
            on_TabbableChanged: if (!dot._tabbable && dot.activeFocus)
                                    dot.focus = false
            property bool _spaceArmed: false
            Keys.onPressed: event => {
                if (!dot._tabbable) return
                if (event.isAutoRepeat) { event.accepted = true; return }
                switch (event.key) {
                case Qt.Key_Left: root._focusDisc(dot.index - 1); break
                case Qt.Key_Right: root._focusDisc(dot.index + 1); break
                case Qt.Key_Home: root._focusDisc(0); break
                case Qt.Key_End: root._focusDisc(2); break
                case Qt.Key_Menu:
                    if (dot.index === 2) root.openZoomMenu(); break
                case Qt.Key_F10:
                    if (dot.index === 2
                            && (event.modifiers & Qt.ShiftModifier))
                        root.openZoomMenu()
                    else return
                    break
                case Qt.Key_Space:
                    dot._spaceArmed = true; break
                case Qt.Key_Return: case Qt.Key_Enter:
                    dot._spaceArmed = false
                    root.activate(dot.index); break
                case Qt.Key_Escape:
                    if (!dot._spaceArmed) return
                    dot._spaceArmed = false; break
                default: return
                }
                event.accepted = true
            }
            Keys.onReleased: event => {
                if (event.key === Qt.Key_Space && dot._spaceArmed) {
                    dot._spaceArmed = false
                    if (dot._tabbable) root.activate(dot.index)
                    event.accepted = true
                }
            }
            Item { anchors.fill: parent; anchors.margins: 1
                   clip: true
                Rectangle { anchors.top: parent.top
                            anchors.left: parent.left
                            anchors.right: parent.right
                            height: 5; radius: 5
                            visible: dot._lit
                            color: Theme.specular; opacity: 0.35 } }
            Rectangle { anchors.fill: parent
                        anchors.margins: -Theme.focusRingOffset
                        visible: dot.activeFocus && dot._tabbable
                                 && Theme.keyboardNavigation
                        radius: 6 + Theme.focusRingOffset
                        color: "transparent"
                        border.width: Math.max(2, Theme.focusRingWidth + 1)
                        border.color: Theme.focusRing }
            Rectangle { anchors.centerIn: parent
                        width: 4; height: 4; radius: 2
                        visible: dot.index === 0
                                 && root.documentModified
                                 && !dot._glyphOn
                        color: Qt.rgba(0, 0, 0, 0.72) }
            Text { anchors.centerIn: parent
                   visible: dot._glyphOn && dot.index !== 2
                   text: dot._glyphOn ? dot._g : ""
                   color: Qt.rgba(0, 0, 0, 0.72)
                   font.family: Theme.font; font.pixelSize: 9
                   font.bold: true }
            GlassIcon { anchors.centerIn: parent; width: 8; height: 8
                        visible: dot._glyphOn && dot.index === 2
                        name: dot._glyphOn && dot.index === 2
                              ? "expand" : ""
                        color: Qt.rgba(0, 0, 0, 0.72) }
            MouseArea { id: area; anchors.fill: parent
                anchors.leftMargin: -4; anchors.rightMargin: -4
                anchors.topMargin: -8; anchors.bottomMargin: -8
                enabled: true
                hoverEnabled: true
                cursorShape: Qt.ArrowCursor
                acceptedButtons: Qt.AllButtons
                pressAndHoldInterval: 450
                property bool _menuOpened: false
                property bool _longPressed: false
                onWheel: wheel => { wheel.accepted = true }
                onPressed: mouse => {
                    area._menuOpened = false
                    area._longPressed = false
                    if (dot.index === 2 && dot.dotEnabled
                            && mouse.button === Qt.RightButton) {
                        area._menuOpened = true
                        root.openZoomMenu()
                    }
                }
                onPressAndHold: mouse => {
                    area._longPressed = true
                    if (dot.index === 2 && dot.dotEnabled
                            && mouse.button === Qt.LeftButton) {
                        area._menuOpened = true
                        root.openZoomMenu()
                    }
                }
                onClicked: mouse => {
                    if (area._menuOpened || area._longPressed) {
                        area._menuOpened = false
                        area._longPressed = false
                        return
                    }
                    if (!dot.dotEnabled) return
                    if (mouse.button !== Qt.LeftButton) return
                    const _modified = mouse.modifiers
                        & (Qt.AltModifier | Qt.ControlModifier
                           | Qt.MetaModifier | Qt.ShiftModifier)
                    if (_modified) {
                        if (dot.index === 2
                                && (mouse.modifiers & Qt.AltModifier)
                                && !(mouse.modifiers
                                     & (Qt.ControlModifier
                                        | Qt.MetaModifier
                                        | Qt.ShiftModifier)))
                            root.openZoomMenu()
                        return
                    }
                    root.activate(dot.index)
                } }
            Accessible.role: Accessible.Button
            Accessible.focusable: dot._tabbable
            Accessible.name: dot._name
            Accessible.description: dot.index === 0
                    && root.documentModified
                        ? qsTr("Unsaved changes")
                : !dot.dotEnabled ? qsTr("Unavailable for this window")
                : dot.index === 2 && root.isFullScreen
                        ? qsTr("Currently full screen")
                : dot.index === 2 && root.isMaximised
                        ? qsTr("Currently maximised")
                : !root.windowActive ? qsTr("Inactive window") : ""
            Accessible.onPressAction: if (dot._tabbable)
                root.activate(dot.index)
        }
    }
}
