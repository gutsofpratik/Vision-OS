pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassContacts
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Contacts")
    color: Theme.dark ? "#17171c" : "#ececf0"
    Rectangle { anchors.fill: parent; z: -1; color: Theme.dark ? "#17171c" : "#ececf0" }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }

    property string selectedId: ""
    property string query: ""
    appId: "org.glassos.contacts"; appName: qsTr("Contacts")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("New Contact"), action: "app:new" },
            { label: qsTr("Delete Contact…"), action: "app:delete" },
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
            win.openContact({id: "", name: "", email: "",
                             phone: "", org: "", notes: ""})
        else if (actionId === "delete" && win.selectedId.length > 0)
            deleteAlert.open()
    }
    GlassAlert { id: deleteAlert; destructive: true
        title: qsTr("Delete this contact?")
        message: qsTr("The contact will be removed from this device. This cannot be undone.")
        confirmLabel: qsTr("Delete")
        onConfirmed: { Contacts.removeContact(win.selectedId)
            win.openContact({id: "", name: "", email: "",
                             phone: "", org: "", notes: ""}) } }
    GlassContextMenu { id: contactMenu
        model: [{ label: qsTr("Open"), id: "open" },
                { separator: true },
                { label: qsTr("Delete…"), id: "delete", danger: true }]
        onTriggered: (index, id) => {
            if (id === "delete") deleteAlert.open() } }
    function openContact(c) {
        win.selectedId = c.id; fName.text = c.name; fEmail.text = c.email
        fPhone.text = c.phone; fOrg.text = c.org; fNotes.text = c.notes
    }
    function initials(name) {
        var p = name.trim().split(" ")
        return String((p[0] ? p[0][0] : "?") + (p.length > 1 && p[1] ? p[1][0] : "")).toUpperCase()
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
                text: qsTr("Contacts"); color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        
        Row { anchors.right: parent.right; anchors.rightMargin: 14
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassTextField { width: 200; placeholder: qsTr("Search contacts")
                             onTextChanged: win.query = text }
            GlassButton { label: qsTr("＋ New contact"); primary: true
                onClicked: win.openContact({id: "", name: "", email: "",
                                            phone: "", org: "", notes: ""}) } }

    }

    Row { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
          Column { width: 320; height: parent.height; spacing: 4
              Item { width: 1; height: 12 }
              EmptyState { width: 280; visible: Contacts.search(win.query).length === 0
                           anchors.horizontalCenter: parent.horizontalCenter
                           glyph: "◉"; title: qsTr("No contacts yet")
                           detail: qsTr("Contacts are stored locally. CardDAV / account sync is not built yet.") }
              Repeater { model: Contacts.search(win.query)
                  SidebarItem { required property var modelData
                      label: modelData.name
                           + (modelData.org ? "  ·  " + modelData.org : "")
                      selected: win.selectedId === modelData.id
                      onClicked: win.openContact(modelData)
                      onRightClicked: (x, y) => {
                          win.openContact(modelData)
                          contactMenu.openAt(x, y) } } } }
          Rectangle { width: 1; height: parent.height; color: Theme.hairline }
          Column { width: parent.width - 321; spacing: 10
              Item { width: 1; height: 14 }
              Row { x: 20; spacing: 14
                  Rectangle { width: 64; height: 64; radius: 32; color: Theme.accent
                      Text { anchors.centerIn: parent
                             text: win.initials(fName.text || "?"); color: "white"
                             font.family: Theme.font; font.pixelSize: 24; font.bold: true } }
                  Text { text: fName.text || qsTr("New contact"); color: Theme.text
                         font.family: Theme.font; font.pixelSize: 22; font.bold: true
                         anchors.verticalCenter: parent.verticalCenter } }
              GlassTextField { id: fName; x: 20; width: 420; placeholder: qsTr("Name") }
              GlassTextField { id: fEmail; x: 20; width: 420; placeholder: qsTr("Email") }
              GlassTextField { id: fPhone; x: 20; width: 420; placeholder: qsTr("Phone") }
              GlassTextField { id: fOrg; x: 20; width: 420; placeholder: qsTr("Company / organisation") }
              GlassTextField { id: fNotes; x: 20; width: 420; placeholder: qsTr("Notes") }
              Row { x: 20; spacing: 8
                  GlassButton { label: qsTr("Save contact"); primary: true
                      onClicked: { var id = Contacts.saveContact(win.selectedId,
                                       fName.text, fEmail.text, fPhone.text,
                                       fOrg.text, fNotes.text)
                                   if (id.length > 0) win.selectedId = id } }
                  GlassButton { label: qsTr("Delete"); enabled: win.selectedId.length > 0
                      onClicked: deleteAlert.open() } }
              Text { x: 20; text: Contacts.error; color: Theme.danger
                     font.family: Theme.font; font.pixelSize: 12
                     width: 500; wrapMode: Text.Wrap }
              Text { x: 20; width: 540; wrapMode: Text.Wrap; color: Theme.muted
                     font.family: Theme.font; font.pixelSize: 11
                     text: qsTr("Stored on this device only. Import (vCard), groups and sync are not built yet.") } } }
}
