pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassMaps
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Maps")
    color: Theme.dark ? "#17171c" : "#ececf0"
    Rectangle { anchors.fill: parent; z: -1; color: Theme.dark ? "#17171c" : "#ececf0" }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }

    property int selected: -1
    function selectPin(i) {
        win.selected = i
        if (i >= 0 && i < Maps.pins.length) {
            var p = Maps.pins[i]
            nameField.text = p.name
            latField.text = String(p.lat)
            lonField.text = String(p.lon)
            noteField.text = p.note
        }
    }
    appId: "org.glassos.maps"; appName: qsTr("Maps")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Open Pin in Browser"), action: "app:open-pin" },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Maps"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "open-pin" && win.selected >= 0)
            Maps.openPin(win.selected) }
    property int menuPin: -1
    GlassContextMenu { id: pinMenu
        model: [{ label: qsTr("Edit Pin"), id: "edit" },
                { label: qsTr("Open in Browser"), id: "open" },
                { separator: true },
                { label: qsTr("Delete Pin"), id: "delete", danger: true }]
        onTriggered: (index, id) => {
            if (win.menuPin < 0) return
            if (id === "edit") win.selectPin(win.menuPin)
            else if (id === "open") Maps.openPin(win.menuPin)
            else if (id === "delete") {
                Maps.removePin(win.menuPin); win.clearForm() } } }
    function clearForm() {
        win.selected = -1
        nameField.text = ""; latField.text = ""
        lonField.text = ""; noteField.text = ""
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
                text: qsTr("Maps"); color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        Row { anchors.right: parent.right; anchors.rightMargin: 14
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassTextField { id: searchField; width: 240
                             placeholder: qsTr("Search a place in OpenStreetMap")
                             onAccepted: Maps.openSearch(text) }
            GlassButton { label: qsTr("Search in browser")
                          onClicked: Maps.openSearch(searchField.text) } }
    }

    Row { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
        Flickable { width: 300; height: parent.height; clip: true
                    contentHeight: sideCol.height
            Column { id: sideCol; width: 300; spacing: 4
                Item { width: 1; height: 12 }
                EmptyState { width: 280; visible: Maps.pins.length === 0
                             anchors.horizontalCenter: parent.horizontalCenter
                             glyph: "◎"; title: qsTr("No pins yet")
                             detail: qsTr("Add a pin with its latitude and longitude. Pins are saved on this device only.") }
                Repeater { model: Maps.pins
                    SidebarItem { required property var modelData
                        required property int index
                        label: modelData.name
                        selected: win.selected === index
                        onClicked: win.selectPin(index)
                        onRightClicked: (x, y) => {
                            win.menuPin = index
                            pinMenu.openAt(x, y) } } } } }
        Rectangle { width: 1; height: parent.height; color: Theme.hairline }
        Flickable { width: parent.width - 301; height: parent.height; clip: true
                    contentHeight: mainCol.height
            Column { id: mainCol; width: parent.width; spacing: 10
                Item { width: 1; height: 8 }
                Text { x: 16; width: parent.width - 32; wrapMode: Text.Wrap
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.fontSize
                       text: qsTr("Embedded map tiles are not built yet. Pins open in OpenStreetMap in your browser; directions and offline maps are not built yet either.") }
                Text { x: 16; width: parent.width - 32; wrapMode: Text.Wrap
                       visible: Maps.error.length > 0; color: Theme.danger
                       font.family: Theme.font; font.pixelSize: Theme.fontSize
                       text: Maps.error }
                Text { x: 16; color: Theme.text; font.family: Theme.font
                       font.pixelSize: 15; font.bold: true
                       text: win.selected >= 0 ? qsTr("Edit pin") : qsTr("New pin") }
                GlassTextField { id: nameField; x: 16; width: parent.width - 32
                                 placeholder: qsTr("Pin name") }
                Row { x: 16; spacing: 8
                    GlassTextField { id: latField; width: 180
                                     placeholder: qsTr("Latitude, e.g. 18.5204") }
                    GlassTextField { id: lonField; width: 180
                                     placeholder: qsTr("Longitude, e.g. 73.8567") } }
                GlassTextField { id: noteField; x: 16; width: parent.width - 32
                                 placeholder: qsTr("Note (optional)") }
                Row { x: 16; spacing: 8
                    GlassButton { label: qsTr("Add pin"); primary: win.selected < 0
                        onClicked: {
                            if (Maps.addPin(nameField.text, parseFloat(latField.text),
                                            parseFloat(lonField.text), noteField.text))
                                win.selectPin(Maps.pins.length - 1)
                        } }
                    GlassButton { label: qsTr("Save changes")
                                  enabled: win.selected >= 0
                        onClicked: Maps.updatePin(win.selected, nameField.text,
                            parseFloat(latField.text), parseFloat(lonField.text),
                            noteField.text) }
                    GlassButton { label: qsTr("Open in browser")
                                  enabled: win.selected >= 0
                                  onClicked: Maps.openPin(win.selected) }
                    GlassButton { label: qsTr("Delete")
                                  enabled: win.selected >= 0
                                  onClicked: { Maps.removePin(win.selected)
                                               win.clearForm() } }
                    GlassButton { label: qsTr("Clear")
                                  onClicked: win.clearForm() } }
                Item { width: 1; height: 12 } } } }
}
