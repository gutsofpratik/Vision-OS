import QtQuick
import QtQuick.Window
import GlassUI
import GlassMail
// batch622: Mail testing619 F1-F14. No transport/inbox exists;
// that stays honestly disclosed and no Send option is shown
// until a real transport lands (inapplicable options are
// removed, never faded).
GlassWindow {
    id: win
    width: 960; height: 660; minimumWidth: 720; minimumHeight: 480; visible: true; title: qsTr("Mail") // batch642 F12
    // F6 material law: content pure white/dark, not hardcoded grey.
    color: "transparent" // rounded GlassSurface paints the body; an opaque window colour squares the corners
    GlassSurface { anchors.fill: parent; z: -1; color: Theme.contentSurface }
    // F5: Settings appearance flips repaint the open window.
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

    property string mode: "drafts"
    readonly property bool narrow: win.width < 640
    appId: "org.glassos.mail"; appName: qsTr("Mail")
    canBack: win.mode !== "drafts"
    onBackRequested: win.requestMode("drafts")
    onModeChanged: win.syncSeg()
    property string notice: ""
    property int draftsTick: 0
    Connections { target: Mail
        function onChanged() { win.draftsTick++ } }

    // --- F1 unsaved-compose guard -------------------------------
    property string selectedId: ""
    property string origTo: ""; property string origSubject: ""
    property string origBody: ""
    readonly property bool composeDirty: win.mode === "compose"
        && (dTo.text !== win.origTo
            || dSubject.text !== win.origSubject
            || dBody.text !== win.origBody)
    readonly property bool composeEmpty:
        dTo.text.trim() === "" && dSubject.text.trim() === ""
        && dBody.text.trim() === ""
    property string pendingMode: ""
    property var pendingDraft: null
    property bool hasPendingDraft: false
    function openDraftNow(d) {
        win.selectedId = d.id || ""
        dTo.text = d.to || ""; dSubject.text = d.subject || ""
        dBody.text = d.body || ""
        win.origTo = dTo.text; win.origSubject = dSubject.text
        win.origBody = dBody.text
        win.notice = ""; win.mode = "compose"
    }
    function requestOpen(d) {
        if (win.composeDirty) {
            win.pendingDraft = d; win.hasPendingDraft = true
            win.pendingMode = "compose"; unsavedAlert.open()
        } else win.openDraftNow(d)
    }
    function requestCompose() {
        win.requestOpen({id: "", to: "", subject: "", body: ""})
    }
    function requestMode(m) {
        if (m === win.mode) return
        if (win.composeDirty) {
            win.pendingDraft = null; win.hasPendingDraft = false
            win.pendingMode = m; unsavedAlert.open(); win.syncSeg()
        } else { win.notice = ""; win.mode = m }
    }
    function applyPending() {
        if (win.hasPendingDraft) win.openDraftNow(win.pendingDraft)
        else { win.notice = ""; win.mode = win.pendingMode }
        win.pendingDraft = null; win.hasPendingDraft = false
        win.pendingMode = ""
    }
    // F2/F7: stay in compose unless the backend really saved.
    function saveCurrent() {
        if (win.composeEmpty) return false
        var id = Mail.saveDraft(win.selectedId, dTo.text,
                                dSubject.text, dBody.text)
        if (!id) return false
        win.selectedId = id
        for (var i = 0; i < Mail.drafts.length; ++i)
            if (Mail.drafts[i].id === id) {
                dTo.text = Mail.drafts[i].to
                dSubject.text = Mail.drafts[i].subject
                dBody.text = Mail.drafts[i].body
                break
            }
        win.origTo = dTo.text; win.origSubject = dSubject.text
        win.origBody = dBody.text
        return true
    }
    GlassDialog { id: unsavedAlert
        title: qsTr("Save draft?")
        message: qsTr("This draft has unsaved changes.")
        buttons: [
            { label: qsTr("Save Draft"), role: "primary", id: "save" },
            { label: qsTr("Discard"), role: "destructive",
              id: "discard" },
            { label: qsTr("Keep editing"), role: "secondary",
              id: "keep" } ]
        onButtonClicked: id => {
            if (id === "save") {
                if (win.saveCurrent()) win.applyPending()
            } else if (id === "discard") win.applyPending()
            else {
                win.pendingDraft = null
                win.hasPendingDraft = false; win.pendingMode = ""
                win.syncSeg()
            }
        } }

    // --- F9 delete confirms, naming the draft -------------------
    property var deleteTarget: null
    function confirmDelete(d) {
        win.deleteTarget = d; deleteAlert.open()
    }
    GlassAlert { id: deleteAlert; destructive: true
        title: qsTr("Delete draft?")
        message: win.deleteTarget
            ? qsTr("“%1” will be deleted from this device.")
                  .arg(win.deleteTarget.subject
                       || qsTr("(no subject)"))
            : ""
        confirmLabel: qsTr("Delete Draft")
        onConfirmed: {
            if (win.deleteTarget)
                Mail.removeDraft(win.deleteTarget.id)
            win.deleteTarget = null
        } }
    property var menuDraft: null
    GlassContextMenu { id: draftMenu
        model: [{ label: qsTr("Open Draft"), id: "open" },
                { separator: true },
                { label: qsTr("Delete Draft"), id: "delete",
                  danger: true }]
        onTriggered: (index, id) => {
            if (!win.menuDraft) return
            if (id === "open") win.requestOpen(win.menuDraft)
            else if (id === "delete") win.confirmDelete(win.menuDraft)
        } }

    // --- F11/F12 search, human time, duplicate distinction ------
    property string searchQuery: ""
    readonly property var filteredDrafts: {
        var tick = win.draftsTick
        var q = win.searchQuery.trim().toLowerCase()
        var out = []
        for (var i = 0; i < Mail.drafts.length; ++i) {
            var d = Mail.drafts[i]
            if (q === ""
                || String(d.subject || "").toLowerCase().indexOf(q) >= 0
                || String(d.to || "").toLowerCase().indexOf(q) >= 0
                || String(d.body || "").toLowerCase().indexOf(q) >= 0)
                out.push(d)
        }
        return out
    }
    function dupOrdinal(d) {
        var n = 0
        for (var i = 0; i < Mail.drafts.length; ++i) {
            var o = Mail.drafts[i]
            if (o.id === d.id) return n
            if (o.to === d.to && o.subject === d.subject
                && o.body === d.body) n++
        }
        return n
    }
    function humanTime(iso) {
        var dt = new Date(iso)
        if (isNaN(dt.getTime())) return ""
        var now = new Date()
        var time = Qt.formatTime(dt, "HH:mm")
        if (dt.toDateString() === now.toDateString())
            return qsTr("Today %1").arg(time)
        var y = new Date(now); y.setDate(now.getDate() - 1)
        if (dt.toDateString() === y.toDateString())
            return qsTr("Yesterday %1").arg(time)
        return Qt.formatDate(dt, "d MMM yyyy") + " " + time
    }
    function focusSearch() {
        win.requestMode("drafts")
        if (win.mode === "drafts") searchField.forceActiveFocus()
    }
    function syncSeg() {
        modeSeg.value = win.mode === "account" ? "account"
            : win.mode === "drafts" ? "drafts" : ""
    }

    // --- F11 menus + shortcuts ----------------------------------
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("New Message"), action: "app:compose",
              shortcut: "Ctrl+N" },
            { label: qsTr("Save Draft"), action: "app:save",
              shortcut: "Ctrl+S",
              enabled: win.mode === "compose" && !win.composeEmpty },
            { sep: true },
            { label: qsTr("Drafts"), action: "app:drafts",
              checked: win.mode === "drafts" },
            { label: qsTr("Account"), action: "app:account",
              checked: win.mode === "account" },
            { sep: true },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Undo"), action: "app:undo" },
            { label: qsTr("Redo"), action: "app:redo" },
            { sep: true },
            { label: qsTr("Cut"), action: "app:cut" },
            { label: qsTr("Copy"), action: "app:copy" },
            { label: qsTr("Paste"), action: "app:paste" },
            { label: qsTr("Select All"), action: "app:select-all" },
            { sep: true },
            { label: qsTr("Search Drafts"), action: "app:search",
              shortcut: "Ctrl+F" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Mail"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "compose") win.requestCompose()
        else if (actionId === "save") {
            if (win.saveCurrent()) win.mode = "drafts"
        }
        else if (actionId === "drafts") win.requestMode("drafts")
        else if (actionId === "account") win.requestMode("account")
        else if (actionId === "search") win.focusSearch()
    }
    Shortcut { sequence: "Ctrl+N"; onActivated: win.requestCompose() }
    Shortcut { sequence: "Ctrl+S"
        onActivated: {
            if (win.mode === "compose" && win.saveCurrent())
                win.mode = "drafts"
        } }
    Shortcut { sequence: "Ctrl+F"; onActivated: win.focusSearch() }
    Shortcut { sequence: "Escape"
        enabled: !draftMenu.shown && !unsavedAlert.shown
            && !deleteAlert.shown
        onActivated: {
            if (win.mode === "compose") win.requestMode("drafts")
            else if (win.searchQuery !== "") {
                searchField.text = ""; win.searchQuery = ""
            }
        } }

    // --- Toolbar (F3 flexible, F6 segmented) --------------------
    Shortcut { sequence: "Ctrl+["; enabled: win.canBack // batch642 F1
               onActivated: win.requestMode("drafts") }
    GlassPanel {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight
        radius: 0; z: 2
        TrafficLights { anchors.left: parent.left
                        anchors.leftMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.visibility === Window.Maximized
                            ? win.showNormal() : win.showMaximized() }
        // batch642 F5: slot reserved, title never shifts; chevron
        // pale-disabled in Drafts (Finder pair grammar).
        GlassNavButtons { showForward: false
                canBack: win.canBack
                backDestination: qsTr("Drafts")
                anchors.left: parent.left; anchors.leftMargin: 78
                anchors.verticalCenter: parent.verticalCenter
                onBack: win.requestMode("drafts") }
        Text { visible: win.width >= 560
                anchors.left: parent.left
                anchors.leftMargin: 132
                anchors.right: toolbarRow.left; anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Mail"); color: Theme.text
                textFormat: Text.PlainText; elide: Text.ElideRight
                font.family: Theme.font; font.pixelSize: 15
                font.bold: true }
        Row { id: toolbarRow
              anchors.right: parent.right; anchors.rightMargin: 12
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassSegmented { id: modeSeg
                width: win.narrow ? 148 : 196
                anchors.verticalCenter: parent.verticalCenter
                label: qsTr("Drafts or Account")
                options: [{ label: qsTr("Drafts"), value: "drafts" },
                          { label: qsTr("Account"),
                            value: "account" }]
                value: "drafts"
                onChanged: value => win.requestMode(value) }
            GlassButton { label: qsTr("＋ Compose")
                primary: win.mode === "compose"
                anchors.verticalCenter: parent.verticalCenter
                onClicked: win.requestCompose() } }
    }

    Item { id: content
        anchors.fill: parent
        anchors.topMargin: Theme.toolbarHeight + 12
        anchors.leftMargin: 16; anchors.rightMargin: 16
        anchors.bottomMargin: 12
        // F3: disclosure height comes from its wrapped text.
        GlassPanel { id: disclosure
            anchors.top: parent.top; anchors.left: parent.left
            anchors.right: parent.right; radius: 12
            height: discText.implicitHeight + 20
            Text { id: discText
                   anchors.fill: parent; anchors.margins: 10
                   wrapMode: Text.Wrap; textFormat: Text.PlainText
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: 12
                   text: qsTr("Mail transport is not built yet — there is no inbox and nothing can be sent or received. Drafts below are real and stored locally; account details are saved for when IMAP/SMTP lands. No password is collected.") } }
        // F2/F4/F14: error/notice pinned visible, dangerText.
        Text { id: errText
            anchors.left: parent.left; anchors.right: parent.right
            anchors.bottom: parent.bottom
            visible: text !== ""
            height: text === "" ? 0 : lineCount * 16 + 2
            wrapMode: Text.Wrap; textFormat: Text.PlainText
            text: Mail.error !== "" ? Mail.error : win.notice
            color: Mail.error !== "" ? Theme.dangerText : Theme.muted
            font.family: Theme.font; font.pixelSize: 12 }

        // --- Drafts: frosted list surface, scrollable (F4/F6) ---
        Rectangle { id: draftsPane
            visible: win.mode === "drafts"
            anchors.top: disclosure.bottom; anchors.topMargin: 10
            anchors.left: parent.left; anchors.right: parent.right
            anchors.bottom: errText.top; anchors.bottomMargin: 8
            radius: 12; color: Theme.sidebarGlass
            border.color: Theme.hairline; border.width: 1
            GlassTextField { id: searchField
                anchors.top: parent.top; anchors.topMargin: 10
                anchors.left: parent.left; anchors.leftMargin: 12
                anchors.right: parent.right; anchors.rightMargin: 12
                search: true; clearButton: true
                placeholder: qsTr("Search drafts")
                label: qsTr("Search drafts")
                onTextChanged: win.searchQuery = text }
            EmptyState { visible: win.filteredDrafts.length === 0
                anchors.centerIn: parent
                glyph: "✉"
                title: win.searchQuery.trim() === ""
                    ? qsTr("No drafts") : qsTr("No matching drafts")
                detail: win.searchQuery.trim() === ""
                    ? qsTr("Compose a message and it will be kept here on this device.")
                    : qsTr("Try a different search.") }
            ListView { id: draftList
                anchors.top: searchField.bottom; anchors.topMargin: 8
                anchors.left: parent.left; anchors.leftMargin: 6
                anchors.right: parent.right; anchors.rightMargin: 6
                anchors.bottom: parent.bottom; anchors.bottomMargin: 6
                clip: true; model: win.filteredDrafts
                boundsBehavior: Flickable.StopAtBounds
                activeFocusOnTab: true
                Accessible.role: Accessible.List
                Accessible.name: qsTr("Drafts")
                Keys.onPressed: event => {
                    var d = win.filteredDrafts[draftList.currentIndex]
                    if (event.key === Qt.Key_Delete && d) {
                        win.confirmDelete(d); event.accepted = true
                    } else if ((event.key === Qt.Key_Return
                                || event.key === Qt.Key_Enter) && d) {
                        win.requestOpen(d); event.accepted = true
                    } else if (event.key === Qt.Key_Home) {
                        draftList.currentIndex = 0
                        event.accepted = true
                    } else if (event.key === Qt.Key_End) {
                        draftList.currentIndex =
                            win.filteredDrafts.length - 1
                        event.accepted = true
                    }
                }
                delegate: Rectangle {
                    id: row
                    required property var modelData
                    required property int index
                    width: draftList.width; height: 58
                    radius: 10
                    color: draftList.currentIndex === row.index
                           && draftList.activeFocus
                        ? Theme.sidebarSelection : "transparent"
                    readonly property string rowSubject:
                        row.modelData.subject || qsTr("(no subject)")
                    readonly property int dup:
                        win.draftsTick >= 0
                            ? win.dupOrdinal(row.modelData) : 0
                    MouseArea { anchors.fill: parent
                        acceptedButtons: Qt.LeftButton
                            | Qt.RightButton | Qt.MiddleButton
                        onClicked: mouse => {
                            draftList.currentIndex = row.index
                            draftList.forceActiveFocus()
                            if (mouse.button === Qt.RightButton) {
                                win.menuDraft = row.modelData
                                const p = row.mapToItem(
                                    null, mouse.x, mouse.y)
                                draftMenu.openAt(p.x, p.y)
                            } else win.requestOpen(row.modelData)
                        }
                        onDoubleClicked: mouse => {
                            if (mouse.button === Qt.LeftButton)
                                win.requestOpen(row.modelData)
                        } }
                    Column { id: rowText
                        anchors.left: parent.left
                        anchors.leftMargin: 12
                        anchors.right: rowButtons.left
                        anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2
                        // F10/F13: literal, elided inside column.
                        Text { width: parent.width
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            text: row.dup > 0
                                ? row.rowSubject + " (" + (row.dup + 1)
                                      + ")"
                                : row.rowSubject
                            color: Theme.text; font.family: Theme.font
                            font.pixelSize: 14; font.bold: true }
                        Text { width: parent.width
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            text: qsTr("To: %1  ·  %2")
                                .arg(row.modelData.to || "—")
                                .arg(win.humanTime(
                                         row.modelData.updated))
                            color: Theme.muted
                            font.family: Theme.font; font.pixelSize: 12 } }
                    Row { id: rowButtons; spacing: 6
                        anchors.right: parent.right
                        anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        GlassButton { label: qsTr("Open"); small: true
                            Accessible.name: qsTr("Open draft %1")
                                .arg(row.rowSubject)
                            onClicked: win.requestOpen(row.modelData) }
                        GlassButton { label: qsTr("Delete"); small: true
                            Accessible.name: qsTr("Delete draft %1")
                                .arg(row.rowSubject)
                            onClicked: win.confirmDelete(
                                           row.modelData) } }
                    Rectangle { anchors.left: parent.left
                        anchors.leftMargin: 12; anchors.right: parent.right
                        anchors.rightMargin: 12
                        anchors.bottom: parent.bottom; height: 1
                        color: Theme.hairline
                        visible: row.index
                            < win.filteredDrafts.length - 1 }
                }
            }
            GlassScrollBar { target: draftList; mode: "always"
                anchors.right: parent.right; anchors.rightMargin: 2
                anchors.top: draftList.top
                anchors.bottom: draftList.bottom }
        }

        // --- Compose (F3 flexible, F7/F12/F13) -----------------
        Item { id: composePane
            visible: win.mode === "compose"
            anchors.top: disclosure.bottom; anchors.topMargin: 10
            anchors.left: parent.left; anchors.right: parent.right
            anchors.bottom: errText.top; anchors.bottomMargin: 8
            GlassTextField { id: dTo
                anchors.top: parent.top; anchors.left: parent.left
                width: Math.min(parent.width, 640)
                placeholder: qsTr("To"); label: qsTr("To") }
            GlassTextField { id: dSubject
                anchors.top: dTo.bottom; anchors.topMargin: 10
                anchors.left: parent.left
                width: Math.min(parent.width, 640)
                placeholder: qsTr("Subject")
                label: qsTr("Subject") }
            Rectangle { id: bodyRect
                anchors.top: dSubject.bottom; anchors.topMargin: 10
                anchors.left: parent.left; anchors.right: parent.right
                anchors.bottom: saveRow.top; anchors.bottomMargin: 10
                radius: 12; color: Theme.contentSurface
                border.color: Theme.hairline; border.width: 1
                Flickable { id: bodyFlick
                    anchors.fill: parent; anchors.margins: 6
                    clip: true
                    contentWidth: width
                    contentHeight: Math.max(height,
                                            dBody.implicitHeight + 12)
                    boundsBehavior: Flickable.StopAtBounds
                    TextEdit { id: dBody
                        width: bodyFlick.width - 16
                        x: 6; y: 6
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: 14; wrapMode: TextEdit.Wrap
                        textFormat: TextEdit.PlainText
                        Accessible.role: Accessible.EditableText
                        Accessible.name: qsTr("Message body")
                        onCursorRectangleChanged: {
                            var r = cursorRectangle
                            if (r.y < bodyFlick.contentY)
                                bodyFlick.contentY = r.y
                            else if (r.y + r.height
                                     > bodyFlick.contentY
                                       + bodyFlick.height)
                                bodyFlick.contentY =
                                    r.y + r.height - bodyFlick.height
                        } } }
                GlassScrollBar { target: bodyFlick; mode: "always"
                    anchors.right: parent.right; anchors.rightMargin: 2
                    anchors.top: parent.top; anchors.bottom: parent.bottom }
            }
            Row { id: saveRow; spacing: 8
                anchors.left: parent.left; anchors.bottom: parent.bottom
                GlassButton { label: qsTr("Save draft"); primary: true
                    enabled: !win.composeEmpty
                    onClicked: {
                        if (win.saveCurrent()) win.mode = "drafts"
                    } }
                Text { text: qsTr("Sending does not exist yet — drafts are kept on this device.")
                       textFormat: Text.PlainText
                       wrapMode: Text.Wrap
                       width: Math.max(0, composePane.width - 140)
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: 12
                       anchors.verticalCenter: parent.verticalCenter } }
        }

        // --- Account (F3/F8 labels, validation, feedback) -------
        Flickable { id: accountFlick
            visible: win.mode === "account"
            anchors.top: disclosure.bottom; anchors.topMargin: 10
            anchors.left: parent.left; anchors.right: parent.right
            anchors.bottom: errText.top; anchors.bottomMargin: 8
            clip: true; contentWidth: width
            contentHeight: accountCol.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            Column { id: accountCol; spacing: 6
                width: Math.min(accountFlick.width - 16, 520)
                Text { text: qsTr("Your name")
                    textFormat: Text.PlainText; color: Theme.muted
                    font.family: Theme.font; font.pixelSize: 12 }
                GlassTextField { id: aName; width: parent.width
                    placeholder: qsTr("Your name")
                    label: qsTr("Your name")
                    text: Mail.accountField("name") }
                Text { text: qsTr("Email address")
                    textFormat: Text.PlainText; color: Theme.muted
                    font.family: Theme.font; font.pixelSize: 12 }
                GlassTextField { id: aEmail; width: parent.width
                    placeholder: qsTr("Email address")
                    label: qsTr("Email address")
                    text: Mail.accountField("email") }
                Text { text: qsTr("IMAP host")
                    textFormat: Text.PlainText; color: Theme.muted
                    font.family: Theme.font; font.pixelSize: 12 }
                GlassTextField { id: aImap; width: parent.width
                    placeholder: qsTr("IMAP host (e.g. imap.example.com)")
                    label: qsTr("IMAP host")
                    text: Mail.accountField("imap") }
                Text { text: qsTr("SMTP host")
                    textFormat: Text.PlainText; color: Theme.muted
                    font.family: Theme.font; font.pixelSize: 12 }
                GlassTextField { id: aSmtp; width: parent.width
                    placeholder: qsTr("SMTP host (e.g. smtp.example.com)")
                    label: qsTr("SMTP host")
                    text: Mail.accountField("smtp") }
                GlassButton { label: qsTr("Save account details")
                    primary: true
                    onClicked: {
                        if (Mail.saveAccount(aName.text, aEmail.text,
                                             aImap.text, aSmtp.text)) {
                            aName.text = Mail.accountField("name")
                            aEmail.text = Mail.accountField("email")
                            aImap.text = Mail.accountField("imap")
                            aSmtp.text = Mail.accountField("smtp")
                            win.notice = qsTr("Account details saved")
                        } else win.notice = ""
                    } }
                Text { width: parent.width; wrapMode: Text.Wrap
                    textFormat: Text.PlainText; color: Theme.muted
                    font.family: Theme.font; font.pixelSize: 11
                    text: qsTr("Saved locally only. There is no password field on purpose — credentials will go through a keyring flow when sign-in is built.") } }
        }
        GlassScrollBar { target: accountFlick; mode: "always"
            visible: win.mode === "account"
            anchors.right: parent.right
            anchors.top: accountFlick.top
            anchors.bottom: accountFlick.bottom }
    }
}
