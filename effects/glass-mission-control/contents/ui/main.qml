// Vision OS Mission Control -- declarative KWin effect (KWin 6.x).
//
// Replaces the stock KWin Overview, which Pratik photographed
// Dec 23 2026 as an ugly white wash, a black void and tiny desktop
// thumbnails. Root cause: stock Overview paints Plasma's theme
// background colour at 0.75 opacity over Plasma's containment
// wallpaper (DesktopBackground). Vision OS runs no Plasma
// containment and ships no Plasma colour scheme, so the backdrop
// resolved to near-white and the window heap sat on black.
//
// This effect is macOS Mission Control in Vision OS material:
//   * the user's own Vision wallpaper, heavily blurred and dimmed
//     (never white, never a black void), read from the
//     WallpaperPath effect config the shell syncs before invoking;
//   * a Spaces strip across the top: live desktop previews with
//     their windows in place, the current Space ringed, and a
//     "+" tile that creates a new Space;
//   * the selected Space's windows as large live thumbnails,
//     arranged in a centred grid with captions;
//   * drag a window thumbnail onto a Space (or the "+") to move
//     it there; click a Space to switch to it (click again to
//     land), click a window to focus it; Esc or a backdrop click
//     exits; four-finger swipe up / Meta+W toggles;
//   * a snap-layout picker row along the bottom (Windows-style
//     zones, mac look): click a zone to tile the target window,
//     or drag a thumbnail onto a zone.
//
// KWin 6 declarative-effect API (org.kde.kwin): SceneEffect with a
// per-screen delegate, SceneView.screen, Workspace (windows,
// desktops, currentDesktop, activeWindow, createDesktop,
// removeDesktop, clientArea), WindowThumbnail.client,
// ShortcutHandler, SwipeGestureHandler. Every Workspace/Window
// call that is not load-bearing is feature-guarded so one missing
// property on a KWin point release degrades a nicety, never the
// whole dashboard. No Plasma/Kirigami imports: Vision OS does not
// ship a Plasma theme, and depending on one is what broke the
// stock effect here.
import QtQuick
import QtQuick.Effects
import org.kde.kwin

SceneEffect {
    id: effect

    // 0 = hidden, 1 = fully presented. Delegates bind opacity /
    // scale / strip offset to this so entry and exit both animate;
    // `visible` itself flips instantly, so hide() animates first
    // and only then drops visibility (see hideTimer).
    property real present: 0
    property int animMs: 240
    // Space whose windows the grid shows. Null until first show,
    // then follows Workspace.currentDesktop unless the user picks
    // another Space in the strip.
    property var selectedDesktop: null
    // Window the snap row acts on: last hovered/dragged thumbnail,
    // falling back to the active window.
    property var snapTarget: null
    property int keyboardIndex: -1
    // Bumped to force delegate models to re-read Workspace state
    // (windows/desktops are plain arrays, not QML models).
    property int revision: 0

    readonly property string wallpaperUrl: {
        var p = "";
        try { p = String(effect.configuration.WallpaperPath || ""); }
        catch (e) { p = ""; }
        if (p === "")
            p = "/usr/share/backgrounds/glassos/glass-first-light-dark.jpg";
        return p.indexOf("://") >= 0 ? p : "file://" + p;
    }

    function desktops() {
        try { return Workspace.desktops || []; } catch (e) { return []; }
    }
    function currentDesktop() {
        try { return Workspace.currentDesktop || null; }
        catch (e) { return null; }
    }
    function sameDesktop(a, b) {
        if (!a || !b) return false;
        if (a === b) return true;
        try { return a.id !== undefined && a.id === b.id; }
        catch (e) { return false; }
    }
    function desktopIndex(d) {
        var ds = effect.desktops();
        for (var i = 0; i < ds.length; ++i)
            if (effect.sameDesktop(ds[i], d)) return i;
        return -1;
    }
    // A window belongs to a Space when its desktops list names it,
    // or is empty (on all Spaces).
    function windowOnDesktop(w, d) {
        if (!w || !d) return false;
        var list = [];
        try { list = w.desktops || []; } catch (e) { list = []; }
        if (list.length === 0) return true;
        for (var i = 0; i < list.length; ++i)
            if (effect.sameDesktop(list[i], d)) return true;
        return false;
    }
    // Real app windows only: no Dock/menu-bar layer surfaces, no
    // desktop, notifications, splash or utility palettes, and
    // never the shell itself.
    function isAppWindow(w) {
        if (!w) return false;
        try {
            if (w.dock || w.desktopWindow || w.notification
                    || w.criticalNotification || w.splash)
                return false;
            var cls = String(w.resourceClass || "").toLowerCase();
            if (cls === "glass-shell" || cls === "org.glassos.shell")
                return false;
            return !!(w.normalWindow || w.dialog);
        } catch (e) { return false; }
    }
    function windowsFor(d, screenName) {
        var out = [];
        var all = [];
        try { all = Workspace.windows || []; } catch (e) { all = []; }
        for (var i = 0; i < all.length; ++i) {
            var w = all[i];
            if (!effect.isAppWindow(w)) continue;
            if (!effect.windowOnDesktop(w, d)) continue;
            if (screenName && w.output && w.output.name
                    && w.output.name !== screenName)
                continue;
            out.push(w);
        }
        return out;
    }
    function refresh() { effect.revision++; }

    function show() {
        effect.selectedDesktop = effect.currentDesktop();
        effect.snapTarget = null;
        effect.keyboardIndex = -1;
        try {
            var ms = Number(effect.configuration.AnimationDuration);
            if (ms >= 0 && ms <= 1000) effect.animMs = ms;
        } catch (e) {}
        effect.refresh();
        hideTimer.stop();
        effect.visible = true;
        effect.present = 1;
    }
    function hide() {
        effect.present = 0;
        hideTimer.restart();
    }
    function toggle() {
        if (effect.visible && effect.present > 0) effect.hide();
        else effect.show();
    }
    Timer {
        id: hideTimer
        interval: effect.animMs + 30
        onTriggered: effect.visible = false
    }
    Behavior on present {
        NumberAnimation {
            duration: effect.animMs
            easing.type: Easing.OutCubic
        }
    }

    function switchToDesktop(d) {
        if (!d) return;
        try { Workspace.currentDesktop = d; } catch (e) {}
        effect.selectedDesktop = d;
        effect.keyboardIndex = -1;
        effect.refresh();
    }
    function createDesktop() {
        var ds = effect.desktops();
        if (ds.length >= 16) return null;
        try {
            Workspace.createDesktop(ds.length,
                                    "Desktop " + (ds.length + 1));
        } catch (e) { return null; }
        var after = effect.desktops();
        effect.refresh();
        return after.length > ds.length ? after[after.length - 1] : null;
    }
    function removeDesktop(d) {
        if (effect.desktops().length <= 1) return;
        try { Workspace.removeDesktop(d); } catch (e) { return; }
        if (effect.sameDesktop(effect.selectedDesktop, d))
            effect.selectedDesktop = effect.currentDesktop();
        effect.refresh();
    }
    function moveWindowToDesktop(w, d) {
        if (!w || !d) return;
        try { w.desktops = [d]; } catch (e) { return; }
        effect.refresh();
    }
    function activateWindow(w) {
        if (!w) return;
        var ds = [];
        try { ds = w.desktops || []; } catch (e) { ds = []; }
        if (ds.length > 0
                && !effect.sameDesktop(ds[0], effect.currentDesktop()))
            effect.switchToDesktop(ds[0]);
        try { w.minimized = false; } catch (e) {}
        try { Workspace.activeWindow = w; } catch (e) {}
        effect.hide();
    }
    // Snap zones as fractions of the work area:
    // [x, y, w, h] -- halves, quarters, thirds, centre, full.
    readonly property var snapZones: [
        { label: "Left half",    rect: [0,    0,   0.5,  1] },
        { label: "Right half",   rect: [0.5,  0,   0.5,  1] },
        { label: "Top half",     rect: [0,    0,   1,    0.5] },
        { label: "Bottom half",  rect: [0,    0.5, 1,    0.5] },
        { label: "Top-left",     rect: [0,    0,   0.5,  0.5] },
        { label: "Top-right",    rect: [0.5,  0,   0.5,  0.5] },
        { label: "Bottom-left",  rect: [0,    0.5, 0.5,  0.5] },
        { label: "Bottom-right", rect: [0.5,  0.5, 0.5,  0.5] },
        { label: "Left third",   rect: [0,    0,   1/3,  1] },
        { label: "Centre third", rect: [1/3,  0,   1/3,  1] },
        { label: "Right third",  rect: [2/3,  0,   1/3,  1] },
        { label: "Left two-thirds",  rect: [0,   0, 2/3, 1] },
        { label: "Right two-thirds", rect: [1/3, 0, 2/3, 1] },
        { label: "Centre",       rect: [0.15, 0.1, 0.7,  0.8] },
        { label: "Fill",         rect: [0,    0,   1,    1] }
    ]
    function applySnap(w, zone, screen) {
        if (!w || !zone) return;
        var area = null;
        try {
            area = Workspace.clientArea(Workspace.MaximizeArea,
                                        w.output || screen,
                                        effect.selectedDesktop
                                            || effect.currentDesktop());
        } catch (e) { area = null; }
        if (!area || area.width <= 0) {
            // Fallback: screen minus menu bar / Dock allowance.
            var g = screen && screen.geometry
                ? screen.geometry : Qt.rect(0, 0, 1920, 1080);
            area = Qt.rect(g.x, g.y + 28, g.width, g.height - 28 - 84);
        }
        var gap = 8;
        var r = zone.rect;
        var target = Qt.rect(
            Math.round(area.x + r[0] * area.width) + gap,
            Math.round(area.y + r[1] * area.height) + gap,
            Math.round(r[2] * area.width) - gap * 2,
            Math.round(r[3] * area.height) - gap * 2);
        try { w.fullScreen = false; } catch (e) {}
        try { w.minimized = false; } catch (e) {}
        try { w.frameGeometry = target; } catch (e) { return; }
        try { Workspace.activeWindow = w; } catch (e) {}
        effect.hide();
    }
    function snapWindow() {
        if (effect.snapTarget) return effect.snapTarget;
        try { return Workspace.activeWindow || null; }
        catch (e) { return null; }
    }

    ShortcutHandler {
        name: "Mission Control"
        text: "Mission Control"
        sequence: "Meta+W"
        onActivated: effect.toggle()
    }
    // macOS Control-Up, same toggle. The shell invokes the
    // "Mission Control" shortcut above by name (kglobalaccel),
    // falling back to Effects.toggleEffect.
    ShortcutHandler {
        name: "Mission Control (Control-Up)"
        text: "Mission Control"
        sequence: "Ctrl+Up"
        onActivated: effect.toggle()
    }
    // External activation (Effects.toggleEffect / loadEffect via
    // D-Bus) flips `visible` without going through show(): adopt
    // it so the dashboard still presents instead of sitting at
    // present=0. External deactivation is instant (no exit
    // animation), which is the caller's choice.
    onVisibleChanged: {
        if (effect.visible && effect.present === 0) {
            effect.selectedDesktop = effect.currentDesktop();
            effect.keyboardIndex = -1;
            effect.refresh();
            effect.present = 1;
        }
    }
    // macOS four-finger swipe up. Stock Overview is disabled in
    // kwinrc so this gesture has exactly one owner.
    SwipeGestureHandler {
        direction: SwipeGestureHandler.Direction.Up
        fingerCount: 4
        // Settings writes GestureEnabled; Off kills only the
        // gesture, never shortcut/hot corner.
        enabled: effect.configuration.GestureEnabled !== false
        onActivated: effect.toggle()
    }
    Connections {
        target: Workspace
        function onWindowAdded() { if (effect.visible) effect.refresh(); }
        function onWindowRemoved() { if (effect.visible) effect.refresh(); }
        function onCurrentDesktopChanged() {
            if (effect.visible) effect.refresh();
        }
    }

    delegate: FocusScope {
        id: screen
        readonly property var targetScreen: SceneView.screen
        readonly property string screenName:
            targetScreen && targetScreen.name ? targetScreen.name : ""
        readonly property rect geo: targetScreen && targetScreen.geometry
            ? targetScreen.geometry : Qt.rect(0, 0, 1920, 1080)
        width: geo.width
        height: geo.height
        focus: true
        opacity: effect.present

        readonly property var desktopList: {
            effect.revision; return effect.desktops();
        }
        readonly property var gridWindows: {
            effect.revision;
            return effect.windowsFor(
                effect.selectedDesktop || effect.currentDesktop(),
                screen.screenName);
        }
        // Spaces strip metrics: previews keep the screen aspect,
        // sized like macOS (small, centred, labels under).
        readonly property real tileH: Math.max(64, Math.min(104, height * 0.11))
        readonly property real tileW: tileH * geo.width / Math.max(1, geo.height)
        readonly property real stripH: tileH + 46

        Keys.onEscapePressed: effect.hide()
        Keys.onLeftPressed: {
            var n = screen.gridWindows.length;
            if (n > 0)
                effect.keyboardIndex =
                    (effect.keyboardIndex - 1 + n) % n;
        }
        Keys.onRightPressed: {
            var n = screen.gridWindows.length;
            if (n > 0)
                effect.keyboardIndex = (effect.keyboardIndex + 1) % n;
        }
        Keys.onReturnPressed: {
            if (effect.keyboardIndex >= 0
                    && effect.keyboardIndex < screen.gridWindows.length)
                effect.activateWindow(
                    screen.gridWindows[effect.keyboardIndex]);
        }
        Keys.onPressed: event => {
            // 1..9 jump straight to that Space.
            if (event.key >= Qt.Key_1 && event.key <= Qt.Key_9) {
                var idx = event.key - Qt.Key_1;
                if (idx < screen.desktopList.length) {
                    effect.switchToDesktop(screen.desktopList[idx]);
                    event.accepted = true;
                }
            }
        }
        Connections {
            target: effect
            function onVisibleChanged() {
                if (effect.visible) screen.forceActiveFocus();
            }
        }

        // ---- Backdrop: blurred Vision wallpaper, never white ----
        Rectangle {
            anchors.fill: parent
            // Deep tinted floor under the picture (and the whole
            // backdrop if the picture cannot load): a dark blue-
            // grey, deliberately neither white nor pure black.
            gradient: Gradient {
                GradientStop { position: 0; color: "#232b3d" }
                GradientStop { position: 1; color: "#12151f" }
            }
        }
        Image {
            id: wall
            anchors.fill: parent
            source: effect.wallpaperUrl
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
            visible: status === Image.Ready
        }
        MultiEffect {
            anchors.fill: parent
            source: wall
            visible: wall.visible
            // Slight overscan hides the blur's transparent edge.
            scale: 1.08
            blurEnabled: true
            blur: 1.0
            blurMax: 56
            saturation: -0.12
            brightness: -0.10
        }
        Rectangle {
            anchors.fill: parent
            color: Qt.rgba(0.04, 0.05, 0.09, 0.34)
            TapHandler { onTapped: effect.hide() }
        }

        // ---- Spaces strip ----
        Item {
            id: strip
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: screen.stripH
            // Slides down into place, mac-style.
            transform: Translate {
                y: (1 - effect.present) * -screen.stripH * 0.6
            }
            Rectangle {
                anchors.fill: parent
                color: Qt.rgba(0, 0, 0, 0.22)
            }
            Row {
                id: stripRow
                anchors.centerIn: parent
                spacing: 18
                Repeater {
                    model: screen.desktopList
                    delegate: Item {
                        id: spaceTile
                        required property var modelData
                        required property int index
                        readonly property bool isCurrent:
                            effect.sameDesktop(modelData,
                                               effect.currentDesktop())
                        readonly property bool isSelected:
                            effect.sameDesktop(modelData,
                                               effect.selectedDesktop)
                        width: screen.tileW
                        height: screen.tileH + 24

                        Item {
                            id: preview
                            width: screen.tileW
                            height: screen.tileH
                            clip: true
                            Image {
                                anchors.fill: parent
                                source: effect.wallpaperUrl
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                cache: true
                            }
                            Rectangle {
                                anchors.fill: parent
                                color: Qt.rgba(0.05, 0.06, 0.10, 0.18)
                            }
                            // Live windows in place, scaled down.
                            Repeater {
                                model: {
                                    effect.revision;
                                    return effect.windowsFor(
                                        spaceTile.modelData,
                                        screen.screenName);
                                }
                                delegate: WindowThumbnail {
                                    required property var modelData
                                    client: modelData
                                    readonly property real sx:
                                        screen.tileW / Math.max(1, screen.geo.width)
                                    readonly property real sy:
                                        screen.tileH / Math.max(1, screen.geo.height)
                                    x: (modelData.x - screen.geo.x) * sx
                                    y: (modelData.y - screen.geo.y) * sy
                                    width: Math.max(6, modelData.width * sx)
                                    height: Math.max(5, modelData.height * sy)
                                    visible: !modelData.minimized
                                }
                            }
                            Rectangle {
                                anchors.fill: parent
                                radius: 8
                                color: "transparent"
                                border.width: spaceTile.isSelected ? 3 : 1
                                border.color: spaceTile.isSelected
                                    ? "#ffffff"
                                    : Qt.rgba(1, 1, 1, 0.45)
                            }
                            MouseArea {
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: {
                                    if (spaceTile.isCurrent
                                            && spaceTile.isSelected)
                                        effect.hide(); // land here
                                    else
                                        effect.switchToDesktop(
                                            spaceTile.modelData);
                                }
                            }
                            DropArea {
                                anchors.fill: parent
                                keys: ["glass-mission-window"]
                                onDropped: drop => {
                                    if (drop.source && drop.source.win)
                                        effect.moveWindowToDesktop(
                                            drop.source.win,
                                            spaceTile.modelData);
                                    drop.accepted = true;
                                }
                            }
                            // Remove Space (hover, more than one).
                            Rectangle {
                                visible: spaceHover.hovered
                                    && screen.desktopList.length > 1
                                anchors.top: parent.top
                                anchors.left: parent.left
                                anchors.margins: 4
                                width: 20; height: 20; radius: 10
                                color: Qt.rgba(0, 0, 0, 0.55)
                                Text {
                                    font.family: "Inter"
                                    anchors.centerIn: parent
                                    text: "×"
                                    color: "white"
                                    font.family: "Inter"
                                    font.pixelSize: 14
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: effect.removeDesktop(
                                        spaceTile.modelData)
                                }
                            }
                            HoverHandler { id: spaceHover }
                        }
                        Text {
                            font.family: "Inter"
                            anchors.top: preview.bottom
                            anchors.topMargin: 5
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: spaceTile.modelData.name
                                || ("Desktop " + (spaceTile.index + 1))
                            color: "white"
                            font.family: "Inter"
                            font.pixelSize: 12
                            font.weight: spaceTile.isCurrent
                                ? Font.DemiBold : Font.Normal
                            style: Text.Outline
                            styleColor: Qt.rgba(0, 0, 0, 0.45)
                        }
                    }
                }
                // "+" new Space. Also a drop target: dragging a
                // window here creates a Space and moves it there,
                // like macOS.
                Item {
                    width: screen.tileW
                    height: screen.tileH + 24
                    Rectangle {
                        id: plusTile
                        width: screen.tileW
                        height: screen.tileH
                        radius: 8
                        color: plusHover.hovered || plusDrop.containsDrag
                            ? Qt.rgba(1, 1, 1, 0.28)
                            : Qt.rgba(1, 1, 1, 0.14)
                        border.width: 1
                        border.color: Qt.rgba(1, 1, 1, 0.5)
                        Text {
                            font.family: "Inter"
                            anchors.centerIn: parent
                            text: "+"
                            color: "white"
                            font.family: "Inter"
                            font.pixelSize: 34
                            font.weight: Font.Light
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                var d = effect.createDesktop();
                                if (d) effect.switchToDesktop(d);
                            }
                        }
                        DropArea {
                            id: plusDrop
                            anchors.fill: parent
                            keys: ["glass-mission-window"]
                            onDropped: drop => {
                                var d = effect.createDesktop();
                                if (d && drop.source && drop.source.win)
                                    effect.moveWindowToDesktop(
                                        drop.source.win, d);
                                drop.accepted = true;
                            }
                        }
                        HoverHandler { id: plusHover }
                    }
                    Text {
                        font.family: "Inter"
                        anchors.top: plusTile.bottom
                        anchors.topMargin: 5
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: "New Space"
                        color: Qt.rgba(1, 1, 1, 0.85)
                        font.family: "Inter"
                        font.pixelSize: 12
                        style: Text.Outline
                        styleColor: Qt.rgba(0, 0, 0, 0.45)
                    }
                }
            }
        }

        // ---- Window grid ----
        Item {
            id: gridArea
            anchors.top: strip.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: snapRow.top
            anchors.margins: 36
            scale: 0.97 + 0.03 * effect.present
            transformOrigin: Item.Center

            readonly property int count: screen.gridWindows.length
            readonly property int cols: count <= 1 ? 1
                : Math.ceil(Math.sqrt(count * width / Math.max(1, height)))
            readonly property int rows:
                Math.max(1, Math.ceil(count / Math.max(1, cols)))
            readonly property real cellW: width / Math.max(1, cols)
            readonly property real cellH: height / Math.max(1, rows)

            Text {
                font.family: "Inter"
                anchors.centerIn: parent
                visible: gridArea.count === 0
                text: "No windows on this Space"
                color: Qt.rgba(1, 1, 1, 0.9)
                font.family: "Inter"
                font.pixelSize: 20
                style: Text.Outline
                styleColor: Qt.rgba(0, 0, 0, 0.45)
            }

            Repeater {
                model: screen.gridWindows
                delegate: Item {
                    id: thumb
                    required property var modelData
                    required property int index
                    readonly property var win: modelData
                    readonly property real aspect:
                        Math.max(0.3, Math.min(3.2,
                            (win.width || 800) / Math.max(1, win.height || 600)))
                    // Fit the cell, keeping the window's aspect,
                    // leaving room for the caption underneath.
                    readonly property real maxW: gridArea.cellW - 40
                    readonly property real maxH: gridArea.cellH - 64
                    width: Math.min(maxW, maxH * aspect)
                    height: width / aspect
                    x: (index % gridArea.cols) * gridArea.cellW
                        + (gridArea.cellW - width) / 2
                    y: Math.floor(index / gridArea.cols) * gridArea.cellH
                        + (gridArea.cellH - height - 30) / 2
                    z: dragArea.drag.active ? 10 : 1
                    scale: dragArea.drag.active ? 1.04
                        : (thumbHover.hovered ? 1.02 : 1)
                    Behavior on scale {
                        NumberAnimation { duration: 140
                                          easing.type: Easing.OutCubic }
                    }
                    Behavior on x {
                        enabled: !dragArea.drag.active
                        NumberAnimation { duration: effect.animMs
                                          easing.type: Easing.OutCubic }
                    }
                    Behavior on y {
                        enabled: !dragArea.drag.active
                        NumberAnimation { duration: effect.animMs
                                          easing.type: Easing.OutCubic }
                    }

                    Drag.active: dragArea.drag.active
                    Drag.keys: ["glass-mission-window"]
                    Drag.hotSpot.x: width / 2
                    Drag.hotSpot.y: height / 2

                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: -6
                        radius: 14
                        color: Qt.rgba(0, 0, 0, 0.35)
                    }
                    Item {
                        anchors.fill: parent
                        clip: true
                        WindowThumbnail {
                            anchors.fill: parent
                            client: thumb.win
                        }
                        Rectangle {
                            anchors.fill: parent
                            radius: 10
                            color: "transparent"
                            border.width:
                                effect.keyboardIndex === thumb.index
                                    || thumbHover.hovered ? 3 : 1
                            border.color:
                                effect.keyboardIndex === thumb.index
                                    || thumbHover.hovered
                                    ? "#ffffff" : Qt.rgba(1, 1, 1, 0.35)
                        }
                    }
                    // Close on hover (middle-click too, below).
                    Rectangle {
                        visible: thumbHover.hovered
                        anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.margins: -8
                        width: 24; height: 24; radius: 12
                        color: Qt.rgba(0.25, 0.25, 0.28, 0.92)
                        border.width: 1
                        border.color: Qt.rgba(1, 1, 1, 0.6)
                        Text {
                            font.family: "Inter"
                            anchors.centerIn: parent
                            text: "×"; color: "white"
                            font.family: "Inter"
                            font.pixelSize: 16
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                try { thumb.win.closeWindow(); }
                                catch (e) {}
                                effect.refresh();
                            }
                        }
                    }
                    Text {
                        font.family: "Inter"
                        anchors.top: parent.bottom
                        anchors.topMargin: 8
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: Math.max(thumb.width, 160)
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        text: thumb.win.caption || ""
                        color: "white"
                        font.family: "Inter"
                        font.pixelSize: 13
                        style: Text.Outline
                        styleColor: Qt.rgba(0, 0, 0, 0.5)
                    }
                    MouseArea {
                        id: dragArea
                        anchors.fill: parent
                        acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                        drag.target: thumb
                        drag.threshold: 10
                        property bool dragged: false
                        onPressed: {
                            dragArea.dragged = false;
                            effect.snapTarget = thumb.win;
                            effect.keyboardIndex = thumb.index;
                        }
                        onPositionChanged: if (dragArea.drag.active)
                            dragArea.dragged = true
                        onClicked: mouse => {
                            if (mouse.button === Qt.MiddleButton) {
                                try { thumb.win.closeWindow(); }
                                catch (e) {}
                                effect.refresh();
                            } else if (!dragArea.dragged) {
                                effect.activateWindow(thumb.win);
                            }
                        }
                        onReleased: {
                            // DropAreas on the Spaces strip / snap
                            // row handle the drop; a release over
                            // empty backdrop just springs back via
                            // the x/y Behaviors.
                            if (thumb.Drag.target)
                                thumb.Drag.drop();
                        }
                    }
                    HoverHandler {
                        id: thumbHover
                        onHoveredChanged: if (hovered)
                            effect.snapTarget = thumb.win
                    }
                }
            }
        }

        // ---- Snap-layout picker ----
        Item {
            id: snapRow
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            height: 92
            transform: Translate {
                y: (1 - effect.present) * 40
            }
            Rectangle {
                anchors.centerIn: parent
                width: snapFlow.width + 36
                height: 76
                radius: 20
                color: Qt.rgba(0.08, 0.09, 0.13, 0.55)
                border.width: 1
                border.color: Qt.rgba(1, 1, 1, 0.28)
            }
            Row {
                id: snapFlow
                anchors.centerIn: parent
                spacing: 8
                Repeater {
                    model: effect.snapZones
                    delegate: Item {
                        id: zone
                        required property var modelData
                        width: 52; height: 56
                        Rectangle {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: 48; height: 34
                            radius: 6
                            color: Qt.rgba(1, 1, 1, 0.12)
                            border.width: 1
                            border.color: zoneHover.hovered
                                || zoneDrop.containsDrag
                                ? "#ffffff" : Qt.rgba(1, 1, 1, 0.45)
                            Rectangle {
                                x: 3 + zone.modelData.rect[0] * 42
                                y: 3 + zone.modelData.rect[1] * 28
                                width: Math.max(5, zone.modelData.rect[2] * 42 - 2)
                                height: Math.max(5, zone.modelData.rect[3] * 28 - 2)
                                radius: 3
                                color: zoneHover.hovered
                                    || zoneDrop.containsDrag
                                    ? Qt.rgba(1, 1, 1, 0.95)
                                    : Qt.rgba(1, 1, 1, 0.75)
                            }
                        }
                        Text {
                            font.family: "Inter"
                            anchors.bottom: parent.bottom
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: 64
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: zone.modelData.label
                            color: Qt.rgba(1, 1, 1, 0.9)
                            font.family: "Inter"
                            font.pixelSize: 9
                            style: Text.Outline
                            styleColor: Qt.rgba(0, 0, 0, 0.45)
                        }
                        MouseArea {
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: effect.applySnap(
                                effect.snapWindow(), zone.modelData,
                                screen.targetScreen)
                        }
                        DropArea {
                            id: zoneDrop
                            anchors.fill: parent
                            keys: ["glass-mission-window"]
                            onDropped: drop => {
                                if (drop.source && drop.source.win)
                                    effect.applySnap(drop.source.win,
                                                     zone.modelData,
                                                     screen.targetScreen);
                                drop.accepted = true;
                            }
                        }
                        HoverHandler { id: zoneHover }
                    }
                }
            }
        }
    }
}
