pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
import GlassInstaller

// Vision Installer — true macOS installer grammar, original glass art.
// Language → Welcome (privacy + license, agree) → Disk Utility →
// Account → Region → Summary → Installing (% + remaining) → Done.
// Dry-run default; real erase needs root + typed ERASE.
GlassWindow {
    id: win
    width: 1120; height: 780; minimumWidth: 1020; minimumHeight: 700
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
        if (typeof shotDisk !== "undefined") win.diskPath = shotDisk
    }
    property int step: 0
    property string language: "English (US)"
    property bool agreed: false
    property string diskPath: ""
    property string diskLabel: ""
    property var diskObj: null
    property string partPath: ""
    property string fullName: ""
    property string username: ""
    property string password: ""
    property string password2: ""
    property string hint: ""
    property string avatarColor: "#0a84ff"
    property string timezone: "Asia/Kolkata"
    property string keyboard: "English (US)"
    property bool dryRun: true
    property string confirmToken: ""
    property bool showLog: false
    // Disk Utility sheet
    property string diskOpKind: ""
    property double opSize: 32
    property string opName: "Vision"
    property bool opDryRun: true
    property string opToken: ""
    readonly property var stepNames: [qsTr("Language"), qsTr("Welcome"),
        qsTr("Disk Utility"), qsTr("Account"), qsTr("Region"),
        qsTr("Summary"), qsTr("Installing"), qsTr("Done")]
    readonly property var nativeNames: ({
        "English (US)": "English", "English (India)": "English (India)",
        "Hindi": "हिन्दी", "Marathi": "मराठी", "Spanish": "Español",
        "French": "Français", "German": "Deutsch", "Japanese": "日本語" })
    readonly property int strength: password.length === 0 ? 0
        : password.length < 6 ? 1
        : (/[0-9]/.test(password) && /[A-Z]/.test(password)
           && password.length >= 10) ? 3 : 2
    readonly property bool canContinue:
        step === 0 ? true
        : step === 1 ? agreed
        : step === 2 ? diskPath.length > 0
        : step === 3 ? fullName.length > 0 && Installer.validUsername(username)
                       && password.length >= 4 && password === password2
        : step === 4 ? true
        : step === 5 ? (dryRun || confirmToken === "ERASE")
        : false
    function suggestUsername() {
        if (username.length > 0) return
        username = fullName.toLowerCase().replace(/[^a-z ]/g, "")
                           .trim().split(" ")[0] || ""
    }
    function next() {
        if (step === 5) {
            step = 6
            Installer.startInstall2(diskPath, fullName, username, password,
                hint, avatarColor, timezone, language, keyboard,
                dryRun, confirmToken)
        } else if (step < 5) step++
    }
    Connections {
        target: Installer
        function onStateChanged() {
            if (Installer.finished && win.step === 6) win.step = 7
            if (Installer.finished && win.diskOpKind !== "")
                Installer.refreshDisks()
        }
        function onDisksChanged() {
            for (var i = 0; i < Installer.disks.length; i++)
                if (Installer.disks[i].path === win.diskPath)
                    win.diskObj = Installer.disks[i]
        }
    }

    // ---- backdrop: original aurora glass wallpaper ----
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0; color: Theme.dark ? "#101826" : "#dfe9f7" }
            GradientStop { position: 0.55; color: Theme.dark ? "#1b1030" : "#e8ddf5" }
            GradientStop { position: 1; color: Theme.dark ? "#07131f" : "#d7f0ec" }
        }
        Rectangle { x: -140; y: -180; width: 560; height: 560; radius: 280
                    color: "#0a84ff"; opacity: Theme.dark ? 0.28 : 0.22 }
        Rectangle { x: parent.width - 420; y: -120; width: 520; height: 520
                    radius: 260; color: "#bf5af2"
                    opacity: Theme.dark ? 0.24 : 0.18 }
        Rectangle { x: parent.width - 560; y: parent.height - 340
                    width: 620; height: 620; radius: 310; color: "#30d5c8"
                    opacity: Theme.dark ? 0.18 : 0.16 }
    }

    component Orb: Rectangle {
        property real size: 92
        width: size; height: size; radius: size / 2
        gradient: Gradient {
            GradientStop { position: 0; color: "#64d2ff" }
            GradientStop { position: 0.55; color: "#0a84ff" }
            GradientStop { position: 1; color: "#bf5af2" }
        }
        border.width: 1; border.color: Qt.rgba(1, 1, 1, 0.55)
        Text { anchors.centerIn: parent; text: "V"; color: "white"
               font.family: Theme.font; font.pixelSize: parent.size * 0.46
               font.weight: Font.Bold }
        Rectangle { x: parent.width * 0.16; y: parent.height * 0.08
                    width: parent.width * 0.5; height: parent.height * 0.3
                    radius: height / 2; color: "white"; opacity: 0.28 }
    }
    component Heading: Column {
        property string title: ""
        property string subtitle: ""
        spacing: 7
        Text { text: parent.title; color: Theme.text
               font.family: Theme.font; font.pixelSize: 32
               font.weight: Font.Bold }
        Text { text: parent.subtitle; color: Theme.muted; width: 680
               wrapMode: Text.WordWrap
               font.family: Theme.font; font.pixelSize: 14; lineHeight: 1.25 }
    }
    component Field: Column {
        property string label: ""
        property alias text: input.text
        property string placeholder: ""
        property bool secret: false
        property real fieldWidth: 380
        spacing: 5
        Text { text: parent.label; color: Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.subhead
               font.weight: Font.DemiBold }
        Rectangle {
            width: parent.fieldWidth; height: 38; radius: 11
            color: Theme.capsule
            border.width: input.activeFocus ? 2 : 1
            border.color: input.activeFocus ? Theme.accent : Theme.hairline
            TextInput { id: input; anchors.fill: parent
                        anchors.leftMargin: 12; anchors.rightMargin: 12
                        verticalAlignment: TextInput.AlignVCenter; clip: true
                        echoMode: parent.parent.secret
                                  ? TextInput.Password : TextInput.Normal
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: 14 }
            Text { visible: input.text.length === 0
                   anchors.left: parent.left; anchors.leftMargin: 12
                   anchors.verticalCenter: parent.verticalCenter
                   text: parent.parent.placeholder; color: Theme.muted
                   font.family: Theme.font; font.pixelSize: 14 }
        }
    }
    component ChoiceRow: Rectangle {
        property string label: ""
        property string detail: ""
        property bool selected: false
        property bool selectable: true
        signal clicked()
        width: 680; height: 50; radius: 14
        color: selected ? Theme.selection
             : (area.containsMouse && selectable ? Theme.hover : Theme.grouped)
        border.width: selected ? 2 : 1
        border.color: selected ? Theme.accent : Theme.hairline
        opacity: selectable ? 1 : 0.45
        Behavior on color { ColorAnimation { duration: 140 } }
        Column { anchors.left: parent.left; anchors.leftMargin: 16
                 anchors.verticalCenter: parent.verticalCenter; spacing: 2
            Text { text: label; color: Theme.text; font.family: Theme.font
                   font.pixelSize: 14; font.weight: Font.DemiBold }
            Text { text: detail; visible: detail.length > 0
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.subhead } }
        Text { visible: selected; anchors.right: parent.right
               anchors.rightMargin: 16
               anchors.verticalCenter: parent.verticalCenter
               text: "✓"; color: Theme.accent; font.pixelSize: 18
               font.weight: Font.Bold }
        MouseArea { id: area; anchors.fill: parent; hoverEnabled: true
                    enabled: parent.selectable
                    onClicked: parent.clicked() }
    }
    component Check: Row {
        property string label: ""
        property bool checked: false
        signal toggled(bool value)
        spacing: 10
        Rectangle { width: 22; height: 22; radius: 6
                    anchors.verticalCenter: parent.verticalCenter
                    color: parent.checked ? Theme.accent : Theme.capsule
                    border.width: 1; border.color: Theme.hairline
            Text { anchors.centerIn: parent; text: "✓"; color: "white"
                   visible: parent.parent.checked
                   font.pixelSize: 13; font.weight: Font.Bold } }
        Text { text: parent.label; color: Theme.text
               anchors.verticalCenter: parent.verticalCenter
               font.family: Theme.font; font.pixelSize: 13 }
        MouseArea { anchors.fill: parent
                    onClicked: parent.toggled(!parent.checked) }
    }

    // ---- centred glass card ----
    Rectangle {
        id: card
        anchors.centerIn: parent
        width: Math.min(parent.width - 72, 1060)
        height: Math.min(parent.height - 72, 720)
        radius: 26; color: Theme.glassStrong
        border.width: 1; border.color: Theme.specular
        Rectangle { anchors.fill: parent; anchors.margins: 1; radius: 25
                    color: "transparent"; border.width: 1
                    border.color: Theme.hairline }

        Row {
            anchors.fill: parent; anchors.margins: 34; spacing: 30
            // Sidebar
            Column {
                width: 196; spacing: 4
                Orb { size: 54 }
                Item { width: 1; height: 8 }
                Text { text: qsTr("Vision"); color: Theme.text
                       font.family: Theme.font; font.pixelSize: 23
                       font.weight: Font.Bold }
                Text { text: qsTr("Installer"); color: Theme.muted
                       font.family: Theme.font; font.pixelSize: 13
                       bottomPadding: 20 }
                Repeater {
                    model: win.stepNames
                    Rectangle {
                        required property int index
                        required property string modelData
                        width: 196; height: 34; radius: 9
                        color: index === win.step
                               ? Theme.sidebarSelection : "transparent"
                        Row { anchors.left: parent.left; anchors.leftMargin: 10
                              anchors.verticalCenter: parent.verticalCenter
                              spacing: 9
                            Rectangle { width: 20; height: 20; radius: 10
                                anchors.verticalCenter: parent.verticalCenter
                                color: index <= win.step ? Theme.accent
                                                          : Theme.off
                                Text { anchors.centerIn: parent
                                       text: index < win.step ? "✓" : (index + 1)
                                       color: "white"; font.pixelSize: 11
                                       font.weight: Font.Bold } }
                            Text { text: modelData
                                   color: index === win.step ? Theme.text
                                                              : Theme.muted
                                   font.family: Theme.font; font.pixelSize: 13
                                   font.weight: index === win.step
                                                ? Font.DemiBold : Font.Normal
                                   anchors.verticalCenter: parent.verticalCenter } }
                    }
                }
                Item { width: 1; height: 22 }
                Text { width: 196; wrapMode: Text.WordWrap; color: Theme.muted
                       font.family: Theme.font; font.pixelSize: Theme.caption
                       lineHeight: 1.3
                       text: Installer.isRoot
                             ? qsTr("Running as administrator.")
                             : qsTr("Dry run needs no permission. A real install asks for administrator permission.") }
            }
            Rectangle { width: 1; height: parent.height
                        color: Theme.separator }

            Flickable {
                width: 700; height: parent.height - 64
                contentHeight: content.height; clip: true
                Column {
                    id: content; width: 700; spacing: 18

                    // 0 Language first
                    Column { visible: win.step === 0; spacing: 18
                        Heading { title: qsTr("Language")
                            subtitle: qsTr("Choose the language for installation and for Vision. You can change this later in Settings.") }
                        Repeater { model: Installer.languages
                            ChoiceRow { required property string modelData
                                label: win.nativeNames[modelData] || modelData
                                detail: modelData
                                selected: win.language === modelData
                                onClicked: win.language = modelData } }
                    }

                    // 1 Welcome: privacy + license
                    Column { visible: win.step === 1; spacing: 16
                        Row { spacing: 20
                            Orb { size: 84 }
                            Column { anchors.verticalCenter: parent.verticalCenter
                                     spacing: 4
                                Text { text: qsTr("Welcome to Vision")
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: 32; font.weight: Font.Bold }
                                Text { text: qsTr("Vision OS by Open Horizon Lab")
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: 14 } } }
                        Rectangle { width: 680; height: 118; radius: 16
                            color: Theme.grouped; border.width: 1
                            border.color: Theme.hairline
                            Column { anchors.fill: parent; anchors.margins: 16
                                     spacing: 6
                                Text { text: qsTr("🔒  Your privacy")
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: 15; font.weight: Font.DemiBold }
                                Text { width: 648; wrapMode: Text.WordWrap
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: 13; lineHeight: 1.3
                                       text: qsTr("Vision is designed to keep your data on this computer. The installer collects nothing, sends nothing, and creates no account online. Updates come from the Vision package repository only when you install them.") } } }
                        Text { text: qsTr("Software License Agreement")
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: 15; font.weight: Font.DemiBold }
                        Rectangle { width: 680; height: 190; radius: 16
                            color: Theme.capsule; border.width: 1
                            border.color: Theme.hairline; clip: true
                            Flickable { anchors.fill: parent; anchors.margins: 16
                                        contentHeight: licenseText.height
                                Text { id: licenseText; width: 648
                                       wrapMode: Text.WordWrap
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: 12; lineHeight: 1.35
                                       text: qsTr("Vision OS is free and open-source software from Open Horizon Lab, provided under the GNU General Public License v3 or later, together with other open-source components under their own licences (full texts are included in the installed system).\n\nBy installing, you agree to those licences. The software is provided “as is”, without warranty of any kind. Installing will erase the disk you select — make a backup of anything you need first. Open Horizon Lab is not responsible for data loss.\n\nVision, the Vision logo and Open Horizon Lab are trademarks of their owner. This software is not affiliated with Apple Inc.") } } }
                        Check { label: qsTr("I have read and agree to the Software License Agreement")
                                checked: win.agreed
                                onToggled: value => win.agreed = value }
                    }

                    // 2 Disk Utility
                    Column { visible: win.step === 2; spacing: 14
                        Heading { title: qsTr("Disk Utility")
                            subtitle: qsTr("Select the disk for Vision. Erase, add, delete, resize or merge partitions here first if you need to. The live / system disk is protected.") }
                        Row { spacing: 8
                            GlassButton { label: qsTr("Erase Disk")
                                enabled: win.diskPath.length > 0
                                onClicked: win.diskOpKind = "erase" }
                            GlassButton { label: qsTr("Add Partition")
                                enabled: win.diskPath.length > 0
                                onClicked: win.diskOpKind = "add" }
                            GlassButton { label: qsTr("Delete")
                                enabled: win.partPath.length > 0
                                onClicked: win.diskOpKind = "delete" }
                            GlassButton { label: qsTr("Resize")
                                enabled: win.partPath.length > 0
                                onClicked: win.diskOpKind = "resize" }
                            GlassButton { label: qsTr("Merge")
                                enabled: win.partPath.length > 0
                                onClicked: win.diskOpKind = "merge" }
                            GlassButton { label: qsTr("Refresh")
                                onClicked: Installer.refreshDisks() }
                        }
                        Repeater { model: Installer.disks
                            Column { required property var modelData; spacing: 6
                                ChoiceRow {
                                    label: "💽  " + modelData.model + "  ·  "
                                           + modelData.sizeText
                                    detail: modelData.path
                                        + (modelData.transport
                                           ? "  ·  " + modelData.transport : "")
                                        + (modelData.refusal
                                           ? "  ·  🔒 " + modelData.refusal : "")
                                    selectable: modelData.selectable
                                    selected: win.diskPath === modelData.path
                                    onClicked: {
                                        win.diskPath = modelData.path
                                        win.diskLabel = modelData.model + " "
                                                        + modelData.sizeText
                                        win.diskObj = modelData
                                        win.partPath = "" } }
                                // partition bar
                                Row { visible: modelData.partitions.length > 0
                                      x: 16; spacing: 3
                                    Repeater { model: modelData.partitions
                                        Rectangle {
                                            required property var modelData
                                            required property int index
                                            readonly property var palette:
                                                ["#0a84ff", "#30d5c8", "#bf5af2",
                                                 "#ff9f0a", "#64d2ff", "#30d158"]
                                            width: Math.max(52, Math.min(320,
                                                40 + Math.log2(Math.max(1,
                                                    modelData.sizeBytes
                                                    / 1073741824)) * 26))
                                            height: 34; radius: 8
                                            color: palette[index % palette.length]
                                            opacity: win.partPath === modelData.path
                                                     ? 1 : 0.75
                                            border.width: win.partPath === modelData.path ? 2 : 0
                                            border.color: "white"
                                            Text { anchors.centerIn: parent
                                                   width: parent.width - 8
                                                   elide: Text.ElideRight
                                                   horizontalAlignment: Text.AlignHCenter
                                                   text: modelData.name + " "
                                                         + modelData.sizeText
                                                   color: "white"
                                                   font.family: Theme.font
                                                   font.pixelSize: 10
                                                   font.weight: Font.DemiBold }
                                            MouseArea { anchors.fill: parent
                                                onClicked: win.partPath = modelData.path } } } }
                                Repeater { model: modelData.partitions
                                    Text { required property var modelData
                                           x: 16; color: Theme.muted
                                           font.family: Theme.font
                                           font.pixelSize: Theme.subhead
                                           text: "      " + modelData.path + "  ·  "
                                                 + (modelData.fstype || qsTr("unformatted"))
                                                 + "  ·  " + modelData.sizeText } }
                            } }
                        Text { visible: Installer.disks.length === 0
                               color: Theme.danger; font.family: Theme.font
                               font.pixelSize: 13; text: qsTr("No disks found.") }
                        Text { visible: Installer.logText.length > 0
                               width: 680; wrapMode: Text.WordWrap
                               color: Theme.muted; font.family: Theme.monoFont
                               font.pixelSize: 11; text: Installer.logText }
                    }

                    // 3 Account
                    Column { visible: win.step === 3; spacing: 14
                        Heading { title: qsTr("Create your account")
                            subtitle: qsTr("This account is the administrator of this computer. Your password also unlocks Vision after sleep.") }
                        Row { spacing: 16
                            Rectangle { width: 84; height: 84; radius: 42
                                color: win.avatarColor
                                border.width: 1; border.color: Theme.specular
                                Text { anchors.centerIn: parent; color: "white"
                                       font.family: Theme.font; font.pixelSize: 34
                                       font.weight: Font.Bold
                                       text: win.fullName.length > 0
                                             ? win.fullName.charAt(0).toUpperCase()
                                             : "?" } }
                            Column { anchors.verticalCenter: parent.verticalCenter
                                     spacing: 8
                                Text { text: qsTr("Account picture")
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.subhead
                                       font.weight: Font.DemiBold }
                                Row { spacing: 8
                                    Repeater { model: ["#0a84ff", "#bf5af2",
                                                       "#ff375f", "#ff9f0a",
                                                       "#30d158", "#64d2ff"]
                                        Rectangle { required property string modelData
                                            width: 30; height: 30; radius: 15
                                            color: modelData
                                            border.width: win.avatarColor === modelData ? 3 : 1
                                            border.color: "white"
                                            MouseArea { anchors.fill: parent
                                                onClicked: win.avatarColor = modelData } } } } } }
                        Field { label: qsTr("Full name")
                                placeholder: qsTr("Your name")
                                text: win.fullName
                                onTextChanged: { win.fullName = text
                                                 win.suggestUsername() } }
                        Field { label: qsTr("Account name")
                                placeholder: "pratik"; text: win.username
                                onTextChanged: win.username = text }
                        Text { visible: win.username.length > 0
                                        && !Installer.validUsername(win.username)
                               color: Theme.danger; font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               text: qsTr("Lowercase letters, numbers, - and _ only. This becomes your home folder name.") }
                        Row { spacing: 16
                            Field { label: qsTr("Password"); secret: true
                                    fieldWidth: 300
                                    onTextChanged: win.password = text }
                            Field { label: qsTr("Verify password"); secret: true
                                    fieldWidth: 300
                                    onTextChanged: win.password2 = text } }
                        Row { spacing: 5
                            Repeater { model: 3
                                Rectangle { required property int index
                                    width: 96; height: 5; radius: 3
                                    color: index < win.strength
                                           ? (win.strength === 1 ? Theme.danger
                                              : win.strength === 2 ? "#ff9f0a"
                                              : "#30d158")
                                           : Theme.off } }
                            Text { color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.subhead
                                   text: win.strength === 0 ? ""
                                         : win.strength === 1 ? qsTr("Weak")
                                         : win.strength === 2 ? qsTr("Good")
                                         : qsTr("Strong") } }
                        Text { visible: win.password2.length > 0
                                        && win.password !== win.password2
                               color: Theme.danger; font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               text: qsTr("Passwords do not match.") }
                        Field { label: qsTr("Password hint (optional)")
                                placeholder: qsTr("Shown after three failed attempts")
                                fieldWidth: 616
                                onTextChanged: win.hint = text }
                    }

                    // 4 Region
                    Column { visible: win.step === 4; spacing: 14
                        Heading { title: qsTr("Region & keyboard")
                            subtitle: qsTr("Time zone drives the clock and calendar. Language and keyboard can be changed any time in Settings.") }
                        Text { text: qsTr("Time zone"); color: Theme.text
                               font.family: Theme.font; font.pixelSize: 15
                               font.weight: Font.DemiBold }
                        Repeater { model: Installer.timezones
                            ChoiceRow { required property string modelData
                                label: modelData.replace("_", " ")
                                selected: win.timezone === modelData
                                onClicked: win.timezone = modelData } }
                        Text { text: qsTr("Keyboard"); color: Theme.text
                               font.family: Theme.font; font.pixelSize: 15
                               font.weight: Font.DemiBold }
                        Repeater { model: Installer.keyboards
                            ChoiceRow { required property string modelData
                                label: modelData
                                selected: win.keyboard === modelData
                                onClicked: win.keyboard = modelData } }
                        Text { text: qsTr("Language: %1").arg(win.language)
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: 13 }
                    }

                    // 5 Summary
                    Column { visible: win.step === 5; spacing: 14
                        Heading { title: qsTr("Summary")
                            subtitle: qsTr("Review everything before anything is written.") }
                        Rectangle { width: 680; radius: 16; color: Theme.grouped
                            border.width: 1; border.color: Theme.hairline
                            height: summaryCol.height + 32
                            Column { id: summaryCol; x: 16; y: 16; spacing: 7
                                Repeater { model: [
                                    qsTr("Disk: %1 (%2) — erased completely")
                                        .arg(win.diskLabel).arg(win.diskPath),
                                    qsTr("Account: %1 (%2), administrator")
                                        .arg(win.fullName).arg(win.username),
                                    qsTr("Language: %1 · Keyboard: %2")
                                        .arg(win.language).arg(win.keyboard),
                                    qsTr("Time zone: %1").arg(win.timezone) ]
                                    Text { required property string modelData
                                           text: "•  " + modelData
                                           color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: 13 } } } }
                        Repeater { model: Installer.planFor(win.diskPath,
                                                            win.username)
                            Row { required property string modelData; spacing: 10
                                Text { text: "•"; color: Theme.accent
                                       font.pixelSize: 14 }
                                Text { text: modelData; color: Theme.muted
                                       width: 650; wrapMode: Text.WordWrap
                                       font.family: Theme.font
                                       font.pixelSize: 13 } } }
                        Row { spacing: 12
                            GlassToggle { on: win.dryRun
                                          onToggled: value => win.dryRun = value }
                            Column { spacing: 2
                                Text { text: qsTr("Dry run (write nothing)")
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: 13
                                       font.weight: Font.DemiBold }
                                Text { text: qsTr("Simulates every step and shows the exact commands.")
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.subhead } } }
                        Column { visible: !win.dryRun; spacing: 8
                            Text { width: 680; wrapMode: Text.WordWrap
                                   color: Theme.danger; font.family: Theme.font
                                   font.pixelSize: 13; font.weight: Font.DemiBold
                                   text: qsTr("⚠ Everything on %1 (%2) will be destroyed. Type ERASE to confirm.")
                                         .arg(win.diskLabel).arg(win.diskPath) }
                            Field { label: qsTr("Confirmation")
                                    placeholder: "ERASE"
                                    onTextChanged: win.confirmToken = text } }
                    }

                    // 6 Installing
                    Column { visible: win.step === 6; spacing: 16
                        Orb { size: 76; anchors.horizontalCenter: parent.horizontalCenter }
                        Text { anchors.horizontalCenter: parent.horizontalCenter
                               text: Installer.failed ? qsTr("Install failed")
                                                      : qsTr("Installing Vision")
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: 30; font.weight: Font.Bold }
                        Text { anchors.horizontalCenter: parent.horizontalCenter
                               text: Installer.percent + "%"
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: 54; font.weight: Font.Bold }
                        Rectangle { width: 680; height: 10; radius: 5
                                    color: Theme.off
                            Rectangle { height: parent.height; radius: 5
                                        width: parent.width * Installer.progress
                                        color: Installer.failed ? Theme.danger
                                                                : Theme.accent
                                        Behavior on width { NumberAnimation {
                                            duration: Theme.reduceMotion ? 0 : 350
                                            easing.type: Easing.OutCubic } } } }
                        Text { anchors.horizontalCenter: parent.horizontalCenter
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: 13
                               text: Installer.statusText
                                     + (Installer.remainingText
                                        ? "  ·  " + Installer.remainingText : "")
                                     + "  ·  " + qsTr("Step %1 of %2")
                                         .arg(Math.min(Installer.stepIndex + 1,
                                                       Installer.totalSteps))
                                         .arg(Installer.totalSteps) }
                        Column { spacing: 5
                            Repeater { model: Installer.stepLabels
                                Row { required property string modelData
                                      required property int index; spacing: 9
                                    Text { width: 18; horizontalAlignment: Text.AlignHCenter
                                           color: index < Installer.stepIndex
                                                  ? Theme.accent : Theme.muted
                                           font.pixelSize: 12
                                           text: index < Installer.stepIndex ? "✓"
                                                 : index === Installer.stepIndex
                                                   && Installer.running ? "◐" : "○" }
                                    Text { text: modelData; font.family: Theme.font
                                           font.pixelSize: 12
                                           color: index === Installer.stepIndex
                                                  ? Theme.text : Theme.muted
                                           font.weight: index === Installer.stepIndex
                                                        ? Font.DemiBold
                                                        : Font.Normal } } } }
                        GlassButton { label: win.showLog ? qsTr("Hide log")
                                                         : qsTr("Show log")
                                      onClicked: win.showLog = !win.showLog }
                        Rectangle { visible: win.showLog; width: 680; height: 220
                            radius: 14; color: Theme.grouped; border.width: 1
                            border.color: Theme.hairline; clip: true
                            Flickable { anchors.fill: parent; anchors.margins: 14
                                        contentHeight: logText.height
                                Text { id: logText; width: 652
                                       text: Installer.logText
                                       color: Theme.muted
                                       font.family: Theme.monoFont
                                       font.pixelSize: 11
                                       wrapMode: Text.WrapAnywhere } } }
                        GlassButton { visible: Installer.failed
                                      label: qsTr("Back to summary")
                                      onClicked: win.step = 5 }
                    }

                    // 7 Done
                    Column { visible: win.step === 7; spacing: 16
                        Orb { size: 92 }
                        Heading { title: qsTr("Vision is installed")
                            subtitle: win.dryRun
                                ? qsTr("Dry run complete — nothing was written. Turn off Dry run on the Summary step for a real install.")
                                : qsTr("Remove the install media, then restart. Your account, language and time zone are ready.") }
                        GlassButton { label: qsTr("Restart"); primary: true
                                      onClicked: Installer.restartNow() }
                    }
                }
            }
        }

        // Footer
        Row {
            anchors.bottom: parent.bottom; anchors.right: parent.right
            anchors.margins: 30; spacing: 12
            GlassButton { label: qsTr("Back")
                          visible: win.step > 0 && win.step < 6
                          onClicked: win.step-- }
            GlassButton { primary: true
                          danger: win.step === 5 && !win.dryRun
                          visible: win.step < 6
                          enabled: win.canContinue
                          label: win.step === 1 ? qsTr("Agree and Continue")
                                 : win.step === 5
                                   ? (win.dryRun ? qsTr("Start dry run")
                                                 : qsTr("Erase and Install"))
                                   : qsTr("Continue")
                          onClicked: win.next() }
        }
    }

    // ---- Disk Utility operation sheet ----
    Rectangle {
        anchors.fill: parent; visible: win.diskOpKind !== ""
        color: Qt.rgba(0, 0, 0, 0.45)
        MouseArea { anchors.fill: parent; onClicked: win.diskOpKind = "" }
        Rectangle {
            anchors.centerIn: parent; width: 520; radius: 22
            height: sheetCol.height + 48
            color: Theme.glassStrong; border.width: 1
            border.color: Theme.specular
            MouseArea { anchors.fill: parent }
            Column { id: sheetCol; x: 28; y: 24; width: 464; spacing: 14
                Text { color: Theme.text; font.family: Theme.font
                       font.pixelSize: 22; font.weight: Font.Bold
                       text: win.diskOpKind === "erase" ? qsTr("Erase Disk")
                             : win.diskOpKind === "add" ? qsTr("Add Partition")
                             : win.diskOpKind === "delete" ? qsTr("Delete Partition")
                             : win.diskOpKind === "resize" ? qsTr("Resize Partition")
                             : qsTr("Merge Partition") }
                Text { width: 464; wrapMode: Text.WordWrap; color: Theme.muted
                       font.family: Theme.font; font.pixelSize: 13
                       lineHeight: 1.3
                       text: win.diskOpKind === "erase"
                             ? qsTr("All data on %1 will be destroyed and a fresh GPT created.").arg(win.diskPath)
                             : win.diskOpKind === "add"
                             ? qsTr("Creates a new partition in free space on %1.").arg(win.diskPath)
                             : win.diskOpKind === "delete"
                             ? qsTr("Deletes %1. Its data will be lost.").arg(win.partPath)
                             : win.diskOpKind === "resize"
                             ? qsTr("Resizes %1 and its filesystem. Shrinking below used space can destroy data.").arg(win.partPath)
                             : qsTr("Deletes %1 and grows the previous partition into its space. Data on %1 will be lost.").arg(win.partPath) }
                Column { visible: win.diskOpKind === "add"
                                  || win.diskOpKind === "resize"; spacing: 6
                    Text { color: Theme.text; font.family: Theme.font
                           font.pixelSize: 13
                           text: qsTr("Size: %1 GiB").arg(Math.round(win.opSize)) }
                    GlassSlider { width: 464; from: 1; to: 1024
                                  value: win.opSize
                                  onMoved: value => win.opSize = value } }
                Field { visible: win.diskOpKind === "add"
                        label: qsTr("Name"); text: win.opName
                        fieldWidth: 464
                        onTextChanged: win.opName = text }
                Row { spacing: 12
                    GlassToggle { on: win.opDryRun
                                  onToggled: value => win.opDryRun = value }
                    Text { text: qsTr("Dry run (write nothing)")
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: 13
                           anchors.verticalCenter: parent.verticalCenter } }
                Field { visible: !win.opDryRun
                        label: qsTr("Type ERASE to confirm")
                        placeholder: "ERASE"; fieldWidth: 464
                        onTextChanged: win.opToken = text }
                Row { spacing: 12
                    GlassButton { label: qsTr("Cancel")
                                  onClicked: win.diskOpKind = "" }
                    GlassButton { label: win.opDryRun ? qsTr("Simulate")
                                                      : qsTr("Apply")
                        primary: true; danger: !win.opDryRun
                        enabled: win.opDryRun || win.opToken === "ERASE"
                        onClicked: {
                            Installer.diskOp(win.diskOpKind, win.diskPath,
                                win.partPath, win.opSize, win.opName,
                                win.opDryRun, win.opToken)
                            win.diskOpKind = "" } } }
            }
        }
    }
}
