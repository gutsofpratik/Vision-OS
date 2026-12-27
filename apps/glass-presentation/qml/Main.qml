// qmllint disable unqualified
import QtQuick
import QtQuick.Window
import GlassUI
import GlassPresentation
GlassWindow {
    id: win
    sidebarPaneWidth: Math.round(win.sideWidth)
    width: 1024; height: 680; minimumWidth: 760; minimumHeight: 480
    visible: true
    title: qsTr("Presentation") + (win.dirty ? " •" : "")
    color: "transparent" // rounded GlassSurface paints the body; an opaque window colour squares the corners
    GlassSurface { anchors.fill: parent; z: -1; color: Theme.contentSurface }
    // Unsaved-changes guard (Keynote grammar): close vetoes into
    // the Save/Discard/Cancel sheet instead of discarding.
    closeGuard: function() {
        if (win.dirty && !win._forceClose) {
            win._pending = "close"; unsavedDialog.open(); return false
        }
        return true
    }
    function applyPrefs() {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }
    Component.onCompleted: { win.applyPrefs(); win.syncEditor() }
    Connections { target: Prefs
        function onDarkChanged() { win.applyPrefs() }
        function onAccentChanged() { win.applyPrefs() }
        function onGlassAlphaChanged() { win.applyPrefs() }
        function onReduceTransparencyChanged() { win.applyPrefs() }
        function onIncreaseContrastChanged() { win.applyPrefs() }
        function onReduceMotionChanged() { win.applyPrefs() } }
    property var slides: [{ "title": "", "body": "" }]
    property int current: 0
    property bool presenting: false
    property string status: qsTr("One blank slide. JSON decks only — no PPTX/ODP yet.")
    property bool dirty: false
    property string _savedSnapshot: JSON.stringify([{ "title": "", "body": "" }])
    property string _pending: ""
    property bool _forceClose: false
    property var _undo: []
    property real _lastWheel: 0
    readonly property real sideWidth: win.width >= 760 ? 240
        : Math.max(120, Math.min(240, win.width * 0.34))
    function _refreshDirty() {
        win.dirty = JSON.stringify(win.slides) !== win._savedSnapshot
    }
    property bool _syncing: false
    function syncEditor() {
        win._syncing = true
        titleField.text = win.slides[win.current].title
        bodyEdit.text = win.slides[win.current].body
        win._syncing = false
    }
    function openSlideMenu(index, x, y) {
        slideMenu.model = [
            { label: qsTr("Duplicate"), id: "dup" },
            { label: qsTr("Move Up"), id: "up", enabled: index > 0 },
            { label: qsTr("Move Down"), id: "down",
              enabled: index < win.slides.length - 1 },
            { separator: true },
            { label: qsTr("Delete"), id: "del", danger: true,
              enabled: win.slides.length > 1 } ]
        slideMenu.openAt(x, y)
    }
    function focusRow(i) {
        var r = slideRepeater.itemAt(i)
        if (r) r.forceActiveFocus()
    }
    function storeEditor() {
        if (win._syncing) return
        var old = win.slides[win.current]
        if (old && old.title === titleField.text && old.body === bodyEdit.text) {
            win._refreshDirty(); return
        }
        var a = win.slides.slice()
        a[win.current] = { "title": titleField.text, "body": bodyEdit.text }
        win.slides = a
        if (win.status.length > 0 && !win._keepStatus) win.status = ""
        win._refreshDirty()
    }
    property bool _keepStatus: false
    function go(i) {
        win.storeEditor()
        win.current = Math.max(0, Math.min(win.slides.length - 1, i))
        win.syncEditor(); win.ensureCurrentVisible()
    }
    function ensureCurrentVisible() {
        var rowH = Theme.sidebarRow + 4
        var y = 12 + win.current * rowH
        if (y < sideFlick.contentY) sideFlick.contentY = Math.max(0, y - 8)
        else if (y + rowH > sideFlick.contentY + sideFlick.height)
            sideFlick.contentY = Math.max(0, y + rowH - sideFlick.height + 8)
    }
    function _pushUndo() {
        var u = win._undo.slice()
        u.push({ slides: JSON.parse(JSON.stringify(win.slides)),
                 current: win.current })
        if (u.length > 50) u.shift()
        win._undo = u
    }
    function undo() {
        if (win._undo.length === 0) return
        win.storeEditor()
        var u = win._undo.slice(); var s = u.pop(); win._undo = u
        win.slides = s.slides
        win.current = Math.max(0, Math.min(win.slides.length - 1, s.current))
        win.syncEditor(); win.status = qsTr("Undone."); win._refreshDirty()
    }
    function addSlide() {
        win.storeEditor(); win._pushUndo()
        var a = win.slides.slice(); a.splice(win.current + 1, 0, { "title": "", "body": "" })
        win.slides = a; win.current = win.current + 1; win.syncEditor()
        win.status = ""; win._refreshDirty(); win.ensureCurrentVisible()
    }
    function duplicateSlide() {
        win.storeEditor(); win._pushUndo()
        var a = win.slides.slice()
        a.splice(win.current + 1, 0,
                 { "title": a[win.current].title, "body": a[win.current].body })
        win.slides = a; win.current = win.current + 1; win.syncEditor()
        win.status = ""; win._refreshDirty(); win.ensureCurrentVisible()
    }
    function moveSlide(dir) {
        var to = win.current + dir
        if (to < 0 || to >= win.slides.length) return
        win.storeEditor(); win._pushUndo()
        var a = win.slides.slice(); var t = a[win.current]
        a[win.current] = a[to]; a[to] = t
        win.slides = a; win.current = to; win.syncEditor()
        win.status = ""; win._refreshDirty(); win.ensureCurrentVisible()
    }
    function deleteSlide() {
        if (win.slides.length <= 1) { win.status = qsTr("A deck keeps at least one slide."); return }
        win.storeEditor(); win._pushUndo()
        var a = win.slides.slice(); a.splice(win.current, 1); win.slides = a
        win.current = Math.min(win.current, a.length - 1); win.syncEditor()
        win.status = ""; win._refreshDirty()
    }
    function save() {
        win.storeEditor()
        var r = Presentation.saveDeck(pathField.text, win.slides)
        win._keepStatus = true
        win.status = r["ok"] ? qsTr("Saved ") + r["path"] : r["error"]
        win._keepStatus = false
        if (r.ok) {
            pathField.text = r.path
            win._savedSnapshot = JSON.stringify(win.slides)
            win._refreshDirty()
        }
        return r.ok
    }
    function load() {
        win.storeEditor()
        if (win.dirty) { win._pending = "open"; unsavedDialog.open(); return }
        win._loadNow()
    }
    function _loadNow() {
        var r = Presentation.loadDeck(pathField.text)
        if (r.ok) {
            win.slides = r.slides; win.current = 0; win._undo = []
            win._savedSnapshot = JSON.stringify(win.slides)
            win.syncEditor(); win._refreshDirty()
            win.status = qsTr("Loaded ") + r.slides.length + qsTr(" slides from ") + r.path
        } else win.status = r.error
    }
    Shortcut { sequence: "Ctrl+N"; enabled: !win.presenting
               onActivated: win.addSlide() }
    Shortcut { sequence: "Ctrl+Z"; enabled: !win.presenting
               onActivated: win.undo() }
    // Presenting keys live on the window, not presentArea focus:
    // clicking Previous/Next/Exit must never kill Esc/arrows.
    Shortcut { sequence: "Escape"; enabled: win.presenting
               onActivated: win.presenting = false }
    Shortcut { sequence: "Right"; enabled: win.presenting
               onActivated: win.go(win.current + 1) }
    Shortcut { sequence: "Left"; enabled: win.presenting
               onActivated: win.go(win.current - 1) }

    GlassPanel {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight; radius: 0; z: 2
        visible: !win.presenting
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.visibility === Window.Maximized
                            ? win.showNormal() : win.showMaximized() }
        Text { anchors.left: parent.left; anchors.leftMargin: 84
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(0, win.width - 84 - toolbarRow.width - 28)
                elide: Text.ElideRight; textFormat: Text.PlainText
                visible: win.width >= 560
                text: qsTr("Presentation") + (win.dirty ? " •" : "")
                color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        Row { id: toolbarRow
              anchors.right: parent.right; anchors.rightMargin: 54
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassTextField { id: pathField
                             width: Math.max(80, Math.min(240, win.width - 420))
                             placeholder: qsTr("~/Documents/deck.json")
                             label: qsTr("Deck path")
                             onAccepted: win.load() }
            GlassButton { label: qsTr("Open"); onClicked: win.load() }
            GlassButton { label: qsTr("Save"); onClicked: win.save() }
            GlassButton { label: qsTr("Present"); primary: true
                          onClicked: { win.storeEditor(); win.presenting = true
                                       presentArea.forceActiveFocus() } } }
    }

    Row { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
          visible: !win.presenting
        Rectangle { width: win.sideWidth; height: parent.height
                    color: Theme.sidebarGlass
            Flickable { id: sideFlick
                anchors.top: parent.top; anchors.left: parent.left
                anchors.right: parent.right; anchors.bottom: sideButtons.top
                clip: true; contentWidth: width
                contentHeight: sideColumn.height
                Column { id: sideColumn; width: sideFlick.width; spacing: 4
                    Item { width: 1; height: 12 }
                    Repeater { id: slideRepeater; model: win.slides
                        SidebarItem { required property var modelData
                            required property int index
                            x: 10; width: sideColumn.width - 20
                            label: (index + 1) + ". " + (modelData.title.length > 0
                                ? modelData.title : qsTr("Untitled slide"))
                            selected: win.current === index
                            onClicked: win.go(index)
                            onRightClicked: function(x, y) {
                                win.go(index); win.openSlideMenu(index, x, y)
                            }
                            Keys.onPressed: function(event) {
                                if (event.key === Qt.Key_Up) {
                                    win.go(index - 1); win.focusRow(win.current)
                                } else if (event.key === Qt.Key_Down) {
                                    win.go(index + 1); win.focusRow(win.current)
                                } else if (event.key === Qt.Key_Home) {
                                    win.go(0); win.focusRow(0)
                                } else if (event.key === Qt.Key_End) {
                                    win.go(win.slides.length - 1)
                                    win.focusRow(win.current)
                                } else if (event.key === Qt.Key_Delete) {
                                    if (win.current === index) win.deleteSlide()
                                } else if (event.key === Qt.Key_Space
                                           || event.key === Qt.Key_Return
                                           || event.key === Qt.Key_Enter) {
                                    win.go(index)
                                } else return
                                event.accepted = true
                            } } }
                    Item { width: 1; height: 8 } }
                GlassScrollBar { target: sideFlick
                    anchors.right: parent.right; anchors.top: parent.top
                    anchors.bottom: parent.bottom } }
            Row { id: sideButtons; x: 12; spacing: 8
                  anchors.bottom: parent.bottom; anchors.bottomMargin: 12
                GlassButton { label: qsTr("Add slide"); onClicked: win.addSlide() }
                GlassButton { label: qsTr("Delete")
                              enabled: win.slides.length > 1
                              onClicked: win.deleteSlide() } } }
        Rectangle { width: 1; height: parent.height; color: Theme.hairline }
        Column { width: Math.max(0, parent.width - win.sideWidth - 1)
                 height: parent.height; spacing: 10
            Item { width: 1; height: 12 }
            GlassTextField { id: titleField; x: 16
                             width: Math.max(0, parent.width - 32); height: 40
                             placeholder: qsTr("Slide title")
                             label: qsTr("Slide title")
                             onTextChanged: win.storeEditor() }
            Rectangle { x: 16; width: Math.max(0, parent.width - 32)
                        height: Math.max(60, parent.height - 190)
                        radius: 10; color: Theme.capsule
                        border.width: 1; border.color: Theme.hairline
                Flickable { anchors.fill: parent; anchors.margins: 10
                            clip: true; contentHeight: bodyEdit.height
                    TextEdit { id: bodyEdit; width: parent.width
                               height: Math.max(implicitHeight, 120)
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: 16
                               wrapMode: TextEdit.Wrap; selectByMouse: true
                               textFormat: TextEdit.PlainText
                               selectionColor: Theme.selection
                               Accessible.role: Accessible.EditableText
                               Accessible.name: qsTr("Slide body")
                               onTextChanged: win.storeEditor() }
                    Text { visible: bodyEdit.text.length === 0
                           text: qsTr("Slide body")
                           textFormat: Text.PlainText; color: Theme.muted
                           font.family: Theme.font; font.pixelSize: 16 } } }
            Text { x: 16; width: Math.max(0, parent.width - 32)
                   height: Theme.fontSize + 6; elide: Text.ElideRight
                   textFormat: Text.PlainText; color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   Accessible.role: Accessible.StaticText
                   Accessible.name: text
                   text: qsTr("Slide ") + (win.current + 1) + qsTr(" of ")
                       + win.slides.length
                       + (win.dirty ? qsTr(" · Unsaved") : "")
                       + (win.status.length > 0 ? " · " + win.status : "") } } }

    Rectangle { id: presentArea; anchors.fill: parent; visible: win.presenting
                color: Theme.contentSurface; z: 5; focus: win.presenting
        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Right || event.key === Qt.Key_Space)
                win.go(win.current + 1)
            else if (event.key === Qt.Key_Left) win.go(win.current - 1)
            else if (event.key === Qt.Key_Escape) win.presenting = false
            else return
            event.accepted = true
        }
        MouseArea { anchors.fill: parent
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onClicked: function(mouse) {
                if (mouse.button === Qt.RightButton
                        || (mouse.modifiers & Qt.ShiftModifier))
                    win.go(win.current - 1)
                else win.go(win.current + 1)
                presentArea.forceActiveFocus()
            }
            onWheel: function(wheel) {
                var now = Date.now()
                if (now - win._lastWheel < 250) return
                win._lastWheel = now
                if (wheel.angleDelta.y < 0) win.go(win.current + 1)
                else if (wheel.angleDelta.y > 0) win.go(win.current - 1)
            } }
        Column { id: presentColumn
                 anchors.centerIn: parent; width: parent.width * 0.78
                 spacing: 24
                 readonly property real fitScale: Math.min(1,
                     Math.max(0.1, (win.height - 110)
                              / Math.max(1, implicitHeight)))
                 transform: Scale { xScale: presentColumn.fitScale
                                    yScale: presentColumn.fitScale
                                    origin.x: presentColumn.width / 2
                                    origin.y: presentColumn.height / 2 }
            Text { width: parent.width; wrapMode: Text.Wrap; color: Theme.text
                   textFormat: Text.PlainText
                   Accessible.role: Accessible.StaticText
                   Accessible.name: text
                   font.family: Theme.font; font.pixelSize: 44; font.bold: true
                   text: win.slides[win.current].title.length > 0
                       ? win.slides[win.current].title : qsTr("Untitled slide") }
            Text { width: parent.width; wrapMode: Text.Wrap; color: Theme.text
                   textFormat: Text.PlainText
                   Accessible.role: Accessible.StaticText
                   Accessible.name: text
                   font.family: Theme.font; font.pixelSize: 24; lineHeight: 1.4
                   text: win.slides[win.current].body } }
        Row { anchors.bottom: parent.bottom; anchors.bottomMargin: 20
              anchors.horizontalCenter: parent.horizontalCenter; spacing: 10
            // batch642 F3/F9: presenting keys win — nav not
            // keyboard-focusable, click returns focus to stage,
            // tooltip opens above the bottom row.
            GlassNavButtons { showForward: false
                              keyboardFocusable: false
                              toolTipAbove: true
                              backLabel: qsTr("Previous slide")
                              canBack: win.current > 0
                              onBack: { win.go(win.current - 1)
                                        presentArea.forceActiveFocus() } }
            Text { anchors.verticalCenter: parent.verticalCenter; color: Theme.muted
                   textFormat: Text.PlainText
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   text: (win.current + 1) + " / " + win.slides.length }
            GlassGroup { GlassIconButton { icon: "chevron-right"
                          label: qsTr("Next slide")
                          keyboardFocusable: false; toolTipAbove: true
                          implicitWidth: 30; implicitHeight: 28
                          enabled: win.current < win.slides.length - 1
                          onClicked: { win.go(win.current + 1)
                                       presentArea.forceActiveFocus() } } }
            GlassButton { label: qsTr("Exit (Esc)"); keyboardFocusable: false
                          onClicked: { win.presenting = false } } }
        Shortcut { sequence: "Ctrl+["; enabled: win.presenting && win.current > 0
                   onActivated: win.go(win.current - 1) }
        Shortcut { sequence: "Ctrl+]"; enabled: win.presenting
                   && win.current < win.slides.length - 1
                   onActivated: win.go(win.current + 1) }
    }
    GlassContextMenu { id: slideMenu
        onTriggered: function(index, id) {
            if (id === "dup") win.duplicateSlide()
            else if (id === "up") win.moveSlide(-1)
            else if (id === "down") win.moveSlide(1)
            else if (id === "del") win.deleteSlide()
        } }
    GlassDialog { id: unsavedDialog
        title: qsTr("Unsaved changes")
        message: qsTr("Save this deck before continuing?")
        buttons: [{ label: qsTr("Save"), role: "primary", id: "save" },
                  { label: qsTr("Discard"), role: "destructive", id: "discard" },
                  { label: qsTr("Cancel"), role: "secondary", id: "cancel" }]
        onButtonClicked: function(id) {
            unsavedDialog.close()
            if (id === "cancel") { win._pending = ""; return }
            if (id === "save" && !win.save()) { win._pending = ""; return }
            var p = win._pending; win._pending = ""
            if (p === "open") win._loadNow()
            else if (p === "close") { win._forceClose = true; win.close() }
        } }
}
