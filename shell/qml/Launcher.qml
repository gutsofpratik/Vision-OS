// NO pragma ComponentBehavior: Bound here (hover segfault class,
// GlassSegmented Dec 20; Search click crashed whole shell in VMware).
import QtQuick
import QtQuick.Window
import GlassShell
import GlassUI as GlassUI
// Prototype launcher: clear glass panel, search capsule centred at top,
// quiet icon grid with real resolved icons. Type to filter, arrows move,
// Enter launches, Escape closes.
Window {
    id: win
    objectName: "launcher"; property bool open: ShellState.launcherOpen
    // Persistent surface (Dec 23 panel fix): configured by
    // main.cpp at startup like Dock/MenuBar, maps on open.
    // Loader-created panel windows never presented in VM
    // (gen648/659: state toggled, highlight persisted,
    // no surface) -- no Loader, no entered gate.
    visible: open; color: "transparent"
    flags: Qt.FramelessWindowHint; width: 896
    // Panel height fits the app count (batch18 vs f-0208): the
    // fixed 648 left the bottom ~30-40% bare glass under the
    // shipped 20 (3 rows). Rows from the full entry count (not
    // the filter/category, so typing never resizes the panel),
    // capped at the old 648 where the grid scrolls like video.
    // 524 = margins 72 + header/chips/spacing 94 + 3*104 grid
    // + 34 bottom pad (the grid item's own slack) + 12 shadow
    // slack (batch94: GlassPanel shadow reaches 14px below the
    // panel but the window margin was 8, so the falloff was
    // cut hard at the surface edge; window grows 6+6 and the
    // panel top/bottom margins go 8->14, panel size and centre
    // unchanged -- centred surface, placement identical).
    readonly property int appRows: appEntries.length > 0
        ? Math.ceil(appEntries.length / 7) : 3
    height: Math.min(660, 212 + appRows * 104)
    property var appEntries: []
    property string status: ""
    // Batch45: the panel is the weakest veil in the shell
    // (launcherGlass = Theme.glass, dark 0.30 Clear) and its
    // category chips + 13px app labels sat white with no
    // halo over the mustard/green bands, washed in Dark
    // (same class as NC batch38/41, Widgets batch42, CC
    // batch43, Accessibility batch44; same study wallpaper
    // proof; Search/menu/Dock-context glassStrong legible,
    // not duplicated). CC recipe: Dark muted ink white
    // 0.88 (Increase Contrast / Light keep Theme.muted) +
    // Text.Outline black 0.65 halo on chip/label/empty/
    // status lines + DemiBold muted lines in Dark only.
    // Light keeps dark ink + Raised white halo + regular.
    // No scrim/slab, Clear/Tinted and veil untouched.
    // Batch66: header row was the remaining unhaloed text
    // on this veil -- store glyph, bare-field placeholder
    // (muted, washed grey Dark beside haloed chips) and
    // the circled ellipsis dots (faint on green) now take
    // the same panelHalo; sort menu is near-opaque and
    // fallback letters large/bold, both untouched.
    // Batch67: category token judged rendered (QA fixture
    // below, short + longest chip name, same wallpaper):
    // bold token text on the selection wash is legible in
    // both modes, untouched; its 11px muted x was the
    // faintest header glyph (pale at the wash edge over
    // mustard on the long token) -- panelMuted ink +
    // panelHalo, same recipe.
    readonly property color panelMuted: Theme.increaseContrast
        || Theme.light ? Theme.muted : Qt.rgba(1, 1, 1, 0.88)
    readonly property int panelTextStyle: Theme.light
        ? Text.Raised : Text.Outline
    readonly property color panelHalo: Theme.light
        ? Theme.menuTextHalo : Qt.rgba(0, 0, 0, 0.65)
    readonly property int panelMutedWeight: Theme.light
        ? Font.Normal : Font.DemiBold
    // Entry cascade plays on open only; filtering/scrolling after
    // that must not replay it (delegates are recreated per keystroke).
    property bool primed: true
    Timer { id: primeTimer; interval: 500
            onTriggered: win.primed = true }
    // Entries load on open (prepare()); no idle prewarm
    // (panel rebuild Dec 22).
    // Filter cache: the model binding re-evaluates per
    // keystroke and a fresh array recreates every GridView
    // delegate even when the result set is unchanged. Same
    // query + same entries = same array identity; a query
    // that extends the previous one filters only its subset.
    // The cache lives in a plain JS object, NOT notified
    // properties: filtered() runs inside the grid model
    // binding, and writing filterEntries/filterQuery/filterOut
    // there wrote properties the binding itself read --
    // "Binding loop detected for property model" twice per
    // shell start (MenuBar titles lesson). JS-object fields
    // emit no notify and are not binding-tracked, so the
    // binding re-runs only on appEntries/field/category.
    property var filterCache: ({ entries: null,
                                 query: "\u0000", out: [] })
    function filtered(t) {
        var q = t.trim().toLowerCase()
        var cache = win.filterCache
        if (cache.entries === win.appEntries
                && q === cache.query)
            return cache.out
        var source = win.appEntries
        if (cache.entries === win.appEntries
                && cache.query.length > 0
                && q.length > cache.query.length
                && q.indexOf(cache.query) === 0)
            source = cache.out
        var out = []
        if (q === "") {
            out = win.appEntries
        } else {
            for (var i = 0; i < source.length; ++i) {
                var a = source[i]
                if ((a.searchText || (a.name + " "
                        + a.keywords + " " + a.comment + " "
                        + a.categories).toLowerCase())
                        .indexOf(q) >= 0)
                    out.push(a)
            }
        }
        cache.entries = win.appEntries
        cache.query = q
        cache.out = out
        return out
    }
    readonly property string queryTrim: field.text.trim()
    // Category chips + token (video 03:27): all-view shows the
    // chip row; picking one filters the grid and the header
    // field carries the category as a token.
    property string category: ""
    // Batch108: picking a category slammed three things in
    // one frame -- chip row vanished (visible: category),
    // token popped in, field width snapped narrower and
    // the grid jumped up 36px (reverse on token clear).
    // chipsShown is the single morph driver (1 = all-view
    // chips, 0 = category token): chip row height/opacity,
    // token width/opacity, field x/width and grid y/height
    // all ride it, settled states identical to before.
    // tokenLabel retains the picked name through the clear
    // fade (category itself empties at once for filtering).
    property string tokenLabel: ""
    property real chipsShown: win.category === "" ? 1 : 0
    Behavior on chipsShown { NumberAnimation {
        duration: Theme.springMs; easing.type: Easing.OutQuint } }
    readonly property var categoryNames: ["Utilities",
        "Productivity & Finance", "Entertainment", "Creativity",
        "Social", "Other"]
    // Token-exact bucketing (Dec 23 chip rework): the old
    // substring regexes misfired ("audiovideo" contains
    // "video", Music landed in Creativity) and left
    // Entertainment + Other empty on the shipped set --
    // chips that filter to a blank grid. Precedence is
    // specific-before-generic so secondary categories win
    // over the Utility/System catch-alls (FontBook
    // Utility;Graphics is Creativity, Text Editor
    // Utility;TextEditor is Productivity, Mail is Social,
    // Maps/Weather Network;Utility stay Utilities).
    function bucketOf(a) {
        var raw = (a.categoryList && a.categoryList.length)
            ? a.categoryList.join(";")
            : (a.categories || "")
        var toks = raw.toLowerCase().split(/[;\s]+/)
        function has(list) {
            for (var i = 0; i < list.length; ++i)
                if (toks.indexOf(list[i]) >= 0) return true
            return false
        }
        if (has(["graphics", "photography", "drawing",
                 "recorder", "video", "imageediting",
                 "audiovideoediting"]))
            return "Creativity"
        if (has(["game", "entertainment", "music", "audio",
                 "podcast", "player", "tv", "multimedia",
                 "audiovideo"]))
            return "Entertainment"
        if (has(["chat", "instantmessaging", "webbrowser",
                 "email", "social", "videoconference",
                 "ircclient"]))
            return "Social"
        if (has(["office", "productivity", "finance",
                 "spreadsheet", "presentation", "calendar",
                 "wordprocessor", "texteditor", "development",
                 "ide", "contact", "contacts", "database",
                 "projectmanagement", "pda"]))
            return "Productivity & Finance"
        if (has(["utility", "system", "settings",
                 "accessibility", "security", "filemanager",
                 "terminalemulator", "packagemanager",
                 "monitor", "archiving", "calculator",
                 "network", "education", "documentation",
                 "dictionary", "clock", "viewer"]))
            return "Utilities"
        return "Other"
    }
    // Chip widths follow the label (f-0208: content-width
    // pills filling the row, "Productivity & Finance" widest,
    // "Other" narrowest), not six equal divisions that left
    // short labels swimming and squeezed the long one.
    // Weight = label length + fixed padding share; the row
    // always sums to the panel inner width, no elide.
    // Honest per-chip count for assistive tech (visible
    // chips stay text-only like f-0208; no invented badges).
    function categoryCount(label) {
        var n = 0, entries = win.appEntries
        for (var i = 0; i < entries.length; ++i)
            if (win.bucketOf(entries[i]) === label) ++n
        return n
    }
    function chipWidth(label, rowWidth) {
        var total = 0
        for (var i = 0; i < win.categoryNames.length; ++i)
            total += win.categoryNames[i].length + 9
        return Math.floor((rowWidth - 6 * 5)
                          * (label.length + 9) / total)
    }
    // Sort order behind the header "…" (video f-0208 circled
    // ellipsis, top-right): by name, or grouped by the same
    // category buckets the chips filter on. Persisted.
    property string sortMode:
        ShellPrefs.getString("launcher/sort", "name") === "category"
        ? "category" : "name"
    property bool sortMenuOpen: false
    function setSortMode(mode) {
        win.sortMode = mode
        win.sortMenuOpen = false
        ShellPrefs.setString("launcher/sort", mode)
        grid.currentIndex = -1
        field.forceActiveFocus()
    }
    // Identity cache for the grid model (delay round 2):
    // visibleEntries() sliced+sorted a fresh array on every
    // binding re-eval, and prepare() reassigns appEntries (a
    // fresh JS array from Apps.entries()) on every open, so
    // the GridView recreated every cell delegate on EVERY
    // open, not just the first. Same content + query +
    // category + sort now returns the identical array, so
    // warm cells survive opens. The content hash
    // (execs) plus the apps-sort pref keep install/uninstall
    // and sort changes honest; cache fields live in a plain
    // JS object (filterCache lesson: no binding loops).
    property var visibleCache: ({ key: "\u0000", out: [] })
    function visibleEntries() {
        var entries = win.appEntries
        var hash = entries.length
        for (var h = 0; h < entries.length; ++h) {
            var exec = (entries[h].exec || "") + "\u0002"
                       + (entries[h].icon || "")
            for (var c = 0; c < exec.length; ++c)
                hash = (hash * 31 + exec.charCodeAt(c)) | 0 }
        var key = [hash, field.text, win.category, win.sortMode,
                   ShellPrefs.sharedGet(
                       "customize/apps-sort-by", "Name")].join("\u0001")
        if (key === win.visibleCache.key)
            return win.visibleCache.out
        var out = win.filtered(field.text)
        if (win.category !== "")
            out = out.filter(function(a) {
                return win.bucketOf(a) === win.category })
        // Copy before sorting: filtered() may hand back the
        // cached array / appEntries itself.
        out = out.slice()
        if (win.sortMode === "category") {
            var order = win.categoryNames
            out.sort(function(a, b) {
                var d = order.indexOf(win.bucketOf(a))
                      - order.indexOf(win.bucketOf(b))
                return d !== 0 ? d
                    : a.name.localeCompare(b.name) })
        } else {
            out.sort(function(a, b) {
                return a.name.localeCompare(b.name) })
        }
        win.visibleCache.key = key
        win.visibleCache.out = out
        return out
    }

    // QA only: sandbox has no installed Glass apps; with qa/icon-dir set,
    // screenshot the shipped 20 with MacTahoe alias icons. Inert live.
    property string qaDir: "\u0000"
    property var qaCache: null
    function qaEntries() {
        var dir = ShellPrefs.getString("qa/icon-dir", "")
        if (dir === win.qaDir) return win.qaCache
        win.qaDir = dir
        if (dir === "") { win.qaCache = null; return null }
        var apps = [["About","apps/scalable/help-about.svg","System;Utility"],
            ["Activity Monitor","apps/scalable/utilities-system-monitor.svg","System;Monitor"],
            ["Archive","apps/scalable/archive-manager.svg","Utility;Archiving"],
            ["Calculator","apps/scalable/accessories-calculator.svg","Utility;Calculator"],
            ["Calendar","apps/scalable/calendar-blue-31.svg","Office;Calendar"],
            ["Camera","apps/scalable/accessories-camera.svg","AudioVideo;Video"],
            ["Clock","apps/scalable/accessories-clock.svg","Utility"],
            ["Disks","apps/scalable/partitions.svg","System;Utility"],
            ["Files","apps/scalable/file-manager.svg","System;FileManager"],
            ["Music","apps/scalable/multimedia-audio-player.svg","AudioVideo;Audio"],
            ["Notes","apps/scalable/accessories-notes.svg","Office;TextEditor"],
            ["Photos","apps/scalable/photo.svg","Graphics;Photography"],
            ["Reminders","apps/scalable/stock_tasks.svg","Office"],
            ["Screenshot","apps/scalable/accessories-screenshot.svg","Utility"],
            ["Settings","apps/scalable/preferences-system.svg","Settings"],
            ["Store","apps/scalable/softwarecenter.svg","System;PackageManager"],
            ["Terminal","apps/scalable/utilities-terminal.svg","System;TerminalEmulator"],
            ["Text Editor","apps/scalable/text-editor.svg","Utility;TextEditor"],
            ["Translate","apps/scalable/translator.svg","Utility"],
            ["Weather","apps/scalable/weather.svg","Network;Utility"]]
        win.qaCache = apps.map(function(a, i) {
            return { name: a[0], comment: "", keywords: "",
                     categories: a[2],
                     categoryList: a[2].split(";"),
                     searchText: a[0].toLowerCase(),
                     exec: "", index: i, icon: dir + "/" + a[1] } })
        return win.qaCache
    }
    onCategoryChanged: { grid.currentIndex = -1
        if (win.category !== "") win.tokenLabel = win.category
         }
    // Drag-to-Dock pin (Pratik Dec 24): press+move lifts
    // the icon (ghost follows inside this surface; the
    // Dock renders its own insertion ghost once the
    // pointer reaches the plate -- separate layer surfaces,
    // ShellState carries the global pointer). Release on
    // the Dock pins + closes; release elsewhere snaps
    // back, never launches. This surface is unanchored
    // (layer-shell centres it), so global = centred origin
    // + window point; the implicit grab keeps delivering
    // moves with out-of-window coords over the Dock.
    property bool dragging: false
    property bool dragJustEnded: false
    property string dragExec: ""
    property string dragName: ""
    property string dragIcon: ""
    property real dragX: 0
    property real dragY: 0
    Timer { id: dragJustEndedTimer; interval: 400
            onTriggered: win.dragJustEnded = false }
    function globalPoint(windowX, windowY) {
        return { x: (Screen.width - win.width) / 2 + windowX,
                 y: (Screen.height - win.height) / 2 + windowY }
    }
    function cancelDrag() {
        if (!win.dragging) return
        win.dragging = false
        win.dragExec = ""; win.dragName = ""; win.dragIcon = ""
        ShellState.endDockDrag(false, -9999, -9999)
    }
    function launchEntry(a) {
        if (!a) return
        // QA entries carry no exec and a synthetic index: launching by
        // index would open an unrelated real app. Refuse plainly.
        if (!a.exec) { win.status = "Couldn't open " + a.name; return }
        if (Apps.launch(a.index)) ShellState.closeOverlays()
        else win.status = "Couldn't open " + a.name
    }
    function launchSelected() {
        if (grid.currentIndex >= 0 && grid.currentIndex < grid.count)
            win.launchEntry(grid.model[grid.currentIndex])
    }
    // Arrow navigation: GridView's own moveCurrentIndex* knows the
    // real column count for the current width (a hardcoded step of 7
    // was wrong at this panel width) and stops at edges instead of
    // wrapping or clamping into another column.
    function moveSelection(dx, dy) {
        if (grid.count === 0) return
        if (grid.currentIndex < 0 || grid.currentIndex >= grid.count)
            grid.currentIndex = 0
        if (dx < 0) grid.moveCurrentIndexLeft()
        else if (dx > 0) grid.moveCurrentIndexRight()
        else if (dy < 0) grid.moveCurrentIndexUp()
        else if (dy > 0) grid.moveCurrentIndexDown()
        grid.positionViewAtIndex(grid.currentIndex, GridView.Contain)
    }
    // PageUp/PageDown jump a screenful of the grid (the field
    // already emits pageNavigate for list surfaces; the grid
    // ignored it, so the keys were dead here). Step is the
    // visible rows x columns at the current panel size.
    function pageSelection(dir) {
        if (grid.count === 0) return
        var cols = Math.max(1, Math.floor(grid.width / grid.cellWidth))
        var rows = Math.max(1, Math.floor(grid.height / grid.cellHeight))
        var at = grid.currentIndex < 0 ? 0 : grid.currentIndex
        grid.currentIndex = Math.max(0, Math.min(grid.count - 1,
                                                 at + dir * cols * rows))
        grid.positionViewAtIndex(grid.currentIndex, GridView.Contain)
    }
    // Async Apps scan (Dec 20 lane A): refresh entries when
    // the scan lands while the Launcher is open.
    Connections { target: Apps
                  function onCountChanged() {
                      win.appEntries = win.qaEntries()
                          || Apps.entries() } }
    // Deferred prepare (gen664): prepare() ran synchronously
    // in onOpenChanged, before the surface mapped/first
    // frame -- Apps rescan + entry rebuild + grid delegate
    // creation blocked the plate's first paint on VM.
    // Light state now, heavy work after first frame(s).
    property bool iconsReady: false
    Timer { id: prepareTimer; interval: 34
            onTriggered: if (win.open) win.prepare() }
    function prepare() {
        win.primed = true
        // QA only (batch67): qa/launcher-category seeds the
        // category token so the proof harness can render it
        // (GLASS_QA_LAUNCHER_CATEGORY, runner stub); the pref
        // is never set live, inert like qa/cc-view. Only a
        // real chip name seeds, anything else stays all-view.
        var qaCat = ShellPrefs.getString(
            "qa/launcher-category", "")
        win.category = win.categoryNames.indexOf(qaCat) >= 0
            ? qaCat : ""
        // QA only (batch93): qa/launcher-sort seeds the sort
        // menu open so the proof harness can render it
        // (GLASS_QA_LAUNCHER_SORT, runner stub); never set
        // live, inert like qa/launcher-category.
        win.sortMenuOpen = ShellPrefs.getString(
            "qa/launcher-sort", "") === "1"
        // Stat-fingerprint gate: a full .desktop rescan + icon
        // re-resolve on every open was the Launcher's main cost;
        // installed/removed/edited apps still land immediately.
        Apps.reloadIfChanged()
        win.appEntries = win.qaEntries() || Apps.entries()
        win.iconsReady = true // icons decode after first frame
        win.status = ""
        field.clear()
        grid.currentIndex = -1 // no default plate (video)
        field.forceActiveFocus()
    }
    onOpenChanged: {
        if (win.open) {
            win.status = ""; field.clear()
            grid.currentIndex = -1
            prepareTimer.restart()
        } else {
            prepareTimer.stop(); win.iconsReady = false
            win.cancelDrag()
        }
    }
    // prepare() can run before the surface is mapped; re-assert focus
    // once visible so the first arrow/Enter is never lost.
    onVisibleChanged: if (visible && win.open) {
        win.requestActivate(); field.forceActiveFocus() }
    GlassPanel { id: panel; objectName: "launcherPanel"
        backdropSurface: "launcher"; backdropAnchor: "centre"
        swipePages: win.open
        // VM: paint opacity 1 the frame the surface maps;
        // no opacity Behavior, no scale/translate entrance
        // (software backend). Hardware keeps the fade+spring.
        opacity: Theme.softwareGlass ? 1 : (win.open ? 1 : 0)
        scale: Theme.softwareGlass || win.open ? 1 : 0.96
        transformOrigin: Item.Center
        transform: Translate { y: Theme.softwareGlass || win.open ? 0 : -14
            Behavior on y { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springPanel
                damping: Theme.springDamping; epsilon: 0.1 } } }
        Behavior on opacity { enabled: !Theme.softwareGlass
            NumberAnimation {
            duration: win.open ? Theme.panelInMs : Theme.panelOutMs
            easing.type: Easing.OutQuint } }
        Behavior on scale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springPanel
            damping: Theme.springDamping; epsilon: 0.002 } }
        anchors.fill: parent; anchors.margins: 8
        anchors.topMargin: 14; anchors.bottomMargin: 14
        // Clicking panel chrome must not strand keyboard focus:
        // arrows/Enter/Escape live in the search field.
        MouseArea { anchors.fill: parent; z: -1
                    onClicked: field.forceActiveFocus() }
        // No dark veil/scrim slab: Clear glass carries the
        // wallpaper colour (video Applications panel, f-0208);
        // legibility comes from the panel blur backdrop.
        Column { anchors.fill: parent; anchors.margins: 28; spacing: 14
            // Anchored, not a Row (batch108): a Row drops the
            // token's spacing slot the frame it hides, which
            // snapped the field/sort button by 10px mid-morph.
            Item { width: parent.width; height: 44
                // Video header glyph (f-0208): the App Store
                // "A" -- MacTahoe repo glyph (store =
                // software-store-symbolic), not a plain bold
                // text "A" (batch18) and no in-house redraw.
                Item { width: 22; height: 22
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    GlassUI.GlassIcon { anchors.centerIn: parent
                        name: "store"; width: 20; height: 20
                        color: Theme.text
                        haloColor: win.panelHalo } }
                // Category token inside the header field area.
                Rectangle { id: categoryToken
                    visible: win.chipsShown < 0.99
                    enabled: win.category !== ""
                    opacity: 1 - win.chipsShown; clip: true
                    x: 32
                    anchors.verticalCenter: parent.verticalCenter
                    width: (tokenText.implicitWidth + 34)
                           * (1 - win.chipsShown); height: 30
                    radius: 15; color: Theme.selection
                    border.color: Theme.hairline; border.width: 1
                    Accessible.role: Accessible.Button
                    Accessible.name: "Category " + win.tokenLabel
                        + ". Press to clear."
                    Accessible.onPressAction: win.category = ""
                    // Left-anchored (17 = settled centre pad):
                    // label stays put while token width morphs.
                    Text { id: tokenText
                        anchors.left: parent.left
                        anchors.leftMargin: 17
                        anchors.verticalCenter: parent.verticalCenter
                        text: win.tokenLabel; color: Theme.text
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSize
                        font.bold: true }
                    GlassUI.GlassIcon { name: "x"; width: 11; height: 11
                        anchors.right: parent.right
                        anchors.rightMargin: 9
                        anchors.verticalCenter: parent.verticalCenter
                        color: win.panelMuted
                        haloColor: win.panelHalo }
                    MouseArea { anchors.fill: parent
                        onClicked: win.category = "" } }
            TextFieldLike { id: field; height: 44; bare: true
                showIcon: false; placeholderHalo: true
                x: 32 + (tokenText.implicitWidth + 44)
                        * (1 - win.chipsShown)
                width: parent.width - 72
                       - (tokenText.implicitWidth + 44)
                         * (1 - win.chipsShown)
                // Video f-0207/f-0208: header placeholder is
                // "Applications" (the mode name), not "Search";
                // typing still filters the grid.
                placeholder: "Applications"
                accessibleName: qsTr("Search applications")
                gridArrows: true; pageKeys: true // batch677 F8
                onTextChanged: {
                    grid.currentIndex = field.text !== ""
                        && grid.count > 0 ? 0 : -1 }
                onAccepted: win.launchSelected()
                onArrowPressed: (dx, dy) => win.moveSelection(dx, dy)
                onPageNavigate: dir => win.pageSelection(dir)
                onTabNavigate: dir => win.moveSelection(dir, 0)
                onEscapePressed: ShellState.closeOverlays()
                onLookUp: word => {
                    ShellState.pendingSearchText = word
                    ShellState.toggleSearch() } }
                // Circled "…" top-right (video f-0208): real
                // sort menu (name / category), persisted --
                // not a dead control.
                Rectangle { id: sortButton
                    width: 30; height: 30; radius: 15
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    color: sortHover.hovered ? Theme.cardHover
                        : Qt.rgba(Theme.card.r, Theme.card.g,
                                  Theme.card.b, Theme.card.a * 0.55)
                    border.width: 1
                    border.color: sortButton.activeFocus
                        ? Theme.focusRing : Theme.hairline
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Sort applications")
                    Accessible.onPressAction:
                        win.sortMenuOpen = !win.sortMenuOpen
                    activeFocusOnTab: Theme.keyboardNavigation
                    Keys.onSpacePressed:
                        win.sortMenuOpen = !win.sortMenuOpen
                    Keys.onReturnPressed:
                        win.sortMenuOpen = !win.sortMenuOpen
                    Text { anchors.centerIn: parent; text: "…"
                        color: Theme.text; font.family: Theme.font
                        style: win.panelTextStyle
                        styleColor: win.panelHalo
                        font.pixelSize: 15; font.bold: true }
                    HoverHandler { id: sortHover }
                    MouseArea { anchors.fill: parent
                        onClicked: win.sortMenuOpen =
                            !win.sortMenuOpen } }
            }
            // No separator line under the header (video
            // f-0208: header flows straight into the chips).
            // Category chips (all-view only; token replaces
            // them): video f-0208 six frosted pills dividing
            // the full panel width, not centred text chips.
            Item { id: chipGrid; width: parent.width
                   height: parent.height - 88 - 4 * win.chipsShown
            Row { id: chipRow; spacing: 6; width: parent.width
                height: 26 * win.chipsShown; clip: true
                opacity: win.chipsShown
                visible: win.chipsShown > 0.01
                enabled: win.category === ""
                Repeater { model: win.categoryNames
                    Rectangle { id: catChip
                        required property string modelData
                        // Video f-0208 chips: shorter and paler
                        // than a card -- barely-there frosted
                        // pills, full card strength only on hover.
                        width: win.chipWidth(catChip.modelData,
                                             chipRow.width)
                        height: 26
                        radius: 13
                        // Pressed = selection wash (the chip
                        // morphs into the header token, so the
                        // press itself is the selected state
                        // the eye tracks); hover = full card.
                        color: catMouse.pressed
                            ? Theme.selection
                            : catHover.hovered
                            ? Theme.cardHover
                            : Qt.rgba(Theme.card.r, Theme.card.g,
                                      Theme.card.b,
                                      Theme.card.a * 0.55)
                        border.color: catChip.activeFocus
                            ? Theme.focusRing
                            : Qt.rgba(Theme.hairline.r,
                                      Theme.hairline.g,
                                      Theme.hairline.b,
                                      Theme.hairline.a * 0.6)
                        border.width: catChip.activeFocus ? 1 : 1
                        Behavior on color { ColorAnimation {
                            duration: Theme.reduceMotion ? 0 : 140 } }
                        scale: catHover.hovered
                               && !Theme.reduceMotion ? 1.04 : 1.0
                        Behavior on scale { SpringAnimation {
                            spring: Theme.springSnap
                            damping: Theme.springDamping
                            epsilon: 0.002 } }
                        Accessible.role: Accessible.Button
                        Accessible.name: "Show " + catChip.modelData
                            + ", " + win.categoryCount(
                                  catChip.modelData) + " apps"
                        Accessible.onPressAction:
                            win.category = catChip.modelData
                        activeFocusOnTab: Theme.keyboardNavigation
                        Keys.onSpacePressed:
                            win.category = catChip.modelData
                        Keys.onReturnPressed:
                            win.category = catChip.modelData
                        Text { id: catText; anchors.centerIn: parent
                            width: parent.width - 12
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: catChip.modelData; color: Theme.text
                            style: win.panelTextStyle
                            styleColor: win.panelHalo
                            font.family: Theme.font
                            font.pixelSize: 12 }
                        HoverHandler { id: catHover }
                        MouseArea { id: catMouse
                            anchors.fill: parent
                            onClicked: win.category =
                                catChip.modelData } } } }
            Item { id: gridWrap; width: parent.width
                   y: 40 * win.chipsShown
                   height: chipGrid.height - 40 * win.chipsShown
                // One selection plate glides between cells (arrow
                // keys + hover) instead of per-cell colour swaps.
                Rectangle { id: selPlate; radius: 16
                    // Animated hover wash (Pratik Dec 23: hover
                    // was static tiles): soft gradient glow that
                    // breathes while the plate glides cell to cell.
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0
                            color: Theme.cardHover }
                        GradientStop { position: selPlate.glowPos
                            color: Theme.selection }
                        GradientStop { position: 1
                            color: Theme.cardHover } }
                    property real glowPos: 0.15
                    SequentialAnimation on glowPos {
                        running: selPlate.opacity > 0.5
                                 && !Theme.reduceMotion
                        loops: Animation.Infinite
                        NumberAnimation { to: 0.85; duration: 900
                            easing.type: Easing.InOutSine }
                        NumberAnimation { to: 0.15; duration: 900
                            easing.type: Easing.InOutSine } }
                    scale: grid.currentIndex >= 0 ? 1.0 : 0.94
                    Behavior on scale { enabled: !Theme.reduceMotion
                        SpringAnimation { spring: Theme.springSnap
                        damping: Theme.springDamping
                        epsilon: 0.002 } }
                    GlassEdge { anchors.fill: parent; radius: Theme.windowRadius }
                    border.color: Theme.hairline; border.width: 1
                    width: 109; height: 96
                    readonly property int cols: Math.max(1,
                        Math.floor(grid.width / grid.cellWidth))
                    x: grid.currentIndex >= 0
                       ? (grid.currentIndex % cols) * grid.cellWidth + 4
                         - grid.contentX : -200
                    y: grid.currentIndex >= 0
                       ? Math.floor(grid.currentIndex / cols)
                         * grid.cellHeight + 4 - grid.contentY : -200
                    opacity: grid.currentIndex >= 0 && win.open ? 1 : 0
                    Behavior on x { enabled: !grid.moving
                                    && selPlate.opacity > 0.5
                                    && !Theme.reduceMotion
                        SpringAnimation { spring: Theme.springSnap
                        damping: Theme.springDamping; epsilon: 0.1 } }
                    Behavior on y { enabled: !grid.moving
                                    && selPlate.opacity > 0.5
                                    && !Theme.reduceMotion
                        SpringAnimation { spring: Theme.springSnap
                        damping: Theme.springDamping; epsilon: 0.1 } }
                    Behavior on opacity { NumberAnimation {
                        duration: Theme.reduceMotion ? 0 : 120 } } }
                GridView { id: grid; anchors.fill: parent
                    cellWidth: 117; cellHeight: 104; clip: true
                    // Focus stays in the search field; the grid only
                    // tracks currentIndex (see moveSelection).
                    keyNavigationEnabled: false
                    highlightFollowsCurrentItem: false
                    boundsBehavior: Flickable.StopAtBounds
                    cacheBuffer: 0 // lazy delegates: visible only
                    model: win.visibleEntries()
                    // Filtering can invalidate the selection after the
                    // field's onTextChanged already ran (model binding
                    // order): never leave Enter/arrows with no target
                    // while matches exist.
                    onCountChanged: {
                        // No default plate: only a typed query
                        // pre-selects its first match.
                        if (count === 0 || field.text === "")
                            currentIndex = -1
                        else if (currentIndex < 0
                                 || currentIndex >= count)
                            currentIndex = 0
                    }
                    delegate: Item { id: cell; required property var modelData
                        required property int index
                        width: 117; height: 104
                        // Assistive-tech route to the cell click;
                        // keyboard stays in the search field (arrows
                        // + Return), selection is announced so the
                        // highlighted app is not colour/plate only.
                        Accessible.role: Accessible.Button
                        Accessible.name: cell.modelData.name
                        Accessible.description:
                            grid.currentIndex === cell.index
                            ? qsTr("Selected. Press to open.")
                            : qsTr("Press to open.")
                        Accessible.onPressAction: {
                            grid.currentIndex = cell.index
                            win.launchEntry(cell.modelData)
                        }
                        // Dwell control (Theme, live): resting the
                        // pointer on a cell launches it after the
                        // same 1.2 s pause as Dock/PillButton/Search
                        // chips; moving >8px restarts, leaving
                        // cancels, once per entry. The win.open
                        // guard stops a pause that outlives the
                        // launcher (hiding may not deliver onExited)
                        // from launching into a closed overlay.
                        property real dwellProgress: 0
                        property bool dwellDone: false
                        property real dwellX: 0
                        property real dwellY: 0
                        NumberAnimation { id: cellDwellAnim
                            target: cell; property: "dwellProgress"
                            from: 0; to: 1; duration: Theme.dwellMs
                            onFinished: { cell.dwellDone = true
                                if (Theme.dwellControl && win.open) {
                                    grid.currentIndex = cell.index
                                    win.launchEntry(cell.modelData)
                                } } }
                        function dwellStart(x, y) {
                            cell.dwellX = x; cell.dwellY = y
                            if (Theme.dwellControl && !cell.dwellDone)
                                cellDwellAnim.restart()
                        }
                        function dwellCancel() {
                            cellDwellAnim.stop()
                            cell.dwellProgress = 0
                            cell.dwellDone = false
                        }
                        property real entered: win.primed ? 1 : 0
                        readonly property bool draggingThis:
                            win.dragging
                            && win.dragExec === cell.modelData.exec
                        opacity: entered
                                 * (cell.draggingThis ? 0.45 : 1)
                        transform: Translate { y: (1 - cell.entered) * 14 }
                        SequentialAnimation {
                            PauseAnimation {
                                duration: Theme.reduceMotion ? 0
                                    : Math.min(cell.index, 13) * 6 }
                            NumberAnimation { target: cell
                                property: "entered"; from: 0; to: 1
                                duration: Theme.reduceMotion ? 0 : 160
                                easing.type: Easing.OutQuint }
                            running: !win.primed }
                        // Selection plate lives outside the grid
                        // (selPlate above) so it can glide.
                        Column { anchors.centerIn: parent; spacing: 8
                            // Hover lift: icon rises + grows a
                            // touch under the pointer (mac grid
                            // grammar), press still squashes.
                            y: cellMouse.containsMouse
                               && !Theme.reduceMotion ? -3 : 0
                            Behavior on y { SpringAnimation {
                                spring: Theme.springSnap
                                damping: Theme.springDamping
                                epsilon: 0.1 } }
                            scale: cellMouse.pressed
                                   ? Theme.pressScaleIcon
                                   : cellMouse.containsMouse
                                     && !Theme.reduceMotion
                                     ? 1.07 : 1.0
                            Behavior on scale { enabled: !Theme.reduceMotion
                                SpringAnimation {
                                spring: Theme.springSnap
                                damping: Theme.springDamping
                                epsilon: 0.002 } }
                            Item { width: 60; height: 60
                                anchors.horizontalCenter: parent.horizontalCenter
                                // Subtle plate so white icons keep
                                // their edge on light glass.
                                Rectangle { anchors.fill: parent; radius: Theme.radiusLauncherPlate
                                    color: Theme.light
                                           ? Qt.rgba(1, 1, 1, 0.28)
                                           : "transparent"
                                    border.color: Theme.light
                                        ? Theme.hairline : "transparent"
                                    border.width: 1
                                    visible: iconImg.status === Image.Error
                                             || !cell.modelData.icon }
                                Image { id: iconImg; anchors.centerIn: parent
                                    width: 60; height: 60
                                    // Lazy: no icon decode until
                                    // deferred prepare lands.
                                    source: win.iconsReady
                                            && cell.modelData.icon
                                            ? "file://" + cell.modelData.icon : ""
                                    sourceSize.width: 120
                                    sourceSize.height: 120
                                    asynchronous: true
                                    visible: status === Image.Ready }
                                Text { anchors.centerIn: parent
                                    color: Theme.text
                                    text: cell.modelData.name.charAt(0)
                                              .toUpperCase()
                                    visible: !cell.modelData.icon
                                              || iconImg.status === Image.Error
                                    font.family: Theme.font
                                    font.pixelSize: Theme.largeTitle; font.bold: true } }
                            Text { text: cell.modelData.name; color: Theme.text
                                   style: win.panelTextStyle
                                   styleColor: win.panelHalo
                                   font.family: Theme.font; font.pixelSize: 13
                                   width: 108
                                   horizontalAlignment: Text.AlignHCenter
                                   // Long names wrap to two lines
                                   // (Activity Monitor) instead of
                                   // one wide elided line.
                                   wrapMode: Text.Wrap
                                   maximumLineCount: 2
                                   elide: Text.ElideRight } }
                        // Dwell pause filling along the cell foot,
                        // inside the selection plate's width.
                        Rectangle { height: 2; radius: 1
                            color: Theme.accent
                            anchors.left: parent.left
                            anchors.leftMargin: 14
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: 6
                            width: (parent.width - 28)
                                   * cell.dwellProgress
                            visible: cell.dwellProgress > 0
                                     && !cell.dwellDone }
                        MouseArea { id: cellMouse; anchors.fill: parent
                            hoverEnabled: true
                            // The grid Flickable must not steal
                            // the press: vertical drag is the
                            // app drag now (wheel/scrollbar/
                            // keys still scroll the grid).
                            preventStealing: true
                            property real pressWinX: 0
                            property real pressWinY: 0
                            // Arm coords only on entry: filtering
                            // recreates cells under a stationary
                            // cursor, and that must not dwell-launch
                            // while typing. Real motion starts it.
                            onEntered: { grid.currentIndex = cell.index
                                         cell.dwellX = mouseX
                                         cell.dwellY = mouseY }
                            onExited: cell.dwellCancel()
                            onPressed: mouse => {
                                var wp = cellMouse.mapToItem(null,
                                    mouse.x, mouse.y)
                                pressWinX = wp.x; pressWinY = wp.y
                                // Holding must not dwell-launch
                                // mid-press/drag.
                                cell.dwellCancel() }
                            onPositionChanged: mouse => {
                                var wp = cellMouse.mapToItem(null,
                                    mouse.x, mouse.y)
                                if (pressed
                                        && (mouse.pressedButtons
                                            & Qt.LeftButton) !== 0) {
                                    var dx = wp.x - pressWinX
                                    var dy = wp.y - pressWinY
                                    if (!win.dragging
                                            && cell.modelData.exec
                                            && dx * dx + dy * dy
                                               > 144) {
                                        win.dragging = true
                                        win.dragExec =
                                            cell.modelData.exec
                                        win.dragName =
                                            cell.modelData.name
                                        win.dragIcon =
                                            cell.modelData.icon || ""
                                        grid.currentIndex = cell.index
                                        cell.dwellCancel()
                                        var g0 = win.globalPoint(
                                            wp.x, wp.y)
                                        ShellState.beginDockDrag(
                                            win.dragExec,
                                            win.dragName,
                                            win.dragIcon,
                                            g0.x, g0.y)
                                    }
                                    if (win.dragging
                                            && win.dragExec
                                               === cell.modelData.exec) {
                                        win.dragX = wp.x
                                        win.dragY = wp.y
                                        var g = win.globalPoint(
                                            wp.x, wp.y)
                                        ShellState.moveDockDrag(
                                            g.x, g.y)
                                    }
                                    return }
                                if (cell.dwellProgress === 0
                                        || Math.abs(mouse.x
                                                    - cell.dwellX) > 8
                                        || Math.abs(mouse.y
                                                    - cell.dwellY) > 8)
                                    cell.dwellStart(mouse.x, mouse.y) }
                            onReleased: mouse => {
                                if (!win.dragging
                                        || win.dragExec
                                           !== cell.modelData.exec)
                                    return
                                var wp = cellMouse.mapToItem(null,
                                    mouse.x, mouse.y)
                                var g = win.globalPoint(wp.x, wp.y)
                                win.dragging = false
                                win.dragExec = ""; win.dragName = ""
                                win.dragIcon = ""
                                win.dragJustEnded = true
                                dragJustEndedTimer.restart()
                                ShellState.endDockDrag(true,
                                                       g.x, g.y)
                                // Dock accepted the pin: close
                                // like a launch. Elsewhere:
                                // snap back, Launcher stays.
                                if (ShellState.dockDropAccepted)
                                    ShellState.closeOverlays() }
                            onCanceled: win.cancelDrag()
                            onClicked: {
                                if (win.dragJustEnded) {
                                    win.dragJustEnded = false
                                    return }
                                win.launchEntry(cell.modelData) } } }
                }
                GlassScrollBar { target: grid
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom }
                Text { anchors.centerIn: parent
                    visible: grid.count === 0
                             && (win.queryTrim !== ""
                                 || win.category !== "")
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                    width: parent.width - 48; elide: Text.ElideRight
                    horizontalAlignment: Text.AlignHCenter
                    text: win.queryTrim !== ""
                          ? "No apps match “" + win.queryTrim
                            + "”"
                          : "No apps in " + win.category
                    color: win.panelMuted; font.family: Theme.font
                    style: win.panelTextStyle
                    styleColor: win.panelHalo
                    font.weight: win.panelMutedWeight
                    font.pixelSize: Theme.fontSize }
            }
            }
            Text { text: win.status; visible: win.status !== ""
                   Accessible.role: Accessible.StaticText
                   Accessible.name: win.status
                   color: win.panelMuted; height: 16
                   style: win.panelTextStyle
                   styleColor: win.panelHalo
                   anchors.horizontalCenter: parent.horizontalCenter
                   font.family: Theme.font
                   font.weight: win.panelMutedWeight
                   font.pixelSize: Theme.callout }
        }
        // Drag ghost: follows the pointer inside this
        // surface; below the panel the Dock's insertion
        // ghost takes over (surface bounds clip this one).
        Item { id: dragGhost; z: 40; visible: win.dragging
            width: 60; height: 60
            x: win.dragX - panel.x - width / 2
            y: win.dragY - panel.y - height / 2
            scale: 1.08; opacity: 0.95
            Image { anchors.fill: parent
                source: win.dragIcon
                    ? "file://" + win.dragIcon : ""
                sourceSize.width: 120; sourceSize.height: 120
                asynchronous: true }
            Text { anchors.centerIn: parent
                visible: !win.dragIcon
                text: win.dragName.charAt(0).toUpperCase()
                color: Theme.text; font.family: Theme.font
                font.pixelSize: Theme.largeTitle
                font.bold: true } }
        // Sort menu for the header "…": click-away layer +
        // two real rows, checkmark on the active order.
        MouseArea { anchors.fill: parent; z: 9
                    visible: win.sortMenuOpen
                    onClicked: win.sortMenuOpen = false }
        // Batch103: sort menu was the last menu popping in/out
        // instantly (visible: toggle) while MenuBar/Dock/desktop
        // menus fade+scale (popInMs/popOutMs, 0.97). Same recipe,
        // origin at the "…" button corner; enabled gates row
        // clicks during the exit fade.
        Rectangle { id: sortMenu; z: 10
            visible: win.sortMenuOpen || opacity > 0.01
            enabled: win.sortMenuOpen
            opacity: win.sortMenuOpen ? 1 : 0
            scale: win.sortMenuOpen ? 1 : 0.97
            transformOrigin: Item.TopRight
            Behavior on opacity { NumberAnimation {
                duration: win.sortMenuOpen
                          ? Theme.popInMs : Theme.popOutMs
                easing.type: Easing.OutQuint } }
            Behavior on scale { enabled: !Theme.reduceMotion
                NumberAnimation { duration: win.sortMenuOpen
                                      ? Theme.popInMs : Theme.popOutMs
                    easing.type: Easing.OutQuint } }
            width: 196; height: 76; radius: 14
            anchors.right: parent.right; anchors.rightMargin: 28
            anchors.top: parent.top; anchors.topMargin: 78
            // Near-opaque menu material: cardHover alone sat
            // translucent over app icons, sort text low contrast
            // (batch3 click). Menus occlude; plate stays glass.
            color: Theme.light ? Qt.rgba(0.97, 0.97, 0.98, 0.96)
                               : Qt.rgba(0.16, 0.16, 0.17, 0.96)
            border.color: Theme.hairline; border.width: 1
            // Batch93: the sort menu floated hairline-only
            // over the app grid, flat pasted-on in both
            // modes, while the video's Launcher panel
            // (f-0208) and every other floating piece
            // (batch85-92) cast a soft underside shadow.
            // Same clipped-strip pieceShadow recipe, so
            // the plate interior is never greyed by its
            // own shadow. Child of sortMenu: hides with
            // the menu for free.
            Loader { z: -1
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.bottom
                height: Theme.pieceShadowOffsetY + 4
                sourceComponent: Item {
                    anchors.fill: parent; clip: true
                    Repeater {
                        model: Theme.pieceShadowOpacities
                        Rectangle {
                            required property var modelData
                            required property int index
                            readonly property int _inset:
                                [10, 6, 2][index]
                            x: _inset
                            width: parent.width - _inset * 2
                            height: sortMenu.height
                            y: -sortMenu.height
                               + [6, 4, 2][index]
                            radius: Math.max(0,
                                sortMenu.radius - _inset)
                            color: Theme.pieceShadow
                            opacity: modelData } } } }
            Column { anchors.fill: parent; anchors.margins: 6
                     spacing: 2
                Repeater { model: [["name", qsTr("Sort by Name")],
                                   ["category",
                                    qsTr("Sort by Category")]]
                    Rectangle { id: sortRow
                        required property var modelData
                        width: parent.width; height: 30; radius: 9
                        color: sortRowHover.hovered || sortRow.activeFocus
                            ? Theme.selection : "transparent"
                        Accessible.role: Accessible.Button
                        Accessible.name: sortRow.modelData[1]
                        Accessible.onPressAction:
                            win.setSortMode(sortRow.modelData[0])
                        // Keyboard route (batch33): rows were
                        // pointer/AT only, no focus at all.
                        activeFocusOnTab: Theme.keyboardNavigation
                        border.width: sortRow.activeFocus ? 1 : 0
                        border.color: Theme.focusRing
                        Keys.onSpacePressed:
                            win.setSortMode(sortRow.modelData[0])
                        Keys.onReturnPressed:
                            win.setSortMode(sortRow.modelData[0])
                        Keys.onEnterPressed:
                            win.setSortMode(sortRow.modelData[0])
                        Text { anchors.left: parent.left
                            anchors.leftMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            text: (win.sortMode
                                       === sortRow.modelData[0]
                                   ? "✓ " : "   ")
                                  + sortRow.modelData[1]
                            color: Theme.text
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSize }
                        HoverHandler { id: sortRowHover }
                        MouseArea { anchors.fill: parent
                            onClicked: win.setSortMode(
                                sortRow.modelData[0]) } } } }
        }
    }
    // Escape/Enter/arrows also work if focus ever leaves the field
    // (click on chrome, compositor focus race on open). Enter/arrows
    // are gated on the field NOT being focused so they cannot double
    // with the field's own accepted/arrow handling.
    Shortcut { sequence: "Escape"; enabled: win.open
               onActivated: ShellState.closeOverlays() }
    Shortcut { sequence: "Return"; enabled: win.open && !field.fieldFocused
               onActivated: win.launchSelected() }
    Shortcut { sequence: "Enter"; enabled: win.open && !field.fieldFocused
               onActivated: win.launchSelected() }
    Shortcut { sequence: "Left"; enabled: win.open && !field.fieldFocused
               onActivated: win.moveSelection(-1, 0) }
    Shortcut { sequence: "Right"; enabled: win.open && !field.fieldFocused
               onActivated: win.moveSelection(1, 0) }
    Shortcut { sequence: "Up"; enabled: win.open && !field.fieldFocused
               onActivated: win.moveSelection(0, -1) }
    Shortcut { sequence: "Down"; enabled: win.open && !field.fieldFocused
               onActivated: win.moveSelection(0, 1) }
    Shortcut { sequence: "PgUp"; enabled: win.open && !field.fieldFocused
               onActivated: win.pageSelection(-1) }
    Shortcut { sequence: "PgDown"; enabled: win.open && !field.fieldFocused
               onActivated: win.pageSelection(1) }
}
