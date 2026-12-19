pragma ComponentBehavior: Bound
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
    width: 1120; height: 720; visible: true; title: qsTr("Store")
    minimumWidth: 900; minimumHeight: 600
    color: "transparent"
    // Danger as small text/glyph: Theme.dangerText (>=5:1 both
    // bodies; the old local copy kept raw Theme.danger in dark).
    property string page: "discover"
    property string currentCategory: ""
    property var selected: null
    property var compat: null
    property string leftoverText: ""
    property string pendingUninstall: ""
    property var pendingInstall: null // app awaiting install confirm
    property bool pendingSystemUpdate: false
    property string sortMode: "name"
    property bool discoverSeeded: false
    Connections { target: Store
        function onChanged() {
            if (!win.discoverSeeded && !Store.busy
                    && win.page === "discover"
                    && Store.results.length === 0) {
                win.discoverSeeded = true
                Store.browseCategory("Create")
            }
        } }
    readonly property bool browsePage: page === "discover"
        || page === "create" || page === "work" || page === "play"
        || page === "develop" || page === "categories"
    readonly property string pageTitle: page === "discover" ? qsTr("Discover")
        : page === "create" ? qsTr("Create")
        : page === "work" ? qsTr("Work")
        : page === "play" ? qsTr("Play")
        : page === "develop" ? qsTr("Develop")
        : page === "categories" ? qsTr("Categories")
        : page === "installed" ? qsTr("Installed")
        : page === "updates" ? qsTr("Updates")
        : page === "system" ? qsTr("System Update")
        : page === "sources" ? qsTr("Sources") : qsTr("Compatibility")
    readonly property string pageSubtitle: page === "discover"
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
        : qsTr("Will it run on Vision?")
    // Results, optionally re-sorted client-side; the data itself is
    // exactly what the remote returned.
    readonly property var displayResults: {
        const rows = Store.results.slice()
        if (win.sortMode === "version")
            rows.sort((a, b) => String(b.version).localeCompare(String(a.version)))
        else
            rows.sort((a, b) => String(a.name).localeCompare(String(b.name)))
        return rows
    }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        Store.refresh()
    }
    function laneColor(lane) {
        return lane === "Linux" ? "#2f9e6e" : lane === "Windows" ? "#2f7fd0"
             : lane === "Android" ? "#7ac74f" : lane === "macOS" ? "#9a9aa5" : "#e5484d"
    }
    function remoteOf(app) {
        return String(app.remotes).split(",")[0].trim() || "flathub"
    }
    // GET opens the confirm sheet (App Store grammar: one clear verb,
    // source + terms stated before anything installs); the sheet's
    // Install is the only path into Store.installApp from Discover.
    function askInstall(app) {
        win.pendingInstall = app; win.selected = app
        installSheet.open()
    }
    function showPermissionsFor(app, installed) {
        Store.showPermissions(app.source || "Flatpak", win.remoteOf(app),
                              app.appId, installed)
        permissionsSheet.open()
    }
    function installNote(app) {
        if (!app) return ""
        const src = app.source || "Flatpak"
        const offline = Store.connectivityKnown && !Store.online
            ? qsTr(" You're offline: Install queues this and retries "
                   + "when the connection returns — it is not "
                   + "installed yet.") : ""
        if (src === "Arch")
            return qsTr("Arch repository package. Installing asks for "
                        + "admin authorisation and is never a partial "
                        + "upgrade. Arch packages are not sandboxed.")
                   + offline
        if (src === "AUR")
            return qsTr("AUR package — built from source on this device "
                        + "by your AUR helper. Review it first; the AUR "
                        + "is community-maintained, not Arch-official.")
                   + offline
        return qsTr("Flatpak from %1, installed for your user only. "
                    + "No store account — check Permissions to see "
                    + "exactly what it can reach.").arg(win.remoteOf(app))
               + offline
    }
    function openCategory(id, name) {
        win.page = id; win.currentCategory = name; win.selected = null
        Store.browseCategory(name)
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
    // Floating original tile shape for the hero artwork.
    component HeroTile: Rectangle {
        id: heroTile
        property string icon: "star"
        property color from: "#5e5ce6"
        property color to: "#64d2ff"
        width: 72; height: 72; radius: 18; clip: true
        gradient: Gradient { orientation: Gradient.Horizontal
            GradientStop { position: 0; color: heroTile.from }
            GradientStop { position: 1; color: heroTile.to } }
        Rectangle { anchors.top: parent.top; anchors.left: parent.left
                    anchors.right: parent.right; height: parent.height / 2
                    color: Qt.rgba(1, 1, 1, 0.16) }
        Rectangle { anchors.fill: parent; radius: parent.radius
                    color: "transparent"; border.width: 1
                    border.color: Qt.rgba(1, 1, 1, 0.35) }
        GlassIcon { anchors.centerIn: parent; name: parent.icon
                    width: 32; height: 32
                    // Pale pairs (cyan/green, pink/orange) wash a
                    // white glyph out -- dark ink there, as AppTile.
                    color: (heroTile.from === "#64d2ff"
                            || heroTile.to === "#64d2ff"
                            || heroTile.to === "#ff9f0a")
                           ? "#1c1c20" : "white" }
    }

    // ---- Content ground: white in light, near-black in dark ----
    Rectangle { anchors.fill: parent; color: Theme.contentGlass
                radius: win.chromeActive ? Theme.windowRadius : 0 }

    // ---- Floating inset sidebar ----
    // Soft shadow under the floating sidebar (GlassSidebar itself
    // carries only hairline + specular; floating chrome casts).
    Rectangle { z: 1; anchors.fill: sidebar
                anchors.margins: -2
                anchors.topMargin: 4; anchors.bottomMargin: -6
                radius: Theme.radiusCard + 2; color: Theme.shadowSoft
                opacity: Theme.reduceTransparency ? 0 : 0.55 }
    GlassSidebar { id: sidebar; z: 2
        color: Theme.dark ? "#242424" : Theme.sidebarGlass
        anchors.left: parent.left; anchors.leftMargin: Theme.sidebarInset
        anchors.top: parent.top; anchors.topMargin: Theme.sidebarInset
        anchors.bottom: parent.bottom; anchors.bottomMargin: Theme.sidebarInset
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
                                          win.selected = null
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
                    badge: sideItem.modelData.id === "updates"
                           && Store.updates.length > 0
                           ? String(Store.updates.length) : ""
                    onClicked: {
                        if (sideItem.modelData.cat)
                            win.openCategory(sideItem.modelData.id,
                                             sideItem.modelData.cat)
                        else {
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
                    { id: "system", label: qsTr("System Update"), icon: "refresh" },
                    { id: "sources", label: qsTr("Sources"), icon: "globe" },
                    { id: "compat", label: qsTr("Compatibility"), icon: "shield" } ]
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
            Item { width: parent.width
                   // Fixed rows + spacing + account row total
                   // 528: 524 overflowed the column by 4px at
                   // minimum height, clipping the account row.
                   height: Math.max(8, parent.height - 528) }
            Rectangle { width: parent.width - 16; x: 8; height: 1
                        color: Theme.separator }
            Item { width: 1; height: 6 }
            // Account row — honest local user, no store account exists.
            Row { width: parent.width; spacing: 10; leftPadding: 8
                Rectangle { width: 34; height: 34; radius: 17; clip: true
                            anchors.verticalCenter: parent.verticalCenter
                    gradient: Gradient { orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: "#48484e" }
                        GradientStop { position: 1; color: "#2c2c30" } }
                    Rectangle { width: 12; height: 12; radius: 6; color: "white"
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: 7 }
                    Rectangle { width: 22; height: 14; radius: 7; color: "white"
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: 22 } }
                Column { anchors.verticalCenter: parent.verticalCenter; spacing: 2
                    Text { text: qsTr("Local user"); color: Theme.text
                           width: 150; elide: Text.ElideRight
                           font.family: Theme.font; font.pixelSize: Theme.fontSize
                           font.weight: Font.DemiBold }
                    Text { text: qsTr("No account needed")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead; width: 150
                           elide: Text.ElideRight } } }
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
                             width: parent.width - (Store.busy ? 210 : 0) }
                Rectangle { visible: Store.busy; width: 120; height: 6; radius: 3
                            Accessible.role: Accessible.ProgressBar
                            Accessible.name: qsTr("Store activity")
                            Accessible.description: Store.progress >= 0
                                ? qsTr("%1 percent").arg(Store.progress)
                                : qsTr("Working")
                            anchors.verticalCenter: parent.verticalCenter
                            color: Theme.off; clip: true
                    Rectangle { height: parent.height; radius: 3; color: Theme.accent
                                Behavior on width { NumberAnimation {
                                    duration: Theme.reduceMotion ? 0
                                              : Theme.fadeMs
                                    easing.type: Easing.OutCubic } }
                                width: Store.progress >= 0
                                       ? parent.width * Store.progress / 100
                                       : parent.width * 0.35 } }
                GlassGroup { visible: Store.busy
                             anchors.verticalCenter: parent.verticalCenter
                    GlassIconButton { icon: "x"; label: qsTr("Cancel")
                                      onClicked: Store.cancel() } } }
            Text { width: parent.width; elide: Text.ElideRight
                   visible: !win.browsePage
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
                                      ? qsTr("Metered connection — downloads are paused by Settings > Apps and queue until an unmetered connection. ") : "")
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

                // ---------- Discover hero ----------
                Rectangle { id: hero; visible: win.page === "discover"
                    width: parent.width; height: 186; radius: Theme.radiusPanel; clip: true
                    gradient: Gradient { orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: "#141416" }
                        GradientStop { position: 0.55; color: "#242428" }
                        GradientStop { position: 1; color: "#141416" } }
                    Rectangle { width: 340; height: 340; radius: 170
                                x: parent.width - 210; y: -150
                                color: Qt.rgba(1, 1, 1, 0.07) }
                    Rectangle { width: 220; height: 220; radius: 110
                                x: parent.width - 330; y: 150
                                color: Qt.rgba(1, 1, 1, 0.05) }
                    HeroTile { icon: "edit"; from: "#ff6482"; to: "#ff9f0a"
                               x: parent.width - 300; y: 26; rotation: -8 }
                    HeroTile { icon: "play"; from: "#30d158"; to: "#64d2ff"
                               width: 88; height: 88; radius: 22
                               x: parent.width - 196; y: 58; rotation: 6 }
                    HeroTile { icon: "terminal"; from: "#0a84ff"; to: "#5e5ce6"
                               width: 60; height: 60; radius: 15
                               x: parent.width - 318; y: 112; rotation: 10 }
                    HeroTile { icon: "globe"; from: "#bf5af2"; to: "#ff6482"
                               width: 54; height: 54; radius: 14
                               x: parent.width - 110; y: 20; rotation: -12 }
                    HeroTile { icon: "store"; from: "#64d2ff"; to: "#30d158"
                               width: 48; height: 48; radius: Theme.radiusMedia
                               x: parent.width - 92; y: 124; rotation: 8 }
                    Column { x: 32; anchors.verticalCenter: parent.verticalCenter
                             width: Math.min(460, parent.width - 400); spacing: 8
                        Text { text: qsTr("STORE")
                               color: Qt.rgba(1, 1, 1, 0.82); font.family: Theme.font
                               font.pixelSize: Theme.subhead; font.weight: Font.Bold
                               font.letterSpacing: 1.6 }
                        Text { width: parent.width; wrapMode: Text.Wrap
                               text: qsTr("Every app your computer can run.")
                               color: "white"; font.family: Theme.font
                               font.pixelSize: 26; font.weight: Font.Bold
                               lineHeight: 1.12 }
                        Text { width: parent.width; wrapMode: Text.Wrap
                               text: qsTr("Linux native, plus Windows, Android and macOS through compatibility lanes — checked before anything installs.")
                               color: Qt.rgba(1, 1, 1, 0.78); font.family: Theme.font
                               font.pixelSize: Theme.title3; lineHeight: 1.35 }
                        Item { width: 1; height: 6 }
                        Rectangle { id: heroBrowseBtn
                                    width: heroBtn.implicitWidth + 32; height: 32
                                    radius: Theme.radiusCapsule
                                    color: heroArea.containsMouse
                                           ? Qt.rgba(1, 1, 1, 0.88) : "white"
                                    Behavior on color { ColorAnimation {
                                        duration: Theme.hoverMs } }
                                    scale: heroArea.pressed
                                           && !Theme.reduceMotion
                                           ? Theme.pressScale : 1
                                    Behavior on scale { NumberAnimation {
                                        duration: Theme.reduceMotion ? 0
                                                  : Theme.pressMs
                                        easing.type: Easing.OutCubic } }
                                    objectName: "localFocus"
                                    activeFocusOnTab: true
                                    Keys.onSpacePressed: win.page = "categories"
                                    Keys.onReturnPressed: win.page = "categories"
                                    Keys.onEnterPressed: win.page = "categories"
                                    border.width: heroBrowseBtn.activeFocus ? 1 : 0
                                    // White pill on the dark hero:
                                    // ring in the pill's own ink,
                                    // accentText lightens in dark
                                    // theme and vanishes on white.
                                    border.color: "#141416"
                            Text { id: heroBtn; anchors.centerIn: parent
                                   text: qsTr("Browse categories"); color: "#141416"
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize
                                   font.weight: Font.DemiBold }
                            MouseArea { id: heroArea; anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: win.page = "categories" }
                            Accessible.role: Accessible.Button
                            Accessible.name: heroBtn.text
                            Accessible.focusable: true
                            Accessible.onPressAction: win.page = "categories" } } }

                // ---------- Editorial cards ----------
                Row { visible: win.page === "discover"
                      width: parent.width; spacing: 20
                    Rectangle { id: createCard
                                width: (parent.width - 20) / 2; height: 136
                                radius: Theme.radiusPanel; clip: true
                                objectName: "localFocus"
                                activeFocusOnTab: true
                                Keys.onSpacePressed: win.openCategory("create", "Create")
                                Keys.onReturnPressed: win.openCategory("create", "Create")
                                Keys.onEnterPressed: win.openCategory("create", "Create")
                                border.width: createCard.activeFocus ? 1 : 1
                                border.color: createCard.activeFocus
                                              ? Theme.focusRing : Theme.separator
                                color: createArea.containsMouse ? Theme.hover
                                       : Theme.grouped
                                Behavior on color { ColorAnimation {
                                    duration: Theme.hoverMs } }
                                scale: createArea.pressed && !Theme.reduceMotion
                                       ? 0.99 : 1
                                Behavior on scale { NumberAnimation {
                                    duration: Theme.reduceMotion ? 0
                                              : Theme.pressMs
                                    easing.type: Easing.OutCubic } }
                        Rectangle { width: 190; height: 190; radius: 95
                                    x: parent.width - 130; y: 40
                            gradient: Gradient { orientation: Gradient.Horizontal
                                GradientStop { position: 0; color: "#ff6482" }
                                GradientStop { position: 1; color: "#ff9f0a" } }
                            GlassIcon { name: "edit"; width: 40; height: 40
                                        color: "white"
                                        anchors.centerIn: parent
                                        anchors.horizontalCenterOffset: -14
                                        anchors.verticalCenterOffset: -24 } }
                        Column { x: 24; y: 24; width: parent.width - 150; spacing: 6
                            Text { text: qsTr("CREATE"); color: Theme.accentText
                                   font.family: Theme.font
                                   font.pixelSize: Theme.subhead
                                   font.weight: Font.Bold; font.letterSpacing: 1.4 }
                            Text { width: parent.width; wrapMode: Text.Wrap
                                   text: qsTr("Make something")
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.title1
                                   font.weight: Font.Bold; lineHeight: 1.15 }
                            Text { width: parent.width; wrapMode: Text.Wrap
                                   text: qsTr("Photo, design and media tools, straight from your remotes.")
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout; lineHeight: 1.35 } }
                        MouseArea { id: createArea; anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: win.openCategory("create", "Create") }
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Create")
                        Accessible.focusable: true
                        Accessible.onPressAction: win.openCategory("create", "Create") }
                    Rectangle { id: compatCard
                                width: (parent.width - 20) / 2; height: 136
                                radius: Theme.radiusPanel; clip: true
                                objectName: "localFocus"
                                activeFocusOnTab: true
                                Keys.onSpacePressed: win.page = "compat"
                                Keys.onReturnPressed: win.page = "compat"
                                Keys.onEnterPressed: win.page = "compat"
                                border.width: compatCard.activeFocus ? 1 : 1
                                border.color: compatCard.activeFocus
                                              ? Theme.focusRing : Theme.separator
                                color: compatArea.containsMouse ? Theme.hover
                                       : Theme.grouped
                                Behavior on color { ColorAnimation {
                                    duration: Theme.hoverMs } }
                                scale: compatArea.pressed && !Theme.reduceMotion
                                       ? 0.99 : 1
                                Behavior on scale { NumberAnimation {
                                    duration: Theme.reduceMotion ? 0
                                              : Theme.pressMs
                                    easing.type: Easing.OutCubic } }
                        Rectangle { width: 190; height: 190; radius: 95
                                    x: parent.width - 130; y: 40
                            gradient: Gradient { orientation: Gradient.Horizontal
                                GradientStop { position: 0; color: "#0a84ff" }
                                GradientStop { position: 1; color: "#30d158" } }
                            GlassIcon { name: "shield"; width: 40; height: 40
                                        color: "white"
                                        anchors.centerIn: parent
                                        anchors.horizontalCenterOffset: -14
                                        anchors.verticalCenterOffset: -24 } }
                        Column { x: 24; y: 24; width: parent.width - 150; spacing: 6
                            Text { text: qsTr("COMPATIBILITY"); color: Theme.accentText
                                   font.family: Theme.font
                                   font.pixelSize: Theme.subhead
                                   font.weight: Font.Bold; font.letterSpacing: 1.4 }
                            Text { width: parent.width; wrapMode: Text.Wrap
                                   text: qsTr("Will it run?")
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.title1
                                   font.weight: Font.Bold; lineHeight: 1.15 }
                            Text { width: parent.width; wrapMode: Text.Wrap
                                   text: qsTr("Check a Windows, Android or macOS file before you open it.")
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout; lineHeight: 1.35 } }
                        MouseArea { id: compatArea; anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: win.page = "compat" }
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Compatibility")
                        Accessible.focusable: true
                        Accessible.onPressAction: win.page = "compat" } }

                // ---------- Categories chips ----------
                Flow { visible: win.page === "categories"
                       width: parent.width; spacing: 8
                    Repeater { model: Store.categories
                        delegate: GlassButton { id: catBtn
                            required property var modelData
                            label: catBtn.modelData.name; enabled: !Store.busy
                            primary: win.currentCategory === catBtn.modelData.name
                            onClicked: { win.currentCategory = catBtn.modelData.name
                                         win.selected = null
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
                            onClicked: Store.search(recentBtn.modelData) } }
                    GlassButton { label: qsTr("Clear")
                                  onClicked: Store.clearRecentSearches() } }
                // ---------- Results (Discover + categories) ----------
                Column { visible: win.browsePage; width: parent.width; spacing: 6
                    Row { width: parent.width; spacing: 12
                        Column { width: parent.width - 190; spacing: 2
                            Text { width: parent.width; elide: Text.ElideRight
                                   text: win.page === "discover"
                                         ? qsTr("From Arch + your remotes")
                                         : (win.currentCategory
                                            ? win.currentCategory + qsTr(" apps")
                                            : qsTr("Pick a category"))
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.title2
                                   font.weight: Font.Bold }
                            Text { width: parent.width; elide: Text.ElideRight
                                   text: Store.results.length > 0
                                         ? qsTr("%1 real results — review size, runtime and permissions before installing.").arg(Store.results.length)
                                         : qsTr("Nothing to show yet — search or pick a category.")
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout } }
                        GlassSegmented { visible: Store.results.length > 0
                            anchors.verticalCenter: parent.verticalCenter
                            options: [{ label: qsTr("Name"), value: "name" },
                                      { label: qsTr("Version"), value: "version" }]
                            value: win.sortMode
                            onChanged: value => win.sortMode = value } }
                    Item { width: 1; height: 6 }
                    Flow { width: parent.width; spacing: 16
                    Repeater { model: win.displayResults
                        delegate: Item { id: row; required property var modelData
                            readonly property bool expanded: win.selected !== null
                                && win.selected.appId === row.modelData.appId
                            // Two columns: three elided even short
                            // app names beside the Get pill.
                            width: expanded ? pageCol.width
                                   : Math.max(240, (pageCol.width - 16) / 2)
                            height: expanded ? 76 + detailCol.implicitHeight + 14 : 76
                            Behavior on height {
                                NumberAnimation { duration: Theme.springMs
                                                  easing.type: Easing.OutCubic } }
                            Rectangle { anchors.fill: parent
                                        radius: Theme.radiusMedia
                                color: rowArea.pressed ? Theme.selection
                                       : (row.expanded || rowArea.containsMouse
                                          ? Theme.hover : "transparent")
                                border.width: row.activeFocus ? 1 : 0
                                border.color: Theme.focusRing
                                Behavior on color { ColorAnimation {
                                    duration: Theme.hoverMs } } }
                            activeFocusOnTab: true
                            Keys.onSpacePressed: win.selected =
                                row.expanded ? null : row.modelData
                            Keys.onReturnPressed: win.selected =
                                row.expanded ? null : row.modelData
                            Keys.onEnterPressed: win.selected =
                                row.expanded ? null : row.modelData
                            Accessible.role: Accessible.Button
                            Accessible.name: row.modelData.name
                            Accessible.description: row.expanded
                                ? qsTr("Expanded. Press to collapse.")
                                : qsTr("Press to expand details.")
                            Accessible.focusable: true
                            Accessible.onPressAction: win.selected =
                                row.expanded ? null : row.modelData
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
                                               + (row.modelData.source || "Flatpak")
                                               + (row.modelData.installed
                                                  ? qsTr(" · installed") : "")
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.callout } }
                            GetPill { anchors.right: parent.right
                                      anchors.rightMargin: 8; y: 19
                                      label: Store.connectivityKnown && !Store.online
                                             ? qsTr("Queue") : qsTr("Get")
                                      enabled: !Store.busy
                                      onClicked: win.askInstall(row.modelData) }
                            // Expanded detail: description, actions, live output
                            Column { id: detailCol; visible: row.expanded
                                     opacity: row.expanded ? 1 : 0
                                     Behavior on opacity {
                                         NumberAnimation {
                                             duration: Theme.fadeMs
                                             easing.type: Easing.OutCubic } }
                                     anchors.left: parent.left; anchors.leftMargin: 64
                                     anchors.right: parent.right
                                     anchors.rightMargin: 12; y: 76; spacing: 10
                                Text { width: parent.width; wrapMode: Text.Wrap
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.fontSize; lineHeight: 1.35
                                       text: row.modelData.longDescription
                                             || row.modelData.description
                                             || row.modelData.appId }
                                Text { width: parent.width; wrapMode: Text.Wrap
                                       visible: !!(row.modelData.developer
                                                   || row.modelData.license
                                                   || row.modelData.homepage)
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.callout
                                       text: [row.modelData.developer,
                                              row.modelData.license,
                                              row.modelData.homepage]
                                             .filter(function(x) { return !!x })
                                             .join(" · ") }
                                Flow { width: parent.width; spacing: 6
                                       visible: !!(row.modelData.categories
                                                   && row.modelData.categories.length > 0)
                                    Repeater { model: row.modelData.categories || []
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
                                            visible: !!(row.modelData.screenshots
                                                        && row.modelData.screenshots.length > 0)
                                            clip: true
                                            contentWidth: shotRow.implicitWidth
                                            contentHeight: height
                                            flickableDirection: Flickable.HorizontalFlick
                                    Row { id: shotRow; spacing: 10; height: 124
                                        Repeater { model: row.modelData.screenshots || []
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
                                       visible: !!(row.modelData.metadataNote)
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.caption
                                       text: row.modelData.metadataNote || "" }
                                Text { text: row.modelData.version + " · "
                                             + row.modelData.remotes
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.callout }
                                Row { spacing: 8
                                    GetPill { enabled: !Store.busy
                                        label: Store.connectivityKnown && !Store.online
                                               ? qsTr("Queue") : qsTr("Get")
                                        onClicked: win.askInstall(row.modelData) }
                                    GlassButton { label: qsTr("Permissions")
                                        enabled: !Store.permissionsBusy
                                        onClicked: win.showPermissionsFor(
                                            row.modelData,
                                            !!row.modelData.installed) }
                                    GlassButton { label: qsTr("Details")
                                        enabled: !Store.busy
                                        onClicked: Store.detailApp(row.modelData.source || "Flatpak",
                                                                   win.remoteOf(row.modelData),
                                                                   row.modelData.appId) }
                                    GlassButton { label: qsTr("Review Install")
                                        enabled: !Store.busy
                                        onClicked: Store.dryRunApp(row.modelData.source || "Flatpak",
                                                                   win.remoteOf(row.modelData),
                                                                   row.modelData.appId) } }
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
                            Rectangle { visible: !row.expanded
                                        anchors.bottom: parent.bottom
                                        anchors.left: parent.left
                                        anchors.leftMargin: 64
                                        anchors.right: parent.right; height: 1
                                        color: Theme.separator }
                            MouseArea { id: rowArea; anchors.fill: parent; z: -1
                                        hoverEnabled: true
                                        onClicked: win.selected =
                                            row.expanded ? null : row.modelData } } } }
                    Item { width: parent.width
                           height: emptyResults.visible ? emptyResults.implicitHeight : 0
                        EmptyState { id: emptyResults; anchors.horizontalCenter: parent.horizontalCenter
                                     visible: Store.results.length === 0
                                              && win.page === "categories" 
                                     icon: "store"
                                     title: win.page === "categories"
                                            && !win.currentCategory
                                            ? qsTr("Pick a category")
                                            : win.currentCategory
                                              && win.browsePage
                                              && win.page !== "discover"
                                              ? qsTr("No apps found")
                                              : qsTr("Find an app")
                                     detail: win.currentCategory
                                             && win.browsePage
                                             && win.page !== "discover"
                                             ? qsTr("Nothing in %1 matched. Try a search in the sidebar instead.").arg(win.currentCategory)
                                             : qsTr("Search in the sidebar — real Arch repository packages plus your Flatpak remotes. Prefix a search with aur: for the AUR (labelled, builds from source).") }
                    } }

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
                                       text: (instRow.modelData.source || "Flatpak")
                                             + " · " + instRow.modelData.appId
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.callout } }
                            Row { id: instBtns; anchors.right: parent.right
                                  anchors.verticalCenter: parent.verticalCenter
                                  spacing: 8
                                GlassGroup {
                                    visible: (instRow.modelData.source || "Flatpak") === "Flatpak"
                                    GlassIconButton { icon: "search"
                                        label: qsTr("Check leftover data")
                                        enabled: !Store.busy
                                        onClicked: win.leftoverText =
                                            Store.leftoverScan(instRow.modelData.appId).text } }
                                GetPill { enabled: !Store.busy
                                    label: qsTr("Open")
                                    visible: (instRow.modelData.source || "Flatpak") === "Flatpak"
                                    onClicked: Store.launchApp(instRow.modelData.appId) }
                                GetPill { enabled: !Store.permissionsBusy
                                    label: qsTr("Permissions")
                                    onClicked: win.showPermissionsFor(
                                        instRow.modelData, true) }
                                GetPill { enabled: !Store.busy
                                    danger: true
                                    label: win.pendingUninstall === (instRow.modelData.source || "Flatpak") + ":" + instRow.modelData.appId
                                           ? qsTr("Confirm") : qsTr("Remove")
                                    onClicked: {
                                        if (win.pendingUninstall === (instRow.modelData.source || "Flatpak") + ":" + instRow.modelData.appId) {
                                            win.pendingUninstall = ""
                                            Store.removeApp(instRow.modelData.source || "Flatpak",
                                                            instRow.modelData.appId)
                                        } else {
                                            win.pendingUninstall = (instRow.modelData.source || "Flatpak") + ":" + instRow.modelData.appId
                                            win.leftoverText =
                                                (instRow.modelData.source || "Flatpak") === "Flatpak"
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
                    Row { spacing: 8
                        GlassButton { label: qsTr("Check for Updates")
                                      enabled: !Store.busy
                                      onClicked: Store.checkUpdates() }
                        GlassButton { label: qsTr("Update All Flatpak"); primary: true
                                      enabled: !Store.busy && Store.updates.length > 0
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
                                           text: (updRow.modelData.source || "Flatpak")
                                                 + " · " + updRow.modelData.version
                                           color: Theme.muted; font.family: Theme.font
                                           font.pixelSize: Theme.callout } }
                                Row { id: updBtns; anchors.right: parent.right; spacing: 8
                                      anchors.verticalCenter: parent.verticalCenter
                                    LaneBadge { lane: "Linux"
                                                anchors.verticalCenter: parent.verticalCenter }
                                    GetPill { enabled: !Store.busy
                                        label: (updRow.modelData.source || "Flatpak") === "Flatpak"
                                               ? qsTr("Update") : qsTr("System Update")
                                        anchors.verticalCenter: parent.verticalCenter
                                        onClicked: {
                                            if ((updRow.modelData.source || "Flatpak") === "Flatpak")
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
                                       : qsTr("pacman is not installed on this system — system updates are unavailable, nothing invented.") }
                            Text { width: parent.width - 28; wrapMode: Text.Wrap
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout; lineHeight: 1.35
                                   text: Store.snapshotStatus }
                            Text { width: parent.width - 28; wrapMode: Text.Wrap
                                   visible: Store.rebootRecommended
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout; lineHeight: 1.35
                                   text: Store.systemUpdates.length > 0
                                       ? qsTr("A restart will be recommended after this update (kernel or core libraries). It is never forced — restart when convenient.")
                                       : qsTr("Restart recommended now — the kernel or core libraries were updated. It is never forced; restart when convenient.") }
                            Row { spacing: 8
                                GlassButton { label: qsTr("Check for Updates")
                                              enabled: !Store.busy && Store.pacmanAvailable
                                              onClicked: Store.checkSystemUpdates() }
                                GlassButton { primary: true
                                              enabled: !Store.busy && Store.systemUpdates.some(r => (r.source || "Arch") === "Arch")
                                              label: win.pendingSystemUpdate
                                                  ? (Store.snapshotAvailable ? qsTr("Confirm Update") : qsTr("Confirm Without Snapshot"))
                                                  : qsTr("Update Now…")
                                              onClicked: {
                                                  if (win.pendingSystemUpdate) {
                                                      win.pendingSystemUpdate = false
                                                      Store.applySystemUpdate(!Store.snapshotAvailable)
                                                  } else win.pendingSystemUpdate = true
                                              } } }
                            Text { width: parent.width - 28; wrapMode: Text.Wrap
                                   visible: win.pendingSystemUpdate
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout; lineHeight: 1.35
                                   text: Store.snapshotAvailable
                                       ? qsTr("A snapshot is taken first; if it fails, the update does not run. Then one full pacman -Syu — never a partial upgrade. Do not power off during the update.")
                                       : qsTr("No snapshot tool is available, so there is no rollback point. Confirm only if you accept that.") } } }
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
                                detail: qsTr("Add one below, or check that flatpak is installed.") } } }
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
                                       : qsTr("pacman is not installed on this system.") }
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
                                   text: qsTr("The last search and update lists are kept on this device so the Store still works offline; they are always labelled with their age. Installs and updates requested offline queue under Updates and retry when you're back — Flatpak automatically, Arch and system updates only when you tap Retry.") }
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
                            ? (win.pendingInstall.version + " · "
                               + (win.pendingInstall.source || "Flatpak")
                               + (win.pendingInstall.remotes
                                  ? " · " + win.pendingInstall.remotes : "")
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
                    onClicked: { const a = win.pendingInstall
                                 installSheet.close()
                                 Store.installApp(a.source || "Flatpak",
                                                  win.remoteOf(a),
                                                  a.appId) } }
                GlassButton { label: qsTr("Review Install")
                    enabled: !Store.busy && win.pendingInstall !== null
                    onClicked: { const a = win.pendingInstall
                                 installSheet.close()
                                 Store.dryRunApp(a.source || "Flatpak",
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
