import QtQuick
import QtQuick.Window
import GlassUI
import GlassBrowser
GlassWindow {
    id: win
    width: 960; height: 660; visible: true; title: qsTr("Browser")
    color: Theme.dark ? "#17171c" : "#ececf0"
    Rectangle { anchors.fill: parent; z: -1; color: Theme.dark ? "#17171c" : "#ececf0" }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }

    property string mode: "home"
    // What Share sends: the address being viewed/typed, else
    // the page this window was opened with, else last visited.
    readonly property string shareUrl: {
        const typed = address.text.trim()
        if (typed.startsWith("http://") || typed.startsWith("https://"))
            return typed
        if (Browser.initialUrl.length > 0) return Browser.initialUrl
        return Browser.history.length > 0
            ? String(Browser.history[0].url || "") : ""
    }
    property string shareNotice: ""
    // Menu-bar compat: per-app menus; actions arrive via menuAction.
    appId: "org.glassos.browser"; appName: qsTr("Browser")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Bookmarks"), action: "app:bookmarks" },
            { label: qsTr("History"), action: "app:history" },
            { sep: true },
            { label: qsTr("Clear History…"), action: "app:clear-history" },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Copy"), action: "app:copy" },
            { label: qsTr("Paste"), action: "app:paste" },
            { label: qsTr("Select All"), action: "app:select-all" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Browser"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "bookmarks") win.mode = "home"
        else if (actionId === "history") win.mode = "history"
        else if (actionId === "clear-history") clearAlert.open()
    }
    GlassAlert { id: clearAlert; destructive: true
        title: qsTr("Clear history?")
        message: qsTr("Your browsing history on this device will be deleted. Bookmarks are kept.")
        confirmLabel: qsTr("Clear History")
        onConfirmed: Browser.clearHistory() }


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
                text: qsTr("Browser"); color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        GlassGroup { anchors.right: parent.right; anchors.rightMargin: 14
                     anchors.verticalCenter: parent.verticalCenter
            GlassIconButton { id: shareBtn; icon: "share"
                label: qsTr("Share")
                enabled: win.shareUrl.length > 0
                onClicked: { sharePop.refresh()
                             sharePop.openAt(shareBtn) } } }

    }

    Column { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight + 16
             anchors.leftMargin: 20; anchors.rightMargin: 20; spacing: 12
        Row { spacing: 8
            GlassTextField { id: address; width: 640
                             text: Browser.initialUrl
                             placeholder: qsTr("Search or enter an address")
                             onAccepted: Browser.openInput(text) }
            GlassButton { label: qsTr("Go"); primary: true
                          onClicked: Browser.openInput(address.text) }
            GlassButton { label: qsTr("★ Bookmark this")
                onClicked: Browser.addBookmark(address.text, address.text) } }
        GlassPanel { width: parent.width; height: 54; radius: 12
            Text { anchors.fill: parent; anchors.margins: 12; wrapMode: Text.Wrap
                   color: Theme.muted; font.family: Theme.font; font.pixelSize: 12
                   text: qsTr("The embedded web engine is not in this build yet, so pages open in your default browser. Bookmarks and history below are real and stored locally — searches go to DuckDuckGo.") } }
        Row { spacing: 8
            GlassButton { label: qsTr("Bookmarks"); primary: win.mode === "home"
                          onClicked: win.mode = "home" }
            GlassButton { label: qsTr("History"); primary: win.mode === "history"
                          onClicked: win.mode = "history" }
            GlassButton { label: qsTr("Clear history"); enabled: Browser.history.length > 0
                          onClicked: clearAlert.open() } }
        Column { spacing: 6; visible: win.mode === "home"; width: parent.width
            EmptyState { visible: Browser.bookmarks.length === 0
                         anchors.horizontalCenter: parent.horizontalCenter
                         glyph: "◎"; title: qsTr("No bookmarks yet")
                         detail: qsTr("Type an address above and bookmark it, or just press Go.") }
            Repeater { model: Browser.bookmarks
                Row { required property var modelData; spacing: 12
                    GlassButton { label: parent.modelData.title
                                  onClicked: Browser.openInput(parent.modelData.url) }
                    Text { text: parent.modelData.url; color: Theme.muted
                           font.family: Theme.font; font.pixelSize: 12
                           anchors.verticalCenter: parent.verticalCenter }
                    GlassButton { label: qsTr("Remove")
                                  onClicked: Browser.removeBookmark(parent.modelData.id) } } } }
        Column { spacing: 6; visible: win.mode === "history"; width: parent.width
            Text { visible: Browser.history.length === 0
                   text: qsTr("Nothing visited yet."); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: 13 }
            Repeater { model: Browser.history
                Row { required property var modelData; spacing: 12
                    GlassButton { label: parent.modelData.input
                                  onClicked: Browser.openInput(parent.modelData.url) }
                    Text { text: parent.modelData.when; color: Theme.muted
                           font.family: Theme.font; font.pixelSize: 12
                           anchors.verticalCenter: parent.verticalCenter } } } }
        Text { text: Browser.error; color: Theme.danger; font.family: Theme.font; font.pixelSize: 12 }
        Text { visible: win.shareNotice.length > 0; text: win.shareNotice
               color: Theme.muted; font.family: Theme.font; font.pixelSize: 12 } }
    // Adaptive share sheet (Dec 23): installed apps that can
    // receive this link, scanned fresh at open with real
    // names/icons; absent apps never show as faded rows.
    GlassSharePopover { id: sharePop
        title: win.shareUrl; subtitle: qsTr("Browser"); icon: "globe"
        function refresh() {
            const apps = ShareTargets.targetsFor(
                "url", [], "", win.shareUrl,
                "org.glassos.Browser.desktop")
            const rows = apps.slice()
            if (rows.length === 0)
                rows.push({ empty: true,
                    label: qsTr("No apps can receive this yet"),
                    detail: qsTr("Install an app like WhatsApp or Mail and it will appear here.") })
            rows.push({ separator: true })
            rows.push({ label: qsTr("Copy Link"), id: "copylink",
                        icon: "copy" })
            model = rows
        }
        onTriggered: (index, id) => {
            if (id === "copylink") {
                ShareTargets.copyText(win.shareUrl)
                win.shareNotice = qsTr("Link copied")
            } else {
                const r = ShareTargets.shareTo(
                    id, "url", [], "", win.shareUrl, win.shareUrl)
                win.shareNotice = r.message
            } } }
}
