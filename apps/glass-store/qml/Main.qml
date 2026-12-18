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
    width: 1180; height: 760; visible: true; title: qsTr("Store")
    minimumWidth: 980; minimumHeight: 640
    color: "transparent"
    property string page: "discover"
    property string currentCategory: ""
    property var selected: null
    property var compat: null
    property string leftoverText: ""
    property string pendingUninstall: ""
    property var pendingInstall: null // app awaiting install confirm
    property bool pendingSystemUpdate: false
    property string sortMode: "name"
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
            ? qsTr("Real apps from the Arch repositories and your Flatpak remotes")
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
    function installNote(app) {
        if (!app) return ""
        const src = app.source || "Flatpak"
        if (src === "Arch")
            return qsTr("Arch repository package. Installing asks for "
                        + "admin authorisation and is never a partial "
                        + "upgrade.")
        if (src === "AUR")
            return qsTr("AUR package — built from source on this device "
                        + "by your AUR helper. Review it first; the AUR "
                        + "is community-maintained, not Arch-official.")
        return qsTr("Flatpak from %1, installed for your user only. "
                    + "No store account; permissions are shown by the "
                    + "install output.").arg(win.remoteOf(app))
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
        Text { id: badgeText; anchors.centerIn: parent
               text: parent.lane + (parent.score >= 0 ? " · " + parent.score + "/100" : "")
               color: Theme.muted; font.family: Theme.font
               font.pixelSize: Theme.caption; font.weight: Font.DemiBold }
    }
    // Original gradient app tile: palette picked from the app name, so
    // every real result gets a stable tile without borrowed artwork.
    component AppTile: Rectangle {
        id: appTile
        property string name: ""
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
        width: 44; height: 44; radius: 11; clip: true
        gradient: Gradient { orientation: Gradient.Horizontal
            GradientStop { position: 0; color: appTile.pair[0] }
            GradientStop { position: 1; color: appTile.pair[1] } }
        Rectangle { anchors.top: parent.top; anchors.left: parent.left
                    anchors.right: parent.right; height: parent.height / 2
                    color: Qt.rgba(1, 1, 1, 0.14) }
        Text { anchors.centerIn: parent
               text: parent.name.length > 0 ? parent.name.charAt(0).toUpperCase() : ""
               color: "white"; font.family: Theme.font
               font.pixelSize: Theme.title2; font.weight: Font.Bold }
    }
    component GetPill: Rectangle {
        property string label: qsTr("Get")
        property bool enabled: true
        signal clicked()
        width: Math.max(64, pillText.implicitWidth + 28); height: 28; radius: 14
        opacity: enabled ? 1 : 0.4
        color: pillArea.containsMouse && enabled
               ? (Theme.dark ? Qt.rgba(1, 1, 1, 0.20) : Qt.rgba(0, 0, 0, 0.10))
