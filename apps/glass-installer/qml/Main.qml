pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
import GlassInstaller

// Vision Installer — custom macOS Recovery/Installer grammar.
// Welcome/language → disk (safety refusals shown, never hidden) →
// account → timezone → summary + typed ERASE → progress → done.
// Dry-run is the default; a real erase needs root + typed ERASE.
GlassWindow {
    id: win
    width: 980; height: 680; minimumWidth: 900; minimumHeight: 620
    visible: true
    title: qsTr("Install Vision")
    color: "transparent"
    appId: "org.glassos.Installer"; appName: qsTr("Install Vision")
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.reduceMotion = Prefs.reduceMotion
        if (typeof shotStep !== "undefined") win.step = shotStep
    }
    property int step: 0
    property string language: "English (US)"
    property string diskPath: ""
    property string diskLabel: ""
    property string fullName: ""
    property string username: ""
    property string password: ""
    property string password2: ""
    property string timezone: "Asia/Kolkata"
    property bool dryRun: true
    property string confirmToken: ""
    readonly property var stepNames: [qsTr("Welcome"), qsTr("Disk"),
        qsTr("Account"), qsTr("Time Zone"), qsTr("Summary"),
        qsTr("Installing"), qsTr("Done")]
    readonly property bool canContinue:
        step === 0 ? true
        : step === 1 ? diskPath.length > 0
        : step === 2 ? fullName.length > 0 && Installer.validUsername(username)
                       && password.length >= 4 && password === password2
        : step === 3 ? true
        : step === 4 ? (dryRun || confirmToken === "ERASE")
        : false
    function next() {
        if (step === 4) {
            step = 5
            Installer.startInstall(diskPath, fullName, username, password,
                                   timezone, language, dryRun, confirmToken)
        } else if (step < 4) step++
    }
    Connections {
        target: Installer
        function onStateChanged() {
            if (Installer.finished && win.step === 5) win.step = 6
        }
    }

    component Heading: Column {
        property string title: ""
        property string subtitle: ""
        spacing: 6
        Text { text: parent.title; color: Theme.text
               font.family: Theme.font; font.pixelSize: 30
               font.weight: Font.Bold }
        Text { text: parent.subtitle; color: Theme.muted
               font.family: Theme.font; font.pixelSize: 14
               wrapMode: Text.WordWrap; width: 640 }
    }
    component Field: Column {
        property string label: ""
        property alias text: field.text
        property string placeholder: ""
        property bool secret: false
        spacing: 5
        Text { text: parent.label; color: Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.subhead
               font.weight: Font.DemiBold }
        GlassTextField {
            id: field; width: 360; placeholder: parent.placeholder
            // GlassTextField has no echo mode; secret fields overlay dots
            // by masking in onTextChanged is wrong — use opacity trick:
            opacity: parent.secret ? 0 : 1
        }
        Text { visible: parent.secret; y: -30; x: 12
               text: "•".repeat(Math.min(24, field.text.length))
               color: Theme.text; font.pixelSize: 14 }
    }
    component ChoiceRow: Rectangle {
        property string label: ""
        property string detail: ""
        property bool selected: false
        property bool selectable: true
        signal clicked()
        width: 640; height: 52; radius: 14
        color: selected ? Theme.selection
             : (area.containsMouse && selectable ? Theme.hover : Theme.grouped)
        border.width: selected ? 2 : 1
        border.color: selected ? Theme.accent : Theme.hairline
        opacity: selectable ? 1 : 0.45
        Column { anchors.left: parent.left; anchors.leftMargin: 16
                 anchors.verticalCenter: parent.verticalCenter; spacing: 2
            Text { text: label; color: Theme.text; font.family: Theme.font
                   font.pixelSize: 14; font.weight: Font.DemiBold }
            Text { text: detail; color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.subhead } }
        Text { visible: selected; anchors.right: parent.right
               anchors.rightMargin: 16; anchors.verticalCenter: parent.verticalCenter
               text: "✓"; color: Theme.accent; font.pixelSize: 18
               font.weight: Font.Bold }
        MouseArea { id: area; anchors.fill: parent; hoverEnabled: true
                    enabled: parent.selectable
                    onClicked: parent.clicked() }
    }

    Row {
        anchors.fill: parent; anchors.margins: 28; spacing: 28
        // Sidebar: step list, mac installer grammar.
        Column {
            width: 200; spacing: 4
            Text { text: qsTr("Vision"); color: Theme.text
                   font.family: Theme.font; font.pixelSize: 22
                   font.weight: Font.Bold }
            Text { text: qsTr("Installer"); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: 13
                   bottomPadding: 18 }
            Repeater {
                model: win.stepNames
                Rectangle {
                    required property int index
                    required property string modelData
                    width: 200; height: 34; radius: 9
                    color: index === win.step ? Theme.sidebarSelection : "transparent"
                    Row { anchors.left: parent.left; anchors.leftMargin: 10
                          anchors.verticalCenter: parent.verticalCenter; spacing: 9
                        Rectangle { width: 20; height: 20; radius: 10
                            anchors.verticalCenter: parent.verticalCenter
                            color: index < win.step ? Theme.accent
                                 : index === win.step ? Theme.accent : Theme.off
                            Text { anchors.centerIn: parent
                                   text: index < win.step ? "✓" : (index + 1)
                                   color: "white"; font.pixelSize: 11
                                   font.weight: Font.Bold } }
                        Text { text: modelData
                               color: index === win.step ? Theme.text : Theme.muted
                               font.family: Theme.font; font.pixelSize: 13
                               font.weight: index === win.step ? Font.DemiBold : Font.Normal
                               anchors.verticalCenter: parent.verticalCenter } }
                }
            }
            Item { height: 24; width: 1 }
            Text { width: 200; wrapMode: Text.WordWrap; color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.caption
                   text: Installer.isRoot ? qsTr("Running as administrator.")
                         : qsTr("Not running as administrator — real install will ask for permission.") }
        }
        Rectangle { width: 1; height: parent.height; color: Theme.separator }
        Column {
            width: 640; spacing: 18
            // 0 Welcome / language
            Column { visible: win.step === 0; spacing: 18
                Heading { title: qsTr("Welcome to Vision")
                          subtitle: qsTr("This installer will set up Vision on this computer. Choose your language to begin.") }
                Repeater { model: Installer.languages
                    ChoiceRow { required property string modelData
                        label: modelData; detail: ""
                        selected: win.language === modelData
                        onClicked: win.language = modelData } }
            }
            // 1 Disk
            Column { visible: win.step === 1; spacing: 14
                Heading { title: qsTr("Choose a disk")
                          subtitle: qsTr("Vision will erase the selected disk completely. The live / system disk is protected and cannot be selected.") }
                Repeater { model: Installer.disks
                    ChoiceRow { required property var modelData
                        label: modelData.model + "  ·  " + modelData.sizeText
                        detail: modelData.path
                                + (modelData.transport ? "  ·  " + modelData.transport : "")
                                + (modelData.refusal ? "  ·  " + modelData.refusal : "")
                        selectable: modelData.selectable
                        selected: win.diskPath === modelData.path
                        onClicked: { win.diskPath = modelData.path
                                     win.diskLabel = modelData.model + " " + modelData.sizeText } } }
                Text { visible: Installer.disks.length === 0; color: Theme.danger
                       font.family: Theme.font; font.pixelSize: 13
                       text: qsTr("No disks found.") }
                GlassButton { label: qsTr("Refresh disks")
                              onClicked: Installer.refreshDisks() }
            }
            // 2 Account
            Column { visible: win.step === 2; spacing: 14
                Heading { title: qsTr("Create your account")
                          subtitle: qsTr("This account will be the administrator of this computer.") }
                Field { label: qsTr("Full name"); placeholder: qsTr("Your name")
                        onTextChanged: win.fullName = text }
                Field { label: qsTr("Account name"); placeholder: "pratik"
                        onTextChanged: win.username = text }
                Text { visible: win.username.length > 0
                                 && !Installer.validUsername(win.username)
                       color: Theme.danger; font.pixelSize: Theme.subhead
                       font.family: Theme.font
                       text: qsTr("Lowercase letters, numbers, - and _ only.") }
                Field { label: qsTr("Password"); secret: true
                        onTextChanged: win.password = text }
                Field { label: qsTr("Verify password"); secret: true
                        onTextChanged: win.password2 = text }
                Text { visible: win.password2.length > 0
                                 && win.password !== win.password2
                       color: Theme.danger; font.pixelSize: Theme.subhead
                       font.family: Theme.font
                       text: qsTr("Passwords do not match.") }
            }
            // 3 Timezone
            Column { visible: win.step === 3; spacing: 14
                Heading { title: qsTr("Time zone")
                          subtitle: qsTr("Used for the clock, calendar and automatic updates.") }
                Repeater { model: Installer.timezones
                    ChoiceRow { required property string modelData
                        label: modelData.replace("_", " "); detail: ""
                        selected: win.timezone === modelData
                        onClicked: win.timezone = modelData } }
            }
            // 4 Summary
            Column { visible: win.step === 4; spacing: 14
                Heading { title: qsTr("Summary")
                          subtitle: qsTr("Review before anything is written.") }
                Repeater { model: Installer.planFor(win.diskPath, win.username)
                    Row { required property string modelData; spacing: 10
                        Text { text: "•"; color: Theme.accent; font.pixelSize: 14 }
                        Text { text: modelData; color: Theme.text; width: 600
                               wrapMode: Text.WordWrap
                               font.family: Theme.font; font.pixelSize: 13 } } }
                Row { spacing: 12
                    GlassToggle { on: win.dryRun
                                  onToggled: value => win.dryRun = value }
                    Column { spacing: 2
                        Text { text: qsTr("Dry run (write nothing)")
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: 13; font.weight: Font.DemiBold }
                        Text { text: qsTr("Simulates every step and shows the exact commands.")
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.subhead } } }
                Column { visible: !win.dryRun; spacing: 8
                    Text { width: 640; wrapMode: Text.WordWrap
                           color: Theme.danger; font.family: Theme.font
                           font.pixelSize: 13; font.weight: Font.DemiBold
                           text: qsTr("⚠ Everything on %1 (%2) will be destroyed. Type ERASE to confirm.")
                                 .arg(win.diskLabel).arg(win.diskPath) }
                    Field { label: qsTr("Confirmation"); placeholder: "ERASE"
                            onTextChanged: win.confirmToken = text } }
            }
            // 5 Progress
            Column { visible: win.step === 5; spacing: 16
                Heading { title: Installer.failed ? qsTr("Install failed")
                                                  : qsTr("Installing Vision")
                          subtitle: Installer.statusText }
                Rectangle { width: 640; height: 8; radius: 4; color: Theme.off
                    Rectangle { height: parent.height; radius: 4
                                width: parent.width * Installer.progress
                                color: Installer.failed ? Theme.danger : Theme.accent
                                Behavior on width { NumberAnimation {
                                    duration: Theme.reduceMotion ? 0 : 300 } } } }
                Rectangle { width: 640; height: 300; radius: 14
                            color: Theme.grouped; border.width: 1
                            border.color: Theme.hairline; clip: true
                    Flickable { id: logFlick; anchors.fill: parent
                                anchors.margins: 14; contentHeight: logText.height
                        Text { id: logText; width: logFlick.width
                               text: Installer.logText; color: Theme.muted
                               font.family: Theme.monoFont; font.pixelSize: 11
                               wrapMode: Text.WrapAnywhere } } }
                GlassButton { visible: Installer.failed; label: qsTr("Back to summary")
                              onClicked: win.step = 4 }
            }
            // 6 Done
            Column { visible: win.step === 6; spacing: 16
                Text { text: "✓"; color: Theme.accent; font.pixelSize: 56
                       font.weight: Font.Bold }
                Heading { title: qsTr("Vision is installed")
                          subtitle: win.dryRun
                              ? qsTr("Dry run complete — nothing was written. Turn off Dry run on the Summary step for a real install.")
                              : qsTr("Remove the install media, then restart to set up your new system.") }
                GlassButton { label: qsTr("Restart"); primary: true
                              onClicked: Installer.restartNow() }
            }
        }
    }
    // Footer navigation
    Row {
        anchors.bottom: parent.bottom; anchors.right: parent.right
        anchors.margins: 28; spacing: 12
        GlassButton { label: qsTr("Back"); visible: win.step > 0 && win.step < 5
                      onClicked: win.step-- }
        GlassButton { label: win.step === 4
                             ? (win.dryRun ? qsTr("Start dry run") : qsTr("Erase and Install"))
                             : qsTr("Continue")
                      primary: true; danger: win.step === 4 && !win.dryRun
                      visible: win.step < 5
                      enabled: win.canContinue
                      onClicked: win.next() }
    }
}
