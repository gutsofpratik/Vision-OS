pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
import GlassInstaller

// Vision Installer — macOS Setup Assistant grammar, original glass art.
// NO logo anywhere (Pratik, Dec 18): type and material carry it.
// Language (180+ locales, searchable, native names) → Welcome
// (privacy + license) → Disk Utility → Account → Region → Summary →
// Installing (% + remaining) → Done. Dry-run default; real erase
// needs root + typed ERASE. Glyph coverage: noto-fonts + noto-fonts-cjk
// package deps; Qt/fontconfig falls back per-glyph from Inter.
GlassWindow {
    id: win
    width: 1280; height: 840; minimumWidth: 1080; minimumHeight: 720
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
    property string language: "en_US"
    property string languageLabel: "English (United States)"
    property string langQuery: ""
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
    property string tzQuery: ""
    property string keyboard: "English (US)"
    property bool dryRun: true
    property string confirmToken: ""
    property bool showLog: false
    property string diskOpKind: ""
    property double opSize: 32
    property string opName: "Vision"
    property bool opDryRun: true
    property string opToken: ""
    readonly property var stepNames: [qsTr("Language"), qsTr("Welcome"),
        qsTr("Disk Utility"), qsTr("Account"), qsTr("Region"),
        qsTr("Summary"), qsTr("Installing"), qsTr("Done")]
    readonly property var titles: [
        qsTr("Select your language"), qsTr("Welcome"),
        qsTr("Select a disk"), qsTr("Create your account"),
        qsTr("Region & keyboard"), qsTr("Summary"),
        qsTr("Installing Vision"), qsTr("Vision is installed")]
    readonly property var subtitles: [
        qsTr("This is the language Vision will use. You can change it later in Settings."),
        qsTr("A few things to know before we begin."),
        qsTr("Vision will be installed on the disk you select. Use Disk Utility to erase or repartition first if you need to."),
        qsTr("This account is the administrator of this computer."),
        qsTr("Your time zone sets the clock and calendar."),
        qsTr("Review everything before anything is written."),
        qsTr("Your computer will restart when installation finishes."),
        qsTr("Remove the install media, then restart.")]
    readonly property var filteredLocales: {
        var q = langQuery.trim().toLowerCase(), out = []
        for (var i = 0; i < Installer.locales.length; i++) {
            var l = Installer.locales[i]
            if (!q || l.native.toLowerCase().indexOf(q) >= 0
                    || l.english.toLowerCase().indexOf(q) >= 0
                    || l.country.toLowerCase().indexOf(q) >= 0
                    || l.code.toLowerCase().indexOf(q) >= 0)
                out.push(l)
        }
        return out
    }
    readonly property var filteredZones: {
        var q = tzQuery.trim().toLowerCase(), out = []
        for (var i = 0; i < Installer.timezones.length; i++)
            if (!q || Installer.timezones[i].toLowerCase().indexOf(q) >= 0)
                out.push(Installer.timezones[i])
        return out
    }
    readonly property int strength: password.length === 0 ? 0
        : password.length < 6 ? 1
        : (/[0-9]/.test(password) && /[A-Z]/.test(password)
           && password.length >= 10) ? 3 : 2
    readonly property bool canContinue:
        step === 0 ? language.length > 0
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
    onStepChanged: if (!Theme.reduceMotion) enterAnim.restart()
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

    // ---- full-screen wallpaper: layered colour wash, no logo ----
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0; color: Theme.dark ? "#0b1226" : "#e9eefb" }
            GradientStop { position: 0.5; color: Theme.dark ? "#1a1033" : "#efe6fa" }
            GradientStop { position: 1; color: Theme.dark ? "#06202a" : "#dcf3ee" }
        }
        Rectangle { x: -260; y: -320; width: 820; height: 820; radius: 410
                    color: "#2563eb"; opacity: Theme.dark ? 0.34 : 0.26 }
        Rectangle { x: parent.width - 520; y: -260; width: 760; height: 760
                    radius: 380; color: "#9333ea"
                    opacity: Theme.dark ? 0.30 : 0.22 }
        Rectangle { x: parent.width - 700; y: parent.height - 420
                    width: 860; height: 860; radius: 430; color: "#0d9488"
                    opacity: Theme.dark ? 0.26 : 0.20 }
        Rectangle { x: 120; y: parent.height - 300; width: 560; height: 560
                    radius: 280; color: "#db2777"
                    opacity: Theme.dark ? 0.16 : 0.12 }
        Rectangle { anchors.fill: parent
                    color: Theme.dark ? Qt.rgba(0.04, 0.05, 0.10, 0.42)
                                      : Qt.rgba(1, 1, 1, 0.38) }
    }

    component PillButton: Rectangle {
        property string label: ""
        property bool primary: false
        property bool danger: false
        property bool enabled: true
        signal clicked()
        implicitWidth: pillText.implicitWidth + 44; implicitHeight: 40
        radius: 20
        scale: pillArea.pressed && enabled && !Theme.reduceMotion ? 0.97 : 1
        Behavior on scale { NumberAnimation { duration: 90
                                              easing.type: Easing.OutCubic } }
        Behavior on color { ColorAnimation { duration: 140 } }
        color: !enabled ? Theme.disabledFill
             : danger ? Theme.danger
             : primary ? (pillArea.containsMouse ? Qt.lighter(Theme.accent, 1.12)
                                                 : Theme.accent)
             : (pillArea.containsMouse ? Theme.capsuleHover : Theme.capsule)
        border.width: 1
        border.color: primary || danger ? "transparent" : Theme.hairline
        Text { id: pillText; anchors.centerIn: parent; text: parent.label
               color: !parent.enabled ? Theme.disabledText
                    : (parent.primary || parent.danger) ? "white" : Theme.text
               font.family: Theme.font; font.pixelSize: 14
               font.weight: Font.DemiBold }
        MouseArea { id: pillArea; anchors.fill: parent; hoverEnabled: true
                    enabled: parent.enabled
                    onClicked: parent.clicked() }
    }
    component SearchField: Rectangle {
        property alias text: searchInput.text
        property string placeholder: ""
        height: 42; radius: 21; color: Theme.capsule
        border.width: searchInput.activeFocus ? 2 : 1
        border.color: searchInput.activeFocus ? Theme.accent : Theme.hairline
        Rectangle { x: 17; anchors.verticalCenter: parent.verticalCenter
                    anchors.verticalCenterOffset: -2
                    width: 13; height: 13; radius: 7; color: "transparent"
                    border.width: 2; border.color: Theme.muted }
        Rectangle { x: 28; y: parent.height / 2 + 4
                    width: 8; height: 2; radius: 1; color: Theme.muted
                    rotation: 45; transformOrigin: Item.Left }
        TextInput { id: searchInput; anchors.fill: parent
                    anchors.leftMargin: 42; anchors.rightMargin: 16
                    verticalAlignment: TextInput.AlignVCenter; clip: true
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: 15 }
        Text { visible: searchInput.text.length === 0
               anchors.left: parent.left; anchors.leftMargin: 42
               anchors.verticalCenter: parent.verticalCenter
               text: parent.placeholder; color: Theme.muted
               font.family: Theme.font; font.pixelSize: 15 }
    }
    component GroupCard: Rectangle {
        radius: 18; color: Theme.grouped
        border.width: 1; border.color: Theme.hairline
    }
    component FieldRow: Item {
        property string label: ""
        property alias text: rowInput.text
        property string placeholder: ""
        property bool secret: false
        signal edited()
        height: 52
        Text { x: 18; width: 190; anchors.verticalCenter: parent.verticalCenter
               text: parent.label; color: Theme.text
               font.family: Theme.font; font.pixelSize: 14 }
        TextInput { id: rowInput; x: 218; width: parent.width - 236
                    anchors.verticalCenter: parent.verticalCenter; clip: true
                    echoMode: parent.secret ? TextInput.Password
                                            : TextInput.Normal
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: 14
                    onTextChanged: parent.edited() }
        Text { visible: rowInput.text.length === 0
               x: 218; anchors.verticalCenter: parent.verticalCenter
               text: parent.placeholder; color: Theme.muted
               font.family: Theme.font; font.pixelSize: 14 }
    }
    component Check: Row {
        property string label: ""
        property bool checked: false
        signal toggled(bool value)
        spacing: 11
        Rectangle { width: 23; height: 23; radius: 7
                    anchors.verticalCenter: parent.verticalCenter
                    color: parent.checked ? Theme.accent : Theme.capsule
                    border.width: 1; border.color: Theme.hairline
                    Behavior on color { ColorAnimation { duration: 140 } }
            Text { anchors.centerIn: parent; text: "✓"; color: "white"
                   visible: parent.parent.checked
                   font.pixelSize: 13; font.weight: Font.Bold } }
        Text { text: parent.label; color: Theme.text
               anchors.verticalCenter: parent.verticalCenter
               font.family: Theme.font; font.pixelSize: 14 }
        MouseArea { anchors.fill: parent
                    onClicked: parent.toggled(!parent.checked) }
    }

    // ---- centred frosted panel ----
    Rectangle {
        id: card
        anchors.centerIn: parent
        width: Math.min(parent.width - 96, 940)
        height: Math.min(parent.height - 96, 760)
        radius: 30
        color: Theme.dark ? Qt.rgba(0.10, 0.11, 0.16, 0.78)
                          : Qt.rgba(1, 1, 1, 0.72)
        border.width: 1; border.color: Theme.specular
        Rectangle { anchors.fill: parent; anchors.margins: 1; radius: 29
                    color: "transparent"; border.width: 1
                    border.color: Theme.hairline }
        Row {
            anchors.top: parent.top; anchors.topMargin: 26
            anchors.horizontalCenter: parent.horizontalCenter; spacing: 6
            Repeater { model: 8
                Rectangle { required property int index
                    width: index === win.step ? 34 : 18; height: 5; radius: 3
                    color: index <= win.step ? Theme.accent : Theme.off
                    Behavior on width { NumberAnimation { duration: 260
                        easing.type: Easing.OutCubic } }
                    Behavior on color { ColorAnimation { duration: 200 } } } }
        }
        Column {
            anchors.top: parent.top; anchors.topMargin: 54
            anchors.horizontalCenter: parent.horizontalCenter
            width: 780; spacing: 8
            Text { anchors.horizontalCenter: parent.horizontalCenter
                   text: qsTr("STEP %1 OF 8 · %2").arg(win.step + 1)
                         .arg(win.stepNames[win.step].toUpperCase())
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: 11; font.weight: Font.Bold
                   font.letterSpacing: 1.6 }
            Text { anchors.horizontalCenter: parent.horizontalCenter
                   text: win.step === 6 && Installer.failed
                         ? qsTr("Installation failed") : win.titles[win.step]
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: 38; font.weight: Font.Bold }
            Text { anchors.horizontalCenter: parent.horizontalCenter
                   width: 640; horizontalAlignment: Text.AlignHCenter
                   wrapMode: Text.WordWrap
                   text: win.subtitles[win.step]
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: 15; lineHeight: 1.3 }
        }
        Item {
            id: stage
            anchors.top: parent.top; anchors.topMargin: 196
            anchors.bottom: parent.bottom; anchors.bottomMargin: 96
            anchors.horizontalCenter: parent.horizontalCenter
            width: 780; opacity: 1
            transform: Translate { id: stageShift; y: 0 }
            SequentialAnimation {
                id: enterAnim
                ParallelAnimation {
                    NumberAnimation { target: stage; property: "opacity"
                                      from: 0; to: 1; duration: 280
                                      easing.type: Easing.OutCubic }
                    NumberAnimation { target: stageShift; property: "y"
                                      from: 18; to: 0; duration: 320
                                      easing.type: Easing.OutCubic }
                }
            }

            // 0 Language — 180+ locales, searchable, native names
            Column { visible: win.step === 0; anchors.fill: parent; spacing: 14
                SearchField { width: parent.width
                    placeholder: qsTr("Search %1 languages and regions…")
                                 .arg(Installer.locales.length)
                    onTextChanged: win.langQuery = text }
                GroupCard { width: parent.width
                            height: parent.height - 56; clip: true
                    ListView {
                        id: langList; anchors.fill: parent; clip: true
                        model: win.filteredLocales
                        boundsBehavior: Flickable.StopAtBounds
                        delegate: Rectangle {
                            required property var modelData
                            required property int index
                            width: langList.width; height: 54
                            color: win.language === modelData.code
                                   ? Theme.selection
                                   : (langArea.containsMouse ? Theme.hover
                                                             : "transparent")
                            Behavior on color { ColorAnimation { duration: 120 } }
                            Column { x: 20
                                     anchors.verticalCenter: parent.verticalCenter
                                     spacing: 1
                                Text { text: modelData.native
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: 17
                                       font.weight: Font.DemiBold }
                                Text { text: modelData.english
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: 12 } }
                            Text { anchors.right: parent.right
                                   anchors.rightMargin: 52
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: modelData.country; color: Theme.muted
                                   font.family: Theme.font; font.pixelSize: 13 }
                            Rectangle { visible: win.language === modelData.code
                                anchors.right: parent.right
                                anchors.rightMargin: 18
                                anchors.verticalCenter: parent.verticalCenter
                                width: 24; height: 24; radius: 12
                                color: Theme.accent
                                Text { anchors.centerIn: parent; text: "✓"
                                       color: "white"; font.pixelSize: 13
                                       font.weight: Font.Bold } }
                            Rectangle { anchors.bottom: parent.bottom
                                        x: 20; width: parent.width - 20
                                        height: 1; color: Theme.separator
                                        visible: index < langList.count - 1 }
                            MouseArea { id: langArea; anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: {
                                            win.language = modelData.code
                                            win.languageLabel = modelData.english
                                        } }
                        }
                        Rectangle { anchors.right: parent.right
                                    anchors.rightMargin: 5
                                    y: langList.visibleArea.yPosition * parent.height
                                    width: 5; radius: 3; color: Theme.off
                                    height: Math.max(36,
                                        langList.visibleArea.heightRatio
                                        * parent.height)
                                    visible: langList.contentHeight > parent.height }
                    }
                    Text { anchors.centerIn: parent
                           visible: langList.count === 0
                           text: qsTr("No language matches “%1”").arg(win.langQuery)
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: 15 }
                }
            }

            // 1 Welcome — privacy + license
            Column { visible: win.step === 1; anchors.fill: parent; spacing: 16
                GroupCard { width: parent.width; height: 150
                    Column { anchors.fill: parent; anchors.margins: 20
                             spacing: 12
                        Repeater { model: [
                            ["✓", qsTr("Private by design"),
                             qsTr("Your data stays on this computer. The installer collects nothing and creates no online account.")],
                            ["↓", qsTr("Updates you control"),
                             qsTr("App and system updates arrive through the Vision repository — only when you install them.")] ]
                            Row { required property var modelData; spacing: 14
                                Rectangle { width: 40; height: 40; radius: 12
                                            color: Theme.selection
                                    Text { anchors.centerIn: parent
                                           text: modelData[0]
                                           font.pixelSize: 17 } }
                                Column { width: 660; spacing: 2
                                    Text { text: modelData[1]
                                           color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: 15
                                           font.weight: Font.DemiBold }
                                    Text { text: modelData[2]; width: 660
                                           wrapMode: Text.WordWrap
                                           color: Theme.muted
                                           font.family: Theme.font
                                           font.pixelSize: 13
                                           lineHeight: 1.3 } } } } } }
                Text { text: qsTr("Software License Agreement")
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: 16; font.weight: Font.DemiBold }
                GroupCard { width: parent.width; height: 196; clip: true
                    Flickable { anchors.fill: parent; anchors.margins: 18
                                contentHeight: licenseText.height; clip: true
                        Text { id: licenseText; width: 744
                               wrapMode: Text.WordWrap
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: 13; lineHeight: 1.4
                               text: qsTr("Vision OS is free and open-source software from Open Horizon Lab, provided under the GNU General Public License v3 or later, together with other open-source components under their own licences (full texts are included in the installed system).\n\nBy installing, you agree to those licences. The software is provided “as is”, without warranty of any kind. Installing will erase the disk you select — make a backup of anything you need first. Open Horizon Lab is not responsible for data loss.\n\nVision and Open Horizon Lab are trademarks of their owner. This software is not affiliated with Apple Inc.") } } }
                Check { label: qsTr("I have read and agree to the Software License Agreement")
                        checked: win.agreed
                        onToggled: value => win.agreed = value }
            }

            // 2 Disk Utility
            Column { visible: win.step === 2; anchors.fill: parent; spacing: 14
                Row { spacing: 8
                    Repeater { model: [
                        ["erase", qsTr("Erase Disk")], ["add", qsTr("Add Partition")],
                        ["delete", qsTr("Delete")], ["resize", qsTr("Resize")],
                        ["merge", qsTr("Merge")] ]
                        PillButton { required property var modelData
                            label: modelData[1]
                            enabled: modelData[0] === "erase"
                                     || modelData[0] === "add"
                                     ? win.diskPath.length > 0
                                     : win.partPath.length > 0
                            onClicked: win.diskOpKind = modelData[0] } }
                    PillButton { label: qsTr("Refresh")
                                 onClicked: Installer.refreshDisks() }
                }
                GroupCard { width: parent.width
                            height: parent.height - 54; clip: true
                    Flickable { anchors.fill: parent; clip: true
                                contentHeight: diskCol.height + 24
                        Column { id: diskCol; x: 20; y: 12
                                 width: 740; spacing: 10
                            Repeater { model: Installer.disks
                                Column { required property var modelData
                                         spacing: 8; width: 740
                                    Rectangle { width: 740; height: 72
                                        radius: 16
                                        color: win.diskPath === modelData.path
                                               ? Theme.selection : Theme.capsule
                                        border.width: win.diskPath === modelData.path ? 2 : 1
                                        border.color: win.diskPath === modelData.path
                                                      ? Theme.accent : Theme.hairline
                                        opacity: modelData.selectable ? 1 : 0.5
                                        Behavior on color { ColorAnimation { duration: 140 } }
                                        Row { x: 16
                                              anchors.verticalCenter: parent.verticalCenter
                                              spacing: 14
                                            Rectangle { width: 46; height: 46
                                                        radius: 13
                                                        color: Theme.grouped
                                                        border.width: 1
                                                        border.color: Theme.hairline
                                                Column { anchors.centerIn: parent
                                                         spacing: 4
                                                    Rectangle { width: 24; height: 15
                                                                radius: 3
                                                                color: "transparent"
                                                                border.width: 2
                                                                border.color: Theme.muted }
                                                    Rectangle { width: 24; height: 3
                                                                radius: 2
                                                                color: Theme.muted } } }
                                            Column { spacing: 2
                                                anchors.verticalCenter: parent.verticalCenter
                                                Text { text: modelData.model
                                                       color: Theme.text
                                                       font.family: Theme.font
                                                       font.pixelSize: 16
                                                       font.weight: Font.DemiBold }
                                                Text { color: Theme.muted
                                                       font.family: Theme.font
                                                       font.pixelSize: 12
                                                       text: modelData.sizeText
                                                           + "  ·  " + modelData.path
                                                           + (modelData.transport
                                                              ? "  ·  " + modelData.transport : "")
                                                           + (modelData.refusal
                                                              ? "  ·  Protected: " + modelData.refusal : "") } } }
                                        Rectangle { visible: win.diskPath === modelData.path
                                            anchors.right: parent.right
                                            anchors.rightMargin: 16
                                            anchors.verticalCenter: parent.verticalCenter
                                            width: 26; height: 26; radius: 13
                                            color: Theme.accent
                                            Text { anchors.centerIn: parent
                                                   text: "✓"; color: "white"
                                                   font.pixelSize: 14
                                                   font.weight: Font.Bold } }
                                        MouseArea { anchors.fill: parent
                                            enabled: modelData.selectable
                                            onClicked: {
                                                win.diskPath = modelData.path
                                                win.diskLabel = modelData.model
                                                    + " " + modelData.sizeText
                                                win.diskObj = modelData
                                                win.partPath = "" } } }
                                    Row { visible: modelData.partitions.length > 0
                                          x: 8; spacing: 3
                                        Repeater { model: modelData.partitions
                                            Rectangle {
                                                required property var modelData
                                                required property int index
                                                readonly property var palette:
                                                    ["#0a84ff", "#30d5c8", "#bf5af2",
                                                     "#ff9f0a", "#64d2ff", "#30d158"]
                                                width: Math.max(64, Math.min(340,
                                                    44 + Math.log2(Math.max(1,
                                                        modelData.sizeBytes
                                                        / 1073741824)) * 28))
                                                height: 38; radius: 9
                                                color: palette[index % palette.length]
                                                opacity: win.partPath === modelData.path ? 1 : 0.72
                                                border.width: win.partPath === modelData.path ? 2 : 0
                                                border.color: "white"
                                                Text { anchors.centerIn: parent
                                                       width: parent.width - 10
                                                       elide: Text.ElideRight
                                                       horizontalAlignment: Text.AlignHCenter
                                                       text: modelData.name + " "
                                                             + modelData.sizeText
                                                       color: "white"
                                                       font.family: Theme.font
                                                       font.pixelSize: 11
                                                       font.weight: Font.DemiBold }
                                                MouseArea { anchors.fill: parent
                                                    onClicked: win.partPath = modelData.path } } } }
                                    Repeater { model: modelData.partitions
                                        Text { required property var modelData
                                               x: 8; color: Theme.muted
                                               font.family: Theme.font
                                               font.pixelSize: 12
                                               text: modelData.path + "  ·  "
                                                     + (modelData.fstype || qsTr("unformatted"))
                                                     + "  ·  " + modelData.sizeText } }
                                } }
                            Text { visible: Installer.disks.length === 0
                                   color: Theme.danger; font.family: Theme.font
                                   font.pixelSize: 14
                                   text: qsTr("No disks found.") }
                        } } }
            }

            // 3 Account
            Column { visible: win.step === 3; anchors.fill: parent; spacing: 16
                Row { anchors.horizontalCenter: parent.horizontalCenter
                      spacing: 18
                    Rectangle { width: 92; height: 92; radius: 46
                                color: win.avatarColor
                                border.width: 1; border.color: Theme.specular
                        Text { anchors.centerIn: parent; color: "white"
                               font.family: Theme.font; font.pixelSize: 38
                               font.weight: Font.Bold
                               text: win.fullName.length > 0
                                     ? win.fullName.charAt(0).toUpperCase()
                                     : "?" } }
                    Column { anchors.verticalCenter: parent.verticalCenter
                             spacing: 9
                        Text { text: qsTr("Account picture")
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: 12; font.weight: Font.DemiBold }
                        Row { spacing: 9
                            Repeater { model: ["#0a84ff", "#bf5af2", "#ff375f",
                                               "#ff9f0a", "#30d158", "#64d2ff"]
                                Rectangle { required property string modelData
                                    width: 32; height: 32; radius: 16
                                    color: modelData
                                    border.width: win.avatarColor === modelData ? 3 : 1
                                    border.color: "white"
                                    MouseArea { anchors.fill: parent
                                        onClicked: win.avatarColor = modelData } } } } } }
                GroupCard { width: parent.width; height: 52 * 5
                    Column { anchors.fill: parent
                        FieldRow { width: parent.width
                            label: qsTr("Full name")
                            placeholder: qsTr("Your name"); text: win.fullName
                            onEdited: { win.fullName = text
                                        win.suggestUsername() } }
                        Rectangle { x: 18; width: parent.width - 18; height: 1
                                    color: Theme.separator }
                        FieldRow { width: parent.width
                            label: qsTr("Account name"); placeholder: "pratik"
                            text: win.username
                            onEdited: win.username = text }
                        Rectangle { x: 18; width: parent.width - 18; height: 1
                                    color: Theme.separator }
                        FieldRow { width: parent.width; secret: true
                            label: qsTr("Password")
                            onEdited: win.password = text }
                        Rectangle { x: 18; width: parent.width - 18; height: 1
                                    color: Theme.separator }
                        FieldRow { width: parent.width; secret: true
                            label: qsTr("Verify password")
                            onEdited: win.password2 = text }
                        Rectangle { x: 18; width: parent.width - 18; height: 1
                                    color: Theme.separator }
                        FieldRow { width: parent.width
                            label: qsTr("Password hint")
                            placeholder: qsTr("Optional")
                            onEdited: win.hint = text } } }
                Row { spacing: 6
                    Repeater { model: 3
                        Rectangle { required property int index
                            width: 110; height: 5; radius: 3
                            color: index < win.strength
                                   ? (win.strength === 1 ? Theme.danger
                                      : win.strength === 2 ? "#ff9f0a"
                                      : "#30d158")
                                   : Theme.off } }
                    Text { color: Theme.muted; font.family: Theme.font
                           font.pixelSize: 12
                           text: win.strength === 0 ? ""
                                 : win.strength === 1 ? qsTr("Weak")
                                 : win.strength === 2 ? qsTr("Good")
                                 : qsTr("Strong") } }
                Text { visible: win.username.length > 0
                                && !Installer.validUsername(win.username)
                       color: Theme.danger; font.family: Theme.font
                       font.pixelSize: 12
                       text: qsTr("Account name: lowercase letters, numbers, - and _ only.") }
                Text { visible: win.password2.length > 0
                                && win.password !== win.password2
                       color: Theme.danger; font.family: Theme.font
                       font.pixelSize: 12
                       text: qsTr("Passwords do not match.") }
            }

            // 4 Region
            Column { visible: win.step === 4; anchors.fill: parent; spacing: 14
                SearchField { width: parent.width
                    placeholder: qsTr("Search time zones…")
                    onTextChanged: win.tzQuery = text }
                GroupCard { width: parent.width; height: 252; clip: true
                    ListView { id: tzList; anchors.fill: parent; clip: true
                        model: win.filteredZones
                        delegate: Rectangle {
                            required property string modelData
                            width: tzList.width; height: 46
                            color: win.timezone === modelData
                                   ? Theme.selection
                                   : (tzArea.containsMouse ? Theme.hover
                                                           : "transparent")
                            Text { x: 20
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: modelData.replace("_", " ")
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: 15 }
                            Text { visible: win.timezone === modelData
                                   anchors.right: parent.right
                                   anchors.rightMargin: 20
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: "✓"; color: Theme.accent
                                   font.pixelSize: 17; font.weight: Font.Bold }
                            MouseArea { id: tzArea; anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: win.timezone = modelData } } } }
                Text { text: qsTr("Keyboard"); color: Theme.text
                       font.family: Theme.font; font.pixelSize: 16
                       font.weight: Font.DemiBold }
                Flow { width: parent.width; spacing: 8
                    Repeater { model: Installer.keyboards
                        Rectangle { required property string modelData
                            width: kbText.implicitWidth + 32; height: 38
                            radius: 19
                            color: win.keyboard === modelData
                                   ? Theme.accent : Theme.capsule
                            border.width: 1; border.color: Theme.hairline
                            Behavior on color { ColorAnimation { duration: 140 } }
                            Text { id: kbText; anchors.centerIn: parent
                                   text: modelData
                                   color: win.keyboard === modelData
                                          ? "white" : Theme.text
                                   font.family: Theme.font; font.pixelSize: 13
                                   font.weight: Font.DemiBold }
                            MouseArea { anchors.fill: parent
                                        onClicked: win.keyboard = modelData } } } }
                Text { text: qsTr("Language: %1").arg(win.languageLabel)
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: 13 }
            }

            // 5 Summary
            Column { visible: win.step === 5; anchors.fill: parent; spacing: 14
                GroupCard { width: parent.width; height: 52 * 4
                    Column { anchors.fill: parent
                        Repeater { model: [
                            [qsTr("Disk"), win.diskLabel + " (" + win.diskPath + ")"],
                            [qsTr("Account"), win.fullName + " (" + win.username + ")"],
                            [qsTr("Language"), win.languageLabel + " · " + win.keyboard],
                            [qsTr("Time zone"), win.timezone] ]
                            Item { required property var modelData
                                   required property int index
                                   width: 780; height: 52
                                Text { x: 18; width: 190
                                       anchors.verticalCenter: parent.verticalCenter
                                       text: modelData[0]; color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: 14 }
                                Text { x: 218
                                       anchors.verticalCenter: parent.verticalCenter
                                       text: modelData[1]; color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: 14
                                       font.weight: Font.DemiBold }
                                Rectangle { visible: index < 3
                                            anchors.bottom: parent.bottom
                                            x: 18; width: 762; height: 1
                                            color: Theme.separator } } } } }
                Column { spacing: 6
                    Repeater { model: Installer.planFor(win.diskPath,
                                                        win.username)
                        Row { required property string modelData; spacing: 10
                            Text { text: "•"; color: Theme.accent
                                   font.pixelSize: 14 }
                            Text { text: modelData; color: Theme.muted
                                   width: 750; wrapMode: Text.WordWrap
                                   font.family: Theme.font
                                   font.pixelSize: 13 } } } }
                Row { spacing: 12
                    GlassToggle { on: win.dryRun
                                  onToggled: value => win.dryRun = value }
                    Column { spacing: 2
                        Text { text: qsTr("Dry run (write nothing)")
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: 14; font.weight: Font.DemiBold }
                        Text { text: qsTr("Simulates every step and shows the exact commands.")
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: 12 } } }
                Column { visible: !win.dryRun; spacing: 8
                    Text { width: 780; wrapMode: Text.WordWrap
                           color: Theme.danger; font.family: Theme.font
                           font.pixelSize: 14; font.weight: Font.DemiBold
                           text: qsTr("⚠ Everything on %1 (%2) will be destroyed. Type ERASE to confirm.")
                                 .arg(win.diskLabel).arg(win.diskPath) }
                    GroupCard { width: 420; height: 52
                        FieldRow { width: parent.width
                            label: qsTr("Confirmation"); placeholder: "ERASE"
                            onEdited: win.confirmToken = text } } }
            }

            // 6 Installing
            Column { visible: win.step === 6; anchors.fill: parent; spacing: 18
                Text { anchors.horizontalCenter: parent.horizontalCenter
                       text: Installer.percent + "%"
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: 76; font.weight: Font.Bold }
                Rectangle { width: 640; height: 8; radius: 4; color: Theme.off
                            anchors.horizontalCenter: parent.horizontalCenter
                    Rectangle { height: parent.height; radius: 4
                                width: parent.width * Installer.progress
                                color: Installer.failed ? Theme.danger
                                                        : Theme.accent
                                Behavior on width { NumberAnimation {
                                    duration: Theme.reduceMotion ? 0 : 350
                                    easing.type: Easing.OutCubic } } } }
                Text { anchors.horizontalCenter: parent.horizontalCenter
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: 14
                       text: Installer.statusText
                             + (Installer.remainingText
                                ? "  ·  " + Installer.remainingText : "")
                             + "  ·  " + qsTr("Step %1 of %2")
                                 .arg(Math.min(Installer.stepIndex + 1,
                                               Installer.totalSteps))
                                 .arg(Installer.totalSteps) }
                Column { anchors.horizontalCenter: parent.horizontalCenter
                         spacing: 6
                    Repeater { model: Installer.stepLabels
                        Row { required property string modelData
                              required property int index; spacing: 10
                            Text { width: 18
                                   horizontalAlignment: Text.AlignHCenter
                                   color: index < Installer.stepIndex
                                          ? Theme.accent : Theme.muted
                                   font.pixelSize: 13
                                   text: index < Installer.stepIndex ? "✓"
                                         : index === Installer.stepIndex
                                           && Installer.running ? "◐" : "○" }
                            Text { text: modelData; font.family: Theme.font
                                   font.pixelSize: 13
                                   color: index === Installer.stepIndex
                                          ? Theme.text : Theme.muted
                                   font.weight: index === Installer.stepIndex
                                                ? Font.DemiBold : Font.Normal } } } }
                Row { anchors.horizontalCenter: parent.horizontalCenter
                      spacing: 10
                    PillButton { label: win.showLog ? qsTr("Hide log")
                                                    : qsTr("Show log")
                                 onClicked: win.showLog = !win.showLog }
                    PillButton { visible: Installer.failed
                                 label: qsTr("Back to summary")
                                 onClicked: win.step = 5 } }
                GroupCard { visible: win.showLog; width: parent.width
                            height: 180; clip: true
                    Flickable { anchors.fill: parent; anchors.margins: 16
                                contentHeight: logText.height; clip: true
                        Text { id: logText; width: 748
                               text: Installer.logText; color: Theme.muted
                               font.family: Theme.monoFont; font.pixelSize: 11
                               wrapMode: Text.WrapAnywhere } } }
            }

            // 7 Done
            Column { visible: win.step === 7; anchors.fill: parent; spacing: 18
                Rectangle { anchors.horizontalCenter: parent.horizontalCenter
                            width: 96; height: 96; radius: 48
                            color: "#30d158"
                    Text { anchors.centerIn: parent; text: "✓"; color: "white"
                           font.pixelSize: 46; font.weight: Font.Bold } }
                Text { anchors.horizontalCenter: parent.horizontalCenter
                       width: 620; horizontalAlignment: Text.AlignHCenter
                       wrapMode: Text.WordWrap
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: 15; lineHeight: 1.35
                       text: win.dryRun
                           ? qsTr("Dry run complete — nothing was written. Turn off Dry run on the Summary step for a real install.")
                           : qsTr("Your account, language and time zone are ready. Welcome to Vision.") }
                PillButton { anchors.horizontalCenter: parent.horizontalCenter
                             label: qsTr("Restart"); primary: true
                             onClicked: Installer.restartNow() }
            }
        }
        PillButton { anchors.bottom: parent.bottom; anchors.left: parent.left
                     anchors.margins: 30; label: qsTr("Back")
                     visible: win.step > 0 && win.step < 6
                     onClicked: win.step-- }
        PillButton { anchors.bottom: parent.bottom; anchors.right: parent.right
                     anchors.margins: 30; primary: true
                     danger: win.step === 5 && !win.dryRun
                     visible: win.step < 6; enabled: win.canContinue
                     label: win.step === 1 ? qsTr("Agree and Continue")
                            : win.step === 5
                              ? (win.dryRun ? qsTr("Start dry run")
                                            : qsTr("Erase and Install"))
                              : qsTr("Continue")
                     onClicked: win.next() }
    }

    // ---- Disk Utility operation sheet ----
    Rectangle {
        anchors.fill: parent; visible: win.diskOpKind !== ""
        color: Qt.rgba(0, 0, 0, 0.45)
        MouseArea { anchors.fill: parent; onClicked: win.diskOpKind = "" }
        Rectangle {
            anchors.centerIn: parent; width: 540; radius: 26
            height: sheetCol.height + 52
            color: Theme.glassStrong; border.width: 1
            border.color: Theme.specular
            MouseArea { anchors.fill: parent }
            Column { id: sheetCol; x: 30; y: 26; width: 480; spacing: 15
                Text { color: Theme.text; font.family: Theme.font
                       font.pixelSize: 24; font.weight: Font.Bold
                       text: win.diskOpKind === "erase" ? qsTr("Erase Disk")
                             : win.diskOpKind === "add" ? qsTr("Add Partition")
                             : win.diskOpKind === "delete" ? qsTr("Delete Partition")
                             : win.diskOpKind === "resize" ? qsTr("Resize Partition")
                             : qsTr("Merge Partition") }
                Text { width: 480; wrapMode: Text.WordWrap; color: Theme.muted
                       font.family: Theme.font; font.pixelSize: 14
                       lineHeight: 1.35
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
                                  || win.diskOpKind === "resize"; spacing: 7
                    Text { color: Theme.text; font.family: Theme.font
                           font.pixelSize: 14
                           text: qsTr("Size: %1 GiB").arg(Math.round(win.opSize)) }
                    GlassSlider { width: 480; from: 1; to: 1024
                                  value: win.opSize
                                  onMoved: value => win.opSize = value } }
                GroupCard { visible: win.diskOpKind === "add"
                            width: 480; height: 52
                    FieldRow { width: parent.width; label: qsTr("Name")
                               text: win.opName
                               onEdited: win.opName = text } }
                Row { spacing: 12
                    GlassToggle { on: win.opDryRun
                                  onToggled: value => win.opDryRun = value }
                    Text { text: qsTr("Dry run (write nothing)")
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: 14
                           anchors.verticalCenter: parent.verticalCenter } }
                GroupCard { visible: !win.opDryRun; width: 480; height: 52
                    FieldRow { width: parent.width
                        label: qsTr("Confirmation"); placeholder: "ERASE"
                        onEdited: win.opToken = text } }
                Row { spacing: 10
                    PillButton { label: qsTr("Cancel")
                                 onClicked: win.diskOpKind = "" }
                    PillButton { label: win.opDryRun ? qsTr("Simulate")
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
