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
    sidebarPaneWidth: Theme.sidebarWidth
    width: 1120; height: 720; visible: true; title: qsTr("Store")
    minimumWidth: 900; minimumHeight: 600
    color: "transparent"
    // Danger as small text/glyph: Theme.dangerText (>=5:1 both
    // bodies; the old local copy kept raw Theme.danger in dark).
    property string page: "discover"
    property string currentCategory: ""
    property var detailApp: null // app shown on the detail page
    property string detailFrom: "discover" // page Back returns to
    property var compat: null
    property string leftoverText: ""
    property string pendingUninstall: ""
    property var pendingInstall: null // app awaiting install confirm
    property string sortMode: "name"
    property bool discoverSeeded: false
    // True only for an explicit sidebar search: browse pages
    // (Discover/categories) exclude already-installed apps;
    // search still shows them, pill disabled (Dec 22).
    property bool searching: false
    Connections { target: Store
        function onChanged() {
            // Discover is the local catalogue first: it must load
            // instantly with no network job (a seeded remote search
            // hung Discover on "Loading..." when the Flatpak
            // appstream fetch blackholed). Only when the catalogue
            // is empty do we seed a category search as a fallback.
            if (!win.discoverSeeded && !Store.busy
                    && win.page === "discover"
                    && Store.results.length === 0
                    && Store.discoverRows.length === 0) {
                win.discoverSeeded = true
                Store.browseCategory("Create")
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
        : page === "installed" ? qsTr("Installed")
        : page === "updates" ? qsTr("Updates")
        : page === "system" ? qsTr("System Update")
        : page === "sources" ? qsTr("Sources") : qsTr("Compatibility")
    readonly property string pageSubtitle: page === "detail"
            ? (win.detailApp ? win.sourceLabel(win.detailApp) : "")
        : page === "discover"
            ? ""
        : page === "create" ? qsTr("Photo, design and media tools")
        : page === "work" ? qsTr("Office and everyday productivity")
        : page === "play" ? qsTr("Games that run on Vision")
        : page === "develop" ? qsTr("Editors and developer tools")
        : page === "categories" ? qsTr("Browse every category")
        : page === "installed" ? qsTr("Installed — Arch packages + Flatpak apps")
        : page === "updates" ? qsTr("All app updates — Arch + Flatpak")
        : page === "system" ? qsTr("All Arch system updates — snapshot first, no forced reboot")
        : page === "sources" ? qsTr("Where apps come from — you control this list")
        : ""
    // Results, optionally re-sorted client-side; the data itself is
    // exactly what the remote returned.
    readonly property var displayResults: {
        // Discover shows real AppStream catalogue rows until a
        // search/category result lands — never zero rows/Get
        // (batch5: seeded search returns nothing without a
        // remote/pacman, catalogue is local and real).
        let rows = (win.page === "discover"
                      && Store.results.length === 0
                      ? Store.discoverRows : Store.results).slice()
        if (!win.searching)
            rows = rows.filter(r => !r.installed)
        if (win.sortMode === "version")
            rows.sort((a, b) => String(b.version).localeCompare(String(a.version)))
        else
            rows.sort((a, b) => String(a.name).localeCompare(String(b.name)))
        return rows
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
        // Seed Discover from the Connections handler once the
        // installed-list refresh finishes: calling browseCategory
        // here raced it, the browse was dropped as busy, and
        // Discover stayed at zero rows. The backend also queues
        // catalog requests made while busy as a second guard.
        Store.refresh()
    }
    function laneColor(lane) {
        return lane === "Linux" ? "#2f9e6e" : lane === "Windows" ? "#2f7fd0"
             : lane === "Android" ? "#7ac74f" : lane === "macOS" ? "#9a9aa5" : "#e5484d"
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
        return src === "Arch" || src === "AUR"
            || (src === "Flatpak" && win.remoteOf(app) !== "")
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
        win.searching = false
        win.page = id; win.currentCategory = name; win.detailApp = null
        Store.browseCategory(name)
    }
    // Clicking an app loads its own detail page (App Store
    // grammar, Pratik Dec 20) -- not an inline row expansion.
    function openDetail(app) {
        if (!app) return
        if (win.page !== "detail") win.detailFrom = win.page
        win.detailApp = app
        win.page = "detail"
        scroller.contentY = 0
        if (!Store.busy && win.installable(app))
            Store.detailApp(win.sourceOf(app), win.remoteOf(app),
                            app.appId)
    }
    function closeDetail() {
        win.page = win.detailFrom
        win.detailApp = null
        scroller.contentY = 0
    }

    component LaneBadge: Rectangle {
        property string lane: "Linux"
        property int score: -1
        width: badgeText.implicitWidth + 14; height: 18; radius: 9
        color: Qt.rgba(win.laneColor(lane).r, win.laneColor(lane).g,
                       win.laneColor(lane).b, 0.16)
        border.width: 1
        border.color: Qt.rgba(win.laneColor(lane).r, win.laneColor(lane).g,
                              win.laneColor(lane).b, 0.38)
        Text { id: badgeText; anchors.centerIn: parent
               text: parent.lane + (parent.score >= 0 ? " · " + parent.score + "/100" : "")
               color: Theme.text; font.family: Theme.font
               font.pixelSize: Theme.caption; font.weight: Font.DemiBold }
    }
    // App tile: the real AppStream icon when metadata resolved one
    // (local cached/stock file or the catalog's remote icon); otherwise
    // an original gradient tile from the app name — never borrowed
    // artwork and never a broken-image placeholder.
    component AppTile: Rectangle {
        id: appTile
        property string name: ""
        property string iconSource: ""
        readonly property var palette: [["#5e5ce6", "#64d2ff"],
            ["#ff6482", "#ff9f0a"], ["#30d158", "#64d2ff"],
            ["#bf5af2", "#ff6482"], ["#0a84ff", "#5e5ce6"],
            ["#ff9f0a", "#ffd60a"], ["#64d2ff", "#30d158"],
            ["#ff453a", "#bf5af2"]]
        readonly property var pair: {
            let h = 0
            for (let i = 0; i < name.length; i++) h = (h * 31 + name.charCodeAt(i)) % 997
            return palette[h % palette.length]
        }
        width: 44; height: 44; radius: Theme.radiusMedia; clip: true
        gradient: Gradient { orientation: Gradient.Horizontal
            GradientStop { position: 0
                color: iconImg.status === Image.Ready
                       ? Theme.grouped : appTile.pair[0] }
            GradientStop { position: 1
                color: iconImg.status === Image.Ready
                       ? Theme.grouped : appTile.pair[1] } }
        Rectangle { anchors.top: parent.top; anchors.left: parent.left
                    anchors.right: parent.right; height: parent.height / 2
                    visible: iconImg.status !== Image.Ready
                    color: Qt.rgba(1, 1, 1, 0.14) }
        Text { anchors.centerIn: parent
               visible: iconImg.status !== Image.Ready
               text: parent.name.length > 0 ? parent.name.charAt(0).toUpperCase() : ""
               // Pale gradient pairs (orange/yellow, cyan/green)
               // wash a white letter out; dark ink there.
               color: (appTile.pair[1] === "#ffd60a"
                       || appTile.pair[0] === "#64d2ff"
                       || appTile.pair[1] === "#64d2ff")
                      ? "#1c1c20" : "white"
               font.family: Theme.font
               style: Text.Outline; styleColor: Qt.rgba(0, 0, 0, 0.35)
               font.pixelSize: Theme.title2; font.weight: Font.Bold }
        Image { id: iconImg; anchors.fill: parent; anchors.margins: 3
                source: appTile.iconSource
                fillMode: Image.PreserveAspectFit
                asynchronous: true; cache: true
                visible: status === Image.Ready }
    }
    component GetPill: Rectangle {
        property string label: qsTr("Get")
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
        Text { id: pillText; anchors.centerIn: parent; text: parent.label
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
        Accessible.role: Accessible.Button; Accessible.name: label
        Accessible.focusable: enabled
        Accessible.onPressAction: if (enabled) clicked()
    }
    component InfoRow: Item {
        property string label: ""
        property string value: ""
        property bool last: false
        width: parent ? parent.width : 400
        implicitHeight: Math.max(38, valueText.implicitHeight + 18)
        Text { anchors.left: parent.left; anchors.leftMargin: 14
               anchors.verticalCenter: parent.verticalCenter; width: 110
               text: parent.label; color: Theme.muted; font.family: Theme.font
               elide: Text.ElideRight
               font.pixelSize: Theme.fontSize }
        Text { id: valueText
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
    // ---- Floating inset sidebar ----
    GlassSidebar { id: sidebar; z: 2
        color: Theme.sidebarGlass // only transparent pane (Pratik Dec 20)
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: Theme.sidebarWidth
        Column { anchors.fill: parent; anchors.margins: 12; spacing: 2
            Item { width: parent.width; height: 30
                TrafficLights { anchors.left: parent.left; anchors.leftMargin: 4
                                anchors.verticalCenter: parent.verticalCenter
                                onCloseClicked: win.close()
                                onMinimiseClicked: win.showMinimized()
                                onZoomClicked: win.toggleMaximised() }
                GlassIconButton { anchors.right: parent.right
                                  anchors.verticalCenter: parent.verticalCenter
                                  icon: "refresh"; label: qsTr("Refresh")
                                  enabled: !Store.busy
                                  onClicked: Store.refresh() } }
            Item { width: 1; height: 8 }
            // Search capsule
            Rectangle { width: parent.width; height: Theme.searchHeight; radius: Theme.radiusCapsule
                color: Theme.dark ? Qt.rgba(1, 1, 1, 0.09)
                                  : Qt.rgba(0, 0, 0, 0.055)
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
                            Keys.onEscapePressed: query.text = ""
                            onAccepted: { win.page = "discover"
                                          win.currentCategory = ""
                                          win.detailApp = null
                                          win.searching = true
                                          Store.search(query.text) } }
                Text { visible: query.text.length === 0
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
                            Keys.onSpacePressed: { query.text = ""
                                                   query.forceActiveFocus() }
                            Keys.onReturnPressed: { query.text = ""
                                                    query.forceActiveFocus() }
                            Keys.onEnterPressed: { query.text = ""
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
                                onClicked: { query.text = ""
                                             query.forceActiveFocus() } }
                    Accessible.role: Accessible.Button
                    Accessible.focusable: true
                    Accessible.name: qsTr("Clear search")
                    Accessible.onPressAction: query.text = "" } }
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
                            if (sideItem.modelData.id === "discover")
                                win.searching = false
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
                    { id: "installed", label: qsTr("Installed"), icon: "check" } ]
                delegate: SidebarItem { id: quietItem; required property var modelData
                    label: quietItem.modelData.label
                    icon: quietItem.modelData.icon
                    selected: win.page === quietItem.modelData.id
                    badge: quietItem.modelData.id === "system"
                           && Store.systemUpdates.length > 0
                           ? String(Store.systemUpdates.length) : ""
                    onClicked: {
                        win.page = quietItem.modelData.id
                        if (quietItem.modelData.id === "installed") Store.refresh()
                        if (quietItem.modelData.id === "sources") Store.refreshRemotes()
                        if (quietItem.modelData.id === "system") Store.checkSystemUpdates()
                    } } }
        }
    }

    // ---- Content ----
    Item { anchors.left: sidebar.right; anchors.right: parent.right
           anchors.top: parent.top; anchors.bottom: parent.bottom
        // Fixed header: large title · status · busy / cancel
        Column { id: header; x: Theme.pageMargin; y: 20
                 width: parent.width - Theme.pageMargin * 2; spacing: 4
            Row { width: parent.width; spacing: 12
                GlassTitle { title: win.pageTitle; size: Theme.largeTitle
                             subtitle: win.pageSubtitle
                             width: parent.width
                                    - (busyCluster.visible
                                       ? busyCluster.implicitWidth + 12 : 0) }
                Row { id: busyCluster; visible: Store.busy; spacing: 10
                      anchors.verticalCenter: parent.verticalCenter
                Text { text: Store.busyLabel; color: Theme.muted
                       anchors.verticalCenter: parent.verticalCenter
                       font.family: Theme.font
                       font.pixelSize: Theme.callout }
                Rectangle { width: 90; height: 6; radius: 3
                            Accessible.role: Accessible.ProgressBar
                            Accessible.name: qsTr("Store activity")
                            Accessible.description: Store.progress >= 0
                                ? qsTr("%1 percent").arg(Store.progress)
                                : qsTr("Working")
                            anchors.verticalCenter: parent.verticalCenter
                            color: Theme.off; clip: true
                    Rectangle { id: busyFill; height: parent.height
                                radius: 3; color: Theme.accent
                                Behavior on width { NumberAnimation {
                                    duration: Theme.reduceMotion ? 0
                                              : Theme.fadeMs
                                    easing.type: Easing.OutCubic } }
                                width: Store.progress >= 0
                                       ? parent.width * Store.progress / 100
                                       : parent.width * 0.35
                                x: Store.progress >= 0 ? 0 : busySlide.x
                        // Indeterminate: sliding segment, never a
                        // static 35% bar that reads as stuck.
                        Item { id: busySlide
                            SequentialAnimation on x {
                                running: Store.busy
                                         && Store.progress < 0
                                         && !Theme.reduceMotion
                                loops: Animation.Infinite
                                NumberAnimation { from: -32; to: 90
                                                  duration: 1100
                                                  easing.type: Easing.InOutCubic }
                                PauseAnimation { duration: 150 } } } } }
                GlassGroup { visible: Store.cancellable
                             anchors.verticalCenter: parent.verticalCenter
                    GlassIconButton { icon: "x"; label: qsTr("Cancel")
                                      onClicked: Store.cancel() } } } }
            Text { width: parent.width; elide: Text.ElideRight
                   visible: !win.browsePage
                            || Store.status.indexOf("failed") >= 0
                            || Store.status.indexOf("timed out") >= 0
                   text: Store.status
                   color: (Store.flatpakAvailable || Store.pacmanAvailable) ? Theme.muted : Theme.dangerText
                   font.family: Theme.font; font.pixelSize: Theme.callout }
            // Offline / cache / queue banner: cached data and queued
            // work are always labelled, never passed off as live.
            Rectangle { width: parent.width; radius: Theme.radiusCard; color: Theme.grouped
                        visible: (Store.connectivityKnown && !Store.online)
                                 || Store.downloadsPausedForMetered
                                 || Store.queuedActions.length > 0
                                 || (win.browsePage && Store.resultsFromCache)
                        height: visible ? bannerRow.implicitHeight + 20 : 0
                Row { id: bannerRow; anchors.left: parent.left
                      anchors.leftMargin: 16; anchors.right: parent.right
                      anchors.rightMargin: 16
                      anchors.verticalCenter: parent.verticalCenter
                      spacing: 10
                    GlassIcon { name: "globe"; width: 16; height: 16
                                anchors.verticalCenter: parent.verticalCenter
                                color: Theme.muted }
                    Text { width: parent.width - 40
                                  - (Store.queuedActions.length > 0 ? 124 : 0)
                                  - ((Store.resultsFromCache
                                      || Store.updatesFromCache) ? 124 : 0)
                           wrapMode: Text.Wrap
                           anchors.verticalCenter: parent.verticalCenter
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.callout; lineHeight: 1.35
                           text: ((Store.connectivityKnown && !Store.online)
                                      ? qsTr("You're offline. ") : "")
                                 + (Store.downloadsPausedForMetered
                                      ? qsTr("Metered connection — automatic queued retries wait for an unmetered connection (Settings > Apps); anything you tap still runs. ") : "")
                                 + ((win.browsePage && Store.resultsFromCache)
                                      ? Store.resultsCacheText + " " : "")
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
                    pageFade.restart()
                    if (win.page === "system") Store.checkSystemUpdates()
                    if (win.page === "updates") Store.checkUpdates()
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
                            onClicked: { win.searching = false
                                         win.currentCategory = catBtn.modelData.name
                                         win.detailApp = null
                                         Store.browseCategory(catBtn.modelData.name) } } } }

                Flow { visible: win.page === "discover" && Store.recentSearches.length > 0
                       width: parent.width; spacing: 8
                    Text { text: qsTr("Recent"); color: Theme.muted
                           font.family: Theme.font; font.pixelSize: Theme.callout
                           font.weight: Font.DemiBold }
                    Repeater { model: Store.recentSearches
                        delegate: GlassButton { id: recentBtn
                            required property string modelData
                            label: recentBtn.modelData; enabled: !Store.busy
                            onClicked: { win.searching = true; Store.search(recentBtn.modelData) } } }
                    GlassButton { label: qsTr("Clear")
                                  onClicked: Store.clearRecentSearches() } }
                // ---------- Results (Discover + categories) ----------
                Column { visible: win.browsePage; width: parent.width; spacing: 6
                    Row { width: parent.width; spacing: 12
                        Column { width: parent.width - 190; spacing: 2
                            Text { width: parent.width; elide: Text.ElideRight
                                   text: win.page === "discover"
                                         ? qsTr("Apps")
                                         : (win.currentCategory
                                            ? win.currentCategory + qsTr(" apps")
                                            : qsTr("Pick a category"))
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.title2
                                   font.weight: Font.Bold }
                            Text { width: parent.width; elide: Text.ElideRight
                                   text: win.displayResults.length > 0
                                         ? qsTr("%1 apps").arg(win.displayResults.length)
                                         : Store.busy ? qsTr("Loading…")
                                         : !Store.pacmanAvailable && !Store.flatpakAvailable
                                           ? qsTr("No app sources are available on this computer, so there's nothing to show yet.")
                                           : Store.connectivityKnown && !Store.online
                                             ? qsTr("You're offline — no saved results for this view. Search can still check the catalogue already on this computer.")
                                             : qsTr("No apps found")
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout } }
                        GlassSegmented { visible: win.displayResults.length > 0
                            anchors.verticalCenter: parent.verticalCenter
                            options: [{ label: qsTr("Name"), value: "name" },
                                      { label: qsTr("Version"), value: "version" }]
                            value: win.sortMode
                            onChanged: value => win.sortMode = value } }
                    Item { width: 1; height: 6 }
                    Flow { width: parent.width; spacing: 16
                    Repeater { model: win.displayResults
                        delegate: Item { id: row; required property var modelData
                            // Two columns: three elided even short
                            // app names beside the Get pill.
                            width: Math.max(240, (pageCol.width - 16) / 2)
                            height: 76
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
                            Accessible.role: Accessible.Button
                            Accessible.name: row.modelData.name
                            Accessible.description: qsTr("Press to open details.")
                            Accessible.focusable: true
                            Accessible.onPressAction: win.openDetail(row.modelData)
                            AppTile { x: 8; y: 12; name: row.modelData.name
                                      iconSource: row.modelData.iconSource || "" }
                            Column { anchors.left: parent.left; anchors.leftMargin: 64
                                     anchors.right: parent.right
                                     anchors.rightMargin: 80; y: 14; spacing: 2
                                Row { spacing: 8
                                    Text { width: Math.min(implicitWidth,
                                               Math.max(60, parent.parent.width
                                                   - (laneBadge.visible
                                                      ? laneBadge.width + 8 : 0)))
                                           elide: Text.ElideRight
                                           text: row.modelData.name
                                           color: Theme.text; font.family: Theme.font
                                           font.pixelSize: Theme.title3
                                           font.weight: Font.DemiBold }
                                    LaneBadge { id: laneBadge
                                                visible: row.modelData.lane !== "Linux"
                                                lane: row.modelData.lane
                                                score: row.modelData.score
                                                anchors.verticalCenter: parent.verticalCenter } }
                                Text { width: parent.width; elide: Text.ElideRight
                                       text: row.modelData.description
                                             ? row.modelData.description
                                             : row.modelData.version + " · "
                                               + win.sourceLabel(row.modelData)
                                               + (row.modelData.installed
                                                  ? qsTr(" · installed") : "")
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.callout } }
                            GetPill { anchors.right: parent.right
                                      anchors.rightMargin: 8; y: 19
                                      label: row.modelData.installed
                                             ? qsTr("Installed")
                                             : Store.connectivityKnown && !Store.online
                                             ? qsTr("Queue") : qsTr("Get")
                                      enabled: !Store.busy
                                          && !row.modelData.installed
                                          && win.installable(row.modelData)
                                      onClicked: win.askInstall(row.modelData) }
                            Rectangle {
                                        anchors.bottom: parent.bottom
                                        anchors.left: parent.left
                                        anchors.leftMargin: 64
                                        anchors.right: parent.right; height: 1
                                        color: Theme.separator }
                            // Whole row is the click target (Get
                            // pill sits above and keeps its own
                            // click): opens the detail page.
                            MouseArea { id: rowArea; anchors.fill: parent; z: -1
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: win.openDetail(row.modelData) } } } }
                    Item { width: parent.width
                           height: emptyResults.visible ? emptyResults.implicitHeight : 0
                        EmptyState { id: emptyResults; anchors.horizontalCenter: parent.horizontalCenter
                                     visible: win.displayResults.length === 0
                                              && !Store.busy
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
                                             ? qsTr("Apps already on this computer live under Installed — Discover only shows apps you don't have yet.")
                                             : win.currentCategory
                                             && win.browsePage
                                             && win.page !== "discover"
                                             ? qsTr("Nothing in %1 matched. Try a search in the sidebar instead.").arg(win.currentCategory)
                                             : qsTr("Search in the sidebar — real Arch repository packages plus your Flatpak remotes. Prefix a search with aur: for the AUR (labelled, builds from source).") }
                    } }

                // ---------- App detail page ----------
                Column { visible: win.page === "detail" && win.detailApp !== null
                         width: parent.width; spacing: 14
                    GlassButton { label: qsTr("\u2039 Back")
                                  onClicked: win.closeDetail() }
                    Row { width: parent.width; spacing: 16
                        AppTile { width: 88; height: 88
                                  name: win.detailApp ? win.detailApp ? win.detailApp.name : "" : ""
                                  iconSource: win.detailApp
                                              ? ((win.detailApp || {}).iconSource || "") : "" }
                        Column { width: parent.width - 104; spacing: 4
                                 anchors.verticalCenter: parent.verticalCenter
                            Text { width: parent.width; elide: Text.ElideRight
                                   text: win.detailApp ? win.detailApp ? win.detailApp.name : "" : ""
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.title1
                                   font.weight: Font.Bold }
                            Text { width: parent.width; wrapMode: Text.Wrap
                                   text: win.detailApp
                                         ? ((win.detailApp || {}).description || "") : ""
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout }
                            Text { width: parent.width; elide: Text.ElideRight
                                   text: win.detailApp
                                         ? (((win.detailApp || {}).version
                                             ? (win.detailApp || {}).version + " \u00b7 " : "")
                                            + win.sourceLabel(win.detailApp)
                                            + " \u00b7 " + (win.detailApp || {}).appId) : ""
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout } } }
                    Column { width: parent.width; spacing: 10
                    Text { width: parent.width; wrapMode: Text.Wrap
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.fontSize; lineHeight: 1.35
                           text: (win.detailApp || {}).longDescription
                                 || (win.detailApp || {}).description
                                 || (win.detailApp || {}).appId || "" }
                    Text { width: parent.width; wrapMode: Text.Wrap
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
                                color: Theme.dark
                                       ? Qt.rgba(1, 1, 1, 0.10)
                                       : Qt.rgba(0, 0, 0, 0.06)
                                Text { id: catChipText
                                       anchors.centerIn: parent
                                       text: catChip.modelData
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.subhead
                                       font.weight: Font.DemiBold } } } }
                    Flickable { width: parent.width; height: 124
                                visible: !!((win.detailApp || {}).screenshots
                                            && (win.detailApp || {}).screenshots.length > 0)
                                clip: true
                                contentWidth: shotRow.implicitWidth
                                contentHeight: height
                                flickableDirection: Flickable.HorizontalFlick
                        Row { id: shotRow; spacing: 10; height: 124
                            Repeater { model: (win.detailApp || {}).screenshots || []
                                Column { id: shotCol
                                    required property var modelData
                                    spacing: 4; width: 200
                                    Rectangle { width: 200; height: 104
                                                radius: Theme.radiusMedia; clip: true
                                                color: Theme.grouped
                                        Image { id: shotImg
                                                anchors.fill: parent
                                                source: shotCol.modelData.thumbnail
                                                        || shotCol.modelData.url
                                                fillMode: Image.PreserveAspectCrop
                                                asynchronous: true; cache: true }
                                        Text { anchors.centerIn: parent
                                               visible: shotImg.status !== Image.Ready
                                               text: qsTr("Screenshot unavailable")
                                               color: Theme.muted
                                               font.family: Theme.font
                                               font.pixelSize: Theme.subhead } }
                                    Text { width: parent.width
                                           elide: Text.ElideRight
                                           text: shotCol.modelData.caption || ""
                                           color: Theme.muted
                                           font.family: Theme.font
                                           font.pixelSize: Theme.caption } } } } }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           visible: !!((win.detailApp || {}).metadataNote)
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.caption
                           text: (win.detailApp || {}).metadataNote || "" }
                    Text { text: ((win.detailApp || {}).version
                                     ? (win.detailApp || {}).version + " · " : "")
                                 + win.sourceLabel(win.detailApp)
                                 + " · " + (win.detailApp || {}).appId
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           visible: !win.installable(win.detailApp)
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout
                           text: win.installNote(win.detailApp) }
                    Row { spacing: 8
                        GetPill { enabled: !Store.busy
                                && !(win.detailApp || {}).installed
                                && win.installable(win.detailApp)
                            label: (win.detailApp || {}).installed
                                   ? qsTr("Installed")
                                   : Store.connectivityKnown && !Store.online
                                   ? qsTr("Queue") : qsTr("Get")
                            onClicked: win.askInstall(win.detailApp) }
                        GlassButton { label: qsTr("Permissions")
                            enabled: !Store.permissionsBusy
                            onClicked: win.showPermissionsFor(
                                win.detailApp,
                                !!(win.detailApp || {}).installed) }
                        GlassButton { label: qsTr("Details")
                            enabled: !Store.busy
                                && win.installable(win.detailApp)
                            onClicked: Store.detailApp(win.sourceOf(win.detailApp),
                                                       win.remoteOf(win.detailApp),
                                                       (win.detailApp || {}).appId) }
                        GlassButton { label: qsTr("Review Install")
                            enabled: !Store.busy
                                && win.installable(win.detailApp)
                            onClicked: Store.dryRunApp(win.sourceOf(win.detailApp),
                                                       win.remoteOf(win.detailApp),
                                                       (win.detailApp || {}).appId) } }
                    Rectangle { width: parent.width; radius: Theme.radiusMedia
                                color: Theme.grouped
                                height: Math.min(220,
                                    outText.implicitHeight + 28)
                        Flickable { anchors.fill: parent
                                    anchors.margins: 14; clip: true
                                    contentWidth: width
                                    contentHeight: outText.implicitHeight
                            Text { id: outText; width: parent.width
                                   wrapMode: Text.Wrap
                                   text: Store.jobOutput
                                         || qsTr("Details and install progress appear here.")
                                   color: Theme.text
                                   font.family: Theme.monoFont
                                   font.pixelSize: Theme.subhead
                                   lineHeight: 1.4 } } } }
                }

                // ---------- Installed ----------
                Column { visible: win.page === "installed"
                         width: parent.width; spacing: 6
                    Repeater { model: Store.installed
                        delegate: Item { id: instRow; required property var modelData
                            width: pageCol.width; height: 68
                            AppTile { x: 8; anchors.verticalCenter: parent.verticalCenter
                                      name: instRow.modelData.name
                                      iconSource: instRow.modelData.iconSource || "" }
                            Column { anchors.left: parent.left; anchors.leftMargin: 64
                                     anchors.right: instBtns.left
                                     anchors.rightMargin: 12
                                     anchors.verticalCenter: parent.verticalCenter
                                     spacing: 2
                                Text { width: parent.width; elide: Text.ElideRight
                                       text: instRow.modelData.name + "  "
                                             + instRow.modelData.version
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: Theme.title3
                                       font.weight: Font.DemiBold }
                                Text { width: parent.width; elide: Text.ElideRight
                                       text: win.sourceLabel(instRow.modelData)
                                             + " · " + instRow.modelData.appId
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.callout } }
                            Row { id: instBtns; anchors.right: parent.right
                                  anchors.verticalCenter: parent.verticalCenter
                                  spacing: 8
                                GlassGroup {
                                    visible: win.sourceOf(instRow.modelData) === "Flatpak"
                                    GlassIconButton { icon: "search"
                                        label: qsTr("Check leftover data")
                                        enabled: !Store.busy
                                        onClicked: win.leftoverText =
                                            Store.leftoverScan(instRow.modelData.appId).text } }
                                GetPill { enabled: !Store.busy
                                    label: qsTr("Open")
                                    visible: win.sourceOf(instRow.modelData) === "Flatpak"
                                    onClicked: Store.launchApp(instRow.modelData.appId) }
                                GetPill { enabled: !Store.permissionsBusy
                                    label: qsTr("Permissions")
                                    onClicked: win.showPermissionsFor(
                                        instRow.modelData, true) }
                                GetPill { enabled: !Store.busy
                                    danger: true
                                    label: win.pendingUninstall === win.sourceOf(instRow.modelData) + ":" + instRow.modelData.appId
                                           ? qsTr("Confirm") : qsTr("Remove")
                                    onClicked: {
                                        if (win.pendingUninstall === win.sourceOf(instRow.modelData) + ":" + instRow.modelData.appId) {
                                            win.pendingUninstall = ""
                                            Store.removeApp(win.sourceOf(instRow.modelData),
                                                            instRow.modelData.appId)
                                        } else {
                                            win.pendingUninstall = win.sourceOf(instRow.modelData) + ":" + instRow.modelData.appId
                                            win.leftoverText =
                                                win.sourceOf(instRow.modelData) === "Flatpak"
                                                ? Store.leftoverScan(instRow.modelData.appId).text
                                                : qsTr("Arch package — removal asks for admin authorisation and does not cascade-remove dependencies.")
                                        } } } }
                            Rectangle { anchors.bottom: parent.bottom
                                        anchors.left: parent.left
                                        anchors.leftMargin: 64
                                        anchors.right: parent.right; height: 1
                                        color: Theme.separator } } }
                    Item { width: parent.width
                           height: emptyInstalled.visible ? emptyInstalled.implicitHeight : 0
                        EmptyState { id: emptyInstalled; anchors.horizontalCenter: parent.horizontalCenter
                                     visible: Store.installed.length === 0 && !Store.busy
                                     icon: "check"; title: qsTr("Nothing installed yet")
                                     detail: qsTr("Apps you install from Discover appear here.") }
                    }
                    // Family sharing (Settings > Family):
                    // other accounts' shared libraries/remotes.
                    Text { visible: Store.familyShared.length > 0
                           width: parent.width
                           text: qsTr("Shared by family on this computer")
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.title3
                           font.weight: Font.DemiBold }
                    Repeater { model: Store.familyShared
                        delegate: Item { id: famRow
                            required property var modelData
                            width: pageCol.width; height: 56
                            Column { anchors.left: parent.left
                                     anchors.leftMargin: 6
                                     anchors.right: parent.right
                                     anchors.rightMargin: 140
                                     anchors.verticalCenter: parent.verticalCenter
                                     spacing: 2
                                Text { width: parent.width
                                       elide: Text.ElideRight
                                       text: famRow.modelData.name
                                             + (famRow.modelData.version
                                                ? "  " + famRow.modelData.version : "")
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.title3
                                       font.weight: Font.DemiBold }
                                Text { width: parent.width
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
                                enabled: !Store.busy
                                label: famRow.modelData.kind === "app"
                                       ? qsTr("Find") : qsTr("Add source")
                                onClicked: {
                                    if (famRow.modelData.kind === "app") {
                                        win.page = "discover"
                                        Store.search(famRow.modelData.appId)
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
                        Text { anchors.verticalCenter: parent.verticalCenter
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.callout
                               text: qsTr("Verbatim flatpak history, below.") } }
                    Rectangle { visible: Store.jobOutput.length > 0
                                width: parent.width; radius: Theme.radiusMedia; color: Theme.grouped
                                height: Math.min(200, histText.implicitHeight + 28)
                        Flickable { anchors.fill: parent; anchors.margins: 14
                                    clip: true; contentWidth: width
                                    contentHeight: histText.implicitHeight
                            Text { id: histText; width: parent.width
                                   wrapMode: Text.Wrap; text: Store.jobOutput
                                   color: Theme.text; font.family: Theme.monoFont
                                   font.pixelSize: Theme.subhead; lineHeight: 1.4 } } }
                    Text { width: parent.width; wrapMode: Text.Wrap; color: Theme.muted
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
                        Repeater { model: Store.queuedActions
                            delegate: Item { id: queueRow
                                required property var modelData
                                required property int index
                                width: pageCol.width; implicitHeight: 64
                                Column { anchors.left: parent.left
                                         anchors.leftMargin: 14
                                         anchors.right: queueBtns.left
                                         anchors.rightMargin: 12
                                         anchors.verticalCenter: parent.verticalCenter
                                         spacing: 2
                                    Text { width: parent.width
                                           elide: Text.ElideRight
                                           text: queueRow.modelData.label
                                           color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.fontSize
                                           font.weight: Font.DemiBold }
                                    Text { width: parent.width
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
                                    Text { width: parent.width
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
                        Text { visible: Store.checkingUpdates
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
                    Text { width: parent.width; wrapMode: Text.Wrap
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout
                           text: Store.updatesCheckedText }
                    Column { width: parent.width; spacing: 6
                        Repeater { model: Store.updates
                            delegate: Item { id: updRow; required property var modelData
                                width: pageCol.width; height: 68
                                AppTile { x: 8; anchors.verticalCenter: parent.verticalCenter
                                          name: updRow.modelData.name
                                          iconSource: updRow.modelData.iconSource || "" }
                                Column { anchors.left: parent.left; anchors.leftMargin: 64
                                         anchors.right: updBtns.left
                                         anchors.rightMargin: 12
                                         anchors.verticalCenter: parent.verticalCenter
                                         spacing: 2
                                    Text { width: parent.width; elide: Text.ElideRight
                                           text: updRow.modelData.name
                                           color: Theme.text; font.family: Theme.font
                                           font.pixelSize: Theme.title3
                                           font.weight: Font.DemiBold }
                                    Text { width: parent.width; elide: Text.ElideRight
                                           text: win.sourceLabel(updRow.modelData)
                                                 + " · " + updRow.modelData.version
                                           color: Theme.muted; font.family: Theme.font
                                           font.pixelSize: Theme.callout } }
                                Row { id: updBtns; anchors.right: parent.right; spacing: 8
                                      anchors.verticalCenter: parent.verticalCenter
                                    LaneBadge { lane: "Linux"
                                                anchors.verticalCenter: parent.verticalCenter }
                                    GetPill { enabled: !Store.busy
                                        label: win.sourceOf(updRow.modelData) === "Flatpak"
                                               ? qsTr("Update") : qsTr("System Update")
                                        anchors.verticalCenter: parent.verticalCenter
                                        onClicked: {
                                            if (win.sourceOf(updRow.modelData) === "Flatpak")
                                                Store.updateApp("Flatpak", updRow.modelData.appId)
                                            else { win.page = "system"; Store.checkSystemUpdates() }
                                        } } }
                                Rectangle { anchors.bottom: parent.bottom
                                            anchors.left: parent.left
                                            anchors.leftMargin: 64
                                            anchors.right: parent.right; height: 1
                                            color: Theme.separator } } }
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
                            Text { width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.fontSize; lineHeight: 1.35
                                   text: Store.pacmanAvailable
                                       ? (Store.systemUpdates.length > 0
                                          ? qsTr("%1 Arch update(s)%2 available.").arg(Store.systemUpdates.filter(r => (r.source || "Arch") === "Arch").length).arg(Store.systemUpdates.some(r => r.source === "AUR") ? qsTr(" and %1 AUR update(s) (not applied by Update Now)").arg(Store.systemUpdates.filter(r => r.source === "AUR").length) : "")
                                          : qsTr("No system updates found at the last check."))
                                       : qsTr("System updates aren't available on this computer.") }
                            Text { width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout; lineHeight: 1.35
                                   text: Store.snapshotStatus }
                            // Failed automatic install (Lane A
                            // Dec 22): honest banner + real Retry.
                            Row { visible: Store.autoUpdateFailed
                                  width: parent.width - 28; spacing: 8
                                Text { width: parent.width - 110
                                       wrapMode: Text.Wrap
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.callout
                                       lineHeight: 1.35
                                       text: Store.autoUpdateStatus }
                                GlassButton { label: qsTr("Retry")
                                              enabled: !Store.busy
                                              onClicked: Store.retryAutoUpdate() } }
                            Text { width: parent.width - 28; wrapMode: Text.Wrap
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
                                Text { visible: Store.checkingSystem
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
                        Repeater { model: Store.systemUpdates
                            delegate: Item { id: sysRow; required property var modelData
                                width: pageCol.width; height: 56
                                Column { anchors.left: parent.left; anchors.leftMargin: 6
                                         anchors.right: parent.right; anchors.rightMargin: 110
                                         anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                    Text { width: parent.width; elide: Text.ElideRight
                                           text: sysRow.modelData.name
                                           color: Theme.text; font.family: Theme.font
                                           font.pixelSize: Theme.title3
                                           font.weight: Font.DemiBold }
                                    Text { width: parent.width; elide: Text.ElideRight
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
                    Rectangle { visible: Store.jobOutput.length > 0
                                width: parent.width; radius: Theme.radiusMedia; color: Theme.grouped
                                height: Math.min(220, sysOutText.implicitHeight + 28)
                        Flickable { anchors.fill: parent; anchors.margins: 14
                                    clip: true; contentWidth: width
                                    contentHeight: sysOutText.implicitHeight
                            Text { id: sysOutText; width: parent.width
                                   wrapMode: Text.Wrap; text: Store.jobOutput
                                   color: Theme.text; font.family: Theme.monoFont
                                   font.pixelSize: Theme.subhead; lineHeight: 1.4 } } } }

                // ---------- Sources ----------
                Column { visible: win.page === "sources"
                         width: parent.width; spacing: 16
                    Text { width: parent.width; wrapMode: Text.Wrap
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.fontSize; lineHeight: 1.35
                           text: qsTr("Apps install per-user from these Flatpak sources. Removing a source does not uninstall its apps; it only stops new installs and updates from there.") }
                    GroupedSection { width: parent.width; title: qsTr("Configured sources")
                        Repeater { model: Store.remotes
                            delegate: Item { id: srcRow; required property var modelData
                                required property int index
                                width: pageCol.width; implicitHeight: 52
                                Column { anchors.left: parent.left; anchors.leftMargin: 14
                                         anchors.right: removeBtn.left; anchors.rightMargin: 12
                                         anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                    Text { width: parent.width; elide: Text.ElideRight
                                           text: srcRow.modelData.name; color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.fontSize
                                           font.weight: Font.DemiBold }
                                    Text { width: parent.width; elide: Text.ElideRight
                                           text: srcRow.modelData.url; color: Theme.muted
                                           font.family: Theme.font
                                           font.pixelSize: Theme.callout } }
                                GlassButton { id: removeBtn; label: qsTr("Remove")
                                              danger: true; enabled: !Store.busy
                                              anchors.right: parent.right
                                              anchors.rightMargin: 14
                                              anchors.verticalCenter: parent.verticalCenter
                                              onClicked: Store.removeRemote(srcRow.modelData.name) }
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
                            Text { width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.fontSize
                                   text: Store.pacmanAvailable
                                       ? (Store.archRepos.length > 0
                                          ? Store.archReposText
                                          : qsTr("Reading /etc/pacman.conf…"))
                                       : qsTr("System package repositories aren't available on this computer.") }
                            Text { width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout; lineHeight: 1.35
                                   text: qsTr("Read-only here — edit /etc/pacman.conf to change repositories. Arch installs ask for admin authorisation and are never a partial upgrade.") } } }
                    GroupedSection { width: parent.width; title: qsTr("AUR (community, unsupported)")
                        Column { width: parent.width; spacing: 4
                                 topPadding: 12; bottomPadding: 12
                                 leftPadding: 14; rightPadding: 14
                            Text { width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.fontSize; lineHeight: 1.35
                                   text: Store.aurHelper
                                       ? qsTr("Search with the aur: prefix (via %1). AUR packages build from source — always review the PKGBUILD; they are not supported by Arch or Vision.").arg(Store.aurHelper)
                                       : qsTr("No AUR helper (yay/paru) installed — AUR search is unavailable, nothing is faked.") } } }
                    GroupedSection { width: parent.width; title: qsTr("AppStream metadata")
                        Column { width: parent.width; spacing: 8
                                 topPadding: 12; bottomPadding: 12
                                 leftPadding: 14; rightPadding: 14
                            Text { width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout; lineHeight: 1.35
                                   text: Store.appStreamStatus }
                            Text { width: parent.width - 28; wrapMode: Text.Wrap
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
                            Text { width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout; lineHeight: 1.35
                                   text: Store.connectivityText }
                            Text { width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout; lineHeight: 1.35
                                   text: Store.meteredText }
                            Text { width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout; lineHeight: 1.35
                                   text: Store.offloadStatus }
                            Text { width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout; lineHeight: 1.35
                                   text: (Store.resultsCacheText
                                              ? Store.resultsCacheText + " " : "")
                                         + Store.updatesCheckedText }
                            Text { width: parent.width - 28; wrapMode: Text.Wrap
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
                            Text { width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout
                                   text: qsTr("Only add sources you trust — apps from a source run with the permissions shown at install time.") } } } }
                // ---------- Compatibility ----------
                Column { visible: win.page === "compat"
                         width: parent.width; spacing: 16
                    Text { width: parent.width; wrapMode: Text.Wrap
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
                                Rectangle { width: 8; height: 8; radius: 4
                                            anchors.left: parent.left
                                            anchors.leftMargin: 14
                                            anchors.verticalCenter: parent.verticalCenter
                                            color: laneRow.modelData.available
                                                   ? "#2f9e6e" : Theme.off }
                                Column { anchors.left: parent.left
                                         anchors.leftMargin: 34
                                         anchors.right: parent.right
                                         anchors.rightMargin: 14
                                         anchors.verticalCenter: parent.verticalCenter
                                         spacing: 2
                                    Text { width: parent.width; elide: Text.ElideRight
                                           text: laneRow.modelData.name + " · "
                                                 + laneRow.modelData.tool
                                           color: Theme.text; font.family: Theme.font
                                           font.pixelSize: Theme.fontSize
                                           font.weight: Font.DemiBold }
                                    Text { width: parent.width; elide: Text.ElideRight
                                           text: laneRow.modelData.note
                                           color: Theme.muted; font.family: Theme.font
                                           font.pixelSize: Theme.callout } }
                                Rectangle { visible: laneRow.index < Store.lanes.length - 1
                                            anchors.bottom: parent.bottom
                                            anchors.left: parent.left
                                            anchors.leftMargin: 34
                                            anchors.right: parent.right; height: 1
                                            color: Theme.separator } } } }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout; lineHeight: 1.35
                           text: qsTr("Apps that need kernel anti-cheat, banking checks or Metal graphics are refused rather than opened broken. Windows apps each get their own isolated environment.") } }
            }
        }
    }

    Rectangle { id: storeThumb; parent: scroller.parent; z: 5
        width: 6; radius: 3
        x: scroller.x + scroller.width - width - 3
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
        sheetHeight: installCol.implicitHeight + 92
        Column { id: installCol; spacing: 16; width: parent.width
            Row { width: parent.width; spacing: 16
                AppTile { width: 56; height: 56; radius: Theme.radiusCard
                    anchors.verticalCenter: parent.verticalCenter
                    name: win.pendingInstall ? win.pendingInstall.name : ""
                    iconSource: win.pendingInstall
                                ? (win.pendingInstall.iconSource || "") : "" }
                Column { width: parent.width - 70; spacing: 4
                    anchors.verticalCenter: parent.verticalCenter
                    Text { width: parent.width; elide: Text.ElideRight
                        text: win.pendingInstall
                              ? win.pendingInstall.name : ""
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.title2
                        font.weight: Font.Bold }
                    Text { width: parent.width; elide: Text.ElideRight
                        text: win.pendingInstall
                            ? ((win.pendingInstall.version
                                  ? win.pendingInstall.version + " · " : "")
                               + win.sourceLabel(win.pendingInstall)
                               + " · " + win.pendingInstall.appId) : ""
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.callout } } }
            Text { width: parent.width; wrapMode: Text.Wrap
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
            Text { width: parent.width; wrapMode: Text.Wrap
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
                Text { id: installNoteText
                    anchors.left: parent.left; anchors.leftMargin: 14
                    anchors.right: parent.right; anchors.rightMargin: 14
                    anchors.verticalCenter: parent.verticalCenter
                    wrapMode: Text.Wrap; lineHeight: 1.35
                    text: win.installNote(win.pendingInstall)
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: Theme.callout } }
            // Flow, right-aligned: Cancel+Permissions+Review+
            // Queue Install is wider than the 440px sheet
            // interior and clipped off the left edge.
            Flow { spacing: 8; width: parent.width
                   layoutDirection: Qt.RightToLeft
                GlassButton { primary: true
                    label: Store.connectivityKnown && !Store.online
                           ? qsTr("Queue Install") : qsTr("Install")
                    enabled: !Store.busy && win.pendingInstall !== null
                        && !win.pendingInstall.installed
                        && win.installable(win.pendingInstall)
                    onClicked: { const a = win.pendingInstall
                                 installSheet.close()
                                 Store.installApp(win.sourceOf(a),
                                                  win.remoteOf(a),
                                                  a.appId) } }
                GlassButton { label: qsTr("Review Install")
                    enabled: !Store.busy && win.pendingInstall !== null
                        && win.installable(win.pendingInstall)
                    onClicked: { const a = win.pendingInstall
                                 installSheet.close()
                                 Store.dryRunApp(win.sourceOf(a),
                                                 win.remoteOf(a), a.appId) } }
                GlassButton { label: qsTr("Permissions")
                    enabled: !Store.permissionsBusy
                             && win.pendingInstall !== null
                    onClicked: { const a = win.pendingInstall
                                 installSheet.close()
                                 win.showPermissionsFor(a, !!a.installed) } }
                GlassButton { label: qsTr("Cancel")
                    onClicked: installSheet.close() } } } }

    // ---- Permissions sheet ----
    // Flatpak: effective permissions + the user's own overrides, or
    // the remote metadata's declared sandbox before install.
    // Installed Flatpak apps get editor toggles (flatpak override);
    // Arch: honest "not sandboxed". Raw output stays visible.
    GlassSheet { id: permissionsSheet; title: qsTr("Permissions")
        sheetWidth: 560; sheetHeight: 580
        Column { spacing: 12; width: parent.width; height: parent.height
            Text { id: permTitle; width: parent.width; elide: Text.ElideRight
                   text: Store.permissions.title || ""
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: Theme.title2; font.weight: Font.Bold }
            Text { id: permSummary; width: parent.width; wrapMode: Text.Wrap
                   text: Store.permissionsBusy
                         ? qsTr("Reading permissions…")
                         : (Store.permissions.summary || "")
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: Theme.fontSize; lineHeight: 1.35 }
            Text { id: permNote; width: parent.width; wrapMode: Text.Wrap
                   visible: !!(Store.permissions.note)
                   text: Store.permissions.note || ""
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout; lineHeight: 1.35 }
            Flickable { width: parent.width; clip: true
                        height: Math.max(110, parent.height
                            - permTitle.implicitHeight
                            - permSummary.implicitHeight
                            - (permNote.visible
                               ? permNote.implicitHeight + 12 : 0) - 78)
                        contentWidth: width
                        contentHeight: permCol.implicitHeight
                Column { id: permCol; width: parent.width; spacing: 0
                    Text { visible: !!(Store.permissions.editable)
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
                                        color: permToggleItem.modelData.level === "broad"
                                               ? Theme.dangerFill
                                               : permToggleItem.modelData.level === "caution"
                                                 ? "#e8a13a" : "#2f9e6e" }
                            Column { id: permToggleText; spacing: 2
                                     anchors.left: parent.left
                                     anchors.leftMargin: 22
                                     anchors.right: parent.right
                                     anchors.rightMargin: 62
                                     anchors.verticalCenter: parent.verticalCenter
                                Text { width: parent.width; wrapMode: Text.Wrap
                                       text: permToggleItem.modelData.label
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: Theme.fontSize
                                       font.weight: Font.DemiBold }
                                Text { width: parent.width; wrapMode: Text.Wrap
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
                    Text { visible: !!(Store.permissions.editable)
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
                                        color: permRowItem.modelData.level === "broad"
                                               ? Theme.dangerFill
                                               : permRowItem.modelData.level === "caution"
                                                 ? "#e8a13a" : "#2f9e6e" }
                            Column { id: permTextCol; spacing: 2
                                     anchors.left: parent.left
                                     anchors.leftMargin: 22
                                     anchors.right: parent.right
                                     anchors.verticalCenter: parent.verticalCenter
                                Text { width: parent.width; wrapMode: Text.Wrap
                                       text: permRowItem.modelData.label
                                             + (permRowItem.modelData.level === "broad"
                                                ? qsTr("  ·  broad access") : "")
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: Theme.fontSize
                                       font.weight: Font.DemiBold }
                                Text { width: parent.width; wrapMode: Text.Wrap
                                       visible: !!(permRowItem.modelData.detail)
                                       text: permRowItem.modelData.detail || ""
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.callout
                                       lineHeight: 1.3 }
                                Text { width: parent.width; elide: Text.ElideRight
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
                                    contentWidth: width
                                    contentHeight: permRawText.implicitHeight
                            Text { id: permRawText; width: parent.width
                                   wrapMode: Text.Wrap
                                   text: Store.permissions.raw || ""
                                   color: Theme.text
                                   font.family: Theme.monoFont
                                   font.pixelSize: Theme.caption
                                   lineHeight: 1.35 } } } } }
            Row { spacing: 8; anchors.right: parent.right
                GlassButton { label: qsTr("Done"); primary: true
                              onClicked: permissionsSheet.close() } } } }

}
