import QtQuick
import QtQuick.Window
import GlassUI
import GlassMail
GlassWindow {
    id: win
    width: 960; height: 660; visible: true; title: qsTr("Mail")
    color: Theme.dark ? "#17171c" : "#ececf0"
    Rectangle { anchors.fill: parent; z: -1; color: Theme.dark ? "#17171c" : "#ececf0" }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }

    property string mode: "drafts"
    appId: "org.glassos.mail"; appName: qsTr("Mail")
    canBack: win.mode !== "drafts"
    onBackRequested: win.mode = "drafts"
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("New Message"), action: "app:compose" },
            { label: qsTr("Drafts"), action: "app:drafts" },
            { label: qsTr("Account"), action: "app:account" },
            { sep: true },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Undo"), action: "app:undo" },
            { label: qsTr("Copy"), action: "app:copy" },
            { label: qsTr("Paste"), action: "app:paste" },
            { label: qsTr("Select All"), action: "app:select-all" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Mail"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "compose")
            win.openDraft({id: "", to: "", subject: "", body: ""})
        else if (actionId === "drafts") win.mode = "drafts"
        else if (actionId === "account") win.mode = "account"
    }
    property var menuDraft: null
    GlassContextMenu { id: draftMenu
        model: [{ label: qsTr("Open Draft"), id: "open" },
                { separator: true },
                { label: qsTr("Delete Draft"), id: "delete",
                  danger: true }]
        onTriggered: (index, id) => {
            if (!win.menuDraft) return
            if (id === "open") win.openDraft(win.menuDraft)
            else if (id === "delete") Mail.removeDraft(win.menuDraft.id)
        } }
    property string selectedId: ""
    function openDraft(d) {
        win.selectedId = d.id; dTo.text = d.to
        dSubject.text = d.subject; dBody.text = d.body; win.mode = "compose"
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
        GlassNavButtons { visible: win.canBack; showForward: false
                anchors.left: parent.left; anchors.leftMargin: 78
                anchors.verticalCenter: parent.verticalCenter
                onBack: win.mode = "drafts" }
        Text { anchors.left: parent.left
                anchors.leftMargin: win.canBack ? 132 : 104
                Behavior on anchors.leftMargin { NumberAnimation {
                    duration: Theme.springMs; easing.type: Easing.OutCubic } }
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Mail"); color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        
        Row { anchors.right: parent.right; anchors.rightMargin: 14
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassButton { label: qsTr("Drafts"); primary: win.mode === "drafts"
                          onClicked: win.mode = "drafts" }
            GlassButton { label: qsTr("＋ Compose"); primary: win.mode === "compose"
                onClicked: win.openDraft({id: "", to: "", subject: "", body: ""}) }
            GlassButton { label: qsTr("Account"); primary: win.mode === "account"
                          onClicked: win.mode = "account" } }

    }

    Column { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight + 16
             anchors.leftMargin: 20; anchors.rightMargin: 20; spacing: 10
        GlassPanel { width: parent.width; height: 54; radius: 12
            Text { anchors.fill: parent; anchors.margins: 12; wrapMode: Text.Wrap
                   color: Theme.muted; font.family: Theme.font; font.pixelSize: 12
                   text: qsTr("Mail transport is not built yet — there is no inbox and nothing can be sent or received. Drafts below are real and stored locally; account details are saved for when IMAP/SMTP lands. No password is collected.") } }
        Column { spacing: 8; visible: win.mode === "drafts"; width: parent.width
            EmptyState { visible: Mail.drafts.length === 0
                         anchors.horizontalCenter: parent.horizontalCenter
                         glyph: "✉"; title: qsTr("No drafts")
                         detail: qsTr("Compose a message and it will be kept here on this device.") }
            Repeater { model: Mail.drafts
                GlassPanel { id: draftCard; required property var modelData
                    width: 920; radius: 12; height: 56
                    MouseArea { anchors.fill: parent; z: -1
                        acceptedButtons: Qt.RightButton
                        onClicked: mouse => {
                            win.menuDraft = draftCard.modelData
                            const p = draftCard.mapToItem(null,
                                                          mouse.x, mouse.y)
                            draftMenu.openAt(p.x, p.y) } }
                    Row { anchors.fill: parent; anchors.margins: 12; spacing: 12
                        Column { width: 720; anchors.verticalCenter: parent.verticalCenter
                            Text { text: draftCard.modelData.subject || qsTr("(no subject)")
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: 14; font.bold: true
                                   width: parent.width; elide: Text.ElideRight }
                            Text { text: qsTr("To: %1  ·  %2").arg(draftCard.modelData.to || "—")
                                             .arg(draftCard.modelData.updated)
                                   color: Theme.muted; font.family: Theme.font; font.pixelSize: 12 } }
                        GlassButton { label: qsTr("Open")
                            onClicked: win.openDraft(draftCard.modelData) }
                        GlassButton { label: qsTr("Delete")
                            onClicked: Mail.removeDraft(draftCard.modelData.id) } } } } }
        Column { spacing: 10; visible: win.mode === "compose"; width: parent.width
            GlassTextField { id: dTo; width: 560; placeholder: qsTr("To") }
            GlassTextField { id: dSubject; width: 560; placeholder: qsTr("Subject") }
            Rectangle { width: parent.width; height: 320; radius: 12
                        color: Theme.off; border.color: Theme.hairline; border.width: 1
                TextEdit { id: dBody; anchors.fill: parent; anchors.margins: 12
                           color: Theme.text; font.family: Theme.font; font.pixelSize: 14
                           wrapMode: TextEdit.Wrap; clip: true } }
            Row { spacing: 8
                GlassButton { label: qsTr("Save draft"); primary: true
                    onClicked: { var id = Mail.saveDraft(win.selectedId,
                                     dTo.text, dSubject.text, dBody.text)
                                 win.selectedId = id; win.mode = "drafts" } }
                GlassButton { label: qsTr("Send"); enabled: false }
                Text { text: qsTr("Sending is disabled until a real mail transport exists.")
                       color: Theme.muted; font.family: Theme.font; font.pixelSize: 12
                       anchors.verticalCenter: parent.verticalCenter } } }
        Column { spacing: 10; visible: win.mode === "account"; width: parent.width
            GlassTextField { id: aName; width: 420; placeholder: qsTr("Your name")
                             text: Mail.accountField("name") }
            GlassTextField { id: aEmail; width: 420; placeholder: qsTr("Email address")
                             text: Mail.accountField("email") }
            GlassTextField { id: aImap; width: 420; placeholder: qsTr("IMAP host (e.g. imap.example.com)")
                             text: Mail.accountField("imap") }
            GlassTextField { id: aSmtp; width: 420; placeholder: qsTr("SMTP host (e.g. smtp.example.com)")
                             text: Mail.accountField("smtp") }
            GlassButton { label: qsTr("Save account details"); primary: true
                onClicked: Mail.saveAccount(aName.text, aEmail.text, aImap.text, aSmtp.text) }
            Text { width: parent.width; wrapMode: Text.Wrap; color: Theme.muted
                   font.family: Theme.font; font.pixelSize: 11
                   text: qsTr("Saved locally only. There is no password field on purpose — credentials will go through a keyring flow when sign-in is built.") } }
        Text { text: Mail.error; color: Theme.danger; font.family: Theme.font; font.pixelSize: 12 } }
}
