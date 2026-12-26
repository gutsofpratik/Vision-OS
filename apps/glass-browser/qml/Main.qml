import QtQuick
import QtQuick.Window
import GlassUI
import GlassBrowser
GlassWindow {
    id: win
    width: 960; height: 660; visible: true; title: qsTr("Browser")
    // batch617 F5 material law: content pure white / pure dark.
    color: "transparent" // rounded GlassSurface paints the body; an opaque window colour squares the corners
    GlassSurface { anchors.fill: parent; z: -1; color: Theme.contentSurface }
    // batch617 F4: live-bind Prefs, not a one-time copy, so a
    // Settings appearance flip repaints an open Browser window.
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

    property string mode: "home"
    readonly property bool narrow: win.width < 640
    // batch617 F1: Share sends exactly what Go would open for the
    // typed text (bare host -> https, search -> search page);
    // empty/invalid disables Share instead of silently sending a
    // stale history page. initialUrl seeds the field, so the
    // opened page is covered without a fallback.
    readonly property string shareUrl: Browser.normalizeInput(address.text)
    property string shareNotice: ""
    property int selected: -1
    // batch617 F10: double-click must not open/write history twice.
    property string _lastOpenUrl: ""
    property double _lastOpenMs: 0
    function openOnce(url) {
        const now = Date.now()
        if (url === win._lastOpenUrl && now - win._lastOpenMs < 700)
            return
        win._lastOpenUrl = url; win._lastOpenMs = now
        Browser.openInput(url)
    }
    // batch617 F8: saved titles are literal text, never markup.
    function plain(s) {
        return String(s === undefined || s === null ? "" : s)
            .replace(/<[^>]*>/g, "")
    }
    function hostOf(url) {
        const m = String(url).match(/^[a-z]+:\/\/([^\/:?#]+)/i)
        return m ? m[1] : String(url)
    }
    // batch617 F10: human time + honest destination subtitle.
    function humanWhen(iso) {
        const d = new Date(String(iso))
        if (isNaN(d.getTime())) return String(iso)
        const today = new Date()
        const sameDay = d.getFullYear() === today.getFullYear()
            && d.getMonth() === today.getMonth()
            && d.getDate() === today.getDate()
        return sameDay
            ? Qt.formatDateTime(d, qsTr("h:mm AP"))
            : Qt.formatDateTime(d, qsTr("MMM d, h:mm AP"))
    }
    function historySubtitle(h) {
        const url = String(h.url || "")
        if (url.indexOf("https://duckduckgo.com/?q=") === 0)
            return qsTr("DuckDuckGo search") + " · " + win.humanWhen(h.when)
        return url + " · " + win.humanWhen(h.when)
    }
    function defaultBookmarkTitle() {
        const typed = address.text.trim()
        const url = Browser.normalizeInput(typed)
        if (url.indexOf("https://duckduckgo.com/?q=") === 0)
            return typed
        return win.hostOf(url)
    }
    // batch617 F7/F9: bookmark title prompt (add + rename),
    // remove always confirms naming the row.
    property string sheetMode: "add"   // add | edit
    property string editId: ""
    function askBookmark() {
        if (address.text.trim().length === 0) return
        win.sheetMode = "add"; win.editId = ""
        titleField.text = win.defaultBookmarkTitle()
        bookmarkSheet.open()
    }
    function askEditBookmark(b) {
        win.sheetMode = "edit"; win.editId = b.id
        titleField.text = win.plain(b.title)
        bookmarkSheet.open()
    }
    property string removeKind: ""     // bookmark | history
    property string removeId: ""
    property string removeName: ""
    function askRemove(kind, id, name) {
        win.removeKind = kind; win.removeId = id
        win.removeName = win.plain(name)
        removeAlert.open()
    }
    property var menuRow: null
    property string menuKind: ""
    function openRowMenu(kind, row, x, y) {
        win.menuKind = kind; win.menuRow = row
        rowMenu.model = kind === "bookmark"
            ? [{ label: qsTr("Open"), id: "open" },
               { label: qsTr("Copy Link"), id: "copy" },
               { label: qsTr("Edit…"), id: "edit" },
               { separator: true },
               { label: qsTr("Remove Bookmark…"), id: "remove",
                 danger: true }]
            : [{ label: qsTr("Open"), id: "open" },
               { label: qsTr("Copy Link"), id: "copy" },
               { separator: true },
               { label: qsTr("Remove from History…"), id: "remove",
                 danger: true }]
        rowMenu.openAt(x, y)
    }
    // batch617 F11: Safari grammar shortcuts.
    Shortcut { sequence: "Ctrl+L"; onActivated: {
        address.forceActiveFocus(); address.selectAll() } }
    Shortcut { sequence: "Ctrl+D"; onActivated: win.askBookmark() }
    Shortcut { sequence: "Ctrl+F"; onActivated: {
        address.forceActiveFocus(); address.selectAll() } }

    appId: "org.glassos.browser"; appName: qsTr("Browser")
    // batch617 F6: complete menus, current mode checked,
    // inapplicable items disabled (never faded rows).
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("New Window"), action: "app:new-window" },
            { label: qsTr("Open Location…"), action: "app:open-location" },
            { sep: true },
            { label: qsTr("Add Bookmark…"), action: "app:add-bookmark",
              enabled: address.text.trim().length > 0 },
            { label: qsTr("Bookmarks"), action: "app:bookmarks",
              checked: win.mode === "home" },
            { label: qsTr("History"), action: "app:history",
              checked: win.mode === "history" },
            { sep: true },
            { label: qsTr("Clear History…"), action: "app:clear-history",
              enabled: Browser.history.length > 0 },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Undo"), action: "app:undo" },
            { label: qsTr("Redo"), action: "app:redo" },
            { sep: true },
            { label: qsTr("Cut"), action: "app:cut" },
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
        else if (actionId === "clear-history"
                 && Browser.history.length > 0) clearAlert.open()
        else if (actionId === "new-window") Browser.newWindow()
        else if (actionId === "open-location") {
            address.forceActiveFocus(); address.selectAll() }
        else if (actionId === "add-bookmark") win.askBookmark()
    }
    GlassAlert { id: clearAlert; destructive: true
        title: qsTr("Clear history?")
        message: qsTr("Your browsing history on this device will be deleted. Bookmarks are kept.")
        confirmLabel: qsTr("Clear History")
        onConfirmed: Browser.clearHistory() }
    GlassAlert { id: removeAlert; destructive: true
        title: win.removeKind === "bookmark"
            ? qsTr("Remove bookmark?") : qsTr("Remove from history?")
        message: qsTr("“%1” will be removed.").arg(win.removeName)
        confirmLabel: qsTr("Remove")
        onConfirmed: {
            if (win.removeKind === "bookmark")
                Browser.removeBookmark(win.removeId)
            else Browser.removeHistory(win.removeId)
        } }
    GlassContextMenu { id: rowMenu
        onTriggered: (index, id) => {
            const r = win.menuRow
            if (!r) return
            if (id === "open") win.openOnce(r.url)
            else if (id === "copy") {
                ShareTargets.copyText(r.url)
                win.shareNotice = qsTr("Link copied")
            } else if (id === "edit") win.askEditBookmark(r)
            else if (id === "remove")
                win.askRemove(win.menuKind, r.id,
                              win.menuKind === "bookmark"
                                  ? r.title : r.input)
        } }
    GlassSheet { id: bookmarkSheet
        title: win.sheetMode === "edit"
            ? qsTr("Edit Bookmark") : qsTr("Add Bookmark")
        sheetWidth: 420; sheetHeight: 210
        Column { spacing: 10; width: 360
            GlassTextField { id: titleField; width: parent.width
                label: qsTr("Bookmark title")
                placeholder: qsTr("Title") }
            Row { spacing: 8
                GlassButton { label: qsTr("Cancel")
                    onClicked: bookmarkSheet.close() }
                GlassButton { label: qsTr("Save"); primary: true
                    enabled: titleField.text.trim().length > 0
                    onClicked: {
                        if (win.sheetMode === "edit")
                            Browser.updateBookmark(win.editId,
                                                   titleField.text)
                        else Browser.addBookmark(titleField.text,
                                                 address.text)
                        bookmarkSheet.close()
                    } } } } }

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

    Item { id: content
        anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight + 16
        anchors.leftMargin: 20; anchors.rightMargin: 20
        anchors.bottomMargin: 14
        // batch617 F2/F12/F14: flexible address field, actions
        // stay on-window at the 420x320 minimum (bookmark label
        // collapses to the star), disabled until non-empty, and
        // anchors mirror cleanly in RTL.
        Item { id: addressRow; width: parent.width; height: 36
            GlassButton { id: bookmarkBtn
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                label: win.narrow ? "★" : qsTr("★ Bookmark this")
                enabled: address.text.trim().length > 0
                Accessible.name: qsTr("Bookmark this page")
                onClicked: win.askBookmark() }
            GlassButton { id: goBtn
                anchors.right: bookmarkBtn.left; anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                label: qsTr("Go"); primary: true
                enabled: address.text.trim().length > 0
                onClicked: Browser.openInput(address.text) }
            GlassTextField { id: address
                anchors.left: parent.left
                anchors.right: goBtn.left; anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                text: Browser.initialUrl
                label: qsTr("Address")
                placeholder: qsTr("Search or enter an address")
                onAccepted: Browser.openInput(text) } }
        GlassPanel { id: disclosure
            anchors.top: addressRow.bottom; anchors.topMargin: 12
            width: parent.width; height: 54; radius: 12
            Text { anchors.fill: parent; anchors.margins: 12
                   wrapMode: Text.Wrap; textFormat: Text.PlainText
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: 12
                   text: qsTr("The embedded web engine is not in this build yet, so pages open in your default browser. Bookmarks and history below are real and stored locally — searches go to DuckDuckGo.") } }
        Item { id: modeRow
            anchors.top: disclosure.bottom; anchors.topMargin: 12
            width: parent.width; height: 36
            GlassSegmented { id: modeSeg
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                label: qsTr("Bookmarks or History")
                options: [{ label: qsTr("Bookmarks"), value: "home" },
                          { label: qsTr("History"), value: "history" }]
                value: win.mode
                onChanged: value => { win.mode = value
                                      win.selected = -1 } }
            GlassButton { id: clearBtn
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                label: qsTr("Clear history")
                enabled: Browser.history.length > 0
                onClicked: clearAlert.open() } }
        // batch617 F3/F5: frosted list surface, scrollable with
        // scrollbar; error/notice pinned below, always visible.
        Rectangle { id: listPanel
            anchors.top: modeRow.bottom; anchors.topMargin: 12
            anchors.bottom: statusCol.top; anchors.bottomMargin: 10
            width: parent.width; radius: 12; clip: true
            color: Theme.sidebarGlass
            border.width: 1; border.color: Theme.hairline
            Flickable { id: listFlick; anchors.fill: parent
                anchors.margins: 8; clip: true
                contentWidth: width; contentHeight: listCol.height
                boundsBehavior: Flickable.StopAtBounds
                Column { id: listCol; width: listFlick.width; spacing: 4
                    EmptyState { width: parent.width
                        visible: win.mode === "home"
                                 && Browser.bookmarks.length === 0
                        glyph: "◎"; title: qsTr("No bookmarks yet")
                        detail: qsTr("Type an address above and bookmark it, or just press Go.") }
                    EmptyState { width: parent.width
                        visible: win.mode === "history"
                                 && Browser.history.length === 0
                        glyph: "◎"; title: qsTr("Nothing visited yet")
                        detail: qsTr("Pages you open will appear here.") }
                    Repeater { model: win.mode === "home"
                                      ? Browser.bookmarks : Browser.history
                        delegate: Rectangle {
                            required property var modelData
                            required property int index
                            readonly property bool isBookmark:
                                win.mode === "home"
                            readonly property string rowTitle:
                                win.plain(isBookmark ? modelData.title
                                                     : modelData.input)
                            width: listCol.width; height: 48; radius: 8
                            color: (activeFocus || index === win.selected)
                                ? Theme.sidebarSelectionHover
                                : "transparent"
                            activeFocusOnTab: true
                            Accessible.role: Accessible.Button
                            Accessible.name: rowTitle
                            Keys.onPressed: event => {
                                const count = win.mode === "home"
                                    ? Browser.bookmarks.length
                                    : Browser.history.length
                                if (event.key === Qt.Key_Down
                                        && index + 1 < count) {
                                    win.selected = index + 1
                                    listCol.children[index + 3]
                                        .forceActiveFocus()
                                    event.accepted = true
                                } else if (event.key === Qt.Key_Up
                                        && index > 0) {
                                    win.selected = index - 1
                                    listCol.children[index + 1]
                                        .forceActiveFocus()
                                    event.accepted = true
                                } else if (event.key === Qt.Key_Home) {
                                    win.selected = 0
                                    listCol.children[2].forceActiveFocus()
                                    event.accepted = true
                                } else if (event.key === Qt.Key_End
                                        && count > 0) {
                                    win.selected = count - 1
                                    listCol.children[count + 1]
                                        .forceActiveFocus()
                                    event.accepted = true
                                } else if (event.key === Qt.Key_Delete) {
                                    win.askRemove(
                                        isBookmark ? "bookmark" : "history",
                                        modelData.id, rowTitle)
                                    event.accepted = true
                                } else if (event.key === Qt.Key_Return
                                        || event.key === Qt.Key_Enter
                                        || event.key === Qt.Key_Space) {
                                    win.openOnce(modelData.url)
                                    event.accepted = true
                                }
                            }
                            Rectangle { id: tile
                                anchors.left: parent.left
                                anchors.leftMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                width: 30; height: 30; radius: 7
                                color: Theme.capsule
                                border.width: 1
                                border.color: Theme.hairline
                                Text { anchors.centerIn: parent
                                    textFormat: Text.PlainText
                                    text: (win.hostOf(modelData.url)
                                               .charAt(0) || "?")
                                              .toUpperCase()
                                    color: Theme.text
                                    font.family: Theme.font
                                    font.pixelSize: 13; font.bold: true } }
                            GlassButton { id: removeBtn
                                anchors.right: parent.right
                                anchors.rightMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                label: qsTr("Remove"); small: true
                                Accessible.name: qsTr("Remove %1")
                                    .arg(parent.rowTitle)
                                onClicked: win.askRemove(
                                    parent.isBookmark ? "bookmark"
                                                      : "history",
                                    parent.modelData.id,
                                    parent.rowTitle) }
                            Column { anchors.left: tile.right
                                anchors.leftMargin: 10
                                anchors.right: removeBtn.left
                                anchors.rightMargin: 10
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 1
                                Text { width: parent.width
                                    textFormat: Text.PlainText
                                    elide: Text.ElideRight
                                    text: parent.parent.rowTitle
                                    color: Theme.text
                                    font.family: Theme.font
                                    font.pixelSize: 13 }
                                Text { width: parent.width
                                    textFormat: Text.PlainText
                                    elide: Text.ElideRight
                                    text: parent.parent.isBookmark
                                        ? parent.parent.modelData.url
                                        : win.historySubtitle(
                                              parent.parent.modelData)
                                    color: Theme.muted
                                    font.family: Theme.font
                                    font.pixelSize: 12 } }
                            MouseArea { anchors.fill: parent; z: -1
                                acceptedButtons: Qt.LeftButton
                                    | Qt.RightButton | Qt.MiddleButton
                                onClicked: mouse => {
                                    parent.forceActiveFocus()
                                    win.selected = parent.index
                                    if (mouse.button === Qt.RightButton) {
                                        const p = parent.mapToItem(
                                            win.contentItem,
                                            mouse.x, mouse.y)
                                        win.openRowMenu(
                                            parent.isBookmark
                                                ? "bookmark" : "history",
                                            parent.modelData, p.x, p.y)
                                    } else {
                                        win.openOnce(parent.modelData.url)
                                    }
                                } }
                        } } } }
            GlassScrollBar { target: listFlick
                anchors.right: parent.right; anchors.rightMargin: 2
                anchors.top: parent.top; anchors.bottom: parent.bottom } }
        Column { id: statusCol; width: parent.width; spacing: 2
            anchors.bottom: parent.bottom
            Text { width: parent.width; wrapMode: Text.Wrap
                   textFormat: Text.PlainText
                   visible: Browser.error.length > 0
                   text: Browser.error; color: Theme.dangerText
                   font.family: Theme.font; font.pixelSize: 12 }
            Text { width: parent.width; wrapMode: Text.Wrap
                   textFormat: Text.PlainText
                   visible: win.shareNotice.length > 0
                   text: win.shareNotice; color: Theme.muted
                   font.family: Theme.font; font.pixelSize: 12 } } }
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
