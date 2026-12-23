import QtQuick
import QtQuick.Window
import GlassUI
import GlassPresentation
GlassWindow {
    id: win
    width: 1024; height: 680; visible: true; title: qsTr("Presentation")
    color: Theme.dark ? "#17171c" : "#ececf0"
    Rectangle { anchors.fill: parent; z: -1; color: Theme.dark ? "#17171c" : "#ececf0" }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        win.syncEditor()
    }
    property var slides: [{ "title": "", "body": "" }]
    property int current: 0
    property bool presenting: false
    property string status: qsTr("One blank slide. JSON decks only — no PPTX/ODP yet.")
    function syncEditor() {
        titleField.text = win.slides[win.current].title
        bodyEdit.text = win.slides[win.current].body
    }
    function storeEditor() {
        var a = win.slides.slice()
        a[win.current] = { "title": titleField.text, "body": bodyEdit.text }
        win.slides = a
    }
    function go(i) {
        win.storeEditor()
        win.current = Math.max(0, Math.min(win.slides.length - 1, i))
        win.syncEditor()
    }
    function addSlide() {
        win.storeEditor()
        var a = win.slides.slice(); a.splice(win.current + 1, 0, { "title": "", "body": "" })
        win.slides = a; win.current = win.current + 1; win.syncEditor()
    }
    function deleteSlide() {
        if (win.slides.length <= 1) { win.status = qsTr("A deck keeps at least one slide."); return }
        var a = win.slides.slice(); a.splice(win.current, 1); win.slides = a
        win.current = Math.min(win.current, a.length - 1); win.syncEditor()
    }
    function save() {
        win.storeEditor()
        var r = Presentation.saveDeck(pathField.text, win.slides)
        win.status = r["ok"] ? qsTr("Saved ") + r["path"] : r["error"]
        if (r.ok) pathField.text = r.path
    }
    function load() {
        var r = Presentation.loadDeck(pathField.text)
        if (r.ok) {
            win.slides = r.slides; win.current = 0; win.syncEditor()
            win.status = qsTr("Loaded ") + r.slides.length + qsTr(" slides from ") + r.path
        } else win.status = r.error
    }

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
                text: qsTr("Presentation"); color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        Row { anchors.right: parent.right; anchors.rightMargin: 14
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassTextField { id: pathField; width: 240
                             placeholder: qsTr("~/Documents/deck.json") }
            GlassButton { label: qsTr("Open"); onClicked: win.load() }
            GlassButton { label: qsTr("Save"); onClicked: win.save() }
            GlassButton { label: qsTr("Present"); primary: true
                          onClicked: { win.storeEditor(); win.presenting = true
                                       presentArea.forceActiveFocus() } } }
    }

    Row { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
          visible: !win.presenting
        Column { width: 240; height: parent.height; spacing: 4
            Item { width: 1; height: 12 }
            Repeater { model: win.slides
                SidebarItem { required property var modelData; required property int index
                    label: (index + 1) + ". " + (modelData.title.length > 0
                        ? modelData.title : qsTr("Untitled slide"))
                    selected: win.current === index
                    onClicked: win.go(index) } }
            Item { width: 1; height: 8 }
            Row { x: 12; spacing: 8
                GlassButton { label: qsTr("Add slide"); onClicked: win.addSlide() }
                GlassButton { label: qsTr("Delete"); onClicked: win.deleteSlide() } } }
        Rectangle { width: 1; height: parent.height; color: Theme.hairline }
        Column { width: parent.width - 241; height: parent.height; spacing: 10
            Item { width: 1; height: 12 }
            GlassTextField { id: titleField; x: 16; width: parent.width - 32; height: 40
                             placeholder: qsTr("Slide title")
                             onTextChanged: win.storeEditor() }
            Flickable { x: 16; width: parent.width - 32; height: parent.height - 190
                        clip: true; contentHeight: bodyEdit.height
                TextEdit { id: bodyEdit; width: parent.width
                           height: Math.max(implicitHeight, 200)
                           color: Theme.text; font.family: Theme.font; font.pixelSize: 16
                           wrapMode: TextEdit.Wrap; selectByMouse: true
                           selectionColor: Theme.selection
                           onTextChanged: win.storeEditor() } }
            Text { x: 16; width: parent.width - 32; wrapMode: Text.Wrap; color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   text: qsTr("Slide ") + (win.current + 1) + qsTr(" of ")
                       + win.slides.length + qsTr(" · ") + win.status } } }

    Rectangle { id: presentArea; anchors.fill: parent; visible: win.presenting
                color: Theme.dark ? "#101014" : "#ffffff"; z: 5; focus: win.presenting
        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Right || event.key === Qt.Key_Space)
                win.go(win.current + 1)
            else if (event.key === Qt.Key_Left) win.go(win.current - 1)
            else if (event.key === Qt.Key_Escape) win.presenting = false
            else return
            event.accepted = true
        }
        Column { anchors.centerIn: parent; width: parent.width * 0.78; spacing: 24
            Text { width: parent.width; wrapMode: Text.Wrap; color: Theme.text
                   font.family: Theme.font; font.pixelSize: 44; font.bold: true
                   text: win.slides[win.current].title.length > 0
                       ? win.slides[win.current].title : qsTr("Untitled slide") }
            Text { width: parent.width; wrapMode: Text.Wrap; color: Theme.text
                   font.family: Theme.font; font.pixelSize: 24; lineHeight: 1.4
                   text: win.slides[win.current].body } }
        Row { anchors.bottom: parent.bottom; anchors.bottomMargin: 20
              anchors.horizontalCenter: parent.horizontalCenter; spacing: 10
            GlassNavButtons { showForward: false
                              backLabel: qsTr("Previous slide")
                              canBack: win.current > 0
                              onBack: win.go(win.current - 1) }
            Text { anchors.verticalCenter: parent.verticalCenter; color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   text: (win.current + 1) + " / " + win.slides.length }
            GlassGroup { GlassIconButton { icon: "chevron-right"
                          label: qsTr("Next slide")
                          implicitWidth: 30; implicitHeight: 28
                          enabled: win.current < win.slides.length - 1
                          onClicked: win.go(win.current + 1) } }
            GlassButton { label: qsTr("Exit (Esc)"); onClicked: win.presenting = false } }
    }
}
