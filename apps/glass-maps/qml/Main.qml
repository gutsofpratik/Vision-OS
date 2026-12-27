import QtQuick
import QtQuick.Window
import GlassUI
import GlassMaps
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Maps")
    // Material law (batch612 F5): content pure white / pure dark.
    color: "transparent" // GlassWindow body paints the rounded content (batch1137: no duplicate GlassSurface over the sidebar cut-out)
    // F4: live-bind Prefs like fixed apps, not a one-time copy, so a
    // Settings appearance flip repaints an open Maps window.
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

    // F2: collapse sidebar + search at narrow widths so the
    // 420x320 minimum stays usable (nothing over the traffic
    // lights, no field or button off-window).
    readonly property bool narrow: win.width < 700
    readonly property int sidebarW: win.narrow
        ? Math.max(150, Math.min(210, Math.round(win.width * 0.38))) : 260

    property int selected: -1
    property string formError: ""
    property string query: ""
    // F6: pin names/notes are user text, never markup.
    function plain(s) {
        return String(s === undefined || s === null ? "" : s)
            .replace(/<[^>]*>/g, "")
    }
    function coordText(p, digits) {
        var d = digits === undefined ? 4 : digits
        return Number(p.lat).toFixed(d) + ", " + Number(p.lon).toFixed(d)
    }
    // F1: strict coordinate parse. parseFloat accepted "", "abc"
    // (NaN), "18,5204" (-> 18) and "18.5xyz" (-> 18.5) as pins.
    // Only a whole-field finite number in range passes; the form
    // text is kept and the honest error names the field.
    function parseCoord(text, isLat) {
        var t = String(text).trim()
        var label = isLat ? qsTr("Latitude") : qsTr("Longitude")
        var limit = isLat ? 90 : 180
        if (!/^[+-]?(\d+(\.\d*)?|\.\d+)([eE][+-]?\d+)?$/.test(t))
            return { ok: false, value: 0,
                     error: qsTr("%1 must be a number between -%2 and %2.")
                         .arg(label).arg(limit) }
        var v = Number(t)
        if (!isFinite(v) || v < -limit || v > limit)
            return { ok: false, value: 0,
                     error: qsTr("%1 must be between -%2 and %2.")
                         .arg(label).arg(limit) }
        return { ok: true, value: v, error: "" }
    }
    // F7: unsaved form edits are never dropped silently.
    function isDirty() {
        if (win.selected >= 0 && win.selected < Maps.pins.length) {
            var p = Maps.pins[win.selected]
            return nameField.text !== p.name
                || latField.text !== String(p.lat)
                || lonField.text !== String(p.lon)
                || noteField.text !== p.note
        }
        return nameField.text.length > 0 || latField.text.length > 0
            || lonField.text.length > 0 || noteField.text.length > 0
    }
    function fillForm(i) {
        win.selected = i
        win.formError = ""
        if (i >= 0 && i < Maps.pins.length) {
            var p = Maps.pins[i]
            nameField.text = p.name
            latField.text = String(p.lat)
            lonField.text = String(p.lon)
            noteField.text = p.note
        }
    }
    property string pendingAction: ""   // select | clear | new
    property int pendingIndex: -1
    function selectPin(i, force) {
        if (!force && i !== win.selected && win.isDirty()) {
            win.pendingAction = "select"; win.pendingIndex = i
            discardAlert.open(); return
        }
        win.fillForm(i)
    }
    function clearForm(force) {
        if (!force && win.isDirty()) {
            win.pendingAction = "clear"; win.pendingIndex = -1
            discardAlert.open(); return
        }
        win.selected = -1; win.formError = ""
        nameField.text = ""; latField.text = ""
        lonField.text = ""; noteField.text = ""
    }
    function newPin() {
        if (win.isDirty() && win.selected >= 0) {
            win.pendingAction = "new"; win.pendingIndex = -1
            discardAlert.open(); return
        }
        win.clearForm(true); nameField.forceActiveFocus()
    }
    // F1/F8/F14: one submit path for Add / Save / Return. Add is
    // disabled while editing, so it can never duplicate the pin;
    // after Save the form is refreshed from the stored (trimmed)
    // pin so form and store agree.
    function submitForm() {
        var lat = win.parseCoord(latField.text, true)
        if (!lat.ok) { win.formError = lat.error; return false }
        var lon = win.parseCoord(lonField.text, false)
        if (!lon.ok) { win.formError = lon.error; return false }
        if (nameField.text.trim().length === 0) {
            win.formError = qsTr("Give the pin a name first."); return false
        }
        win.formError = ""
        if (win.selected >= 0) {
            if (!Maps.updatePin(win.selected, nameField.text,
                                lat.value, lon.value, noteField.text))
                return false
            win.fillForm(win.selected)
            return true
        }
        if (!Maps.addPin(nameField.text, lat.value, lon.value,
                         noteField.text))
            return false
        win.fillForm(Maps.pins.length - 1)
        return true
    }
    // F7: Open with unsaved edits warns and saves first, never
    // silently opens the stored coordinates.
    function openSelected() {
        if (win.selected < 0) {
            win.formError = qsTr("Select a pin first."); return
        }
        if (win.isDirty()) { saveOpenAlert.open(); return }
        win.formError = ""; Maps.openPin(win.selected)
    }
    // F3/F9: delete always confirms, naming the pin, and only
    // clears the form when the deleted pin was the selected one;
    // deleting an earlier pin shifts the selection, form intact.
    property int deleteIndex: -1
    property string deleteName: ""
    function askDelete(i) {
        if (i < 0 || i >= Maps.pins.length) return
        win.deleteIndex = i
        win.deleteName = win.plain(Maps.pins[i].name)
        deleteAlert.open()
    }
    function doDelete() {
        var i = win.deleteIndex
        if (i < 0 || i >= Maps.pins.length) return
        var wasSelected = (i === win.selected)
        Maps.removePin(i)
        if (wasSelected) win.clearForm(true)
        else if (i < win.selected) win.selected = win.selected - 1
    }
    function submitSearch() {
        if (searchField.text.trim().length === 0) {
            win.formError = qsTr("Type a place to search for first.")
            return
        }
        win.formError = ""; Maps.openSearch(searchField.text)
    }
    // F11: double-click a row opens the pin (manual timing; the
    // row's own MouseArea owns the click).
    property int lastClickIndex: -1
    property double lastClickMs: 0
    function rowClicked(i) {
        var now = Date.now()
        var dbl = (i === win.lastClickIndex && now - win.lastClickMs < 450)
        win.lastClickIndex = i; win.lastClickMs = now
        if (dbl && i === win.selected) { win.openSelected(); return }
        win.selectPin(i)
    }

    Shortcut { sequence: "Ctrl+F"
               onActivated: searchField.forceActiveFocus() }
    Shortcut { sequence: "Ctrl+N"; onActivated: win.newPin() }
    Shortcut { sequence: "Delete"
        onActivated: if (win.selected >= 0
                         && (!win.activeFocusItem
                             || win.activeFocusItem.text === undefined
                             || win.activeFocusItem.isSidebarItem))
                         win.askDelete(win.selected) }

    appId: "org.glassos.maps"; appName: qsTr("Maps")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("New Pin"), action: "app:new-pin" },
            { label: qsTr("Open Pin in Browser"), action: "app:open-pin",
              enabled: win.selected >= 0 },
            { sep: true },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Maps"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "new-pin") win.newPin()
        else if (actionId === "open-pin") win.openSelected() }
    property int menuPin: -1
    GlassAlert { id: deleteAlert; destructive: true
        title: qsTr("Delete pin “%1”?").arg(win.deleteName)
        message: qsTr("The pin and its note are removed from this device. This cannot be undone.")
        confirmLabel: qsTr("Delete Pin")
        onConfirmed: win.doDelete() }
    GlassAlert { id: discardAlert; destructive: true
        title: qsTr("Discard unsaved changes?")
        message: qsTr("The pin form has edits that have not been saved.")
        confirmLabel: qsTr("Discard")
        onConfirmed: {
            if (win.pendingAction === "select")
                win.fillForm(win.pendingIndex)
            else if (win.pendingAction === "new") {
                win.clearForm(true); nameField.forceActiveFocus()
            } else win.clearForm(true)
            win.pendingAction = ""; win.pendingIndex = -1 } }
    GlassAlert { id: saveOpenAlert
        title: qsTr("Save changes before opening?")
        message: qsTr("The form coordinates differ from the saved pin. Opening now would use the saved coordinates.")
        confirmLabel: qsTr("Save and Open")
        onConfirmed: if (win.submitForm()) Maps.openPin(win.selected) }
    GlassContextMenu { id: pinMenu
        model: [{ label: qsTr("Edit Pin"), id: "edit" },
                { label: qsTr("Open in Browser"), id: "open" },
                { separator: true },
                { label: qsTr("Delete Pin"), id: "delete", danger: true }]
        onTriggered: (index, id) => {
            if (win.menuPin < 0) return
            if (id === "edit") win.selectPin(win.menuPin)
            else if (id === "open") {
                if (win.menuPin === win.selected) win.openSelected()
                else Maps.openPin(win.menuPin)
            } else if (id === "delete") win.askDelete(win.menuPin) } }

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
                text: qsTr("Maps"); color: Theme.text
                textFormat: Text.PlainText
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        Row { anchors.right: parent.right; anchors.rightMargin: 54
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassTextField { id: searchField
                             width: win.narrow
                                 ? Math.max(110, win.width - 260) : 240
                             search: true; clearButton: true; label: qsTr("Search a place")
                             placeholder: qsTr("Search a place in OpenStreetMap")
                             onAccepted: win.submitSearch() }
            GlassButton { label: win.narrow ? qsTr("Search")
                                            : qsTr("Search in browser")
                          enabled: searchField.text.trim().length > 0
                          onClicked: win.submitSearch() } }
    }

    Row { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
        Item { width: win.sidebarW; height: parent.height
            // F5: heavily frosted sidebar flush inside the window,
            // inset rounded selection, pin tile per row.
            GlassSidebar { anchors.fill: parent; squareTop: true }
            Flickable { id: sideFlick; anchors.fill: parent; clip: true
                        contentHeight: sideCol.height
                Column { id: sideCol; x: 8; width: win.sidebarW - 16
                         spacing: 4
                    property int visiblePinCount: {
                        var n = 0
                        for (var i = 0; i < Maps.pins.length; ++i) {
                            var p = Maps.pins[i]
                            if (win.query.length === 0
                                || win.plain(p.name).toLowerCase()
                                       .indexOf(win.query.toLowerCase()) >= 0
                                || win.plain(p.note).toLowerCase()
                                       .indexOf(win.query.toLowerCase()) >= 0
                                || win.coordText(p).indexOf(win.query) >= 0)
                                ++n
                        }
                        return n
                    }
                    Item { width: 1; height: 12 }
                    // F12: filter the pin list like mac Maps sidebar.
                    GlassTextField { id: filterField; width: parent.width
                                     visible: Maps.pins.length > 0
                                     placeholder: qsTr("Filter pins")
                                     onTextChanged: win.query = text.trim() }
                    EmptyState { width: parent.width
                                 visible: Maps.pins.length === 0
                                 glyph: "◎"; title: qsTr("No pins yet")
                                 detail: qsTr("Add a pin with its latitude and longitude. Pins are saved on this device only.") }
                    Repeater { model: Maps.pins
                        SidebarItem { required property var modelData
                            required property int index
                            visible: win.query.length === 0
                                || win.plain(modelData.name).toLowerCase()
                                       .indexOf(win.query.toLowerCase()) >= 0
                                || win.plain(modelData.note).toLowerCase()
                                       .indexOf(win.query.toLowerCase()) >= 0
                                || win.coordText(modelData)
                                       .indexOf(win.query) >= 0
                            icon: "location"; chipColor: "#ff453a"
                            label: win.plain(modelData.name)
                            // F12: duplicates are told apart by coords.
                            badge: win.narrow ? "" : win.coordText(modelData, 2)
                            Accessible.name: qsTr("%1, %2")
                                .arg(win.plain(modelData.name))
                                .arg(win.coordText(modelData))
                            selected: win.selected === index
                            onClicked: win.rowClicked(index)
                            onRightClicked: (x, y) => {
                                win.menuPin = index
                                pinMenu.openAt(x, y) } } }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           visible: Maps.pins.length > 0
                               && win.query.length > 0
                               && sideCol.visiblePinCount === 0
                           color: Theme.muted; textFormat: Text.PlainText
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize
                           text: qsTr("No pins match “%1”.").arg(win.query) }
                    Item { width: 1; height: 12 } }
                }
            // F13: scrollbar affordance on the long pin list.
            GlassScrollBar { target: sideFlick
                anchors.right: parent.right; anchors.top: parent.top
                anchors.bottom: parent.bottom } }
        Item { width: parent.width - win.sidebarW; height: parent.height
            Flickable { id: mainFlick; anchors.fill: parent; clip: true
                        contentHeight: mainCol.height
                Column { id: mainCol; width: parent.width; spacing: 10
                    Item { width: 1; height: 8 }
                    Text { x: 16; width: parent.width - 32
                           wrapMode: Text.Wrap
                           color: Theme.muted; textFormat: Text.PlainText
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize
                           text: qsTr("Embedded map tiles are not built yet. Pins open in OpenStreetMap in your browser; directions and offline maps are not built yet either.") }
                    Text { x: 16; width: parent.width - 32
                           wrapMode: Text.Wrap
                           visible: win.formError.length > 0
                               || Maps.error.length > 0
                           color: Theme.danger; textFormat: Text.PlainText
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize
                           text: win.formError.length > 0
                               ? win.formError : Maps.error }
                    Text { x: 16; color: Theme.text
                           textFormat: Text.PlainText
                           font.family: Theme.font
                           font.pixelSize: 15; font.bold: true
                           text: win.selected >= 0 ? qsTr("Edit pin")
                                                   : qsTr("New pin") }
                    GlassTextField { id: nameField; x: 16
                                     width: parent.width - 32
                                     placeholder: qsTr("Pin name")
                                     onAccepted: win.submitForm() }
                    Flow { x: 16; width: parent.width - 32; spacing: 8
                        GlassTextField { id: latField
                                         width: Math.min(180,
                                             parent.width)
                                         placeholder: qsTr("Latitude, e.g. 18.5204")
                                         onAccepted: win.submitForm() }
                        GlassTextField { id: lonField
                                         width: Math.min(180,
                                             parent.width)
                                         placeholder: qsTr("Longitude, e.g. 73.8567")
                                         onAccepted: win.submitForm() } }
                    GlassTextField { id: noteField; x: 16
                                     width: parent.width - 32
                                     placeholder: qsTr("Note (optional)")
                                     onAccepted: win.submitForm() }
                    Flow { x: 16; width: parent.width - 32; spacing: 8
                        GlassButton { label: qsTr("Add pin")
                                      primary: win.selected < 0
                                      enabled: win.selected < 0
                                      onClicked: win.submitForm() }
                        GlassButton { label: qsTr("Save changes")
                                      primary: win.selected >= 0
                                      enabled: win.selected >= 0
                                      onClicked: win.submitForm() }
                        GlassButton { label: qsTr("Open in browser")
                                      enabled: win.selected >= 0
                                      onClicked: win.openSelected() }
                        GlassButton { label: qsTr("Delete")
                                      enabled: win.selected >= 0
                                      onClicked: win.askDelete(win.selected) }
                        GlassButton { label: qsTr("Clear")
                                      onClicked: win.clearForm() } }
                    Item { width: 1; height: 12 } } }
            GlassScrollBar { target: mainFlick
                anchors.right: parent.right; anchors.top: parent.top
                anchors.bottom: parent.bottom } } }
}
