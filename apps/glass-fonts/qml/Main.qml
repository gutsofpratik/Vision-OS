pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassFonts
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Font Book")
    color: Theme.dark ? "#17171c" : "#ececf0"
    Rectangle { anchors.fill: parent; z: -1; color: Theme.dark ? "#17171c" : "#ececf0" }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        win.refresh()
    }

    property string query: ""
    property var shown: []
    property string selected: ""
    function refresh() { win.shown = Fonts.search(win.query) }
    Connections { target: Fonts; function onChanged() { win.refresh() } }
    appId: "org.glassos.fonts"; appName: qsTr("Font Book")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Refresh"), action: "app:refresh" },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Font Book"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "refresh") Fonts.refresh() }
    property var menuFont: null
    GlassContextMenu { id: fontMenu
        model: [{ label: qsTr("Preview"), id: "preview" },
                { label: qsTr("Specimen Popover"), id: "specimen" }]
        onTriggered: (index, id) => {
            if (!win.menuFont) return
            win.selected = win.menuFont.family
            if (id === "specimen") specimenPop.openAt(specimenBtn) } }
    GlassPopover { id: specimenPop; panelWidth: 340; panelHeight: 170
        Column { spacing: 6
            Text { text: win.selected.length > 0 ? win.selected
                                                 : qsTr("No family selected")
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: 15; font.bold: true }
            Text { width: 300; wrapMode: Text.Wrap; color: Theme.text
                   font.pixelSize: 30
                   font.family: win.selected.length > 0 ? win.selected
                                                        : Theme.font
                   text: qsTr("AaBbCc 0123") }
            Text { width: 300; wrapMode: Text.Wrap; color: Theme.muted
                   font.family: Theme.font; font.pixelSize: 12
                   text: qsTr("The quick brown fox jumps over the lazy dog") } } }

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
                text: qsTr("Font Book"); color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        Row { anchors.right: parent.right; anchors.rightMargin: 14
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassTextField { width: 220; placeholder: qsTr("Search fonts")
                             onTextChanged: { win.query = text; win.refresh() } }
            GlassButton { id: specimenBtn; label: qsTr("Specimen")
                          enabled: win.selected.length > 0
                          onClicked: specimenPop.openAt(specimenBtn) }
            GlassButton { label: qsTr("Refresh"); onClicked: Fonts.refresh() } }
    }

    Row { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
        Flickable { width: 320; height: parent.height; clip: true
                    contentHeight: sideCol.height
            Column { id: sideCol; width: 320; spacing: 4
                Item { width: 1; height: 12 }
                EmptyState { width: 290; visible: win.shown.length === 0
                             anchors.horizontalCenter: parent.horizontalCenter
                             glyph: "F"; title: qsTr("No fonts listed")
                             detail: Fonts.error.length > 0 ? Fonts.error
                                 : qsTr("No family matches your search.") }
                Repeater { model: win.shown
                    SidebarItem { required property var modelData
                        label: modelData.family + "  ·  " + modelData.styles
                        selected: win.selected === modelData.family
                        onClicked: win.selected = modelData.family
                        onRightClicked: (x, y) => {
                            win.menuFont = modelData
                            fontMenu.openAt(x, y) } } } } }
        Rectangle { width: 1; height: parent.height; color: Theme.hairline }
        Column { width: parent.width - 321; height: parent.height; spacing: 12
            Item { width: 1; height: 8 }
            Text { x: 16; width: parent.width - 32; color: Theme.text
                   font.family: Theme.font; font.pixelSize: 15; font.bold: true
                   text: win.selected.length > 0 ? win.selected : qsTr("Pick a font family") }
            Text { x: 16; width: parent.width - 32; wrapMode: Text.Wrap
                   color: Theme.muted; font.family: Theme.font; font.pixelSize: 12
                   text: qsTr("Families installed on this device, from fontconfig. The number is how many font files report that family. Installing or removing fonts is not built yet.") }
            GlassTextField { id: previewField; x: 16; width: parent.width - 32
                             placeholder: qsTr("Preview text") }
            Repeater { model: [13, 18, 24, 36, 54]
                Text { required property int modelData
                       x: 16; width: parent.width - 32; wrapMode: Text.Wrap
                       color: Theme.text; font.pixelSize: modelData
                       font.family: win.selected.length > 0 ? win.selected : Theme.font
                       text: previewField.text.length > 0 ? previewField.text
                           : qsTr("The quick brown fox jumps over the lazy dog 0123456789") } } } }

}
