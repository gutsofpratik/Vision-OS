import QtQuick
import QtQuick.Window
import GlassUI
import GlassPodcasts
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Podcasts")
    // Material law: content pure white / pure dark (F5).
    color: "transparent" // GlassWindow body paints the rounded content (batch1137: no duplicate GlassSurface over the sidebar cut-out)
    // F4: live-bind Prefs like fixed apps, not a one-time copy.
    function applyPrefs() {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }
    Connections { target: Prefs
        function onDarkChanged() { win.applyPrefs() }
        function onAccentChanged() { win.applyPrefs() }
        function onGlassAlphaChanged() { win.applyPrefs() }
        function onReduceTransparencyChanged() { win.applyPrefs() }
        function onIncreaseContrastChanged() { win.applyPrefs() }
        function onReduceMotionChanged() { win.applyPrefs() } }
    Component.onCompleted: win.applyPrefs()

    // F2: collapse sidebar + feed field at narrow widths so the
    // 420x320 minimum stays usable (nothing over traffic lights,
    // buttons never off-window).
    readonly property bool narrow: win.width < 700
    readonly property int sidebarW: win.narrow
        ? Math.max(150, Math.min(210, Math.round(win.width * 0.38))) : 280
    property var menuSub: null
    // F1/F9: unsubscribe target is snapshotted when the alert is
    // opened and named in it; a stale right-click can never
    // redirect File/toolbar Unsubscribe to another feed.
    property string unsubUrl: ""
    property string unsubName: ""
    property string query: ""
    function plain(s) {
        return String(s === undefined || s === null ? "" : s)
            .replace(/<[^>]*>/g, "")
    }
    function hostOf(u) {
        var m = String(u).match(/^[a-z]+:\/\/([^\/:?#]+)/i)
        return m ? m[1] : String(u)
    }
    function isHttp(u) { return /^https?:\/\//i.test(String(u || "")) }
    function dupTitle(t) {
        var n = 0
        for (var i = 0; i < Podcasts.subscriptions.length; ++i)
            if (Podcasts.subscriptions[i].title === t) ++n
        return n > 1
    }
    function humanDate(s) {
        var str = String(s)
        var m = str.match(/(\d{1,2})\s+(Jan|Feb|Mar|Apr|May|Jun|Jul|Aug|Sep|Oct|Nov|Dec)[a-z]*\s+(\d{4})/i)
        if (m) return m[1] + " " + m[2] + " " + m[3]
        var iso = str.match(/^(\d{4})-(\d{2})-(\d{2})/)
        if (iso) {
            var months = ["Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"]
            return Number(iso[3]) + " " + months[Number(iso[2]) - 1] + " " + iso[1]
        }
        return str
    }
    function askUnsubscribe(sub) {
        if (!sub || Podcasts.busy) return
        win.unsubUrl = sub.url
        win.unsubName = sub.title && sub.title.length > 0
            ? win.plain(sub.title) : sub.url
        unsubAlert.open()
    }
    function currentSub() {
        for (var i = 0; i < Podcasts.subscriptions.length; ++i)
            if (Podcasts.subscriptions[i].url === Podcasts.currentUrl)
                return Podcasts.subscriptions[i]
        return Podcasts.currentUrl.length > 0
            ? { url: Podcasts.currentUrl, title: Podcasts.feedTitle } : null
    }
    // F6: never destroy typed input on rejection; clear only once
    // that exact feed actually landed as current.
    function submitFeed() {
        var u = feedField.text.trim()
        if (u.length === 0 || Podcasts.busy) return
        Podcasts.subscribe(u)
    }
    Connections { target: Podcasts
        function onCurrentUrlChanged() {
            if (feedField.text.trim().length > 0
                    && feedField.text.trim() === Podcasts.currentUrl)
                feedField.text = ""
        } }
    Shortcut { sequence: "Ctrl+F"; onActivated: feedField.forceActiveFocus() }
    Shortcut { sequence: "Ctrl+R"
        onActivated: if (!Podcasts.busy && Podcasts.currentUrl.length > 0)
                         Podcasts.openFeed(Podcasts.currentUrl) }
    Shortcut { sequence: "Delete"
        onActivated: if (!win.activeFocusItem || win.activeFocusItem.text === undefined || win.activeFocusItem.isSidebarItem)
                         win.askUnsubscribe(win.currentSub()) }

    appId: "org.glassos.podcasts"; appName: qsTr("Podcasts")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Refresh Feed"), action: "app:refresh" },
            { label: qsTr("Unsubscribe…"), action: "app:unsubscribe" },
            { sep: true },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Podcasts"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "refresh" && !Podcasts.busy
                && Podcasts.currentUrl.length > 0)
            Podcasts.openFeed(Podcasts.currentUrl)
        else if (actionId === "unsubscribe") {
            win.menuSub = null // F1: File acts on current, always
            win.askUnsubscribe(win.currentSub())
        }
    }
    GlassAlert { id: unsubAlert; destructive: true
        title: qsTr("Unsubscribe from “%1”?").arg(win.unsubName)
        message: qsTr("%1\n\nEpisodes from this feed will no longer be fetched. This does not delete anything on the publisher's site.").arg(win.unsubUrl)
        confirmLabel: qsTr("Unsubscribe")
        onConfirmed: Podcasts.unsubscribe(win.unsubUrl) }
    GlassContextMenu { id: subMenu
        model: [{ label: qsTr("Open Feed"), id: "open" },
                { separator: true },
                { label: qsTr("Unsubscribe…"), id: "unsubscribe",
                  danger: true }]
        onTriggered: (index, id) => {
            if (!win.menuSub || Podcasts.busy) return
            if (id === "open") Podcasts.openFeed(win.menuSub.url)
            else if (id === "unsubscribe") win.askUnsubscribe(win.menuSub) } }
    GlassPanel {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight; radius: 0; z: 2
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.visibility === Window.Maximized
                            ? win.showNormal() : win.showMaximized() }
        Text { anchors.left: parent.left; anchors.leftMargin: 104
                anchors.verticalCenter: parent.verticalCenter
                visible: !win.narrow
                text: qsTr("Podcasts"); color: Theme.text
                textFormat: Text.PlainText
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        Row { anchors.right: parent.right; anchors.rightMargin: 54
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassTextField { id: feedField
                             width: win.narrow
                                 ? Math.max(120, win.width - 230) : 300
                             enabled: !Podcasts.busy
                             placeholder: qsTr("Podcast RSS feed URL (https://…)")
                             onAccepted: win.submitFeed() }
            GlassButton { label: Podcasts.busy ? qsTr("Fetching…") : qsTr("Subscribe")
                          enabled: !Podcasts.busy
                              && feedField.text.trim().length > 0
                          onClicked: win.submitFeed() } }
    }

    Row { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
        Item { width: win.sidebarW; height: parent.height
            // F5: heavily frosted sidebar flush inside the window,
            // inset rounded selection, artwork tile per feed.
            GlassSidebar { anchors.fill: parent; squareTop: true }
            Flickable { id: sideFlick; anchors.fill: parent; clip: true
                        contentHeight: sideCol.height
                Column { id: sideCol; x: 8; width: win.sidebarW - 16; spacing: 4
                    Item { width: 1; height: 12 }
                    EmptyState { width: parent.width
                                 visible: Podcasts.subscriptions.length === 0
                                 glyph: "◉"; title: qsTr("No subscriptions yet")
                                 detail: qsTr("Paste a podcast RSS feed URL above to subscribe. Episodes are fetched live from the feed.") }
                    Repeater { model: Podcasts.subscriptions
                        SidebarItem { required property var modelData
                            visible: win.query.length === 0
                                || win.plain(modelData.title).toLowerCase()
                                       .indexOf(win.query.toLowerCase()) >= 0
                                || modelData.url.toLowerCase()
                                       .indexOf(win.query.toLowerCase()) >= 0
                            icon: "radio"; chipColor: Theme.accent
                            label: modelData.title.length > 0
                                ? win.plain(modelData.title) : modelData.url
                            // F13: duplicate titles get their host.
                            badge: modelData.title.length > 0
                                   && win.dupTitle(modelData.title)
                                ? win.hostOf(modelData.url) : ""
                            selected: Podcasts.currentUrl === modelData.url
                            enabled: !Podcasts.busy
                            onClicked: Podcasts.openFeed(modelData.url)
                            onRightClicked: (x, y) => {
                                win.menuSub = modelData
                                subMenu.openAt(x, y) } } } } }
            GlassScrollBar { target: sideFlick
                anchors.right: parent.right; anchors.top: parent.top
                anchors.bottom: parent.bottom } }
        Item { width: parent.width - win.sidebarW; height: parent.height
            Flickable { id: mainFlick; anchors.fill: parent; clip: true
                        contentHeight: mainCol.height
                Column { id: mainCol; width: parent.width; spacing: 10
                    Item { width: 1; height: 8 }
                    Text { x: 16; width: parent.width - 32; wrapMode: Text.Wrap
                           visible: Podcasts.error.length > 0; color: Theme.danger
                           textFormat: Text.PlainText
                           font.family: Theme.font; font.pixelSize: Theme.fontSize
                           text: Podcasts.error }
                    Text { x: 16; width: parent.width - 32; wrapMode: Text.Wrap
                           visible: Podcasts.warning.length > 0
                           color: Theme.danger; textFormat: Text.PlainText
                           font.family: Theme.font; font.pixelSize: Theme.fontSize
                           text: Podcasts.warning }
                    Text { x: 16; width: parent.width - 32; wrapMode: Text.Wrap
                           color: Theme.text; font.family: Theme.font
                           textFormat: Text.PlainText
                           font.pixelSize: 15; font.bold: true
                           text: Podcasts.feedTitle.length > 0
                               ? win.plain(Podcasts.feedTitle)
                               : qsTr("Pick a subscription") }
                    Text { x: 16; width: parent.width - 32; wrapMode: Text.Wrap
                           visible: Podcasts.currentUrl.length > 0
                           color: Theme.muted; font.family: Theme.font
                           textFormat: Text.PlainText
                           font.pixelSize: Theme.fontSize
                           text: qsTr("%1 episode(s)").arg(Podcasts.episodes.length)
                               + (Podcasts.episodesTruncated
                                  ? qsTr(" — showing the first 100") : "") }
                    Text { x: 16; width: parent.width - 32; wrapMode: Text.Wrap
                           color: Theme.muted; font.family: Theme.font
                           textFormat: Text.PlainText
                           font.pixelSize: Theme.fontSize
                           text: qsTr("In-app playback is not built yet — open an episode's audio or page link in your browser. Downloads and played-state tracking are not built yet either.") }
                    GlassTextField { id: searchField; x: 16
                                     width: Math.min(300, parent.width - 32)
                                     visible: Podcasts.currentUrl.length > 0
                                     search: true; clearButton: true; label: qsTr("Search episodes")
                                     placeholder: qsTr("Search episodes")
                                     onTextChanged: win.query = text.trim() }
                    Flow { x: 16; width: parent.width - 32; spacing: 8
                           visible: Podcasts.currentUrl.length > 0
                        GlassButton { label: qsTr("Refresh feed")
                                      enabled: !Podcasts.busy
                                      onClicked: Podcasts.openFeed(Podcasts.currentUrl) }
                        GlassButton { label: qsTr("Unsubscribe")
                                      enabled: !Podcasts.busy
                                      onClicked: { win.menuSub = null
                                                   win.askUnsubscribe(win.currentSub()) } } }
                    Repeater { model: Podcasts.episodes
                        Column { id: epCol; required property var modelData
                            x: 16; width: mainCol.width - 32; spacing: 3
                            visible: win.query.length === 0
                                || win.plain(modelData.title).toLowerCase()
                                       .indexOf(win.query.toLowerCase()) >= 0
                                || win.plain(modelData.summary).toLowerCase()
                                       .indexOf(win.query.toLowerCase()) >= 0
                            Text { width: parent.width; wrapMode: Text.Wrap
                                   color: Theme.text; font.family: Theme.font
                                   textFormat: Text.PlainText
                                   font.pixelSize: Theme.fontSize; font.bold: true
                                   text: win.plain(epCol.modelData.title) }
                            Text { width: parent.width; wrapMode: Text.Wrap
                                   visible: epCol.modelData.date !== undefined
                                   color: Theme.muted; font.family: Theme.font
                                   textFormat: Text.PlainText
                                   font.pixelSize: 11
                                   text: epCol.modelData.date !== undefined
                                       ? win.humanDate(epCol.modelData.date) : "" }
                            Text { width: parent.width; wrapMode: Text.Wrap
                                   visible: epCol.modelData.summary !== undefined
                                   color: Theme.muted; font.family: Theme.font
                                   textFormat: Text.PlainText
                                   font.pixelSize: Theme.fontSize
                                   text: epCol.modelData.summary !== undefined
                                       ? win.plain(epCol.modelData.summary) : "" }
                            Flow { width: parent.width; spacing: 8
                                // F8: non-http(s) links get no button
                                // at all (removed, never faded/dead).
                                GlassButton { label: qsTr("Open audio")
                                    visible: win.isHttp(epCol.modelData.audio)
                                    Accessible.name: qsTr("Open audio for %1")
                                        .arg(win.plain(epCol.modelData.title))
                                    onClicked: Podcasts.openLink(epCol.modelData.audio) }
                                GlassButton { label: qsTr("Open episode page")
                                    visible: win.isHttp(epCol.modelData.link)
                                    Accessible.name: qsTr("Open episode page for %1")
                                        .arg(win.plain(epCol.modelData.title))
                                    onClicked: Podcasts.openLink(epCol.modelData.link) } }
                            Rectangle { width: parent.width; height: 1
                                        color: Theme.hairline } } }
                    Item { width: 1; height: 12 } } }
            GlassScrollBar { target: mainFlick
                anchors.right: parent.right; anchors.top: parent.top
                anchors.bottom: parent.bottom } } }
}
