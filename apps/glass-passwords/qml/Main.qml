pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassPasswords
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Passwords")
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
    property string deletedId: ""
    property bool reveal: false
    property int totpTick: 0
    Timer { interval: 1000; repeat: true
            running: !Passwords.locked
                     && win.selectedId.length > 0
            onTriggered: win.totpTick++ }
    function totpText() {
        const tick = win.totpTick // re-evaluate every second
        if (win.selectedId.length === 0) return ""
        const c = Passwords.totpCode(win.selectedId)
        if (!c || !c.code) return ""
        return "\n" + qsTr("Verification code: ") + c.code
            + qsTr("  (new code in ") + c.secondsRemaining
            + qsTr("s)")
    }
    function tryUnlock() {
        const ok = Passwords.hasPassphrase ? Passwords.unlock(passInput.text)
                                         : Passwords.setPassphrase(passInput.text)
        if (ok) passInput.text = ""
    }
    appId: "org.glassos.passwords"; appName: qsTr("Passwords")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Lock"), action: "app:lock" },
            { label: qsTr("Delete Entry…"), action: "app:delete" },
            { sep: true },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Passwords"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "lock") {
            Passwords.lock(); win.selectedId = ""; win.reveal = false
        } else if (actionId === "delete"
                   && win.selectedId.length > 0) deleteAlert.open()
    }
    GlassAlert { id: deleteAlert; destructive: true
        title: qsTr("Delete this entry?")
        message: qsTr("The entry moves to Recently Deleted in the sidebar, where it can be restored or deleted permanently.")
        confirmLabel: qsTr("Delete")
        onConfirmed: { Passwords.removeEntry(win.selectedId)
                       win.selectedId = ""; win.reveal = false } }
    function detailText() {
        for (let i = 0; i < Passwords.entries.length; ++i) {
            const e = Passwords.entries[i]
            if (e.id === win.selectedId)
                return e.title + "\n" + qsTr("Username: ") + e.username
                    + "\n" + qsTr("Secret: ")
                    + (win.reveal ? e.secret : "••••••••")
                    + win.totpText()
                    + (e.notes.length > 0 ? "\n" + e.notes : "")
        }
        return ""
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
                text: qsTr("Passwords"); color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        Row { anchors.right: parent.right; anchors.rightMargin: 14
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassButton { label: qsTr("Lock"); visible: !Passwords.locked
                          onClicked: { Passwords.lock(); win.selectedId = ""; win.reveal = false } } }
    }

    Column { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
             anchors.leftMargin: 20; anchors.rightMargin: 20; spacing: 12
             visible: Passwords.locked
        Item { width: 1; height: 30 }
        EmptyState { anchors.horizontalCenter: parent.horizontalCenter; glyph: "⚿"
                     title: Passwords.hasPassphrase ? qsTr("Vault is locked")
                                                     : qsTr("Set a passphrase")
                     detail: qsTr("Important: this vault is not encrypted yet. Entries are stored as plain text in ")
                         + Passwords.vaultPath
                         + qsTr(" (readable only by your user account). The passphrase only locks this app's screen. Do not store real secrets here until encryption is built.") }
        Rectangle { anchors.horizontalCenter: parent.horizontalCenter
                    width: 280; height: 30; radius: Theme.radiusSmall
                    color: Theme.off
                    border.color: passInput.activeFocus ? Theme.focusRing : Theme.hairline
                    border.width: 1
            TextInput { id: passInput; anchors.fill: parent
                        anchors.leftMargin: 10; anchors.rightMargin: 10
                        verticalAlignment: TextInput.AlignVCenter; clip: true
                        echoMode: TextInput.Password
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.fontSize
                        onAccepted: win.tryUnlock() }
            Text { visible: passInput.text.length === 0
                   anchors.left: parent.left; anchors.leftMargin: 10
                   anchors.verticalCenter: parent.verticalCenter
                   text: qsTr("Passphrase"); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.fontSize } }
        GlassButton { anchors.horizontalCenter: parent.horizontalCenter; primary: true
                      label: Passwords.hasPassphrase ? qsTr("Unlock") : qsTr("Set passphrase")
                      onClicked: win.tryUnlock() }
        Text { anchors.horizontalCenter: parent.horizontalCenter
               text: Passwords.error; color: Theme.danger
               font.family: Theme.font; font.pixelSize: 12 } }
    Row { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
          visible: !Passwords.locked
        Flickable { width: 300; height: parent.height; clip: true
                    contentHeight: sideCol.height
            Column { id: sideCol; width: 300; spacing: 4
                Item { width: 1; height: 12 }
                EmptyState { width: 280; visible: Passwords.entries.length === 0
                             anchors.horizontalCenter: parent.horizontalCenter
                             glyph: "⚿"; title: qsTr("No entries yet")
                             detail: qsTr("Add one on the right. Remember: not encrypted yet.") }
                Repeater { model: Passwords.entries
                    SidebarItem { required property var modelData
                        label: modelData.title
                        selected: win.selectedId === modelData.id
                        onClicked: { win.selectedId = modelData.id; win.reveal = false } } }
                Text { visible: Passwords.deletedEntries.length > 0
                       x: 16; topPadding: 14; bottomPadding: 4
                       text: qsTr("Recently Deleted")
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: 12; font.weight: Font.DemiBold }
                Repeater { model: Passwords.deletedEntries
                    SidebarItem { required property var modelData
                        label: modelData.title
                        selected: win.deletedId === modelData.id
                        onClicked: { win.deletedId = modelData.id
                                     win.selectedId = "" } } } } }
        Rectangle { width: 1; height: parent.height; color: Theme.hairline }
        Column { width: parent.width - 301; height: parent.height; spacing: 10
            Item { width: 1; height: 8 }
            Text { x: 16; width: parent.width - 32; wrapMode: Text.Wrap
                   color: Theme.danger; font.family: Theme.font; font.pixelSize: 12
                   text: qsTr("Not encrypted yet — plain-text local file, screen lock only. Do not store real secrets.") }
            GlassTextField { id: fTitle; x: 16; width: parent.width - 32
                             placeholder: qsTr("Title (e.g. Example site)") }
            GlassTextField { id: fUser; x: 16; width: parent.width - 32
                             placeholder: qsTr("Username") }
            GlassTextField { id: fSecret; x: 16; width: parent.width - 32
                             placeholder: qsTr("Password / secret") }
            GlassTextField { id: fNotes; x: 16; width: parent.width - 32
                             placeholder: qsTr("Notes (optional)") }
            GlassTextField { id: fTotp; x: 16; width: parent.width - 32
                             placeholder: qsTr("Verification code secret (base32 or otpauth:// URL, optional)") }
            Row { x: 16; spacing: 8
                GlassButton { label: qsTr("＋ Add entry"); primary: true
                    onClicked: { Passwords.addEntry(fTitle.text, fUser.text, fSecret.text, fNotes.text, fTotp.text)
                                 if (Passwords.error.length === 0) {
                                     fTitle.text = ""; fUser.text = ""
                                     fSecret.text = ""; fNotes.text = ""
                                     fTotp.text = "" } } }
                GlassButton { label: win.reveal ? qsTr("Hide secret") : qsTr("Reveal secret")
                              enabled: win.selectedId.length > 0
                              onClicked: win.reveal = !win.reveal }
                GlassButton { label: qsTr("Set code secret")
                              enabled: win.selectedId.length > 0
                              onClicked: { if (Passwords.setEntryTotp(win.selectedId, fTotp.text)) fTotp.text = "" } }
                GlassButton { label: qsTr("Delete entry")
                              enabled: win.selectedId.length > 0
                              onClicked: deleteAlert.open() }
                GlassButton { label: qsTr("Restore deleted")
                              visible: win.deletedId.length > 0
                              onClicked: { Passwords.restoreEntry(win.deletedId)
                                           win.deletedId = "" } }
                GlassButton { label: qsTr("Delete permanently")
                              visible: win.deletedId.length > 0
                              onClicked: { Passwords.purgeDeleted(win.deletedId)
                                           win.deletedId = "" } } }
            Text { x: 16; width: parent.width - 32; wrapMode: Text.Wrap
                   color: Theme.text; font.family: Theme.monoFont; font.pixelSize: Theme.fontSize
                   text: win.detailText() }
            Text { x: 16; text: Passwords.error; color: Theme.danger
                   font.family: Theme.font; font.pixelSize: 12 } } }

}
