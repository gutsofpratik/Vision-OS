import QtQuick
import QtQuick.Window
import GlassUI
import GlassStore
// Store — Discover / Create / Work / Play / Develop / Categories /
// Installed / Updates / Compatibility. Floating inset sidebar (traffic
// lights + search inside), white / near-black content, editorial hero.
// Real Flatpak search, detail, dry-run and install / uninstall / update
// with streamed progress; categories are labelled remote searches, never
// a seeded catalogue. The universal installer routes Linux, Windows,
// Android and macOS files with an honest score before anything runs.
// All artwork is original QML gradients and shapes — no borrowed art,
// copy or account. Installs are per-user; there is no store account.
GlassWindow {
    id: win
    // Was 224 against a 216-wide sidebar: an 8px clear
    // wallpaper strip down the divider. Track the pane.
    sidebarPaneWidth: sidebar.width
    canBack: win.page === "detail"
    glassControls: false
    onBackRequested: win.closeDetail()
    width: 1120; height: 720; visible: true; title: qsTr("Store")
    minimumWidth: 900; minimumHeight: 600
    color: "transparent"
    // batch967 F10: mirror the whole surface in RTL locales;
    // children inherit so sidebar/rows/thumb flip together.
    LayoutMirroring.enabled:
        Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    // Danger as small text/glyph: Theme.dangerText (>=5:1 both
    // bodies; the old local copy kept raw Theme.danger in dark).
    property bool sidebarOpen: true
    property string page: "discover"
    property string currentCategory: ""
    property var detailApp: null // app shown on the detail page
    property string detailFrom: "discover" // page Back returns to
    property var compat: null
    property string leftoverText: ""
    property string pendingUninstall: ""
    property var pendingConfirmApp: null // batch967 F2
    property string pendingConfirmKind: "" // remove|source|reinstall
    property string searchReturnPage: "discover" // batch967 F5
    property string searchReturnCategory: ""
    property bool browseRestored: false
    property int visibleResultLimit: 60 // batch967 F9 cap+page
    property string typeAheadBuffer: "" // batch967 F6
    property double typeAheadAt: 0
    property var pendingInstall: null // app awaiting install confirm
    property bool installing: false
    property bool descExpanded: false
    // Rendering pagination only: displayResults always holds
    // the FULL list and the count label shows its real total;
    // delegates render in batches so opening Store stays fast
    // with a full catalogue.
    property int visibleResults: 48
    // True only for an explicit sidebar search: browse pages
    // (Discover/categories) exclude already-installed apps;
    // search still shows them, pill disabled (Dec 22).
    property bool searching: false
    Shortcut { sequence: "Ctrl+["; enabled: win.page === "detail" // batch642 F1
               onActivated: win.closeDetail() }
    Connections { target: Store
        function onChanged() {
            if (win.installing && !Store.busy) {
                win.installing = false
                installSheet.close()
            }
        } }
    readonly property bool browsePage: page === "discover"
        || page === "create" || page === "work" || page === "play"
        || page === "develop" || page === "categories"
    readonly property string pageTitle: page === "detail"
        ? (win.detailApp ? win.detailApp.name : qsTr("App"))
        : page === "discover" ? qsTr("Discover")
        : page === "create" ? qsTr("Create")
        : page === "work" ? qsTr("Work")
        : page === "play" ? qsTr("Play")
        : page === "develop" ? qsTr("Develop")
        : page === "categories" ? qsTr("Categories")
        : page === "updates" ? qsTr("Updates") : qsTr("Compatibility")
    readonly property string pageSubtitle: page === "detail"
            ? (win.detailApp ? ((win.detailApp || {}).developer || "") : "")
        : page === "discover"
            ? ""
        : page === "create" ? qsTr("Photo, design and media tools")
        : page === "work" ? qsTr("Office and everyday productivity")
        : page === "play" ? qsTr("Games that run on Vision")
        : page === "develop" ? qsTr("Editors and developer tools")
        : page === "categories" ? qsTr("Browse every category")
        : page === "updates" ? qsTr("System and app updates, and your apps")
        : ""
    // Results, optionally re-sorted client-side; the data itself is
    // exactly what the remote returned.
    readonly property var displayResults: {
        // Discover shows real AppStream catalogue rows until a
        // search/category result lands — never zero rows/Get
        // (batch5: seeded search returns nothing without a
        // remote/pacman, catalogue is local and real).
        let rows = (win.page === "discover"
                      && (Store.results.length === 0
                          || win.browseRestored)
                      ? Store.discoverRows : Store.results).slice()
        if (!win.searching)
            rows = rows.filter(r => !r.installed)
        rows.sort((a, b) => String(a.name).localeCompare(String(b.name)))
        return rows
    }
    readonly property var detailTags: {
        const seen = {}
        const out = []
        for (const t of ((win.detailApp || {}).categories || [])
                        .concat((win.detailApp || {}).keywords || [])) {
            const k = String(t).toLowerCase()
            if (t && !seen[k]) { seen[k] = true; out.push(t) }
        }
        return out.slice(0, 12)
    }
    readonly property int rawResultCount: (win.page === "discover"
        && Store.results.length === 0
        ? Store.discoverRows : Store.results).length
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        // Discover renders the full catalogue immediately;
        // refresh only loads the installed list so installed
        // apps drop out of Discover as soon as it lands. Only
        // a truly empty catalogue (no AppStream data on the
        // device) falls back to a live category fetch, with
        // the loading state -- never a cached list.
        Store.refresh()
        if (Store.discoverRows.length === 0)
            Store.browseCategory("Create")
    }
    function laneColor(lane) {
        // Theme tokens only (batch967 F10): Clear/Tinted/contrast
        // flips move the badge tint with the rest of the surface;
        // the lane name text, not the tint, carries the meaning.
        return lane === "Linux" ? Theme.accentText
             : lane === "Windows" ? Theme.accent
             : lane === "Android" ? Theme.accentText
             : lane === "macOS" ? Theme.muted : Theme.dangerText
    }
    function levelColor(level) {
        return level === "broad" ? Theme.dangerFill
             : level === "caution" ? Theme.accent : Theme.accentText
    }
    function levelLabel(level) {
        return level === "broad" ? qsTr("broad access")
             : level === "caution" ? qsTr("worth a look") : qsTr("ok")
    }
    // Source is never invented: no default remote, no default
    // Flatpak. A row whose source is unknown (local metadata
    // only) shows "Source unknown" and Get stays disabled.
    function sourceOf(app) {
        return app && app.source ? String(app.source) : ""
    }
    function remoteOf(app) {
        return app && app.remotes
            ? String(app.remotes).split(",")[0].trim() : ""
    }
    function installable(app) {
        const src = win.sourceOf(app)
        // AUR is deliberately not installable here: the backend
        // refuses it pending a PKGBUILD review step, so an
        // Install pill would only error. The detail page
        // explains the Terminal route instead.
        return src === "Arch"
            || (src === "Flatpak" && win.remoteOf(app) !== "")
    }
    // Update available for an installed app? Store.updates is
    // the checked list (Flatpak + Arch); match by appId, and
    // by source when both sides name one. Pratik Dec 23: the
    // Store must offer Update + Install buttons -- installed
    // apps with an update showed only Reinstall/Installed.
    function updateFor(app) {
        if (!app || !app.appId) return null
        const src = win.sourceOf(app)
        for (const u of Store.updates)
            if (u.appId === app.appId
                    && (!src || !u.source || u.source === src))
                return u
        return null
    }
    function doUpdate(app) {
        // Flatpak updates per-app; Arch app updates ride the
        // system upgrade (never a partial upgrade), so land
        // on Updates with its Update Now card.
        if (win.sourceOf(app) === "Flatpak")
            Store.updateApp("Flatpak", app.appId)
        else { win.page = "updates"; Store.checkSystemUpdates() }
    }
    function sourceLabel(app) {
        const src = win.sourceOf(app)
        if (!src) return qsTr("Source unknown")
        const remote = win.remoteOf(app)
        return remote && remote !== src ? src + " · " + remote : src
    }
    // GET opens the confirm sheet (App Store grammar: one clear verb,
    // source + terms stated before anything installs); the sheet's
    // Install is the only path into Store.installApp from Discover.
    function askInstall(app) {
        win.pendingInstall = app
        win.installing = false
        Store.showPermissions(win.sourceOf(app), win.remoteOf(app),
                              app.appId, !!app.installed)
        installSheet.open()
    }
    function showPermissionsFor(app, installed) {
        Store.showPermissions(win.sourceOf(app), win.remoteOf(app),
                              app.appId, installed)
        permissionsSheet.open()
    }
    function installNote(app) {
        if (!app) return ""
        const src = win.sourceOf(app)
        const offline = Store.connectivityKnown && !Store.online
            ? qsTr(" You appear offline: Install still tries, and "
                   + "a real network failure queues it for "
                   + "automatic retry.") : ""
        if (src === "Arch") {
            const repo = win.remoteOf(app)
            return qsTr("Arch package %1. Installing asks for "
                        + "admin authorisation and is never a partial "
                        + "upgrade. Arch packages are not sandboxed.")
                       .arg(repo ? repo + "/" + app.appId : app.appId)
                   + offline
        }
        if (src === "AUR")
            return qsTr("AUR package — built from source on this device "
                        + "by your AUR helper. Review it first; the AUR "
                        + "is community-maintained, not Arch-official.")
                   + offline
        if (src === "Flatpak" && win.remoteOf(app) !== "")
            return qsTr("Flatpak from %1, installed for your user only. "
                        + "No store account — check Permissions to see "
                        + "exactly what it can reach.").arg(win.remoteOf(app))
                   + offline
        return qsTr("Install source unknown — this listing came from "
                    + "local metadata with no package source behind "
                    + "it, so Install is disabled rather than "
                    + "guessing a source.")
    }
    function openCategory(id, name) {
        win.searching = false; win.browseRestored = false
        query.text = ""
        win.page = id; win.currentCategory = name; win.detailApp = null
        Store.browseCategory(name)
    }
    // batch967 F5: trim + ignore empty, never search while busy
    // (chips already disable then), remember the browse state Esc
    // returns to, and keep the capsule in sync with the results.
    function submitSearch() {
        const term = query.text.trim()
        if (term.length === 0 || Store.busy) return
        if (!win.searching) {
            win.searchReturnPage = win.browsePage ? win.page : "discover"
            win.searchReturnCategory = win.currentCategory
        }
        query.text = term
        win.page = "discover"; win.currentCategory = ""
        win.detailApp = null; win.searching = true
        win.browseRestored = false
        Store.search(term)
    }
    function clearSearch(restore) {
        query.text = ""
        if (!win.searching) return
        win.searching = false; win.detailApp = null
        if (restore && win.searchReturnCategory.length > 0) {
            win.page = win.searchReturnPage
            win.currentCategory = win.searchReturnCategory
            Store.browseCategory(win.searchReturnCategory)
        } else {
            win.page = "discover"; win.currentCategory = ""
            win.browseRestored = true
            Store.refresh()
        }
    }
    function syncNav(pageId) {
        // Sidebar/category navigation ends any search view, so the
        // capsule never shows a term whose results are off screen.
        if (pageId !== "discover" || !win.searching) {
            query.text = ""; win.searching = false
        }
        win.browseRestored = false
    }
    // batch967 F2: destructive verbs confirm first, naming the
    // app/source and the data deletion; Cancel is the default.
    function askRemoveApp(app) {
        if (!app) return
        win.pendingConfirmApp = app
        win.pendingUninstall = app.appId || ""
        win.pendingConfirmKind = "remove"
        confirmAlert.open()
    }
    function askRemoveSource(name, url) {
        win.pendingConfirmApp = { name: name, url: url }
        win.pendingUninstall = name
        win.pendingConfirmKind = "source"
        confirmAlert.open()
    }
    function askReinstall(app) {
        if (!app) return
        win.pendingConfirmApp = app
        win.pendingUninstall = app.appId || ""
        win.pendingConfirmKind = "reinstall"
        confirmAlert.open()
    }
    function copyText(text) {
        clipHelper.text = text
        clipHelper.selectAll(); clipHelper.copy()
        clipHelper.text = ""
    }
    // batch967 F7: row menu with existing verbs only.
    function openAppMenu(app, kind, x, y) {
        if (!app) return
        appMenu.app = app; appMenu.kind = kind
        const items = []
        if (kind === "source") {
            items.push({ label: qsTr("Copy Name"), id: "copy" })
            items.push({ separator: true })
            items.push({ label: qsTr("Remove Source…"), id: "remove",
                         danger: true, enabled: !Store.busy })
        } else {
            items.push({ label: qsTr("Open Details"), id: "detail" })
            if (app.installed && win.sourceOf(app) === "Flatpak")
                items.push({ label: qsTr("Open"), id: "open",
                             enabled: !Store.busy })
            if (!app.installed)
                items.push({ label: qsTr("Install…"), id: "install",
                             enabled: !Store.busy
                                 && win.installable(app) })
            else if (win.updateFor(app))
                items.push({ label: qsTr("Update"), id: "update",
                             enabled: !Store.busy })
            items.push({ label: qsTr("Permissions"), id: "permissions" })
            items.push({ label: qsTr("Copy Name"), id: "copy" })
            if (app.installed) {
                items.push({ separator: true })
                items.push({ label: qsTr("Remove…"), id: "remove",
                             danger: true, enabled: !Store.busy })
            }
        }
        appMenu.model = items
        appMenu.openAt(x, y)
    }
    function focusResult(index) {
        const n = win.displayResults.length
        if (n === 0) return
        const i = Math.max(0, Math.min(n - 1, index))
        if (i >= win.visibleResultLimit)
            win.visibleResultLimit = i + 1
        const item = resultsRepeater.itemAt(i)
        if (item) item.forceActiveFocus()
    }
    function typeAhead(text) {
        const now = Date.now()
        win.typeAheadBuffer = now - win.typeAheadAt > 900
            ? text.toLowerCase()
            : win.typeAheadBuffer + text.toLowerCase()
        win.typeAheadAt = now
        for (let i = 0; i < win.displayResults.length; ++i)
            if (String(win.displayResults[i].name || "")
                    .toLowerCase().startsWith(win.typeAheadBuffer)) {
                win.focusResult(i); return
            }
    }
    // Clicking an app loads its own detail page (App Store
    // grammar, Pratik Dec 20) -- not an inline row expansion.
    function openDetail(app) {
        if (!app) return
        if (win.page !== "detail") win.detailFrom = win.page
        // Merge AppStream metadata synchronously (screenshots,
        // developer, long description, tags): the old detail
        // process job only dumped raw output into the status
        // line, left the page unchanged, and wedged the busy
        // corner cross on a routine tap.
        const meta = Store.metadataFor(win.sourceOf(app),
                                       win.remoteOf(app), app.appId)
        const merged = Object.assign({}, meta, app)
        for (const k of ["screenshots", "screenshot", "developer",
                         "longDescription", "keywords", "categories",
                         "license", "homepage", "iconSource"])
            if ((!merged[k] || merged[k].length === 0) && meta[k])
                merged[k] = meta[k]
        win.detailApp = merged
        win.descExpanded = false
        win.page = "detail"
        scroller.contentY = 0
    }
    function closeDetail() {
        win.page = win.detailFrom
        win.detailApp = null
        scroller.contentY = 0
    }

    component LaneBadge: Rectangle {
        id: badge
        property string lane: "Linux"
        property int score: -1
        // Normalise once (testing414 F3): strip bidi/control
        // chars, trim, match case-insensitively to a canonical
        // lane; empty/unknown hides the badge instead of an
        // orphan " · 50/100" pill or a danger-red guess.
        readonly property string canonicalLane: {
            const clean = String(lane).replace(
                /[\u0000-\u001f\u007f-\u009f\u200b-\u200f\u202a-\u202e\u2060-\u2064\ufeff]/g,
                "").trim().toLowerCase()
            return clean === "linux" ? "Linux"
                 : clean === "windows" ? "Windows"
                 : clean === "android" ? "Android"
                 : clean === "macos" ? "macOS" : ""
        }
        // Score clamped for display (F4); negative = no score.
        readonly property int shownScore: score >= 0
                                          ? Math.min(100, score) : -1
        // laneColor returns a string; Qt.color it before reading
        // .r/.g/.b or every lane tints black (F1).
        readonly property color laneCol: Qt.color(
                                             win.laneColor(canonicalLane))
        readonly property string meaning: canonicalLane === "" ? ""
            : qsTr("%1 compatibility").arg(canonicalLane)
              + (shownScore >= 0
                 ? qsTr(", score %1 out of 100").arg(shownScore) : "")
        visible: canonicalLane !== ""
        width: Math.min(badgeText.implicitWidth + 14, 180)
        height: 18; radius: 9
        opacity: enabled ? 1 : 0.45
        // Reduce Transparency / Increase Contrast (F7): solid
        // tint + stronger, wider border, mirroring Theme.
        color: Qt.rgba(laneCol.r, laneCol.g, laneCol.b,
                       Theme.solidGlass ? 0.32 : 0.16)
        border.width: Theme.increaseContrast ? 2 : 1
        border.color: Qt.rgba(laneCol.r, laneCol.g, laneCol.b,
                              Theme.increaseContrast ? 0.85 : 0.38)
        Accessible.role: Accessible.StaticText
        Accessible.name: meaning
        Text { textFormat: Text.PlainText; id: badgeText; anchors.centerIn: parent
               width: Math.min(implicitWidth, badge.width - 14)
               elide: Text.ElideRight; clip: true
               Accessible.ignored: true
               text: badge.canonicalLane
                     + (badge.shownScore >= 0
                        ? " · " + badge.shownScore + "/100" : "")
               color: Theme.text; font.family: Theme.font
               font.pixelSize: Theme.caption; font.weight: Font.DemiBold }
        // Hover explains lane + score (F2); NoButton so clicks
        // and wheel still fall through to the row. No clip on
        // the pill itself or the tooltip above it is clipped;
        // the elided, width-capped text cannot overflow (F5).
        MouseArea { id: hoverArea; anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.NoButton
                    Accessible.ignored: true }
        GlassTooltip { text: badge.meaning
                       shown: hoverArea.containsMouse && badge.enabled }
    }
    // App tile: the real AppStream icon when metadata resolved one
    // (local cached/stock file or the catalog's remote icon); otherwise
    // an original gradient tile from the app name — never borrowed
    // artwork and never a broken-image placeholder.
    component AppTile: Rectangle {
        id: appTile
        property string name: ""
        property string iconSource: ""
        // Fallback identity from the name (testing409 F1): a stable
        // hash picks an original gradient pair and the initial is
        // the mark, store glyph secondary — unresolved apps no
        // longer all show the same generic tile.
        readonly property int _hash: {
            var h = 0, s = name || ""
            for (var i = 0; i < s.length; i++)
                h = ((h << 5) - h + s.charCodeAt(i)) | 0
            return Math.abs(h)
        }
        readonly property var _palette: [
            ["#5e5ce6", "#bf5af2"], ["#0a5cff", "#00a3c8"],
            ["#00875a", "#00a3c8"], ["#c93400", "#e8590c"],
            ["#a4133c", "#e53888"], ["#6d28d9", "#2563eb"],
            ["#b45309", "#92400e"], ["#0f766e", "#155e75"]]
        readonly property color _tileA: _palette[_hash % _palette.length][0]
        readonly property color _tileB: _palette[_hash % _palette.length][1]
        readonly property string _initial: {
            var s = (name || "").trim()
            for (var i = 0; i < s.length; i++)
                if (/[A-Za-z0-9]/.test(s[i])) return s[i].toUpperCase()
            return s.length ? s[0].toUpperCase() : ""
        }
        // Transparent-icon guard (F3): a Ready icon whose painted
        // pixels are all but invisible is treated as unresolved.
        property bool _iconBlank: false
        property bool _iconChecked: false
        property string _checkedSource: ""
        readonly property bool _iconShown: iconImg.status === Image.Ready
                                           && _iconChecked && !_iconBlank
        readonly property real _r: Math.min(radius, width / 2, height / 2)
        property real _pulse: 1
        width: 52; height: 52
        radius: Math.min(Theme.radiusMedia, width / 2, height / 2)
        clip: true
        color: Theme.grouped
        // Decorative beside the row/detail title that names the
        // app; never an unnamed AT node (F4), never a Tab stop,
        // pointer falls through to the row (no MouseArea).
        Accessible.ignored: true
        // Disabled rows dim the whole tile (F5).
        opacity: enabled ? 1 : 0.45
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
        onIconSourceChanged: {
            _iconChecked = false; _iconBlank = false; _checkedSource = ""
            if (iconSource) iconCanvas.loadImage(iconSource)
            iconCanvas.requestPaint()
        }
        onWidthChanged: iconCanvas.requestPaint()
        onHeightChanged: iconCanvas.requestPaint()
        Component.onCompleted: if (iconSource) iconCanvas.loadImage(iconSource)
        // Loading pulses the glyph; error/missing stay steady (F5).
        SequentialAnimation {
            running: iconImg.status === Image.Loading && !Theme.reduceMotion
            loops: Animation.Infinite
            onRunningChanged: if (!running) appTile._pulse = 1
            NumberAnimation { target: appTile; property: "_pulse"
                              from: 1; to: 0.35; duration: 500 }
            NumberAnimation { target: appTile; property: "_pulse"
                              from: 0.35; to: 1; duration: 500 }
        }
        Item { id: fallback; anchors.fill: parent
               opacity: appTile._iconShown ? 0 : 1
               visible: !appTile._iconShown || opacity > 0
               Behavior on opacity { NumberAnimation {
                   duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
            Rectangle { anchors.fill: parent; radius: appTile._r
                        Accessible.ignored: true
                        gradient: Gradient {
                            GradientStop { position: 0; color: appTile._tileA }
                            GradientStop { position: 1; color: appTile._tileB } } }
            Text { objectName: "fallbackInitial"
                   anchors.centerIn: parent
                   anchors.verticalCenterOffset: -Math.min(parent.width,
                       parent.height) * 0.07
                   text: appTile._initial
                   visible: text !== ""
                   color: "white"; font.family: Theme.font
                   font.pixelSize: Math.max(10, Math.round(
                       Math.min(parent.width, parent.height) * 0.42))
                   font.weight: Font.Bold
                   opacity: iconImg.status === Image.Loading ? 0.8 : 1
                   Accessible.ignored: true }
            GlassIcon { objectName: "fallbackGlyph"
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: appTile._initial === ""
                           ? (parent.height - height) / 2
                           : parent.height - height
                             - Math.max(3, parent.height * 0.07)
                        name: "store"
                        width: Math.max(8, Math.min(parent.width,
                            parent.height) * 0.24)
                        height: width
                        color: Qt.rgba(1, 1, 1, 0.85)
                        opacity: appTile._pulse
                        Accessible.ignored: true }
        }
        Image { id: iconImg; objectName: "iconImage"
                anchors.fill: parent
                source: appTile.iconSource
                // Decode at tile size x DPR, capped (F6), not a
                // fixed 256 for every 52/56/88 tile.
                sourceSize.width: Math.min(256, Math.max(1, Math.round(
                    appTile.width * Screen.devicePixelRatio)))
                sourceSize.height: Math.min(256, Math.max(1, Math.round(
                    appTile.height * Screen.devicePixelRatio)))
                fillMode: Image.PreserveAspectFit
                asynchronous: true; cache: true
                smooth: true; mipmap: true
                visible: false
                Accessible.ignored: true }
        // The icon paints clipped to the rounded tile inset by the
        // hairline, so opaque square icons keep rounded corners
        // (F2); crossfades in on Ready, instant under Reduce
        // Motion (F5). Alpha is sampled once per source (F3);
        // remote icons that cannot be sampled are assumed painted.
        Canvas { id: iconCanvas; objectName: "iconCanvas"
                 anchors.fill: parent
                 opacity: appTile._iconShown ? 1 : 0
                 Behavior on opacity { NumberAnimation {
                     duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
                 Accessible.ignored: true
                 onImageLoaded: requestPaint()
                 onPaint: {
                     var ctx = getContext("2d")
                     ctx.clearRect(0, 0, width, height)
                     if (!appTile.iconSource
                             || !isImageLoaded(appTile.iconSource)) return
                     var iw = iconImg.implicitWidth
                     var ih = iconImg.implicitHeight
                     if (iw <= 0 || ih <= 0) return
                     var s = Math.min(Math.max(1, width - 2) / iw,
                                      Math.max(1, height - 2) / ih)
                     var dw = iw * s, dh = ih * s
                     var r = Math.max(0, appTile._r - 1)
                     ctx.save(); ctx.beginPath()
                     ctx.moveTo(1 + r, 1)
                     ctx.lineTo(width - 1 - r, 1)
                     ctx.arcTo(width - 1, 1, width - 1, 1 + r, r)
                     ctx.lineTo(width - 1, height - 1 - r)
                     ctx.arcTo(width - 1, height - 1, width - 1 - r,
                               height - 1, r)
                     ctx.lineTo(1 + r, height - 1)
                     ctx.arcTo(1, height - 1, 1, height - 1 - r, r)
                     ctx.lineTo(1, 1 + r)
                     ctx.arcTo(1, 1, 1 + r, 1, r)
                     ctx.closePath(); ctx.clip()
                     ctx.drawImage(appTile.iconSource,
                                   (width - dw) / 2, (height - dh) / 2,
                                   dw, dh)
                     ctx.restore()
                     if (appTile._checkedSource !== appTile.iconSource) {
                         var blank = false
                         try {
                             var data = ctx.getImageData(0, 0, width,
                                                         height).data
                             var maxA = 0
                             for (var i = 3; i < data.length; i += 16) {
                                 if (data[i] > maxA) maxA = data[i]
                                 if (maxA >= 24) break
                             }
                             blank = maxA < 24
                         } catch (e) { blank = false }
                         appTile._checkedSource = appTile.iconSource
                         appTile._iconBlank = blank
                         appTile._iconChecked = true
                     }
                 } }
        // Hairline above the icon, rounded (F2).
        Rectangle { anchors.fill: parent; radius: appTile._r
                    color: "transparent"
                    border.width: 1; border.color: Theme.hairline
                    Accessible.ignored: true }
    }
    component ProgressRing: Item {
        property int value: -1
        // AT verb per call site (busyLabel); the install sheet's
        // "Downloading" is only the default (testing404 F3).
        property string label: qsTr("Downloading")
        readonly property int shownValue: value < 0 ? -1
                                          : Math.min(100, value)
        readonly property bool spinning: value < 0 && !Theme.reduceMotion
                                         && visible && enabled
        width: 44; height: 44
        opacity: enabled ? 1 : 0.45
        // Determinate / Reduce Motion / hidden / disabled all leave
        // the arc at the top, never frozen at a spin angle (F1/F4).
        onSpinningChanged: if (!spinning) ring.rotation = 0
        onValueChanged: ring.requestPaint()
        onEnabledChanged: ring.requestPaint()
        Canvas { id: ring; anchors.fill: parent
            onPaint: {
                const ctx = getContext("2d"); ctx.clearRect(0,0,width,height)
                const d = Math.min(width, height)
                ctx.lineWidth = Math.max(1, Math.min(4, d/8))
                ctx.lineCap = "round"
                const radius = Math.max(0, d/2 - ctx.lineWidth/2 - 2)
                ctx.strokeStyle = Theme.separator
                ctx.beginPath(); ctx.arc(width/2,height/2,radius,0,Math.PI*2); ctx.stroke()
                ctx.strokeStyle = parent.enabled ? Theme.accent
                                                 : Theme.disabledGlyph
                const frac = parent.shownValue >= 0 ? parent.shownValue/100 : 0.3
                ctx.beginPath()
                ctx.arc(width/2,height/2,radius,-Math.PI/2,-Math.PI/2+Math.PI*2*frac)
                ctx.stroke()
            }
            // Theme/accent/contrast flips repaint live, incl. the
            // startup dark-default -> Prefs.dark apply (F2).
            Connections { target: Theme
                          function onDarkChanged() { ring.requestPaint() }
                          function onAccentChanged() { ring.requestPaint() }
                          function onIncreaseContrastChanged() { ring.requestPaint() } }
            RotationAnimation on rotation {
                running: ring.parent.spinning
                from: 0; to: 360; duration: 1100
                loops: Animation.Infinite } }
        Text { textFormat: Text.PlainText; anchors.centerIn: parent
               // Mini rings (34px toolbar) carry no % label, like
               // macOS; larger rings scale it (F5).
               visible: parent.shownValue >= 0
                        && Math.min(parent.width, parent.height) >= 40
               text: parent.shownValue + "%"
               color: parent.enabled ? Theme.text : Theme.disabledText
               font.family: Theme.font
               font.pixelSize: Math.max(8, Math.round(
                   Math.min(parent.width, parent.height) * 10 / 44))
               font.weight: Font.DemiBold }
        // Swallow left clicks so the surface behind a busy ring is
        // not activated; wheel still reaches the scroller (F6).
        MouseArea { anchors.fill: parent
                    acceptedButtons: Qt.LeftButton }
        Accessible.role: Accessible.ProgressBar
        Accessible.name: label
        Accessible.description: shownValue >= 0
            ? qsTr("%1 percent complete").arg(shownValue)
            : qsTr("In progress")
    }
    component GetPill: Rectangle {
        property string label: qsTr("Get")
        property string appName: "" // batch967 F8: "Install <app>"
        property bool enabled: true
        property bool danger: false
        signal clicked()
        width: Math.max(64, pillText.implicitWidth + 28)
        height: Theme.buttonH; radius: Theme.radiusButton
        border.width: activeFocus && enabled ? 1 : 1
        border.color: activeFocus && enabled ? Theme.focusRing : Theme.separator
        activeFocusOnTab: enabled
        Keys.onSpacePressed: if (enabled) clicked()
        Keys.onReturnPressed: if (enabled) clicked()
        Keys.onEnterPressed: if (enabled) clicked()
        // Disabled desaturates (Theme tokens), never blanket opacity.
        color: !enabled ? Theme.disabledCapsule
               : pillArea.containsMouse ? Theme.capsuleHover
               : Theme.capsule
        Text { textFormat: Text.PlainText; id: pillText; anchors.centerIn: parent; text: parent.label
               color: !parent.enabled ? Theme.disabledText
                      : parent.danger ? Theme.dangerText
                      : Theme.accentText
               font.family: Theme.font
               font.pixelSize: Theme.fontSize; font.weight: Font.DemiBold }
        scale: pillArea.pressed && enabled && !Theme.reduceMotion
               ? Theme.pressScale : 1
        Behavior on scale { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.pressMs
            easing.type: Easing.OutCubic } }
        Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
        MouseArea { id: pillArea; anchors.fill: parent; hoverEnabled: true
                    enabled: parent.enabled
                    onClicked: { parent.forceActiveFocus(); parent.clicked() } }
        Accessible.role: Accessible.Button
        Accessible.name: appName.length > 0
            ? label + " " + appName : label
        Accessible.focusable: enabled
        Accessible.onPressAction: if (enabled) clicked()
    }
    component InfoRow: Item {
        property string label: ""
        property string value: ""
        property bool last: false
        width: parent ? parent.width : 400
        implicitHeight: Math.max(38, valueText.implicitHeight + 18)
        Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 14
               anchors.verticalCenter: parent.verticalCenter; width: 110
               text: parent.label; color: Theme.muted; font.family: Theme.font
               elide: Text.ElideRight
               font.pixelSize: Theme.fontSize }
        Text { textFormat: Text.PlainText; id: valueText
               anchors.left: parent.left; anchors.leftMargin: 132
               anchors.right: parent.right; anchors.rightMargin: 14
               anchors.verticalCenter: parent.verticalCenter
               text: parent.value; color: Theme.text; font.family: Theme.font
               font.pixelSize: Theme.fontSize; wrapMode: Text.Wrap
               horizontalAlignment: Text.AlignRight }
        Rectangle { visible: !parent.last; anchors.bottom: parent.bottom
                    anchors.left: parent.left; anchors.leftMargin: 14
                    anchors.right: parent.right; height: 1; color: Theme.separator }
    }
    // Content ground is GlassWindow's pure surface (white
    // light / charcoal dark), cut out under the sidebar so
    // only the sidebar is transparent (Pratik Dec 20). No
    // black shadow slab under the floating sidebar either.
    // ---- Integrated sidebar (flush, full height) ----
    // Material is the shared GlassSidebar/Theme.sidebarGlass
    // (sidebar-edges lane owns it); Store adds no overlay of
    // its own -- the old scrollEdge frost darkened the top of
    // the pane over the search field for no scrolling content.
    GlassSidebar { id: sidebar; z: 2
        color: Theme.sidebarGlass // only transparent pane (Pratik Dec 20)
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: win.sidebarOpen ? Theme.sidebarWidth : 0
        visible: width > 1; clip: true
        Behavior on width { NumberAnimation { duration: Theme.sidebarAnimMs
                                              easing.type: Easing.OutCubic } }
        Column { anchors.fill: parent; anchors.leftMargin: 10
                 anchors.rightMargin: 10; anchors.topMargin: 12
                 anchors.bottomMargin: 12; spacing: 2
            Item { width: parent.width; height: 30
                TrafficLights { anchors.left: parent.left; anchors.leftMargin: 4
                                anchors.verticalCenter: parent.verticalCenter
                                onCloseClicked: win.close()
                                onMinimiseClicked: win.showMinimized()
                                onZoomClicked: win.toggleMaximised() }
                }
            // Clear of the traffic + sidebar-toggle row above:
            // the toggle must not mix into the search capsule.
            Item { width: 1; height: 16 }
            // Search capsule
            Rectangle { width: parent.width; height: Theme.searchHeight; radius: Theme.radiusCapsule
                color: Theme.capsule // batch967 F10 token
                border.width: query.activeFocus ? 1 : 1
                border.color: query.activeFocus ? Theme.focusRing : Theme.hairline
                Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
                Behavior on border.color { ColorAnimation { duration: Theme.hoverMs } }
                GlassIcon { name: "search"; width: 14; height: 14
                            anchors.left: parent.left; anchors.leftMargin: 9
                            anchors.verticalCenter: parent.verticalCenter
                            color: Theme.muted }
                TextInput { id: query; anchors.fill: parent
                            anchors.leftMargin: 30
                            anchors.rightMargin: query.text.length > 0 ? 34 : 10
                            verticalAlignment: TextInput.AlignVCenter; clip: true
                            color: Theme.text; font.family: Theme.font
                            font.pixelSize: Theme.fontSize
                            selectionColor: Theme.selection
                            selectedTextColor: Theme.text
                            Accessible.role: Accessible.EditableText
                            Accessible.name: qsTr("Search apps")
                            maximumLength: 128
                            Keys.onEscapePressed: {
                                win.clearSearch(true)
                                scroller.forceActiveFocus() }
                            onAccepted: win.submitSearch() }
                Text { textFormat: Text.PlainText; visible: query.text.length === 0
                       anchors.left: parent.left; anchors.leftMargin: 30
                       anchors.right: parent.right; anchors.rightMargin: 10
                       elide: Text.ElideRight
                       anchors.verticalCenter: parent.verticalCenter
                       text: qsTr("Search"); color: Theme.muted
                       font.family: Theme.font; font.pixelSize: Theme.fontSize }
                Rectangle { visible: query.text.length > 0
                            anchors.right: parent.right; anchors.rightMargin: 5
                            anchors.verticalCenter: parent.verticalCenter
                            width: 22; height: 22; radius: 11
                            color: clearArea.containsMouse ? Theme.hover : "transparent"
                            border.width: activeFocus ? 1 : 0
                            border.color: Theme.focusRing
                            activeFocusOnTab: visible
                            Keys.onSpacePressed: { win.clearSearch(true)
                                                   query.forceActiveFocus() }
                            Keys.onReturnPressed: { win.clearSearch(true)
                                                    query.forceActiveFocus() }
                            Keys.onEnterPressed: { win.clearSearch(true)
                                                   query.forceActiveFocus() }
                            Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
                            scale: clearArea.pressed && !Theme.reduceMotion
                                   ? Theme.pressScaleIcon : 1
                            Behavior on scale { NumberAnimation {
                                duration: Theme.reduceMotion ? 0 : Theme.pressMs
                                easing.type: Easing.OutCubic } }
                    GlassIcon { anchors.centerIn: parent; name: "x"
                                width: 11; height: 11; color: Theme.muted }
                    MouseArea { id: clearArea; anchors.fill: parent
                                hoverEnabled: true
                                onClicked: { win.clearSearch(true)
                                             query.forceActiveFocus() } }
                    Accessible.role: Accessible.Button
                    Accessible.focusable: true
                    Accessible.name: qsTr("Clear search")
                    Accessible.onPressAction: win.clearSearch(true) } }
            Item { width: 1; height: 10 }
            Repeater { model: [
                    { id: "discover", label: qsTr("Discover"), icon: "star" },
                    { id: "create", label: qsTr("Create"), icon: "pen", cat: "Create" },
                    { id: "work", label: qsTr("Work"), icon: "document", cat: "Work" },
                    { id: "play", label: qsTr("Play"), icon: "play", cat: "Play" },
                    { id: "develop", label: qsTr("Develop"), icon: "wrench", cat: "Develop" },
                    { id: "categories", label: qsTr("Categories"), icon: "grid" },
                    { id: "updates", label: qsTr("Updates"), icon: "download" } ]
                delegate: SidebarItem { id: sideItem; required property var modelData
                    label: sideItem.modelData.label
                    icon: sideItem.modelData.icon
                    selected: win.page === sideItem.modelData.id
                              || (win.page === "detail"
                                  && win.detailFrom === sideItem.modelData.id)
                    badge: sideItem.modelData.id === "updates"
                           && Store.updates.length > 0
                           ? String(Store.updates.length) : ""
                    onClicked: {
                        if (sideItem.modelData.cat)
                            win.openCategory(sideItem.modelData.id,
                                             sideItem.modelData.cat)
                        else {
                            win.syncNav(sideItem.modelData.id)
                            win.page = sideItem.modelData.id
                            if (sideItem.modelData.id === "updates")
                                Store.checkUpdates()
                        }
                    } } }
            Item { width: 1; height: 10 }
            Rectangle { width: parent.width - 16; x: 8; height: 1
                        color: Theme.separator }
            Item { width: 1; height: 10 }
            // Quiet group
            Repeater { model: [
                    { id: "installed", label: qsTr("Installed"), icon: "check" },
                    { id: "system", label: qsTr("System Update"), icon: "gear" },
                    { id: "sources", label: qsTr("Sources"), icon: "globe" },
                    { id: "compat", label: qsTr("Compatibility"), icon: "devices" } ]
                delegate: SidebarItem { id: quietItem; required property var modelData
                    height: 32
                    label: quietItem.modelData.label
                    icon: quietItem.modelData.icon
                    selected: win.page === quietItem.modelData.id
                    badge: quietItem.modelData.id === "system"
                           && Store.systemUpdates.length > 0
                           ? String(Store.systemUpdates.length) : ""
                    onClicked: {
                        win.syncNav(quietItem.modelData.id)
                        win.page = quietItem.modelData.id
                        if (quietItem.modelData.id === "installed") Store.refresh()
                        if (quietItem.modelData.id === "sources") Store.refreshRemotes()
                        if (quietItem.modelData.id === "system") Store.checkSystemUpdates()
                    } } }
        }
    }

    TrafficLights { visible: !win.sidebarOpen; z: 60
                    anchors.left: parent.left; anchors.leftMargin: 14
                    anchors.top: parent.top; anchors.topMargin: 14
                    onCloseClicked: win.close()
                    onMinimiseClicked: win.showMinimised()
                    onZoomClicked: win.toggleMaximised() }
    GlassGroup { x: 78; y: 5; z: 60
        GlassSidebarToggle { sidebarOpen: win.sidebarOpen
            onToggled: win.sidebarOpen = !win.sidebarOpen } }

    // ---- Content ----
    Item { anchors.left: sidebar.right; anchors.right: parent.right
           // Hidden: clear traffic+toggle cluster.
           anchors.leftMargin: win.sidebarOpen ? 0 : 112
           Behavior on anchors.leftMargin { NumberAnimation {
               duration: Theme.springMs; easing.type: Easing.OutCubic } }
           anchors.top: parent.top; anchors.bottom: parent.bottom
        // Fixed header: large title · status · busy / cancel
        Column { id: header; x: Theme.pageMargin; y: 20
                 width: parent.width - Theme.pageMargin * 2; spacing: 4
            Row { width: parent.width; spacing: 12
                // batch642 F5: Back pinned in header, never
                // scrolls away with the detail page.
                GlassNavButtons { showForward: false
                    visible: win.page === "detail"
                    canBack: win.page === "detail"
                    backDestination: win.detailFrom
                    anchors.verticalCenter: parent.verticalCenter
                    onBack: win.closeDetail() }
                GlassTitle { title: win.pageTitle; size: Theme.largeTitle
                             subtitle: win.pageSubtitle
                             width: parent.width
                                    - (busyCluster.visible
                                       ? busyCluster.implicitWidth + 12 : 0) }
                Row { id: busyCluster; spacing: 10
                      visible: Store.busy // batch967 F3: never hide a job
                      anchors.verticalCenter: parent.verticalCenter
                Text { textFormat: Text.PlainText; text: Store.busyLabel; color: Theme.muted
                       anchors.verticalCenter: parent.verticalCenter
                       font.family: Theme.font
                       font.pixelSize: Theme.callout
                       Accessible.role: Accessible.StaticText
                       Accessible.name: text }
                ProgressRing { value: Store.progress
                               label: Store.busyLabel ? Store.busyLabel
                                                      : qsTr("Working\u2026")
                               visible: busyCluster.visible
                               width: 34; height: 34
                               anchors.verticalCenter: parent.verticalCenter }
                GlassGroup { visible: Store.cancellable
                             anchors.verticalCenter: parent.verticalCenter
                    GlassIconButton { icon: "x"; label: qsTr("Cancel")
                                      onClicked: Store.cancel() } } } }
            Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                   visible: !win.browsePage
                            || Store.status.indexOf("failed") >= 0
                            || Store.status.indexOf("timed out") >= 0
                   text: Store.status
                   color: (Store.flatpakAvailable || Store.pacmanAvailable) ? Theme.muted : Theme.dangerText
                   font.family: Theme.font; font.pixelSize: Theme.callout
                   Accessible.role: Accessible.StaticText
                   Accessible.name: text }
            // Offline / metered / queue banner. There is no
            // cached catalogue to label any more (Dec 26).
            Rectangle { width: parent.width; radius: Theme.radiusCard; color: Theme.grouped
                        visible: (Store.connectivityKnown && !Store.online)
                                 || Store.downloadsPausedForMetered
                                 || Store.queuedActions.length > 0
                        height: visible ? bannerRow.implicitHeight + 20 : 0
                Row { id: bannerRow; anchors.left: parent.left
                      anchors.leftMargin: 16; anchors.right: parent.right
                      anchors.rightMargin: 16
                      anchors.verticalCenter: parent.verticalCenter
                      spacing: 10
                    GlassIcon { name: "globe"; width: 16; height: 16
                                anchors.verticalCenter: parent.verticalCenter
                                color: Theme.muted }
                    Text { textFormat: Text.PlainText; width: parent.width - 40
                                  - (Store.queuedActions.length > 0 ? 124 : 0)
                           wrapMode: Text.Wrap
                           anchors.verticalCenter: parent.verticalCenter
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.callout; lineHeight: 1.35
                           text: ((Store.connectivityKnown && !Store.online)
                                      ? qsTr("You're offline. ") : "")
                                 + (Store.downloadsPausedForMetered
                                      ? qsTr("Metered connection — automatic queued retries wait for an unmetered connection (Settings > Apps); anything you tap still runs. ") : "")
                                 + (Store.queuedActions.length > 0
                                      ? qsTr("%1 action(s) queued — not installed or updated yet.")
                                            .arg(Store.queuedActions.length) : "") }
                    GlassButton { label: qsTr("View Queue")
                                  visible: Store.queuedActions.length > 0
                                  anchors.verticalCenter: parent.verticalCenter
                                  onClicked: win.page = "updates" }
                    GlassButton { label: qsTr("Clear Cache")
                                  visible: Store.resultsFromCache
                                           || Store.updatesFromCache
                                  anchors.verticalCenter: parent.verticalCenter
                                  onClicked: Store.clearCache() } } } }

        Flickable { id: scroller; clip: true
            activeFocusOnTab: true
            Accessible.role: Accessible.Pane
            Accessible.name: win.pageTitle
            Keys.onPageDownPressed:
                contentY = Math.min(contentHeight - height,
                                    contentY + height * 0.9)
            Keys.onPageUpPressed:
                contentY = Math.max(0, contentY - height * 0.9)
            Keys.onHomePressed: contentY = 0
            Keys.onEndPressed:
                contentY = Math.max(0, contentHeight - height)
            Keys.onDownPressed:
                contentY = Math.min(contentHeight - height,
                                    contentY + 48)
            Keys.onUpPressed: contentY = Math.max(0, contentY - 48)
            anchors.left: parent.left; anchors.right: parent.right
            anchors.top: header.bottom; anchors.topMargin: 14
            anchors.bottom: parent.bottom
            contentWidth: width; contentHeight: pageCol.implicitHeight + 40
            // Tabbing cards/rows walked focus below the fold.
            Connections { target: win
                function onActiveFocusItemChanged() {
                    var item = win.activeFocusItem
                    if (!item) return
                    for (var n = item; n; n = n.parent)
                        if (n === pageCol) {
                            var y = item.mapToItem(pageCol, 0, 0).y
                            if (y < scroller.contentY)
                                scroller.contentY = Math.max(0, y - 8)
                            else if (y + item.height
                                     > scroller.contentY + scroller.height)
                                scroller.contentY = y + item.height
                                                    - scroller.height + 8
                            return
                        }
                } }
            Column { id: pageCol; x: Theme.pageMargin
                     width: scroller.width - Theme.pageMargin * 2
                     spacing: Theme.sectionGap
                opacity: 1
                transform: Translate { id: pageShift; x: 0 }
                Connections { target: win; function onPageChanged() {
                    // batch967 F6/F9: new page starts at the top
                    // with the first capped page of rows.
                    scroller.contentY = 0
                    win.visibleResultLimit = 60
                    pageFade.restart()
                    win.visibleResults = 48
                    if (win.page === "updates") {
                        Store.refresh()
                        Store.checkUpdates()
                        Store.checkSystemUpdates()
                    }
                } }
                SequentialAnimation { id: pageFade
                    ParallelAnimation {
                        NumberAnimation { target: pageCol; property: "opacity"
                            from: 0; to: 1; duration: Theme.springMs
                            easing.type: Easing.OutCubic }
                        NumberAnimation { target: pageShift; property: "x"
                            from: 0; to: 0; duration: Theme.springMs
                            easing.type: Easing.OutCubic } } }

                // ---------- Categories chips ----------
                Flow { visible: win.page === "categories"
                       width: parent.width; spacing: 8
                    Repeater { model: Store.categories
                        delegate: GlassButton { id: catBtn
                            required property var modelData
                            label: catBtn.modelData.name; enabled: !Store.busy
                            primary: win.currentCategory === catBtn.modelData.name
                            onClicked: { win.syncNav("categories")
                                         win.currentCategory = catBtn.modelData.name
                                         win.detailApp = null
                                         Store.browseCategory(catBtn.modelData.name) } } } }

                Flow { visible: win.page === "discover" && Store.recentSearches.length > 0
                       width: parent.width; spacing: 8
                    Text { textFormat: Text.PlainText; text: qsTr("Recent"); color: Theme.muted
                           font.family: Theme.font; font.pixelSize: Theme.callout
                           font.weight: Font.DemiBold }
                    Repeater { model: Store.recentSearches
                        delegate: GlassButton { id: recentBtn
                            required property string modelData
                            label: recentBtn.modelData; enabled: !Store.busy
                            onClicked: { query.text = recentBtn.modelData
                                         win.submitSearch() } } }
                    GlassButton { label: qsTr("Clear")
                                  onClicked: Store.clearRecentSearches() } }
                // ---------- Results (Discover + categories) ----------
                Column { visible: win.browsePage; width: parent.width; spacing: 6
                    Row { width: parent.width; spacing: 12
                        Column { width: parent.width; spacing: 2
                            Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                                   text: win.page === "discover"
                                         ? qsTr("Apps")
                                         : (win.currentCategory
                                            ? win.currentCategory + qsTr(" apps")
                                            : qsTr("Pick a category"))
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.title2
                                   font.weight: Font.Bold }
                            Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                                   text: win.displayResults.length > 0
                                         ? qsTr("%1 apps").arg(win.displayResults.length)
                                         : Store.busy ? qsTr("Apps will appear here")
                                         : !Store.pacmanAvailable && !Store.flatpakAvailable
                                           ? qsTr("No app sources are available on this computer, so there's nothing to show yet.")
                                           : Store.connectivityKnown && !Store.online
                                             ? qsTr("You're offline — no saved results for this view. Search can still check the catalogue already on this computer.")
                                             : qsTr("No apps found")
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout } }
                    }
                    Item { width: 1; height: 6 }
                    Flow { width: parent.width; spacing: 16
                    Repeater { id: resultsRepeater
                        model: win.displayResults.slice(
                            0, win.visibleResultLimit)
                        delegate: Item { id: row; required property var modelData
                            required property int index
                            // Two columns: three elided even short
                            // app names beside the Get pill.
                            width: Math.max(240, (pageCol.width - 16) / 2)
                            height: 84
                            Rectangle { anchors.fill: parent
                                        radius: Theme.radiusMedia
                                color: rowArea.pressed ? Theme.selection
                                       : rowArea.containsMouse
                                          ? Theme.hover : "transparent"
                                border.width: row.activeFocus ? 1 : 0
                                border.color: Theme.focusRing
                                Behavior on color { ColorAnimation {
                                    duration: Theme.hoverMs } } }
                            activeFocusOnTab: true
                            Keys.onSpacePressed: win.openDetail(row.modelData)
                            Keys.onReturnPressed: win.openDetail(row.modelData)
                            Keys.onEnterPressed: win.openDetail(row.modelData)
                            // batch967 F6: arrow-grid (2 columns,
                            // RTL-aware), Home/End/Page, type-ahead,
                            // Menu key opens the row menu (F7).
                            Keys.onRightPressed:
                                win.focusResult(row.index
                                    + (LayoutMirroring.enabled ? -1 : 1))
                            Keys.onLeftPressed:
                                win.focusResult(row.index
                                    + (LayoutMirroring.enabled ? 1 : -1))
                            Keys.onDownPressed:
                                win.focusResult(row.index + 2)
                            Keys.onUpPressed:
                                win.focusResult(row.index - 2)
                            Keys.onHomePressed: win.focusResult(0)
                            Keys.onEndPressed: win.focusResult(
                                win.displayResults.length - 1)
                            Keys.onPageDownPressed:
                                win.focusResult(row.index + 10)
                            Keys.onPageUpPressed:
                                win.focusResult(row.index - 10)
                            Keys.onMenuPressed:
                                win.openAppMenu(row.modelData, "app",
                                    row.mapToItem(null, 0, row.height).x,
                                    row.mapToItem(null, 0, row.height).y)
                            Keys.onPressed: event => {
                                if (event.text.length === 1
                                        && event.text > " "
                                        && !(event.modifiers
                                             & Qt.ControlModifier)) {
                                      visible: row.modelData.installed
                                               || win.installable(row.modelData)
                                    win.typeAhead(event.text)
                                    event.accepted = true
                                } }
                            Accessible.role: Accessible.Button
                            Accessible.name: row.modelData.name
                                + (row.modelData.developer
                                   ? ", " + row.modelData.developer : "")
                                + ", " + win.sourceLabel(row.modelData)
                                + (row.modelData.installed
                                   ? qsTr(", installed") : "")
                            Accessible.description:
                                row.modelData.description
                                || qsTr("Press to open details.")
                            Accessible.focusable: true
                            Accessible.onPressAction: win.openDetail(row.modelData)
                            AppTile { x: 8; y: 14; name: row.modelData.name
                                      iconSource: row.modelData.iconSource || "" }
                            Column { anchors.left: parent.left; anchors.leftMargin: 64
                                     anchors.right: parent.right
                                     anchors.rightMargin: 84; y: 16; spacing: 3
                                Row { spacing: 8
                                    Text { textFormat: Text.PlainText; width: Math.min(implicitWidth,
                                               Math.max(60, parent.parent.width
                                                   - (laneBadge.visible
                                                      ? laneBadge.width + 8 : 0)))
                                           elide: Text.ElideRight
                                           // batch881: catalog name/description/developer are third-party
                                           // AppStream strings -- PlainText only, never AutoText markup fetch.
                                           text: row.modelData.name
                                           color: Theme.text; font.family: Theme.font
                                           font.pixelSize: Theme.title3
                                           font.weight: Font.DemiBold }
                                    LaneBadge { id: laneBadge
                                                visible: laneBadge.canonicalLane !== ""
                                                         && laneBadge.canonicalLane !== "Linux"
                                                lane: row.modelData.lane
                                                score: row.modelData.score
                                                anchors.verticalCenter: parent.verticalCenter } }
                                Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                                       text: row.modelData.description
                                             ? row.modelData.description
                                             : (row.modelData.developer || "")
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.callout } }
                            GetPill { anchors.right: parent.right
                                      anchors.rightMargin: 8; y: 14
                                      appName: row.modelData.name
                                      label: row.modelData.installed
                                             ? (win.updateFor(row.modelData)
                                                ? qsTr("Update")
                                                : qsTr("Installed"))
                                             : Store.connectivityKnown && !Store.online
                                             ? qsTr("Queue") : qsTr("Install")
                                      enabled: !Store.busy
                                          && win.installable(row.modelData)
                                          && (!row.modelData.installed
                                              || !!win.updateFor(row.modelData))
                                      onClicked: row.modelData.installed
                                          ? win.doUpdate(row.modelData)
                                          : win.askInstall(row.modelData) }
                            Rectangle {
                                        anchors.bottom: parent.bottom
                                        anchors.left: parent.left
                                        anchors.leftMargin: 64
                                        anchors.right: parent.right; height: 1
                                        color: Theme.separator }
                            // Whole row is the click target (Get
                            // pill sits above and keeps its own
                            // click): opens the detail page.
                            GlassTooltip {
                                text: row.modelData.name
                                    + (row.modelData.description
                                       ? " — " + row.modelData.description
                                       : "")
                                shown: rowArea.containsMouse }
                            MouseArea { id: rowArea; anchors.fill: parent; z: -1
                                        hoverEnabled: true
                                        acceptedButtons: Qt.LeftButton
                                            | Qt.RightButton
                                            | Qt.MiddleButton
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: mouse => {
                                            row.forceActiveFocus()
                                            if (mouse.button
                                                    === Qt.RightButton) {
                                                const p = row.mapToItem(
                                                    null, mouse.x, mouse.y)
                                                win.openAppMenu(
                                                    row.modelData, "app",
                                                    p.x, p.y)
                                            } else
                                                win.openDetail(row.modelData)
                                        } } } } }
                    GlassButton {
                        visible: win.displayResults.length
                                 > win.visibleResultLimit
                        label: qsTr("Show More (%1 of %2)")
                            .arg(win.visibleResultLimit)
                            .arg(win.displayResults.length)
                        onClicked: win.visibleResultLimit += 60 }
                    GlassButton { label: qsTr("Show More")
                                  visible: win.visibleResults
                                           < win.displayResults.length
                                  anchors.horizontalCenter: parent.horizontalCenter
                                  onClicked: win.visibleResults += 48 }
                    Item { width: parent.width
                           height: emptyResults.visible ? emptyResults.implicitHeight : 0
                        EmptyState { id: emptyResults; anchors.horizontalCenter: parent.horizontalCenter
                                     visible: win.displayResults.length === 0
                                              && !Store.loadingResults
                                              && win.browsePage
                                     icon: "store"
                                     title: win.rawResultCount > 0
                                            && win.displayResults.length === 0
                                            ? qsTr("Everything here is already installed")
                                            : win.page === "categories"
                                            && !win.currentCategory
                                            ? qsTr("Pick a category")
                                            : win.currentCategory
                                              && win.browsePage
                                              && win.page !== "discover"
                                              ? qsTr("No apps found")
                                              : qsTr("Find an app")
                                     detail: win.rawResultCount > 0
                                             && win.displayResults.length === 0
                                             ? qsTr("Apps already on this computer live under Updates — Discover only shows apps you don't have yet.")
                                             : win.currentCategory
                                             && win.browsePage
                                             && win.page !== "discover"
                                             ? qsTr("Nothing in %1 matched. Try a search in the sidebar instead.").arg(win.currentCategory)
                                             : qsTr("Search in the sidebar — real Arch repository packages plus your Flatpak remotes. Prefix a search with aur: for the AUR (labelled, builds from source).") }
                    } }

                // ---------- App detail page ----------
                Column { visible: win.page === "detail" && win.detailApp !== null
                         width: parent.width; spacing: 14
                    Row { width: parent.width; spacing: 16
                        AppTile { width: 88; height: 88
                                  name: win.detailApp ? win.detailApp ? win.detailApp.name : "" : ""
                                  iconSource: win.detailApp
                                              ? ((win.detailApp || {}).iconSource || "") : "" }
                        Column { width: parent.width - 104 - 148; spacing: 4
                                 anchors.verticalCenter: parent.verticalCenter
                            Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                                   text: win.detailApp ? win.detailApp ? win.detailApp.name : "" : ""
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.title1
                                   font.weight: Font.Bold }
                            Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                                   text: win.detailApp
                                         ? ((win.detailApp || {}).description || "") : ""
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout }
                            Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                                   visible: !!((win.detailApp || {}).developer)
                                   text: (win.detailApp || {}).developer || ""
                                   color: Theme.accentText; font.family: Theme.font
                                   font.pixelSize: Theme.callout } } }
                    Column { width: parent.width; spacing: 10
                    Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.fontSize; lineHeight: 1.35
                           text: (win.detailApp || {}).longDescription
                                 || (win.detailApp || {}).description
                                 || (win.detailApp || {}).appId || "" }
                    Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                           visible: !!((win.detailApp || {}).developer
                                       || (win.detailApp || {}).license
                                       || (win.detailApp || {}).homepage)
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout
                           text: [(win.detailApp || {}).developer,
                                  (win.detailApp || {}).license,
                                  (win.detailApp || {}).homepage]
                                 .filter(function(x) { return !!x })
                                 .join(" · ") }
                    Flow { width: parent.width; spacing: 6
                           visible: !!((win.detailApp || {}).categories
                                       && (win.detailApp || {}).categories.length > 0)
                        Repeater { model: (win.detailApp || {}).categories || []
                            Rectangle { id: catChip
                                required property string modelData
                                width: catChipText.implicitWidth + 18
                                height: 22; radius: 11
                                color: Theme.capsule // batch967 F10
                                Text { textFormat: Text.PlainText; id: catChipText
                                       anchors.centerIn: parent
                                       text: catChip.modelData
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.subhead
                                       font.weight: Font.DemiBold } } } }
                    Flickable { id: shotFlick
                                width: parent.width; height: 212
                                activeFocusOnTab: true
                                Accessible.role: Accessible.Pane
                                Accessible.name: qsTr("Screenshots")
                                Keys.onRightPressed: contentX =
                                    Math.min(contentWidth - width,
                                             contentX + 332)
                                Keys.onLeftPressed: contentX =
                                    Math.max(0, contentX - 332)
                                Keys.onHomePressed: contentX = 0
                                Keys.onEndPressed: contentX =
                                    Math.max(0, contentWidth - width)
                                visible: !!((win.detailApp || {}).screenshots
                                            && (win.detailApp || {}).screenshots.length > 0)
                                clip: true
                                contentWidth: shotRow.implicitWidth
                                contentHeight: height
                                flickableDirection: Flickable.HorizontalFlick
                        Row { id: shotRow; spacing: 12; height: 212
                            Repeater { model: (win.detailApp || {}).screenshots || []
                                Column { id: shotCol
                                    required property var modelData
                                    spacing: 4; width: 320
                                    Rectangle { width: 320; height: 180
                                                radius: Theme.radiusMedia; clip: true
                                                color: Theme.grouped
                                        Image { id: shotImg
                                                anchors.fill: parent
                                                source: shotCol.modelData.thumbnail
                                                        || shotCol.modelData.url
                                                sourceSize.width: 640
                                                sourceSize.height: 360
                                                fillMode: Image.PreserveAspectCrop
                                                asynchronous: true; cache: true }
                                        Text { textFormat: Text.PlainText; anchors.centerIn: parent
                                               visible: shotImg.status !== Image.Ready
                                               text: qsTr("Screenshot unavailable")
                                               color: Theme.muted
                                               font.family: Theme.font
                                               font.pixelSize: Theme.subhead } }
                                    Text { textFormat: Text.PlainText; width: parent.width
                                           elide: Text.ElideRight
                                           text: shotCol.modelData.caption || ""
                                           color: Theme.muted
                                           font.family: Theme.font
                                           font.pixelSize: Theme.caption } } } } }
                    Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                           visible: !!((win.detailApp || {}).metadataNote)
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.caption
                           text: (win.detailApp || {}).metadataNote || "" }
                    GroupedSection { width: parent.width
                                     title: qsTr("Information")
                        InfoRow { label: qsTr("Developer")
                                  value: (win.detailApp || {}).developer || qsTr("Not listed") }
                        InfoRow { label: qsTr("Version")
                                  value: (win.detailApp || {}).version || qsTr("Not listed") }
                        InfoRow { label: qsTr("Category")
                                  value: ((win.detailApp || {}).categories || []).join(", ") || qsTr("Not listed") }
                        InfoRow { label: qsTr("License")
                                  value: (win.detailApp || {}).license || qsTr("Not listed") }
                        InfoRow { label: qsTr("Source")
                                  value: win.sourceLabel(win.detailApp) }
                        InfoRow { label: qsTr("Website"); last: true
                                  value: (win.detailApp || {}).homepage || qsTr("Not listed") } }
                    Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                           visible: !win.installable(win.detailApp)
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout
                           text: win.installNote(win.detailApp) }
                    GlassButton { label: qsTr("Open Website")
                        visible: /^https?:\/\//.test(
                            (win.detailApp || {}).homepage || "")
                        onClicked: Qt.openUrlExternally(
                            (win.detailApp || {}).homepage) }
                    Row { spacing: 8
                        GetPill { enabled: !Store.busy
                                && win.installable(win.detailApp)
                            appName: (win.detailApp || {}).name || ""
                            label: (win.detailApp || {}).installed
                                   ? (win.updateFor(win.detailApp)
                                      ? qsTr("Update")
                                      : qsTr("Reinstall"))
                                   : Store.connectivityKnown && !Store.online
                                   ? qsTr("Queue") : qsTr("Install")
                            onClicked: (win.detailApp || {}).installed
                                ? (win.updateFor(win.detailApp)
                                   ? win.doUpdate(win.detailApp)
                                   : win.askReinstall(win.detailApp))
                                : win.askInstall(win.detailApp) }
                        GlassButton { label: qsTr("Open")
                            visible: !!(win.detailApp || {}).installed
                                && win.sourceOf(win.detailApp) === "Flatpak"
                            enabled: !Store.busy
                            onClicked: Store.launchApp((win.detailApp || {}).appId) }
                        GlassButton { label: qsTr("Permissions")
                            onClicked: win.showPermissionsFor(
                                win.detailApp,
                                !!(win.detailApp || {}).installed) }
                        GlassButton { label: qsTr("Remove"); danger: true
                            visible: !!(win.detailApp || {}).installed
                            enabled: !Store.busy
                            onClicked: win.askRemoveApp(win.detailApp) } }
                    Row { visible: Store.busy; spacing: 12
                        ProgressRing { value: Store.progress
                                       label: Store.busyLabel ? Store.busyLabel
                                                              : qsTr("Working\u2026")
                                       visible: Store.busy }
                        Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter
                               text: Store.busyLabel; color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.callout } }
                    }
                }

                // ---------- Installed ----------
                Column { visible: win.page === "installed"
                         width: parent.width; spacing: 6
                    Repeater { model: Store.installed.slice(
                            0, win.visibleResultLimit)
                        delegate: Item { id: instRow; required property var modelData
                            width: pageCol.width; height: 68
                            activeFocusOnTab: true
                            Rectangle { anchors.fill: parent
                                color: "transparent"
                                border.width: parent.activeFocus ? 1 : 0
                                border.color: Theme.focusRing
                                radius: Theme.radiusMedia }
                            Accessible.role: Accessible.ListItem
                            Accessible.name: instRow.modelData.name + ", " + win.sourceLabel(instRow.modelData)
                            Accessible.description: instRow.modelData.developer || instRow.modelData.description || ""
                            Accessible.focusable: true
                            Keys.onSpacePressed: win.openDetail(instRow.modelData)
                            Keys.onReturnPressed: win.openDetail(instRow.modelData)
                            Keys.onEnterPressed: win.openDetail(instRow.modelData)
                            Keys.onMenuPressed: win.openAppMenu(instRow.modelData, "app", instRow.mapToItem(null, 0, instRow.height).x, instRow.mapToItem(null, 0, instRow.height).y)
                            AppTile { x: 8; anchors.verticalCenter: parent.verticalCenter
                                      name: instRow.modelData.name
                                      iconSource: instRow.modelData.iconSource || "" }
                            Column { anchors.left: parent.left; anchors.leftMargin: 72
                                     anchors.right: instBtns.left
                                     anchors.rightMargin: 12
                                     anchors.verticalCenter: parent.verticalCenter
                                     spacing: 2
                                Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                                       text: instRow.modelData.name + "  "
                                             + instRow.modelData.version
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: Theme.title3
                                       font.weight: Font.DemiBold }
                                Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                                       text: instRow.modelData.developer
                                             || instRow.modelData.description || ""
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.callout } }
                            Row { id: instBtns; anchors.right: parent.right
                                  anchors.verticalCenter: parent.verticalCenter
                                  spacing: 8
                                GetPill { enabled: !Store.busy
                                    appName: instRow.modelData.name
                                    label: qsTr("Open")
                                    visible: win.sourceOf(instRow.modelData) === "Flatpak"
                                    onClicked: Store.launchApp(instRow.modelData.appId) }
                                GetPill { enabled: !Store.busy
                                    appName: instRow.modelData.name
                                    label: qsTr("Update")
                                    visible: !!win.updateFor(instRow.modelData)
                                    onClicked: win.doUpdate(instRow.modelData) }
                                GlassButton { label: qsTr("Permissions")
                                    onClicked: win.showPermissionsFor(instRow.modelData, true) }
                                GetPill { enabled: !Store.busy
                                          && win.installable(instRow.modelData)
                                    appName: instRow.modelData.name
                                    label: qsTr("Reinstall")
                                    onClicked: win.askReinstall(
                                        instRow.modelData) } }
                            GlassTooltip {
                                text: instRow.modelData.name
                                    + (instRow.modelData.description
                                       ? " — " + instRow.modelData.description : "")
                                shown: instArea.containsMouse }
                            MouseArea { id: instArea; anchors.fill: parent
                                z: -1; hoverEnabled: true
                                acceptedButtons: Qt.LeftButton
                                    | Qt.RightButton | Qt.MiddleButton
                                onClicked: mouse => {
                                    instRow.forceActiveFocus()
                                    if (mouse.button === Qt.RightButton) {
                                        const p = instRow.mapToItem(
                                            null, mouse.x, mouse.y)
                                        win.openAppMenu(instRow.modelData,
                                                        "app", p.x, p.y)
                                    } else win.openDetail(instRow.modelData)
                                } }
                            Rectangle { anchors.bottom: parent.bottom
                                        anchors.left: parent.left
                                        anchors.leftMargin: 64
                                        anchors.right: parent.right; height: 1
                                        color: Theme.separator } } }
                    GlassButton {
                        visible: Store.installed.length
                                 > win.visibleResultLimit
                        label: qsTr("Show More (%1 of %2)")
                            .arg(win.visibleResultLimit)
                            .arg(Store.installed.length)
                        onClicked: win.visibleResultLimit += 60 }
                    Item { width: parent.width
                           height: emptyInstalled.visible ? emptyInstalled.implicitHeight : 0
                        EmptyState { id: emptyInstalled; anchors.horizontalCenter: parent.horizontalCenter
                                     visible: Store.installed.length === 0 && !Store.busy
                                     icon: "check"; title: qsTr("Nothing installed yet")
                                     detail: qsTr("Apps you install from Discover appear here.") }
                    }
                    // Family sharing (Settings > Family):
                    // other accounts' shared libraries/remotes.
                    Text { textFormat: Text.PlainText; visible: Store.familyShared.length > 0
                           width: parent.width
                           text: qsTr("Shared by family on this computer")
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.title3
                           font.weight: Font.DemiBold }
                    Repeater { model: Store.familyShared.slice(
                            0, win.visibleResultLimit)
                        delegate: Item { id: famRow
                            required property var modelData
                            width: pageCol.width; height: 56
                            activeFocusOnTab: true
                            Rectangle { anchors.fill: parent
                                color: "transparent"
                                border.width: parent.activeFocus ? 1 : 0
                                border.color: Theme.focusRing
                                radius: Theme.radiusMedia }
                            Accessible.role: Accessible.ListItem
                            Accessible.name: famRow.modelData.name
                            Accessible.description: famRow.modelData.appId || famRow.modelData.url || ""
                            Accessible.focusable: true
                            Column { anchors.left: parent.left
                                     anchors.leftMargin: 6
                                     anchors.right: parent.right
                                     anchors.rightMargin: 140
                                     anchors.verticalCenter: parent.verticalCenter
                                     spacing: 2
                                Text { textFormat: Text.PlainText; width: parent.width
                                       elide: Text.ElideRight
                                       text: famRow.modelData.name
                                             + (famRow.modelData.version
                                                ? "  " + famRow.modelData.version : "")
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.title3
                                       font.weight: Font.DemiBold }
                                Text { textFormat: Text.PlainText; width: parent.width
                                       elide: Text.ElideRight
                                       text: (famRow.modelData.kind === "app"
                                              ? qsTr("App library shared by %1 · %2")
                                              : qsTr("App source followed by %1 · %2"))
                                             .arg(famRow.modelData.user)
                                             .arg(famRow.modelData.kind === "app"
                                                  ? famRow.modelData.appId
                                                  : famRow.modelData.url)
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.callout } }
                            GetPill { anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                appName: famRow.modelData.name
                                enabled: !Store.busy
                                label: famRow.modelData.kind === "app"
                                       ? qsTr("Find") : qsTr("Add source")
                                onClicked: {
                                    if (famRow.modelData.kind === "app") {
                                        query.text = famRow.modelData.appId
                                        win.submitSearch()
                                    } else {
                                        Store.addRemote(famRow.modelData.name,
                                                        famRow.modelData.url)
                                    } } }
                            Rectangle { anchors.bottom: parent.bottom
                                        anchors.left: parent.left
                                        anchors.leftMargin: 6
                                        anchors.right: parent.right
                                        height: 1
                                        color: Theme.separator } } }
                    Row { spacing: 8
                        GlassButton { label: qsTr("Install History")
                                      enabled: !Store.busy
                                      onClicked: Store.showHistory() }
                        Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.callout
                               text: qsTr("Verbatim flatpak history, below.") } }
                    Rectangle { visible: Store.jobOutput.length > 0
                                width: parent.width; radius: Theme.radiusMedia; color: Theme.grouped
                                height: Math.min(200, histText.implicitHeight + 28)
                        Flickable { id: histFlick
                                    anchors.fill: parent; anchors.margins: 14
                                    clip: true; contentWidth: width
                                    contentHeight: histText.implicitHeight
                                    activeFocusOnTab: true
                                    Accessible.role: Accessible.Pane
                                    Accessible.name: qsTr("Install history")
                                    Keys.onDownPressed: contentY =
                                        Math.min(contentHeight - height,
                                                 contentY + 48)
                                    Keys.onUpPressed: contentY =
                                        Math.max(0, contentY - 48)
                                    Keys.onPageDownPressed: contentY =
                                        Math.min(contentHeight - height,
                                                 contentY + height * 0.9)
                                    Keys.onPageUpPressed: contentY =
                                        Math.max(0, contentY - height * 0.9)
                                    Keys.onHomePressed: contentY = 0
                                    Keys.onEndPressed: contentY =
                                        Math.max(0, contentHeight - height)
                            Text { textFormat: Text.PlainText; id: histText; width: parent.width
                                   wrapMode: Text.Wrap; text: Store.jobOutput
                                   color: Theme.text; font.family: Theme.monoFont
                                   font.pixelSize: Theme.subhead; lineHeight: 1.4 } } }
                    Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap; color: Theme.muted
                           font.family: Theme.font; font.pixelSize: Theme.callout
                           text: win.leftoverText
                                 || qsTr("Removing an app also deletes its data, after a leftover check.") } }

                // ---------- Updates ----------
                Column { visible: win.page === "updates"
                         width: parent.width; spacing: 16
                    // Queued installs/updates: persisted, labelled as
                    // not done yet, retryable/removable. Flatpak items
                    // also retry automatically when back online.
                    GroupedSection { width: parent.width
                                     visible: Store.queuedActions.length > 0
                                     title: qsTr("Waiting to retry")
                        Repeater { model: Store.queuedActions.slice(
                                0, win.visibleResultLimit)
                            delegate: Item { id: queueRow
                                required property var modelData
                                required property int index
                                width: pageCol.width; implicitHeight: 64
                            activeFocusOnTab: true
                            Rectangle { anchors.fill: parent
                                color: "transparent"
                                border.width: parent.activeFocus ? 1 : 0
                                border.color: Theme.focusRing
                                radius: Theme.radiusMedia }
                            Accessible.role: Accessible.ListItem
                            Accessible.name: queueRow.modelData.label
                            Accessible.description: queueRow.modelData.lastError || qsTr("Waiting to retry")
                            Accessible.focusable: true
                                Column { anchors.left: parent.left
                                         anchors.leftMargin: 14
                                         anchors.right: queueBtns.left
                                         anchors.rightMargin: 12
                                         anchors.verticalCenter: parent.verticalCenter
                                         spacing: 2
                                    Text { textFormat: Text.PlainText; width: parent.width
                                           elide: Text.ElideRight
                                           text: queueRow.modelData.label
                                           color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.fontSize
                                           font.weight: Font.DemiBold }
                                    Text { textFormat: Text.PlainText; width: parent.width
                                           elide: Text.ElideRight
                                           color: Theme.muted
                                           font.family: Theme.font
                                           font.pixelSize: Theme.callout
                                           text: qsTr("Queued %1 · %2 · not installed or updated yet")
                                               .arg(queueRow.modelData.queuedAtText)
                                               .arg(queueRow.modelData.state === "failed"
                                                    ? qsTr("auto-retry gave up — retry manually")
                                                    : (queueRow.modelData.auto
                                                       ? qsTr("retries automatically when online")
                                                       : qsTr("needs your tap (admin authorisation)"))) }
                                    Text { textFormat: Text.PlainText; width: parent.width
                                           elide: Text.ElideRight
                                           visible: !!(queueRow.modelData.lastError)
                                           color: Theme.muted
                                           font.family: Theme.monoFont
                                           font.pixelSize: Theme.caption
                                           text: queueRow.modelData.lastError || "" } }
                                Row { id: queueBtns; spacing: 8
                                      anchors.right: parent.right
                                      anchors.rightMargin: 14
                                      anchors.verticalCenter: parent.verticalCenter
                                    GlassButton { label: qsTr("Retry")
                                                  enabled: !Store.busy
                                                  onClicked: Store.retryQueued(queueRow.modelData.id) }
                                    GlassButton { label: qsTr("Remove")
                                                  danger: true
                                                  enabled: !Store.busy
                                                  onClicked: Store.removeQueued(queueRow.modelData.id) } }
                                Rectangle { visible: queueRow.index < Store.queuedActions.length - 1
                                            anchors.bottom: parent.bottom
                                            anchors.left: parent.left
                                            anchors.leftMargin: 14
                                            anchors.right: parent.right; height: 1
                                            color: Theme.separator } } } }
                    // One button at a time (Dec 22): checking ->
                    // neither; Flatpak updates exist -> Update
                    // All only; otherwise (none / Arch-only /
                    // partial failure) -> Check only.
                    Row { spacing: 8
                        Text { textFormat: Text.PlainText; visible: Store.checkingUpdates
                               text: qsTr("Checking for updates…")
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.callout
                               anchors.verticalCenter: parent.verticalCenter }
                        GlassButton { label: qsTr("Check for Updates")
                                      visible: !Store.checkingUpdates
                                          && (Store.updatesPartial
                                              || Store.updates.filter(r => r.source === "Flatpak").length === 0)
                                      enabled: !Store.busy
                                      onClicked: Store.checkUpdates() }
                        GlassButton { label: qsTr("Update All Flatpak"); primary: true
                                      visible: !Store.checkingUpdates
                                          && !Store.updatesPartial
                                          && Store.updates.filter(r => r.source === "Flatpak").length > 0
                                      enabled: !Store.busy
                                      onClicked: Store.applyUpdates() } }
                    Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout
                           text: Store.updatesCheckedText }
                    Column { width: parent.width; spacing: 6
                        Repeater { model: Store.updates.slice(
                                0, win.visibleResultLimit)
                            delegate: Item { id: updRow; required property var modelData
                                width: pageCol.width; height: 68
                            activeFocusOnTab: true
                            Rectangle { anchors.fill: parent
                                color: "transparent"
                                border.width: parent.activeFocus ? 1 : 0
                                border.color: Theme.focusRing
                                radius: Theme.radiusMedia }
                            Accessible.role: Accessible.ListItem
                            Accessible.name: updRow.modelData.name + ", " + win.sourceLabel(updRow.modelData)
                            Accessible.description: updRow.modelData.version ? qsTr("Version %1").arg(updRow.modelData.version) : ""
                            Accessible.focusable: true
                            Keys.onSpacePressed: win.openDetail(updRow.modelData)
                            Keys.onReturnPressed: win.openDetail(updRow.modelData)
                            Keys.onEnterPressed: win.openDetail(updRow.modelData)
                            Keys.onMenuPressed: win.openAppMenu(updRow.modelData, "app", updRow.mapToItem(null, 0, updRow.height).x, updRow.mapToItem(null, 0, updRow.height).y)
                                AppTile { x: 8; anchors.verticalCenter: parent.verticalCenter
                                          name: updRow.modelData.name
                                          iconSource: updRow.modelData.iconSource || "" }
                                Column { anchors.left: parent.left; anchors.leftMargin: 64
                                         anchors.right: updBtns.left
                                         anchors.rightMargin: 12
                                         anchors.verticalCenter: parent.verticalCenter
                                         spacing: 2
                                    Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                                           text: updRow.modelData.name
                                           color: Theme.text; font.family: Theme.font
                                           font.pixelSize: Theme.title3
                                           font.weight: Font.DemiBold }
                                    Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                                           text: updRow.modelData.version
                                                 ? qsTr("Version %1").arg(updRow.modelData.version) : ""
                                           color: Theme.muted; font.family: Theme.font
                                           font.pixelSize: Theme.callout } }
                                Row { id: updBtns; anchors.right: parent.right; spacing: 8
                                      anchors.verticalCenter: parent.verticalCenter
                                    LaneBadge { lane: "Linux"
                                                anchors.verticalCenter: parent.verticalCenter }
                                    GetPill { enabled: !Store.busy
                                        appName: updRow.modelData.name
                                        label: win.sourceOf(updRow.modelData) === "Flatpak"
                                               ? qsTr("Update") : qsTr("System Update")
                                        anchors.verticalCenter: parent.verticalCenter
                                        onClicked: {
                                            if (win.sourceOf(updRow.modelData) === "Flatpak")
                                                Store.updateApp("Flatpak", updRow.modelData.appId)
                                            else { win.page = "system"; Store.checkSystemUpdates() }
                                        } } }
                                MouseArea { anchors.fill: parent; z: -1
                                    hoverEnabled: true
                                    acceptedButtons: Qt.LeftButton
                                        | Qt.RightButton | Qt.MiddleButton
                                    onClicked: mouse => {
                                        updRow.forceActiveFocus()
                                        if (mouse.button === Qt.RightButton) {
                                            const p = updRow.mapToItem(
                                                null, mouse.x, mouse.y)
                                            win.openAppMenu(updRow.modelData,
                                                            "app", p.x, p.y)
                                        } else win.openDetail(updRow.modelData)
                                    } }
                                Rectangle { anchors.bottom: parent.bottom
                                            anchors.left: parent.left
                                            anchors.leftMargin: 64
                                            anchors.right: parent.right; height: 1
                                            color: Theme.separator } } }
                        GlassButton {
                            visible: Store.updates.length
                                     > win.visibleResultLimit
                            label: qsTr("Show More (%1 of %2)")
                                .arg(win.visibleResultLimit)
                                .arg(Store.updates.length)
                            onClicked: win.visibleResultLimit += 60 }
                        Item { width: parent.width
                               height: emptyUpdates.visible ? emptyUpdates.implicitHeight : 0
                        EmptyState { id: emptyUpdates; anchors.horizontalCenter: parent.horizontalCenter
                                         visible: Store.updates.length === 0 && !Store.busy
                                         icon: "check"
                                         title: Store.updatesPartial
                                                ? qsTr("Couldn't check everything")
                                                : Store.updatesFromCache
                                                  ? qsTr("No updates at last check")
                                                  : qsTr("You're up to date")
                                         detail: Store.updatesPartial
                                                ? qsTr("Part of the update check failed, so whether updates exist is unknown — not \"up to date\". Check again when you're online.")
                                                : Store.updatesFromCache
                                                  ? qsTr("This is the cached list — check again when you're online to be sure.")
                                                  : qsTr("No Arch or Flatpak app updates are available. Arch system updates also appear under System Update.") }
                        } } }


                // ---------- System Update (all Arch-related updates) ----------
                Column { visible: win.page === "system"
                         width: parent.width; spacing: 16
                    GroupedSection { width: parent.width; title: qsTr("Vision system software")
                        Column { width: parent.width; spacing: 6
                                 topPadding: 12; bottomPadding: 12
                                 leftPadding: 14; rightPadding: 14
                            Text { textFormat: Text.PlainText; width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.fontSize; lineHeight: 1.35
                                   text: Store.pacmanAvailable
                                       ? (Store.systemUpdates.length > 0
                                          ? qsTr("%1 Arch update(s)%2 available.").arg(Store.systemUpdates.filter(r => (r.source || "Arch") === "Arch").length).arg(Store.systemUpdates.some(r => r.source === "AUR") ? qsTr(" and %1 AUR update(s) (not applied by Update Now)").arg(Store.systemUpdates.filter(r => r.source === "AUR").length) : "")
                                          : qsTr("No system updates found at the last check."))
                                       : qsTr("System updates aren't available on this computer.") }
                            Text { textFormat: Text.PlainText; width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout; lineHeight: 1.35
                                   text: Store.snapshotStatus }
                            // Failed automatic install (Lane A
                            // Dec 22): honest banner + real Retry.
                            Row { visible: Store.autoUpdateFailed
                                  width: parent.width - 28; spacing: 8
                                Text { textFormat: Text.PlainText; width: parent.width - 110
                                       wrapMode: Text.Wrap
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.callout
                                       lineHeight: 1.35
                                       text: Store.autoUpdateStatus }
                                GlassButton { label: qsTr("Retry")
                                              enabled: !Store.busy
                                              onClicked: Store.retryAutoUpdate() } }
                            Text { textFormat: Text.PlainText; width: parent.width - 28; wrapMode: Text.Wrap
                                   visible: Store.rebootRecommended
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout; lineHeight: 1.35
                                   text: Store.systemUpdates.length > 0
                                       ? qsTr("A restart will be recommended after this update (kernel or core libraries). It is never forced — restart when convenient.")
                                       : qsTr("Restart recommended now — the kernel or core libraries were updated. It is never forced; restart when convenient.") }
                            // One button at a time (Dec 22):
                            // checking -> neither; Arch updates
                            // exist -> Update Now only; none /
                            // AUR-only / partial failure ->
                            // Check only.
                            Row { spacing: 8
                                Text { textFormat: Text.PlainText; visible: Store.checkingSystem
                                       text: qsTr("Checking for updates…")
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.callout
                                       anchors.verticalCenter: parent.verticalCenter }
                                GlassButton { label: qsTr("Check for Updates")
                                              visible: !Store.checkingSystem
                                                  && (Store.systemPartial
                                                      || Store.systemUpdates.filter(r => (r.source || "Arch") === "Arch").length === 0)
                                              enabled: !Store.busy && Store.pacmanAvailable
                                              onClicked: Store.checkSystemUpdates() }
                                GlassButton { primary: true
                                              visible: !Store.checkingSystem
                                                  && !Store.systemPartial
                                                  && Store.systemUpdates.filter(r => (r.source || "Arch") === "Arch").length > 0
                                              enabled: !Store.busy && Store.pacmanAvailable
                                              label: qsTr("Update Now")
                                              onClicked: Store.applySystemUpdate(true) } } } }
                    Column { width: parent.width; spacing: 6
                        Repeater { model: Store.systemUpdates.slice(
                                0, win.visibleResultLimit)
                            delegate: Item { id: sysRow; required property var modelData
                                width: pageCol.width; height: 56
                            activeFocusOnTab: true
                            Rectangle { anchors.fill: parent
                                color: "transparent"
                                border.width: parent.activeFocus ? 1 : 0
                                border.color: Theme.focusRing
                                radius: Theme.radiusMedia }
                            Accessible.role: Accessible.ListItem
                            Accessible.name: sysRow.modelData.name
                            Accessible.description: (sysRow.modelData.source || "Arch") + " " + sysRow.modelData.version
                            Accessible.focusable: true
                                Column { anchors.left: parent.left; anchors.leftMargin: 6
                                         anchors.right: parent.right; anchors.rightMargin: 110
                                         anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                    Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                                           text: sysRow.modelData.name
                                           color: Theme.text; font.family: Theme.font
                                           font.pixelSize: Theme.title3
                                           font.weight: Font.DemiBold }
                                    Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                                           text: (sysRow.modelData.source || "Arch") + " · "
                                                 + sysRow.modelData.version
                                           color: Theme.muted; font.family: Theme.font
                                           font.pixelSize: Theme.callout } }
                                LaneBadge { lane: "Linux"
                                            anchors.right: parent.right
                                            anchors.verticalCenter: parent.verticalCenter }
                                Rectangle { anchors.bottom: parent.bottom
                                            anchors.left: parent.left; anchors.leftMargin: 6
                                            anchors.right: parent.right; height: 1
                                            color: Theme.separator } } }
                        Item { width: parent.width
                               height: emptySystem.visible ? emptySystem.implicitHeight : 0
                            EmptyState { id: emptySystem; anchors.horizontalCenter: parent.horizontalCenter
                                         visible: Store.systemUpdates.length === 0 && !Store.busy
                                         icon: "check"
                                         title: Store.systemFromCache
                                                ? qsTr("No updates at last check")
                                                : qsTr("You're up to date")
                                         detail: Store.systemFromCache
                                                ? qsTr("This is the cached list — check again when you're online to be sure.")
                                                : qsTr("Arch system packages are checked read-only (checkupdates). App updates are under Updates.") } } }
                    Row { visible: Store.busy; spacing: 12
                        ProgressRing { value: Store.progress
                                       label: Store.busyLabel ? Store.busyLabel
                                                              : qsTr("Working\u2026")
                                       visible: Store.busy }
                        Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter
                               text: Store.busyLabel; color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.callout } }
                }

                // ---------- Sources ----------
                Column { visible: win.page === "sources"
                         width: parent.width; spacing: 16
                    Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.fontSize; lineHeight: 1.35
                           text: qsTr("Apps install per-user from these Flatpak sources. Removing a source does not uninstall its apps; it only stops new installs and updates from there.") }
                    GroupedSection { width: parent.width; title: qsTr("Configured sources")
                        Repeater { model: Store.remotes.slice(
                                0, win.visibleResultLimit)
                            delegate: Item { id: srcRow; required property var modelData
                                required property int index
                                width: pageCol.width; implicitHeight: 52
                            activeFocusOnTab: true
                            Rectangle { anchors.fill: parent
                                color: "transparent"
                                border.width: parent.activeFocus ? 1 : 0
                                border.color: Theme.focusRing
                                radius: Theme.radiusMedia }
                            Accessible.role: Accessible.ListItem
                            Accessible.name: srcRow.modelData.name
                            Accessible.description: srcRow.modelData.url
                            Accessible.focusable: true
                            Keys.onMenuPressed: win.openAppMenu(srcRow.modelData, "source", srcRow.mapToItem(null, 0, srcRow.height).x, srcRow.mapToItem(null, 0, srcRow.height).y)
                                Column { anchors.left: parent.left; anchors.leftMargin: 14
                                         anchors.right: removeBtn.left; anchors.rightMargin: 12
                                         anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                    Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                                           text: srcRow.modelData.name; color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.fontSize
                                           font.weight: Font.DemiBold }
                                    Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                                           text: srcRow.modelData.url; color: Theme.muted
                                           font.family: Theme.font
                                           font.pixelSize: Theme.callout } }
                                GlassButton { id: removeBtn; label: qsTr("Remove")
                                              danger: true; enabled: !Store.busy
                                              anchors.right: parent.right
                                              anchors.rightMargin: 14
                                              anchors.verticalCenter: parent.verticalCenter
                                              onClicked: win.askRemoveSource(
                                                  srcRow.modelData.name,
                                                  srcRow.modelData.url) }
                                GlassTooltip { text: srcRow.modelData.url
                                    shown: srcArea.containsMouse }
                                MouseArea { id: srcArea
                                    anchors.fill: parent; z: -1
                                    hoverEnabled: true
                                    acceptedButtons: Qt.RightButton
                                        | Qt.MiddleButton
                                    onClicked: mouse => {
                                        srcRow.forceActiveFocus()
                                        const p = srcRow.mapToItem(
                                            null, mouse.x, mouse.y)
                                        win.openAppMenu(srcRow.modelData,
                                                        "source", p.x, p.y)
                                    } }
                                Rectangle { visible: srcRow.index < Store.remotes.length - 1
                                            anchors.bottom: parent.bottom
                                            anchors.left: parent.left; anchors.leftMargin: 14
                                            anchors.right: parent.right; height: 1
                                            color: Theme.separator } } }
                        Item { width: parent.width
                               // EmptyState is ~140px tall; the
                               // old 64px slot spilled it over the
                               // next section.
                               height: Store.remotes.length === 0
                                       ? emptySources.implicitHeight + 16 : 0
                               visible: Store.remotes.length === 0
                            EmptyState { id: emptySources
                                anchors.centerIn: parent; icon: "globe"
                                title: qsTr("No sources yet")
                                detail: qsTr("Add one below.") } } }
                    GroupedSection { width: parent.width; title: qsTr("Arch repositories (system packages)")
                        Column { width: parent.width; spacing: 4
                                 topPadding: 12; bottomPadding: 12
                                 leftPadding: 14; rightPadding: 14
                            Text { textFormat: Text.PlainText; width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.fontSize
                                   text: Store.pacmanAvailable
                                       ? (Store.archRepos.length > 0
                                          ? Store.archReposText
                                          : qsTr("Reading /etc/pacman.conf…"))
                                       : qsTr("System package repositories aren't available on this computer.") }
                            Text { textFormat: Text.PlainText; width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout; lineHeight: 1.35
                                   text: qsTr("Read-only here — edit /etc/pacman.conf to change repositories. Arch installs ask for admin authorisation and are never a partial upgrade.") } } }
                    GroupedSection { width: parent.width; title: qsTr("AUR (community, unsupported)")
                        Column { width: parent.width; spacing: 4
                                 topPadding: 12; bottomPadding: 12
                                 leftPadding: 14; rightPadding: 14
                            Text { textFormat: Text.PlainText; width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.fontSize; lineHeight: 1.35
                                   text: Store.aurHelper
                                       ? qsTr("Search with the aur: prefix (via %1). AUR packages build from source — always review the PKGBUILD; they are not supported by Arch or Vision.").arg(Store.aurHelper)
                                       : qsTr("No AUR helper (yay/paru) installed — AUR search is unavailable, nothing is faked.") } } }
                    GroupedSection { width: parent.width; title: qsTr("AppStream metadata")
                        Column { width: parent.width; spacing: 8
                                 topPadding: 12; bottomPadding: 12
                                 leftPadding: 14; rightPadding: 14
                            Text { textFormat: Text.PlainText; width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout; lineHeight: 1.35
                                   text: Store.appStreamStatus }
                            Text { textFormat: Text.PlainText; width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout; lineHeight: 1.35
                                   text: qsTr("Names, icons, screenshots and categories are merged from local metainfo files, Flatpak appstream catalogs and app-info caches. Apps without metadata show package data only — nothing is invented.") }
                            GlassButton { label: qsTr("Rescan Metadata")
                                          enabled: !Store.busy
                                          onClicked: Store.refreshAppStream() } } }
                    GroupedSection { width: parent.width; title: qsTr("Connection and cache")
                        Column { width: parent.width; spacing: 8
                                 topPadding: 12; bottomPadding: 12
                                 leftPadding: 14; rightPadding: 14
                            Text { textFormat: Text.PlainText; width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout; lineHeight: 1.35
                                   text: Store.connectivityText }
                            Text { textFormat: Text.PlainText; width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout; lineHeight: 1.35
                                   text: Store.meteredText }
                            Text { textFormat: Text.PlainText; width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout; lineHeight: 1.35
                                   text: Store.offloadStatus }
                            Text { textFormat: Text.PlainText; width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout; lineHeight: 1.35
                                   text: (Store.resultsCacheText
                                              ? Store.resultsCacheText + " " : "")
                                         + Store.updatesCheckedText }
                            Text { textFormat: Text.PlainText; width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout; lineHeight: 1.35
                                   text: qsTr("The last search and update lists are kept on this device so the Store still works offline; they are always labelled with their age. Installs and updates still try when you appear offline; real network failures queue under Updates and retry — Flatpak automatically without giving up, Arch and system updates when you tap Retry.") }
                            GlassButton { label: qsTr("Clear Cache")
                                          enabled: !Store.busy
                                          onClicked: Store.clearCache() } } }
                    GroupedSection { width: parent.width; title: qsTr("Add a Flatpak source")
                        Column { width: parent.width; spacing: 10
                                 topPadding: 12; bottomPadding: 12
                                 leftPadding: 14; rightPadding: 14
                            Row { width: parent.width - 28; spacing: 8
                                GlassTextField { id: srcName; width: 180; height: 36
                                                 placeholder: qsTr("Name (e.g. flathub)") }
                                GlassTextField { id: srcUrl; height: 36
                                                 width: parent.width - srcName.width
                                                        - addSourceBtn.width - 16
                                                 placeholder: qsTr("https://…/repo.flatpakrepo") }
                                GlassButton { id: addSourceBtn; label: qsTr("Add Source"); primary: true
                                              enabled: !Store.busy
                                              anchors.verticalCenter: parent.verticalCenter
                                              onClicked: Store.addRemote(srcName.text, srcUrl.text) } }
                            Text { textFormat: Text.PlainText; width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout
                                   text: qsTr("Only add sources you trust — apps from a source run with the permissions shown at install time.") } } } }
                // ---------- Compatibility ----------
                Column { visible: win.page === "compat"
                         width: parent.width; spacing: 16
                    Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.fontSize; lineHeight: 1.35
                           text: qsTr("Check an installer file before opening it. Vision rates how well it will run and names anything that will block it — Linux apps, Windows .exe/.msi, Android .apk and macOS .app/.dmg.") }
                    Row { width: parent.width; spacing: 8
                        GlassTextField { id: compatPath; height: 36
                                         width: parent.width - checkBtn.width
                                                - routeBtn.width - 16
                                         placeholder: qsTr("~/Downloads/setup.exe")
                                         onAccepted: win.compat =
                                             Store.analyseFile(compatPath.text) }
                        GlassButton { id: checkBtn; label: qsTr("Check"); primary: true
                                      anchors.verticalCenter: parent.verticalCenter
                                      onClicked: win.compat =
                                          Store.analyseFile(compatPath.text) }
                        GlassButton { id: routeBtn; label: qsTr("Install or Open")
                                      anchors.verticalCenter: parent.verticalCenter
                                      enabled: !Store.busy && win.compat !== null
                                               && win.compat.canRoute
                                      onClicked: Store.routeFile(compatPath.text) } }
                    GroupedSection { width: parent.width
                        title: win.compat
                               ? (win.compat.file + " — " + win.compat.lane
                                  + " · " + win.compat.score + "/100 " + win.compat.band
                                  + (win.compat.exists ? " · " + win.compat.size
                                                       : qsTr(" · not found")))
                               : qsTr("Result")
                        InfoRow { label: qsTr("Verdict")
                                  value: win.compat ? win.compat.verdict
                                                    : qsTr("No file checked yet") }
                        InfoRow { label: qsTr("Opens with")
                                  value: win.compat ? win.compat.route : "—" }
                        InfoRow { label: qsTr("Runtime")
                                  value: win.compat
                                      ? (win.compat.tool === "" ? qsTr("Built in")
                                         : win.compat.tool + (win.compat.toolPresent
                                             ? qsTr(" — installed")
                                             : qsTr(" — not installed")))
                                      : "—" }
                        InfoRow { label: qsTr("Score")
                                  value: win.compat
                                      ? win.compat.band + " · " + win.compat.scoreWhy
                                      : "—" }
                        InfoRow { label: qsTr("Blockers")
                                  value: win.compat ? win.compat.blockers : "—" }
                        InfoRow { label: qsTr("Try instead")
                                  visible: !win.compat || win.compat.alternative !== ""
                                  value: win.compat ? win.compat.alternative : "—" }
                        InfoRow { label: qsTr("Why not install"); last: true
                                  visible: !win.compat || !win.compat.canRoute
                                  value: win.compat
                                      ? win.compat.gateReasons.join(" ")
                                      : "—" } }
                    GroupedSection { width: parent.width; title: qsTr("Platforms")
                        Repeater { model: Store.lanes
                            delegate: Item { id: laneRow; required property var modelData
                                required property int index
                                width: pageCol.width; implicitHeight: 44
                            activeFocusOnTab: true
                            Rectangle { anchors.fill: parent
                                color: "transparent"
                                border.width: parent.activeFocus ? 1 : 0
                                border.color: Theme.focusRing
                                radius: Theme.radiusMedia }
                            Accessible.role: Accessible.ListItem
                            Accessible.name: laneRow.modelData.name + ", " + (laneRow.modelData.available ? qsTr("available") : qsTr("not available"))
                            Accessible.description: laneRow.modelData.note
                            Accessible.focusable: true
                                Rectangle { width: 8; height: 8; radius: 4
                                            anchors.left: parent.left
                                            anchors.leftMargin: 14
                                            anchors.verticalCenter: parent.verticalCenter
                                            color: laneRow.modelData.available
                                                   ? Theme.accentText : Theme.off }
                                Column { anchors.left: parent.left
                                         anchors.leftMargin: 34
                                         anchors.right: parent.right
                                         anchors.rightMargin: 14
                                         anchors.verticalCenter: parent.verticalCenter
                                         spacing: 2
                                    Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                                           text: laneRow.modelData.name + " · "
                                                 + laneRow.modelData.tool
                                                 + " · " + (laneRow.modelData.available
                                                     ? qsTr("available")
                                                     : qsTr("not available"))
                                           color: Theme.text; font.family: Theme.font
                                           font.pixelSize: Theme.fontSize
                                           font.weight: Font.DemiBold }
                                    Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                                           text: laneRow.modelData.note
                                           color: Theme.muted; font.family: Theme.font
                                           font.pixelSize: Theme.callout } }
                                Rectangle { visible: laneRow.index < Store.lanes.length - 1
                                            anchors.bottom: parent.bottom
                                            anchors.left: parent.left
                                            anchors.leftMargin: 34
                                            anchors.right: parent.right; height: 1
                                            color: Theme.separator } } } }
                    Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout; lineHeight: 1.35
                           text: qsTr("Apps that need kernel anti-cheat, banking checks or Metal graphics are refused rather than opened broken. Windows apps each get their own isolated environment.") } }
            }
        }
    }

    Rectangle { id: storeThumb; parent: scroller.parent; z: 5
        width: 6; radius: 3
        x: LayoutMirroring.enabled ? 3
           : scroller.x + scroller.width - width - 3
        visible: scroller.contentHeight > scroller.height + 1
        opacity: scroller.moving || storeThumbArea.containsMouse
                 || storeThumbArea.pressed ? 0.85 : 0.45
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
        color: Theme.muted
        height: Math.max(36, scroller.height * scroller.height
                              / Math.max(1, scroller.contentHeight))
        y: scroller.y + (scroller.height - height)
           * Math.max(0, Math.min(1, scroller.contentY
               / Math.max(1, scroller.contentHeight - scroller.height)))
        MouseArea { id: storeThumbArea; anchors.fill: parent
                    anchors.leftMargin: -6; anchors.rightMargin: -3
                    hoverEnabled: true
                    drag.target: storeThumb; drag.axis: Drag.YAxis
                    drag.minimumY: scroller.y
                    drag.maximumY: scroller.y + scroller.height
                                   - storeThumb.height
                    onPositionChanged: if (pressed)
                        scroller.contentY = (storeThumb.y - scroller.y)
                            / Math.max(1, scroller.height - storeThumb.height)
                            * (scroller.contentHeight - scroller.height) } }

    // ---- Install confirm sheet ----
    GlassSheet { id: installSheet; title: qsTr("Install")
        sheetWidth: 480
        sheetHeight: Math.min(640, installCol.implicitHeight + 150)
        Column { spacing: 12; width: parent.width; height: parent.height
        Flickable { id: installFlick; clip: true; width: parent.width
                    height: Math.max(120, parent.height
                        - installActions.implicitHeight - 12)
                    contentWidth: width
                    contentHeight: installCol.implicitHeight
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Pane
                    Accessible.name: qsTr("Install details")
                    Keys.onDownPressed: contentY =
                        Math.min(contentHeight - height, contentY + 48)
                    Keys.onUpPressed: contentY =
                        Math.max(0, contentY - 48)
                    Keys.onPageDownPressed: contentY =
                        Math.min(contentHeight - height,
                                 contentY + height * 0.9)
                    Keys.onPageUpPressed: contentY =
                        Math.max(0, contentY - height * 0.9)
        Column { id: installCol; spacing: 16; width: parent.width
            Row { width: parent.width; spacing: 16
                AppTile { width: 56; height: 56; radius: Theme.radiusCard
                    anchors.verticalCenter: parent.verticalCenter
                    name: win.pendingInstall ? win.pendingInstall.name : ""
                    iconSource: win.pendingInstall
                                ? (win.pendingInstall.iconSource || "") : "" }
                Column { width: parent.width - 70; spacing: 4
                    anchors.verticalCenter: parent.verticalCenter
                    Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                        text: win.pendingInstall
                              ? win.pendingInstall.name : ""
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.title2
                        font.weight: Font.Bold }
                    Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                        text: win.pendingInstall
                            ? (win.pendingInstall.developer
                               || win.pendingInstall.description || "") : ""
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.callout } } }
            Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                visible: win.pendingInstall !== null
                    && (win.pendingInstall.description || "").length > 0
                text: win.pendingInstall
                      ? (win.pendingInstall.description || "") : ""
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.fontSize; lineHeight: 1.35
                maximumLineCount: 3; elide: Text.ElideRight }
            Rectangle { width: parent.width; height: 150; radius: Theme.radiusMedia
                        clip: true; color: Theme.grouped
                        visible: !!(win.pendingInstall
                                    && win.pendingInstall.screenshot)
                Image { anchors.fill: parent
                        source: win.pendingInstall
                                ? (win.pendingInstall.screenshot || "") : ""
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true; cache: true } }
            Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                   visible: !!(win.pendingInstall
                               && ((win.pendingInstall.categories
                                    && win.pendingInstall.categories.length > 0)
                                   || win.pendingInstall.developer))
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   text: win.pendingInstall
                         ? [(win.pendingInstall.categories || []).join(" · "),
                            win.pendingInstall.developer || ""]
                           .filter(function(x) { return !!x }).join(" — ")
                         : "" }
            Rectangle { width: parent.width; radius: Theme.radiusMedia
                color: Theme.grouped
                height: installNoteText.implicitHeight + 24
                Text { textFormat: Text.PlainText; id: installNoteText
                    anchors.left: parent.left; anchors.leftMargin: 14
                    anchors.right: parent.right; anchors.rightMargin: 14
                    anchors.verticalCenter: parent.verticalCenter
                    wrapMode: Text.Wrap; lineHeight: 1.35
                    text: win.installNote(win.pendingInstall)
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: Theme.callout } }
            Column { width: parent.width; spacing: 6
                     visible: !win.installing
                Text { textFormat: Text.PlainText; text: qsTr("Permissions"); color: Theme.text
                       font.family: Theme.font
                       font.pixelSize: Theme.title3
                       font.weight: Font.DemiBold }
                Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                       text: Store.permissionsBusy
                             ? qsTr("Reading permissions…")
                             : (Store.permissions.summary || "")
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.callout; lineHeight: 1.35 }
                Repeater { model: (Store.permissions.rows || []).slice(0, 6)
                    delegate: Row { id: permMini; required property var modelData
                        width: parent.width; spacing: 8
                        Rectangle { width: 8; height: 8; radius: 4
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: win.levelColor(
                                        permMini.modelData.level) }
                        Text { textFormat: Text.PlainText; width: parent.width - 16; elide: Text.ElideRight
                               text: permMini.modelData.label + " · "
                                     + win.levelLabel(
                                         permMini.modelData.level)
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.callout } } } }
            Row { visible: win.installing; spacing: 14
                  anchors.horizontalCenter: parent.horizontalCenter
                ProgressRing { value: Store.progress; width: 56; height: 56
                               label: qsTr("Downloading")
                               visible: win.installing }
                Column { anchors.verticalCenter: parent.verticalCenter; spacing: 2
                    Text { textFormat: Text.PlainText; text: qsTr("Downloading…"); color: Theme.text
                           font.family: Theme.font
                           font.pixelSize: Theme.title3
                           font.weight: Font.DemiBold }
                    Text { textFormat: Text.PlainText; text: Store.busyLabel; color: Theme.muted
                           font.family: Theme.font
                           font.pixelSize: Theme.callout } } }
        } }
            // Pinned action row (batch967 F9): always on-sheet,
            // however long the description/permissions list is.
            // Flow, right-aligned in LTR (mirrored in RTL, F10).
            Flow { id: installActions; spacing: 8; width: parent.width
                   layoutDirection: LayoutMirroring.enabled
                       ? Qt.LeftToRight : Qt.RightToLeft
                GlassButton {
                    visible: !win.installing
                    label: (Store.permissions.rows || []).length > 6
                        ? qsTr("Show All Permissions (%1)")
                              .arg((Store.permissions.rows || []).length)
                        : qsTr("Permissions")
                    onClicked: permissionsSheet.open() }
                GlassButton { primary: true; visible: !win.installing
                    label: Store.connectivityKnown && !Store.online
                           ? qsTr("Queue Install") : qsTr("Install")
                    // batch967 F3: never install before the
                    // permissions read has finished successfully;
                    // a failed read states itself in the summary
                    // above and keeps Install disabled.
                    enabled: !Store.busy && win.pendingInstall !== null
                        && !win.pendingInstall.installed
                        && win.installable(win.pendingInstall)
                        && !Store.permissionsBusy
                        && Store.permissions.ok === true
                    onClicked: { const a = win.pendingInstall
                                 win.installing = true
                                 Store.installApp(win.sourceOf(a),
                                                  win.remoteOf(a),
                                                  a.appId) } }
                GlassButton {
                    label: win.installing && !Store.cancellable
                        ? qsTr("Close — install continues")
                        : qsTr("Cancel")
                    onClicked: {
                        if (win.installing && !Store.cancellable) {
                            // Job keeps running; the header busy
                            // cluster stays visible (F3).
                            installSheet.close()
                        } else {
                            if (Store.cancellable) Store.cancel()
                            win.installing = false
                            installSheet.close()
                        } } } } } }

    // ---- Permissions sheet ----
    // Flatpak: effective permissions + the user's own overrides, or
    // the remote metadata's declared sandbox before install.
    // Installed Flatpak apps get editor toggles (flatpak override);
    // Arch: honest "not sandboxed". Raw output stays visible.
    GlassSheet { id: permissionsSheet; title: qsTr("Permissions")
        sheetWidth: 560; sheetHeight: 580
        Column { spacing: 12; width: parent.width; height: parent.height
            Text { textFormat: Text.PlainText; id: permTitle; width: parent.width; elide: Text.ElideRight
                   text: Store.permissions.title || ""
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: Theme.title2; font.weight: Font.Bold }
            Text { textFormat: Text.PlainText; id: permSummary; width: parent.width; wrapMode: Text.Wrap
                   text: Store.permissionsBusy
                         ? qsTr("Reading permissions…")
                         : (Store.permissions.summary || "")
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: Theme.fontSize; lineHeight: 1.35 }
            Text { textFormat: Text.PlainText; id: permNote; width: parent.width; wrapMode: Text.Wrap
                   visible: !!(Store.permissions.note)
                   text: Store.permissions.note || ""
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout; lineHeight: 1.35 }
            Flickable { id: permFlick; width: parent.width; clip: true
                        activeFocusOnTab: true
                        Accessible.role: Accessible.Pane
                        Accessible.name: qsTr("Permissions list")
                        Keys.onDownPressed: contentY =
                            Math.min(contentHeight - height, contentY + 48)
                        Keys.onUpPressed: contentY =
                            Math.max(0, contentY - 48)
                        Keys.onPageDownPressed: contentY =
                            Math.min(contentHeight - height,
                                     contentY + height * 0.9)
                        Keys.onPageUpPressed: contentY =
                            Math.max(0, contentY - height * 0.9)
                        Keys.onHomePressed: contentY = 0
                        Keys.onEndPressed: contentY =
                            Math.max(0, contentHeight - height)
                        height: Math.max(110, parent.height
                            - permTitle.implicitHeight
                            - permSummary.implicitHeight
                            - (permNote.visible
                               ? permNote.implicitHeight + 12 : 0) - 78)
                        contentWidth: width
                        contentHeight: permCol.implicitHeight
                Column { id: permCol; width: parent.width; spacing: 0
                    Text { textFormat: Text.PlainText; visible: !!(Store.permissions.editable)
                           width: parent.width; bottomPadding: 6
                           text: qsTr("Your overrides")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead
                           font.weight: Font.DemiBold }
                    Repeater { model: Store.permissions.toggles || []
                        delegate: Item { id: permToggleItem
                            required property var modelData
                            width: permCol.width
                            implicitHeight: Math.max(48,
                                permToggleText.implicitHeight + 16)
                            Rectangle { width: 8; height: 8; radius: 4
                                        x: 2; y: 18
                                        color: win.levelColor(
                                            permToggleItem.modelData.level) }
                            Column { id: permToggleText; spacing: 2
                                     anchors.left: parent.left
                                     anchors.leftMargin: 22
                                     anchors.right: parent.right
                                     anchors.rightMargin: 62
                                     anchors.verticalCenter: parent.verticalCenter
                                Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                                       text: permToggleItem.modelData.label
                                             + " · " + win.levelLabel(
                                                 permToggleItem.modelData.level)
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: Theme.fontSize
                                       font.weight: Font.DemiBold }
                                Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                                       text: permToggleItem.modelData.detail
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.callout
                                       lineHeight: 1.3 } }
                            GlassToggle {
                                anchors.right: parent.right
                                anchors.rightMargin: 4
                                anchors.verticalCenter: parent.verticalCenter
                                label: permToggleItem.modelData.label
                                enabled: !Store.permissionsBusy
                                on: permToggleItem.modelData.on === true
                                onToggled: v => Store.setPermission(
                                    permToggleItem.modelData.key, v) }
                            Rectangle { anchors.bottom: parent.bottom
                                        anchors.left: parent.left
                                        anchors.leftMargin: 22
                                        anchors.right: parent.right; height: 1
                                        color: Theme.separator } } }
                    Text { textFormat: Text.PlainText; visible: !!(Store.permissions.editable)
                           width: parent.width; topPadding: 10; bottomPadding: 6
                           text: qsTr("All permissions")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead
                           font.weight: Font.DemiBold }
                    Repeater { model: Store.permissions.rows || []
                        delegate: Item { id: permRowItem
                            required property var modelData
                            required property int index
                            width: permCol.width
                            implicitHeight: Math.max(44,
                                permTextCol.implicitHeight + 16)
                            Rectangle { width: 8; height: 8; radius: 4
                                        x: 2; y: 16
                                        color: win.levelColor(
                                            permRowItem.modelData.level) }
                            Column { id: permTextCol; spacing: 2
                                     anchors.left: parent.left
                                     anchors.leftMargin: 22
                                     anchors.right: parent.right
                                     anchors.verticalCenter: parent.verticalCenter
                                Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                                       text: permRowItem.modelData.label
                                             + " · " + win.levelLabel(
                                                 permRowItem.modelData.level)
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: Theme.fontSize
                                       font.weight: Font.DemiBold }
                                Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                                       visible: !!(permRowItem.modelData.detail)
                                       text: permRowItem.modelData.detail || ""
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.callout
                                       lineHeight: 1.3 }
                                Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                                       text: permRowItem.modelData.origin
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.caption } }
                            Rectangle { anchors.bottom: parent.bottom
                                        anchors.left: parent.left
                                        anchors.leftMargin: 22
                                        anchors.right: parent.right; height: 1
                                        color: Theme.separator } } }
                    Rectangle { width: parent.width; radius: Theme.radiusMedia
                                visible: !!(Store.permissions.raw)
                                color: Theme.grouped
                                height: Math.min(180,
                                    permRawText.implicitHeight + 24)
                        Flickable { anchors.fill: parent
                                    anchors.margins: 12; clip: true
                                    activeFocusOnTab: true
                                    Accessible.role: Accessible.Pane
                                    Accessible.name: qsTr("Raw permissions")
                                    Keys.onDownPressed: contentY =
                                        Math.min(contentHeight - height,
                                                 contentY + 48)
                                    Keys.onUpPressed: contentY =
                                        Math.max(0, contentY - 48)
                                    contentWidth: width
                                    contentHeight: permRawText.implicitHeight
                            Text { textFormat: Text.PlainText; id: permRawText; width: parent.width
                                   wrapMode: Text.Wrap
                                   text: Store.permissions.raw || ""
                                   color: Theme.text
                                   font.family: Theme.monoFont
                                   font.pixelSize: Theme.caption
                                   lineHeight: 1.35 } } } } }
            Row { spacing: 8; anchors.right: parent.right
                GlassButton { label: qsTr("Done"); primary: true
                              onClicked: permissionsSheet.close() } } } }


    // batch967 F2: Cancel is the primary (default-focused,
    // Return-safe) button; the destructive verb is secondary.
    GlassAlert { id: confirmAlert; destructive: true
        title: win.pendingConfirmKind === "source"
            ? qsTr("Remove this source?")
            : win.pendingConfirmKind === "reinstall"
            ? qsTr("Reinstall %1?").arg(
                  (win.pendingConfirmApp || {}).name || "")
            : qsTr("Remove %1?").arg(
                  (win.pendingConfirmApp || {}).name || "")
        message: win.pendingConfirmKind === "source"
            ? qsTr("Removing %1 (%2) stops new installs and updates "
                   + "from it. Apps already installed from it stay "
                   + "installed.")
                  .arg((win.pendingConfirmApp || {}).name || "")
                  .arg((win.pendingConfirmApp || {}).url || "")
            : win.pendingConfirmKind === "reinstall"
            ? qsTr("Reinstalling %1 from %2 replaces the installed "
                   + "copy. This cannot be undone.")
                  .arg((win.pendingConfirmApp || {}).name || "")
                  .arg(win.sourceLabel(win.pendingConfirmApp))
            : qsTr("Removing %1 from %2 also deletes its app data, "
                   + "after a leftover check. This cannot be undone.")
                  .arg((win.pendingConfirmApp || {}).name || "")
                  .arg(win.sourceLabel(win.pendingConfirmApp))
        buttons: [
            { label: qsTr("Cancel"), role: "primary", id: "cancel" },
            { label: win.pendingConfirmKind === "reinstall"
                         ? qsTr("Reinstall") : qsTr("Remove"),
              role: "destructive", id: "destructive" } ]
        onButtonClicked: id => {
            const app = win.pendingConfirmApp
            const kind = win.pendingConfirmKind
            win.pendingConfirmApp = null
            win.pendingConfirmKind = ""
            win.pendingUninstall = ""
            if (id !== "destructive" || !app) return
            if (kind === "source") Store.removeRemote(app.name)
            else if (kind === "reinstall")
                Store.reinstallApp(win.sourceOf(app),
                                   win.remoteOf(app), app.appId)
            else Store.removeApp(win.sourceOf(app), app.appId)
        } }
    GlassContextMenu { id: appMenu
        property var app: null
        property string kind: "app"
        onTriggered: (index, id) => {
            const app = appMenu.app
            if (!app) return
            if (id === "detail") win.openDetail(app)
            else if (id === "open") Store.launchApp(app.appId)
            else if (id === "install") win.askInstall(app)
            else if (id === "update") win.doUpdate(app)
            else if (id === "permissions")
                win.showPermissionsFor(app, !!app.installed)
            else if (id === "copy") win.copyText(app.name || "")
            else if (id === "remove" && appMenu.kind === "source")
                win.askRemoveSource(app.name, app.url || "")
            else if (id === "remove") win.askRemoveApp(app)
        } }
    TextEdit { id: clipHelper; visible: false; width: 1; height: 1; font.family: Theme.font }
}
