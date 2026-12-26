import QtQuick
import QtQuick.Window
import GlassUI
import GlassPasswords
// batch627 (testing624 F1-F14): masked secret/TOTP fields cleared
// on lock, Add gated on title+secret with confirmed-success clear,
// named destructive confirms, 420x320 layout, code gated behind
// auto-hiding reveal, set-passphrase confirm, live Prefs repaint,
// contentSurface + frosted sidebar, inapplicable actions removed
// (never faded), separate add/edit/code-secret surfaces, search +
// scrollbar + context menu + shortcuts + File/Edit menus, grouped
// labelled detail rows with copy/edit, PlainText user text,
// labelled fields/actions, dangerText, real key icon.
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Passwords")
    color: "transparent" // rounded GlassSurface paints the body; an opaque window colour squares the corners
    GlassSurface { anchors.fill: parent; z: -1; color: Theme.contentSurface }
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
    Component.onCompleted: { win.applyPrefs(); passField.forceActiveFocus() }

    property string selectedId: ""
    property string deletedId: ""
    property bool reveal: false
    property int revealTimeoutMs: 30000
    property int totpTick: 0
    property string query: ""
    property string mode: "detail" // detail | add | edit
    property string notice: ""
    property var menuEntry: null
    readonly property bool narrow: win.width < 640
    readonly property var sel: win.entryById(win.selectedId)
    readonly property var del: win.deletedById(win.deletedId)
    readonly property bool selHasTotp: !!(win.sel && win.sel.totp
                                          && String(win.sel.totp).length > 0)

    function entryById(id) {
        if (!id) return null
        for (let i = 0; i < Passwords.entries.length; ++i)
            if (Passwords.entries[i].id === id) return Passwords.entries[i]
        return null
    }
    function deletedById(id) {
        if (!id) return null
        for (let i = 0; i < Passwords.deletedEntries.length; ++i)
            if (Passwords.deletedEntries[i].id === id)
                return Passwords.deletedEntries[i]
        return null
    }
    function filtered() {
        const q = win.query.trim().toLowerCase()
        if (!q) return Passwords.entries
        return Passwords.entries.filter(e =>
            String(e.title).toLowerCase().indexOf(q) >= 0
            || String(e.username).toLowerCase().indexOf(q) >= 0)
    }
    function totpCodeText() {
        const tick = win.totpTick
        if (!win.reveal || !win.selHasTotp) return ""
        const c = Passwords.totpCode(win.selectedId)
        return (c && c.code) ? String(c.code) : ""
    }
    function totpSeconds() {
        const tick = win.totpTick
        if (!win.reveal || !win.selHasTotp) return 0
        const c = Passwords.totpCode(win.selectedId)
        return (c && c.secondsRemaining) ? c.secondsRemaining : 0
    }
    Timer { interval: 1000; repeat: true
            running: !Passwords.locked && win.reveal && win.selHasTotp
            onTriggered: win.totpTick++ }
    Timer { id: revealTimer; interval: win.revealTimeoutMs
            onTriggered: win.reveal = false }
    onRevealChanged: { if (win.reveal) revealTimer.restart()
                       else revealTimer.stop() }
    onActiveChanged: if (!win.active) win.reveal = false

    function clearForm() {
        fTitle.text = ""; fUser.text = ""; fSecret.text = ""
        fNotes.text = ""; fTotp.text = ""; eTotp.text = ""
        win.showSecret = false; win.showTotp = false
    }
    property bool showSecret: false
    property bool showTotp: false
    property bool showPass: false
    function lockVault() {
        win.clearForm()
        passField.text = ""; confirmField.text = ""
        win.selectedId = ""; win.deletedId = ""; win.reveal = false
        win.query = ""; win.mode = "detail"; win.notice = ""
        win.showPass = false
        Passwords.lock()
        passField.forceActiveFocus()
    }
    function selectEntry(id) {
        win.selectedId = id; win.deletedId = ""; win.reveal = false
        win.mode = "detail"; win.notice = ""; eTotp.text = ""
    }
    function startAdd() {
        win.clearForm(); win.mode = "add"; win.reveal = false
        win.notice = ""; fTitle.forceActiveFocus()
    }
    function startEdit() {
        if (!win.sel) return
        fTitle.text = win.sel.title; fUser.text = win.sel.username
        fSecret.text = win.sel.secret; fNotes.text = win.sel.notes
        fTotp.text = ""; win.showSecret = false
        win.mode = "edit"; win.reveal = false; win.notice = ""
        fTitle.forceActiveFocus()
    }
    function cancelForm() { win.clearForm(); win.mode = "detail" }
    function submitForm() {
        if (win.mode === "add") {
            const id = Passwords.addEntry(fTitle.text, fUser.text,
                                          fSecret.text, fNotes.text,
                                          fTotp.text)
            if (id && String(id).length > 0) {
                win.clearForm(); win.selectEntry(String(id))
                win.notice = qsTr("Entry added.")
            } // failure: form kept, backend error shown
        } else if (win.mode === "edit") {
            if (Passwords.updateEntry(win.selectedId, fTitle.text,
                                      fUser.text, fSecret.text,
                                      fNotes.text)) {
                win.clearForm(); win.mode = "detail"
                win.notice = qsTr("Entry saved.")
            }
        }
    }
    function copyValue(text, what) {
        if (Passwords.copyText(text))
            win.notice = qsTr("%1 copied.").arg(what)
        else win.notice = qsTr("Copy is not available in this session.")
    }
    function tryUnlock() {
        if (Passwords.hasPassphrase) {
            if (Passwords.unlock(passField.text)) {
                passField.text = ""; confirmField.text = ""
            }
        } else if (passField.text.length >= 4
                   && passField.text === confirmField.text) {
            if (Passwords.setPassphrase(passField.text)) {
                passField.text = ""; confirmField.text = ""
            }
        }
    }
    readonly property bool passValid: Passwords.hasPassphrase
        ? passField.text.length > 0
        : passField.text.length >= 4
          && passField.text === confirmField.text

    appId: "org.glassos.passwords"; appName: qsTr("Passwords")
    appMenus: {
        const file = []
        if (!Passwords.locked) {
            file.push({ label: qsTr("New Entry"), action: "app:new" })
            if (win.selectedId.length > 0)
                file.push({ label: qsTr("Delete Entry…"),
                            action: "app:delete" })
            file.push({ label: qsTr("Lock"), action: "app:lock" })
            file.push({ sep: true })
        }
        file.push({ label: qsTr("Close Window"), action: "app:close" })
        const edit = [
            { label: qsTr("Undo"), action: "app:edit-undo" },
            { label: qsTr("Redo"), action: "app:edit-redo" },
            { sep: true },
            { label: qsTr("Cut"), action: "app:edit-cut" },
            { label: qsTr("Copy"), action: "app:edit-copy" },
            { label: qsTr("Paste"), action: "app:edit-paste" },
            { label: qsTr("Select All"), action: "app:edit-selectall" } ]
        if (!Passwords.locked && win.sel) {
            edit.push({ sep: true })
            edit.push({ label: qsTr("Copy Password"),
                        action: "app:copy-password" })
            if (win.sel.username.length > 0)
                edit.push({ label: qsTr("Copy Username"),
                            action: "app:copy-username" })
        }
        return [
            { title: qsTr("File"), items: file },
            { title: qsTr("Edit"), items: edit },
            { title: qsTr("Window"), items: [
                { label: qsTr("Minimise"), action: "app:minimise" },
                { label: qsTr("Zoom"), action: "app:zoom" },
                { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
            { title: qsTr("Help"), items: [
                { label: qsTr("About Passwords"), action: "app:about" } ] } ]
    }
    onMenuAction: actionId => {
        if (actionId === "lock") win.lockVault()
        else if (actionId === "new" && !Passwords.locked) win.startAdd()
        else if (actionId === "delete" && win.sel) deleteAlert.open()
        else if (actionId === "copy-password" && win.sel)
            win.copyValue(win.sel.secret, qsTr("Password"))
        else if (actionId === "copy-username" && win.sel)
            win.copyValue(win.sel.username, qsTr("Username"))
        else if (actionId.indexOf("edit-") === 0) {
            const item = win.activeFocusItem
            const fn = actionId.substring(5)
            if (item && typeof item[fn] === "function") item[fn]()
            else if (item && fn === "selectall"
                     && typeof item.selectAll === "function")
                item.selectAll()
        }
    }
    Shortcut { sequence: "Ctrl+N"; enabled: !Passwords.locked
               onActivated: win.startAdd() }
    Shortcut { sequence: "Ctrl+L"; enabled: !Passwords.locked
               onActivated: win.lockVault() }
    Shortcut { sequence: "Ctrl+F"; enabled: !Passwords.locked
               onActivated: searchField.forceActiveFocus() }
    Shortcut { sequence: "Escape"
               enabled: !Passwords.locked && !deleteAlert.visible
                        && !purgeAlert.visible && !removeTotpAlert.visible
                        && !rowMenu.visible
               onActivated: win.lockVault() }
    Shortcut { sequence: "Delete"
               enabled: !Passwords.locked && !!win.sel
                        && win.mode === "detail"
                        && !(win.activeFocusItem
                             && win.activeFocusItem.cursorPosition !== undefined)
               onActivated: deleteAlert.open() }

    GlassAlert { id: deleteAlert; destructive: true
        title: win.sel ? qsTr("Delete “%1”?").arg(win.sel.title)
                       : qsTr("Delete this entry?")
        message: qsTr("The entry moves to Recently Deleted in the sidebar, where it can be restored or deleted permanently.")
        confirmLabel: qsTr("Delete")
        onConfirmed: { Passwords.removeEntry(win.selectedId)
                       win.selectedId = ""; win.reveal = false
                       win.mode = "detail" } }
    GlassAlert { id: purgeAlert; destructive: true
        title: win.del ? qsTr("Delete “%1” permanently?").arg(win.del.title)
                       : qsTr("Delete permanently?")
        message: qsTr("This cannot be undone.")
        confirmLabel: qsTr("Delete Permanently")
        onConfirmed: { Passwords.purgeDeleted(win.deletedId)
                       win.deletedId = "" } }
    GlassAlert { id: removeTotpAlert; destructive: true
        title: win.sel ? qsTr("Remove verification code from “%1”?")
                             .arg(win.sel.title)
                       : qsTr("Remove verification code?")
        message: qsTr("The stored verification-code secret is deleted. The entry itself is kept.")
        confirmLabel: qsTr("Remove Code Secret")
        onConfirmed: {
            if (Passwords.setEntryTotp(win.selectedId, ""))
                win.notice = qsTr("Verification code secret removed.")
            win.reveal = false } }
    GlassContextMenu { id: rowMenu
        model: {
            const m = [{ label: qsTr("Reveal Secret"), id: "reveal" },
                       { label: qsTr("Copy Password"), id: "copy-password" }]
            if (win.menuEntry && win.menuEntry.username.length > 0)
                m.push({ label: qsTr("Copy Username"), id: "copy-username" })
            m.push({ separator: true })
            m.push({ label: qsTr("Delete Entry…"), id: "delete",
                     danger: true })
            return m
        }
        onTriggered: (index, id) => {
            if (!win.menuEntry) return
            win.selectEntry(win.menuEntry.id)
            if (id === "reveal") win.reveal = true
            else if (id === "copy-password")
                win.copyValue(win.menuEntry.secret, qsTr("Password"))
            else if (id === "copy-username")
                win.copyValue(win.menuEntry.username, qsTr("Username"))
            else if (id === "delete") deleteAlert.open()
        } }

    GlassPanel {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight
        radius: 0; z: 2
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.visibility === Window.Maximized
                            ? win.showNormal() : win.showMaximized() }
        Text { anchors.left: parent.left; anchors.leftMargin: 104
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Passwords"); textFormat: Text.PlainText
                color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        Row { anchors.right: parent.right; anchors.rightMargin: 14
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassButton { label: qsTr("＋ New Entry")
                          visible: !Passwords.locked && win.mode !== "add"
                          onClicked: win.startAdd() }
            GlassButton { label: qsTr("Lock"); visible: !Passwords.locked
                          onClicked: win.lockVault() } }
    }

    // ---- Locked -------------------------------------------------
    Flickable { id: lockFlick
        anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
        visible: Passwords.locked; clip: true
        contentHeight: lockCol.height + 32
        Column { id: lockCol
            width: Math.min(parent.width - 40, 420)
            x: (parent.width - width) / 2; spacing: win.height < 420 ? 7 : 12
            Item { width: 1; height: win.height < 420 ? 0 : 24 }
            EmptyState { width: parent.width; icon: "key"
                visible: win.height >= 420
                title: Passwords.hasPassphrase ? qsTr("Vault is locked")
                                                : qsTr("Set a passphrase")
                detail: win.height < 420
                    ? qsTr("Not encrypted yet — plain-text local file, screen lock only. Do not store real secrets.")
                    : qsTr("Important: this vault is not encrypted yet. Entries are stored as plain text in ")
                      + Passwords.vaultPath
                      + qsTr(" (readable only by your user account). The passphrase only locks this app's screen. Do not store real secrets here until encryption is built.") }
            Text { visible: win.height < 420; width: parent.width
                   horizontalAlignment: Text.AlignHCenter
                   text: Passwords.hasPassphrase ? qsTr("Vault is locked")
                                                  : qsTr("Set a passphrase")
                   textFormat: Text.PlainText
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: 17; font.bold: true }
            Text { visible: win.height < 420; width: parent.width
                   wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter
                   text: qsTr("Not encrypted yet — plain-text local file, screen lock only. Do not store real secrets.")
                   textFormat: Text.PlainText
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: 12 }
            Text { text: qsTr("Passphrase"); textFormat: Text.PlainText
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: 12; font.weight: Font.DemiBold }
            GlassTextField { id: passField; width: parent.width
                label: qsTr("Passphrase"); placeholder: qsTr("Passphrase")
                echoMode: win.showPass ? TextInput.Normal
                                       : TextInput.Password
                onAccepted: if (win.passValid) win.tryUnlock() }
            Text { visible: !Passwords.hasPassphrase
                   text: qsTr("Confirm passphrase")
                   textFormat: Text.PlainText
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: 12; font.weight: Font.DemiBold }
            GlassTextField { id: confirmField; width: parent.width
                visible: !Passwords.hasPassphrase
                label: qsTr("Confirm passphrase")
                placeholder: qsTr("Confirm passphrase")
                echoMode: win.showPass ? TextInput.Normal
                                       : TextInput.Password
                onAccepted: if (win.passValid) win.tryUnlock() }
            Text { visible: !Passwords.hasPassphrase
                   width: parent.width; wrapMode: Text.Wrap
                   textFormat: Text.PlainText
                   text: passField.text.length > 0
                           && passField.text.length < 4
                         ? qsTr("Use at least 4 characters.")
                         : confirmField.text.length > 0
                           && passField.text !== confirmField.text
                         ? qsTr("Passphrases do not match.")
                         : qsTr("Use at least 4 characters.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: 12 }
            Flow { width: parent.width; spacing: 8
                GlassButton { primary: true; enabled: win.passValid
                    label: Passwords.hasPassphrase ? qsTr("Unlock")
                                                   : qsTr("Set passphrase")
                    onClicked: win.tryUnlock() }
                GlassButton { label: win.showPass ? qsTr("Hide passphrase")
                                                  : qsTr("Show passphrase")
                    onClicked: win.showPass = !win.showPass } }
            Text { width: parent.width; wrapMode: Text.Wrap
                   text: Passwords.error; textFormat: Text.PlainText
                   color: Theme.dangerText
                   font.family: Theme.font; font.pixelSize: 12 }
            Item { width: 1; height: 16 } }
        GlassScrollBar { target: lockFlick; mode: "always"
            anchors.right: parent.right; anchors.top: parent.top
            anchors.bottom: parent.bottom } }

    // ---- Unlocked -----------------------------------------------
    Row { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
          visible: !Passwords.locked
        Rectangle { width: win.narrow ? 148 : 280; height: parent.height
                    color: Theme.sidebarGlass
            Column { anchors.fill: parent; spacing: 6
                Item { width: 1; height: 6 }
                GlassTextField { id: searchField
                    x: 10; width: parent.width - 20; search: true
                    clearButton: true
                    label: qsTr("Search entries")
                    placeholder: qsTr("Search")
                    text: win.query
                    onTextChanged: if (text !== win.query) win.query = text }
                Flickable { id: sideFlick
                    width: parent.width
                    height: parent.height - searchField.height - 24
                    clip: true; contentHeight: sideCol.height
                    Column { id: sideCol; width: parent.width; spacing: 4
                        EmptyState { width: parent.width - 16
                            x: 8
                            visible: Passwords.entries.length === 0
                            icon: "key"; title: qsTr("No entries yet")
                            detail: qsTr("Add one with New Entry. Remember: not encrypted yet.") }
                        Text { visible: Passwords.entries.length > 0
                                       && win.filtered().length === 0
                               x: 16; width: parent.width - 32
                               wrapMode: Text.Wrap
                               text: qsTr("No entries match “%1”.")
                                         .arg(win.query)
                               textFormat: Text.PlainText
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: 12 }
                        Repeater { model: win.filtered()
                            SidebarItem { required property var modelData
                                width: sideCol.width - 16; x: 8
                                label: modelData.title
                                selected: win.selectedId === modelData.id
                                onClicked: win.selectEntry(modelData.id)
                                onRightClicked: (x, y) => {
                                    win.menuEntry = modelData
                                    rowMenu.openAt(x, y) } } }
                        Text { visible: Passwords.deletedEntries.length > 0
                               x: 16; topPadding: 14; bottomPadding: 4
                               text: qsTr("Recently Deleted")
                               textFormat: Text.PlainText
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: 12
                               font.weight: Font.DemiBold }
                        Repeater { model: Passwords.deletedEntries
                            SidebarItem { required property var modelData
                                width: sideCol.width - 16; x: 8
                                label: modelData.title
                                selected: win.deletedId === modelData.id
                                onClicked: { win.deletedId = modelData.id
                                             win.selectedId = ""
                                             win.reveal = false
                                             win.mode = "detail" } } }
                        Item { width: 1; height: 12 } }
                    GlassScrollBar { target: sideFlick; mode: "always"
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom } } } }
        Rectangle { width: 1; height: parent.height; color: Theme.hairline }
        Item { width: parent.width - (win.narrow ? 149 : 281)
               height: parent.height
            Flickable { id: detailFlick; anchors.fill: parent; clip: true
                        contentHeight: detailCol.height + 24
                Column { id: detailCol
                    x: 16; width: parent.width - 32; spacing: 10
                    Item { width: 1; height: 8 }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           textFormat: Text.PlainText
                           color: Theme.dangerText; font.family: Theme.font
                           font.pixelSize: 12
                           text: qsTr("Not encrypted yet — plain-text local file, screen lock only. Do not store real secrets.") }
                    Text { visible: Passwords.error.length > 0
                           width: parent.width; wrapMode: Text.Wrap
                           text: Passwords.error
                           textFormat: Text.PlainText
                           color: Theme.dangerText; font.family: Theme.font
                           font.pixelSize: 12 }
                    Text { visible: win.notice.length > 0
                           width: parent.width; wrapMode: Text.Wrap
                           text: win.notice; textFormat: Text.PlainText
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: 12 }

                    // Add / edit form (separate surfaces, F10/F12)
                    Column { width: parent.width; spacing: 8
                             visible: win.mode === "add"
                                      || win.mode === "edit"
                        Text { text: win.mode === "add"
                                     ? qsTr("New Entry")
                                     : qsTr("Edit Entry")
                               textFormat: Text.PlainText
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: 17; font.bold: true }
                        Text { text: qsTr("Title"); textFormat: Text.PlainText
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: 12; font.weight: Font.DemiBold }
                        GlassTextField { id: fTitle; width: parent.width
                            label: qsTr("Title")
                            placeholder: qsTr("Title (e.g. Example site)") }
                        Text { text: qsTr("Username")
                               textFormat: Text.PlainText
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: 12; font.weight: Font.DemiBold }
                        GlassTextField { id: fUser; width: parent.width
                            label: qsTr("Username")
                            placeholder: qsTr("Username") }
                        Text { text: qsTr("Password / secret")
                               textFormat: Text.PlainText
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: 12; font.weight: Font.DemiBold }
                        GlassTextField { id: fSecret; width: parent.width
                            label: qsTr("Password / secret")
                            placeholder: qsTr("Password / secret")
                            echoMode: win.showSecret ? TextInput.Normal
                                                     : TextInput.Password }
                        Flow { width: parent.width; spacing: 8
                            GlassButton {
                                label: win.showSecret ? qsTr("Hide typed secret")
                                                      : qsTr("Show typed secret")
                                onClicked: win.showSecret = !win.showSecret } }
                        Text { text: qsTr("Notes (optional)")
                               textFormat: Text.PlainText
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: 12; font.weight: Font.DemiBold }
                        GlassTextField { id: fNotes; width: parent.width
                            label: qsTr("Notes")
                            placeholder: qsTr("Notes (optional)") }
                        Text { visible: win.mode === "add"
                               text: qsTr("Verification code secret (optional)")
                               textFormat: Text.PlainText
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: 12; font.weight: Font.DemiBold }
                        GlassTextField { id: fTotp; width: parent.width
                            visible: win.mode === "add"
                            label: qsTr("Verification code secret")
                            placeholder: qsTr("Verification code secret (base32 or otpauth:// URL, optional)")
                            echoMode: win.showTotp ? TextInput.Normal
                                                   : TextInput.Password }
                        Flow { width: parent.width; spacing: 8
                               visible: win.mode === "add"
                            GlassButton {
                                label: win.showTotp ? qsTr("Hide typed code secret")
                                                    : qsTr("Show typed code secret")
                                onClicked: win.showTotp = !win.showTotp } }
                        Flow { width: parent.width; spacing: 8
                            GlassButton { primary: true
                                label: win.mode === "add"
                                       ? qsTr("＋ Add entry")
                                       : qsTr("Save changes")
                                enabled: fTitle.text.trim().length > 0
                                         && fSecret.text.length > 0
                                onClicked: win.submitForm() }
                            GlassButton { label: qsTr("Cancel")
                                onClicked: win.cancelForm() } } }

                    // Selected entry detail (grouped rows, F8/F12)
                    Column { width: parent.width; spacing: 10
                             visible: win.mode === "detail" && !!win.sel
                        Text { width: parent.width; wrapMode: Text.Wrap
                               text: win.sel ? win.sel.title : ""
                               textFormat: Text.PlainText
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: 20; font.bold: true }
                        Rectangle { width: parent.width
                            height: rowsCol.height + 16
                            radius: Theme.radiusField; color: Theme.grouped
                            Column { id: rowsCol; x: 14; y: 8
                                     width: parent.width - 28; spacing: 8
                                Text { text: qsTr("Username")
                                       textFormat: Text.PlainText
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: 12
                                       font.weight: Font.DemiBold }
                                Text { width: parent.width; wrapMode: Text.Wrap
                                       text: win.sel ? win.sel.username : ""
                                       textFormat: Text.PlainText
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize }
                                Text { text: qsTr("Password")
                                       textFormat: Text.PlainText
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: 12
                                       font.weight: Font.DemiBold }
                                Text { width: parent.width; wrapMode: Text.Wrap
                                       text: win.sel
                                             ? (win.reveal ? win.sel.secret
                                                           : "••••••••")
                                             : ""
                                       textFormat: Text.PlainText
                                       color: Theme.text
                                       font.family: Theme.monoFont
                                       font.pixelSize: Theme.fontSize }
                                Text { visible: win.selHasTotp
                                       text: qsTr("Verification code")
                                       textFormat: Text.PlainText
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: 12
                                       font.weight: Font.DemiBold }
                                Text { visible: win.selHasTotp
                                       width: parent.width; wrapMode: Text.Wrap
                                       text: win.reveal
                                             ? win.totpCodeText()
                                               + qsTr("  (new code in %1s)")
                                                     .arg(win.totpSeconds())
                                             : "••••••"
                                       textFormat: Text.PlainText
                                       color: Theme.text
                                       font.family: Theme.monoFont
                                       font.pixelSize: Theme.fontSize }
                                Text { visible: !!(win.sel
                                                   && win.sel.notes.length > 0)
                                       text: qsTr("Notes")
                                       textFormat: Text.PlainText
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: 12
                                       font.weight: Font.DemiBold }
                                Text { visible: !!(win.sel
                                                   && win.sel.notes.length > 0)
                                       width: parent.width; wrapMode: Text.Wrap
                                       text: win.sel ? win.sel.notes : ""
                                       textFormat: Text.PlainText
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize } } }
                        Flow { width: parent.width; spacing: 8
                            GlassButton {
                                label: win.reveal ? qsTr("Hide secret")
                                                  : qsTr("Reveal secret")
                                Accessible.name: win.sel
                                    ? (win.reveal
                                       ? qsTr("Hide secret for %1").arg(win.sel.title)
                                       : qsTr("Reveal secret for %1").arg(win.sel.title))
                                    : label
                                onClicked: win.reveal = !win.reveal }
                            GlassButton { label: qsTr("Copy password")
                                visible: !!win.sel
                                onClicked: win.copyValue(win.sel.secret,
                                                         qsTr("Password")) }
                            GlassButton { label: qsTr("Copy username")
                                visible: !!(win.sel
                                            && win.sel.username.length > 0)
                                onClicked: win.copyValue(win.sel.username,
                                                         qsTr("Username")) }
                            GlassButton { label: qsTr("Copy code")
                                visible: win.selHasTotp && win.reveal
                                onClicked: win.copyValue(win.totpCodeText(),
                                                         qsTr("Verification code")) }
                            GlassButton { label: qsTr("Edit entry")
                                onClicked: win.startEdit() }
                            GlassButton { label: qsTr("Delete entry")
                                Accessible.name: win.sel
                                    ? qsTr("Delete entry %1").arg(win.sel.title)
                                    : label
                                onClicked: deleteAlert.open() } }
                        Text { text: qsTr("Verification code secret")
                               textFormat: Text.PlainText
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: 12; font.weight: Font.DemiBold }
                        GlassTextField { id: eTotp; width: parent.width
                            label: qsTr("New verification code secret")
                            placeholder: qsTr("New verification code secret (base32 or otpauth:// URL)")
                            echoMode: TextInput.Password }
                        Flow { width: parent.width; spacing: 8
                            GlassButton { label: qsTr("Set code secret")
                                visible: eTotp.text.trim().length > 0
                                onClicked: {
                                    if (Passwords.setEntryTotp(
                                            win.selectedId, eTotp.text)) {
                                        eTotp.text = ""
                                        win.notice = qsTr("Verification code secret saved.")
                                    } } }
                            GlassButton { label: qsTr("Remove code secret")
                                visible: win.selHasTotp
                                onClicked: removeTotpAlert.open() } } }

                    // Recently Deleted detail
                    Column { width: parent.width; spacing: 10
                             visible: win.mode === "detail" && !!win.del
                                      && !win.sel
                        Text { width: parent.width; wrapMode: Text.Wrap
                               text: win.del ? win.del.title : ""
                               textFormat: Text.PlainText
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: 20; font.bold: true }
                        Text { width: parent.width; wrapMode: Text.Wrap
                               text: qsTr("In Recently Deleted. Restore it, or delete it permanently.")
                               textFormat: Text.PlainText
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.fontSize }
                        Flow { width: parent.width; spacing: 8
                            GlassButton { label: qsTr("Restore deleted")
                                onClicked: {
                                    Passwords.restoreEntry(win.deletedId)
                                    win.deletedId = "" } }
                            GlassButton { label: qsTr("Delete permanently")
                                danger: true
                                Accessible.name: win.del
                                    ? qsTr("Delete %1 permanently").arg(win.del.title)
                                    : label
                                onClicked: purgeAlert.open() } } }

                    EmptyState { width: Math.min(parent.width, 340)
                        anchors.horizontalCenter: parent.horizontalCenter
                        visible: win.mode === "detail" && !win.sel
                                 && !win.del
                        icon: "key"; title: qsTr("No entry selected")
                        detail: qsTr("Select an entry, or add a new one.") }
                    Item { width: 1; height: 12 } }
                GlassScrollBar { target: detailFlick; mode: "always"
                    anchors.right: parent.right; anchors.top: parent.top
                    anchors.bottom: parent.bottom } } } }
}
