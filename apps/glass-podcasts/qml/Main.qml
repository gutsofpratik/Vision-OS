pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassPodcasts
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Podcasts")
    color: Theme.dark ? "#17171c" : "#ececf0"
    Rectangle { anchors.fill: parent; z: -1; color: Theme.dark ? "#17171c" : "#ececf0" }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }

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
        if (actionId === "refresh" && Podcasts.currentUrl.length > 0)
            Podcasts.openFeed(Podcasts.currentUrl)
        else if (actionId === "unsubscribe"
                 && Podcasts.currentUrl.length > 0) unsubAlert.open()
    }
    property var menuSub: null
    GlassAlert { id: unsubAlert; destructive: true
        title: qsTr("Unsubscribe?")
        message: qsTr("Episodes from this feed will no longer be fetched. This does not delete anything on the publisher's site.")
        confirmLabel: qsTr("Unsubscribe")
        onConfirmed: Podcasts.unsubscribe(
            win.menuSub ? win.menuSub.url : Podcasts.currentUrl) }
    GlassContextMenu { id: subMenu
        model: [{ label: qsTr("Open Feed"), id: "open" },
                { separator: true },
                { label: qsTr("Unsubscribe…"), id: "unsubscribe",
                  danger: true }]
        onTriggered: (index, id) => {
            if (!win.menuSub) return
            if (id === "open") Podcasts.openFeed(win.menuSub.url)
            else if (id === "unsubscribe") unsubAlert.open() } }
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
                text: qsTr("Podcasts"); color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        Row { anchors.right: parent.right; anchors.rightMargin: 14
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassTextField { id: feedField; width: 300
                             placeholder: qsTr("Podcast RSS feed URL (https://…)")
                             onAccepted: { Podcasts.subscribe(text); text = "" } }
            GlassButton { label: Podcasts.busy ? qsTr("Fetching…") : qsTr("Subscribe")
                          enabled: !Podcasts.busy
                          onClicked: { Podcasts.subscribe(feedField.text)
                                       feedField.text = "" } } }
    }

    Row { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
        Flickable { width: 280; height: parent.height; clip: true
                    contentHeight: sideCol.height
            Column { id: sideCol; width: 280; spacing: 4
                Item { width: 1; height: 12 }
                EmptyState { width: 260; visible: Podcasts.subscriptions.length === 0
                             anchors.horizontalCenter: parent.horizontalCenter
                             glyph: "◉"; title: qsTr("No subscriptions yet")
                             detail: qsTr("Paste a podcast RSS feed URL above to subscribe. Episodes are fetched live from the feed.") }
                Repeater { model: Podcasts.subscriptions
                    SidebarItem { required property var modelData
                        label: modelData.title.length > 0 ? modelData.title : modelData.url
                        selected: Podcasts.currentUrl === modelData.url
                        onClicked: Podcasts.openFeed(modelData.url)
                        onRightClicked: (x, y) => {
                            win.menuSub = modelData
                            subMenu.openAt(x, y) } } } } }
        Rectangle { width: 1; height: parent.height; color: Theme.hairline }
        Flickable { width: parent.width - 281; height: parent.height; clip: true
                    contentHeight: mainCol.height
            Column { id: mainCol; width: parent.width; spacing: 10
                Item { width: 1; height: 8 }
                Text { x: 16; width: parent.width - 32; wrapMode: Text.Wrap
                       visible: Podcasts.error.length > 0; color: Theme.danger
                       font.family: Theme.font; font.pixelSize: Theme.fontSize
                       text: Podcasts.error }
                Text { x: 16; width: parent.width - 32; wrapMode: Text.Wrap
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: 15; font.bold: true
                       text: Podcasts.feedTitle.length > 0 ? Podcasts.feedTitle
                           : qsTr("Pick a subscription") }
                Text { x: 16; width: parent.width - 32; wrapMode: Text.Wrap
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.fontSize
                       text: qsTr("In-app playback is not built yet — open an episode's audio or page link in your browser. Downloads and played-state tracking are not built yet either.") }
                Row { x: 16; spacing: 8; visible: Podcasts.currentUrl.length > 0
                    GlassButton { label: qsTr("Refresh feed")
                                  enabled: !Podcasts.busy
                                  onClicked: Podcasts.openFeed(Podcasts.currentUrl) }
                    GlassButton { label: qsTr("Unsubscribe")
                                  onClicked: { win.menuSub = null
                                               unsubAlert.open() } } }
                Repeater { model: Podcasts.episodes
                    Column { id: epCol; required property var modelData
                        x: 16; width: mainCol.width - 32; spacing: 3
                        Text { width: parent.width; wrapMode: Text.Wrap
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.fontSize; font.bold: true
                               text: epCol.modelData.title }
                        Text { width: parent.width; wrapMode: Text.Wrap
                               visible: epCol.modelData.date !== undefined
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: 11
                               text: epCol.modelData.date !== undefined
                                   ? epCol.modelData.date : "" }
                        Text { width: parent.width; wrapMode: Text.Wrap
                               visible: epCol.modelData.summary !== undefined
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.fontSize
                               text: epCol.modelData.summary !== undefined
                                   ? epCol.modelData.summary : "" }
                        Row { spacing: 8
                            GlassButton { label: qsTr("Open audio")
                                visible: epCol.modelData.audio !== undefined
                                onClicked: Podcasts.openLink(epCol.modelData.audio) }
                            GlassButton { label: qsTr("Open episode page")
                                visible: epCol.modelData.link !== undefined
                                onClicked: Podcasts.openLink(epCol.modelData.link) } }
                        Rectangle { width: parent.width; height: 1
                                    color: Theme.hairline } } }
                Item { width: 1; height: 12 } } } }
}
