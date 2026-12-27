import QtQuick
import QtQuick.Window
import GlassUI
import GlassContacts
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Contacts")
    // Material law: content is the pure opaque surface (white
    // light / flat charcoal dark); only the sidebar pane is
    // transparent frosted glass over the wallpaper (sidebarGlass,
    // Clear truly clear, Tinted dark = charcoal via Theme).
    color: "transparent" // GlassWindow body paints the rounded content (batch1137: no duplicate GlassSurface over the sidebar cut-out)
    sidebarPaneWidth: win.sidebarW
    function applyPrefs() {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }
    Component.onCompleted: {
        win.applyPrefs()
        // Open on the first contact, not a blank form (F9).
        if (Contacts.contacts.length > 0)
            win.openContact(Contacts.contacts[0])
    }
    // Live appearance flip while Contacts is open (F7).
    Connections { target: Prefs
        function onDarkChanged() { win.applyPrefs() }
        function onAccentChanged() { win.applyPrefs() }
        function onGlassAlphaChanged() { win.applyPrefs() }
        function onReduceTransparencyChanged() { win.applyPrefs() }
        function onIncreaseContrastChanged() { win.applyPrefs() }
        function onReduceMotionChanged() { win.applyPrefs() } }
    // If the selected contact disappears (deleted elsewhere, store
    // replaced), fall to the first remaining contact or the blank
    // form instead of editing a ghost (F9). A blank new-contact
    // form (selectedId "") is never reconciled away mid-typing.
    Connections { target: Contacts
        function onChanged() {
            if (win.selectedId.length === 0) return
            for (var i = 0; i < Contacts.contacts.length; i++)
                if (Contacts.contacts[i].id === win.selectedId) return
            if (Contacts.contacts.length > 0)
                win.openContact(Contacts.contacts[0])
            else
                win.openContact(win.blankContact())
        } }

    property string selectedId: ""
    property string query: ""
    // Responsive split (F4): the sidebar shrinks with the window
    // so the 420x320 minimum still shows both panes; fields cap
    // at 420 but never overflow the detail pane.
    readonly property int sidebarW: Math.max(120,
        Math.min(320, Math.round(win.width * 0.36)))
    readonly property int detailW: win.width - win.sidebarW - 1
    readonly property int fieldW: Math.min(420,
        Math.max(120, win.detailW - 40))
    // Unsaved-edit guard (F1): snapshot of the loaded contact;
    // switching away auto-saves a named contact (mac grammar)
    // and asks before discarding a nameless one.
    property var loaded: ({ name: "", email: "", phone: "",
                            org: "", notes: "" })
    readonly property bool dirty:
        fName.text.trim() !== win.loaded.name
        || fEmail.text.trim() !== win.loaded.email
        || fPhone.text.trim() !== win.loaded.phone
        || fOrg.text.trim() !== win.loaded.org
        || fNotes.text.trim() !== win.loaded.notes
    property var pendingContact: null
    property var contextContact: null
    function blankContact() {
        return { id: "", name: "", email: "", phone: "",
                 org: "", notes: "" }
    }
    appId: "org.glassos.contacts"; appName: qsTr("Contacts")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("New Contact"), action: "app:new" },
            { label: qsTr("Delete Contact…"), action: "app:delete",
              enabled: win.selectedId.length > 0 },
            { sep: true },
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
            { label: qsTr("About Contacts"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "new")
            win.requestOpen(win.blankContact())
        else if (actionId === "delete" && win.selectedId.length > 0)
            deleteAlert.open()
    }
    Shortcut { sequence: "Ctrl+F"
               onActivated: searchField.forceActiveFocus() }
    Shortcut { sequence: "Ctrl+N"
               onActivated: win.requestOpen(win.blankContact()) }
    GlassAlert { id: deleteAlert; destructive: true; z: 100
        title: qsTr("Delete this contact?")
        message: qsTr("The contact will be removed from this device. This cannot be undone.")
        confirmLabel: qsTr("Delete")
        onConfirmed: {
            // Select the neighbour that slides into the deleted
            // row's place, not a blank form (F9).
            var list = Contacts.contacts, idx = -1
            for (var i = 0; i < list.length; i++)
                if (list[i].id === win.selectedId) idx = i
            Contacts.removeContact(win.selectedId)
            var rest = Contacts.contacts
            if (rest.length > 0)
                win.openContact(rest[Math.min(Math.max(idx, 0),
                                              rest.length - 1)])
            else
                win.openContact(win.blankContact())
        } }
    GlassAlert { id: discardAlert; destructive: true; z: 100
        title: qsTr("Discard unsaved contact?")
        message: qsTr("This contact has no name yet, so it cannot be saved. Discarding removes what you typed.")
        confirmLabel: qsTr("Discard")
        onConfirmed: {
            if (win.pendingContact) win.openContact(win.pendingContact)
            win.pendingContact = null
        } }
    GlassContextMenu { id: contactMenu; z: 100
        model: [{ label: qsTr("Open"), id: "open" },
                { separator: true },
                { label: qsTr("Delete…"), id: "delete", danger: true }]
        onTriggered: (index, id) => {
            if (id === "open" && win.contextContact)
                win.requestOpen(win.contextContact)
            else if (id === "delete") deleteAlert.open() } }
    function openContact(c) {
        win.selectedId = c.id; fName.text = c.name; fEmail.text = c.email
        fPhone.text = c.phone; fOrg.text = c.org; fNotes.text = c.notes
        win.loaded = { name: (c.name || "").trim(),
                       email: (c.email || "").trim(),
                       phone: (c.phone || "").trim(),
                       org: (c.org || "").trim(),
                       notes: (c.notes || "").trim() }
        Contacts.clearError()
        Qt.callLater(win.ensureSelectedVisible)
    }
    function requestOpen(c) {
        if (c.id.length > 0 && c.id === win.selectedId) return
        if (win.dirty) {
            if (fName.text.trim().length > 0) {
                if (!win.saveCurrent()) return
            } else {
                win.pendingContact = c
                discardAlert.open()
                return
            }
        }
        win.openContact(c)
    }
    function saveCurrent() {
        var id = Contacts.saveContact(win.selectedId,
            fName.text, fEmail.text, fPhone.text,
            fOrg.text, fNotes.text)
        if (id.length === 0) return false
        win.selectedId = id
        win.loaded = { name: fName.text.trim(),
                       email: fEmail.text.trim(),
                       phone: fPhone.text.trim(),
                       org: fOrg.text.trim(),
                       notes: fNotes.text.trim() }
        return true
    }
    function ensureSelectedVisible() {
        var list = Contacts.search(win.query), idx = -1
        for (var i = 0; i < list.length; i++)
            if (list[i].id === win.selectedId) idx = i
        if (idx < 0) return
        var rowY = 12 + idx * (Theme.sidebarRow + 4)
        var maxY = Math.max(0, sideFlick.contentHeight - sideFlick.height)
        if (rowY < sideFlick.contentY)
            sideFlick.contentY = Math.max(0, rowY - 8)
        else if (rowY + Theme.sidebarRow
                 > sideFlick.contentY + sideFlick.height)
            sideFlick.contentY = Math.min(maxY,
                rowY + Theme.sidebarRow - sideFlick.height + 8)
    }
    function rowLabel(c) {
        var label = c.name + (c.org ? "  ·  " + c.org : "")
        // Duplicate name+org rows get an email/phone
        // disambiguator instead of reading pixel-identical (F11).
        var dupes = 0
        for (var i = 0; i < Contacts.contacts.length; i++) {
            var o = Contacts.contacts[i]
            if (o.name === c.name && (o.org || "") === (c.org || ""))
                dupes++
        }
        if (dupes > 1 && (c.email || c.phone))
            label += "  ·  " + (c.email || c.phone)
        return label
    }
    function initials(name) {
        var p = name.trim().split(/\s+/).filter(function (s) {
            return s.length > 0 })
        return String((p[0] ? p[0][0] : "?")
            + (p.length > 1 && p[1] ? p[1][0] : "")).toUpperCase()
    }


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
                visible: win.width >= 560
                text: qsTr("Contacts"); color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }

        Row { anchors.right: parent.right; anchors.rightMargin: 54
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassTextField { id: searchField
                             width: win.width < 640 ? 130 : 200
                             search: true; clearButton: true; label: qsTr("Search contacts")
                             placeholder: qsTr("Search contacts")
                             onTextChanged: win.query = text
                             Keys.onEscapePressed: searchField.text = "" }
            GlassButton { label: qsTr("＋ New contact"); primary: true
                onClicked: win.requestOpen(win.blankContact()) } }

    }

    Rectangle { anchors.right: parent.right
                anchors.top: parent.top
                anchors.topMargin: Theme.toolbarHeight
                anchors.bottom: parent.bottom
                width: win.detailW; color: Theme.contentSurface }
    Row { id: body
          anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
          // Delete/Backspace deletes only while a sidebar row has
          // focus, never while editing a field (F6).
          Keys.onPressed: event => {
              var f = win.activeFocusItem
              if ((event.key === Qt.Key_Delete
                   || event.key === Qt.Key_Backspace)
                  && f && f.isSidebarItem === true
                  && win.selectedId.length > 0) {
                  deleteAlert.open()
                  event.accepted = true
              }
          }
          Rectangle { width: win.sidebarW; height: parent.height
                      color: Theme.sidebarGlass
              Flickable { id: sideFlick; anchors.fill: parent; clip: true
                          contentWidth: width
                          contentHeight: sideCol.height + 16
                  Column { id: sideCol; x: 8; width: win.sidebarW - 16
                           spacing: 4
                      Item { width: 1; height: 12 }
                      EmptyState {
                          width: Math.min(280, win.sidebarW - 24)
                          visible: Contacts.contacts.length === 0
                          anchors.horizontalCenter: parent.horizontalCenter
                          glyph: "◉"; title: qsTr("No contacts yet")
                          detail: qsTr("Contacts are stored locally. CardDAV / account sync is not built yet.") }
                      EmptyState {
                          width: Math.min(280, win.sidebarW - 24)
                          visible: Contacts.contacts.length > 0
                              && win.query.trim().length > 0
                              && Contacts.search(win.query).length === 0
                          anchors.horizontalCenter: parent.horizontalCenter
                          glyph: "◉"; title: qsTr("No results")
                          detail: qsTr("No contacts match \"%1\".").arg(win.query.trim()) }
                      Repeater { model: Contacts.search(win.query)
                          SidebarItem { required property var modelData
                              label: win.rowLabel(modelData)
                              selected: win.selectedId === modelData.id
                              onClicked: win.requestOpen(modelData)
                              onRightClicked: (x, y) => {
                                  win.contextContact = modelData
                                  win.requestOpen(modelData)
                                  contactMenu.openAt(x, y) } } } } } }
          Rectangle { width: 1; height: parent.height; color: Theme.hairline }
          Flickable { id: detailFlick; width: win.detailW
                      height: parent.height; clip: true
                      contentWidth: width
                      contentHeight: detailCol.height + 16
          Column { id: detailCol; width: win.detailW; spacing: 10
              Item { width: 1; height: 14 }
              Row { x: 20; spacing: 14
                  Rectangle { width: 64; height: 64; radius: 32; color: Theme.accent
                      Text { anchors.centerIn: parent
                             text: win.initials(fName.text || "?"); color: "white"
                             font.family: Theme.font; font.pixelSize: 24; font.bold: true } }
                  Text { text: fName.text || qsTr("New contact"); color: Theme.text
                         font.family: Theme.font; font.pixelSize: 22; font.bold: true
                         width: Math.max(60, win.detailW - 118)
                         elide: Text.ElideRight
                         anchors.verticalCenter: parent.verticalCenter
                         Accessible.role: Accessible.StaticText
                         Accessible.name: text } }
              GlassTextField { id: fName; x: 20; width: win.fieldW
                               placeholder: qsTr("Name")
                               onAccepted: win.saveCurrent() }
              GlassTextField { id: fEmail; x: 20; width: win.fieldW
                               placeholder: qsTr("Email")
                               onAccepted: win.saveCurrent() }
              GlassTextField { id: fPhone; x: 20; width: win.fieldW
                               placeholder: qsTr("Phone")
                               onAccepted: win.saveCurrent() }
              GlassTextField { id: fOrg; x: 20; width: win.fieldW
                               placeholder: qsTr("Company / organisation")
                               onAccepted: win.saveCurrent() }
              // Notes is a multiline block, not a single-line
              // field (F8); same capsule grammar as GlassTextField.
              Rectangle { id: fNotes; x: 20; width: win.fieldW; height: 84
                  property string placeholder: qsTr("Notes")
                  property alias text: notesEdit.text
                  radius: Theme.radiusField
                  color: notesEdit.activeFocus ? Theme.content
                       : Theme.capsule
                  border.color: notesEdit.activeFocus ? Theme.appAccent
                              : Theme.hairline
                  border.width: notesEdit.activeFocus ? 2 : 1
                  Accessible.role: Accessible.EditableText
                  Accessible.name: fNotes.placeholder
                  Flickable { id: notesFlick
                              anchors.fill: parent; anchors.margins: 8
                              clip: true; interactive: false
                              contentWidth: width
                              contentHeight: Math.max(height,
                                  notesEdit.implicitHeight)
                      TextEdit { id: notesEdit; width: parent.width
                          wrapMode: TextEdit.Wrap
                          activeFocusOnTab: true
                          // Tab leaves the field (mac form grammar),
                          // it does not insert a tab character.
                          Keys.onTabPressed: {
                              var n = notesEdit.nextItemInFocusChain()
                              if (n) n.forceActiveFocus() }
                          Keys.onBacktabPressed: {
                              var n = notesEdit.nextItemInFocusChain(false)
                              if (n) n.forceActiveFocus() }
                          onCursorRectangleChanged: {
                              var r = notesEdit.cursorRectangle
                              if (r.y < notesFlick.contentY)
                                  notesFlick.contentY = r.y
                              else if (r.y + r.height
                                       > notesFlick.contentY
                                         + notesFlick.height)
                                  notesFlick.contentY = r.y + r.height
                                      - notesFlick.height }
                          color: Theme.text
                          font.family: Theme.font
                          font.pixelSize: Theme.fontSize
                          selectionColor: Theme.selection
                          selectedTextColor: Theme.text } }
                  MouseArea { anchors.fill: parent
                      propagateComposedEvents: true
                      onPressed: mouse => {
                          notesEdit.forceActiveFocus()
                          mouse.accepted = false } }
                  WheelHandler { onWheel: event => {
                      var maxY = Math.max(0, notesFlick.contentHeight
                                              - notesFlick.height)
                      notesFlick.contentY = Math.max(0, Math.min(maxY,
                          notesFlick.contentY - event.angleDelta.y / 2))
                      event.accepted = true } }
                  Text { visible: notesEdit.text.length === 0
                         x: 10; y: 8; text: fNotes.placeholder
                         color: Theme.muted
                         font.family: Theme.font
                         font.pixelSize: Theme.fontSize } }
              Row { x: 20; spacing: 8
                  GlassButton { label: qsTr("Save contact"); primary: true
                      onClicked: win.saveCurrent() }
                  GlassButton { label: qsTr("Delete"); enabled: win.selectedId.length > 0
                      onClicked: deleteAlert.open() } }
              Text { x: 20; text: Contacts.error; color: Theme.danger
                     font.family: Theme.font; font.pixelSize: 12
                     width: win.fieldW; wrapMode: Text.Wrap }
              Text { x: 20; width: win.fieldW; wrapMode: Text.Wrap; color: Theme.muted
                     font.family: Theme.font; font.pixelSize: 11
                     text: qsTr("Stored on this device only. Import (vCard), groups and sync are not built yet.") } } } }
}
