pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
import GlassSettings
// General (Pratik refs Dec 18): hero icon + title + subtitle, then
// grouped inset rows — About (device picture, name, grouped
// Name/Processor/Graphics/Memory/OS/Displays), Software Update,
// Storage, Date & Time, Language, Login Items, Sharing, Startup
// Disk, Backup. Every value real; unavailable rows say so.
Flickable {
    id: root
    contentHeight: col.implicitHeight + 48; clip: true
    boundsBehavior: Flickable.StopAtBounds
    property string expanded: "About"
    property bool updateArmed: false
    QtObject { id: gprefs
        property string category: "glass-settings-general"
        property bool automaticUpdates: true
        property bool _loaded: false
        Component.onCompleted: {
            automaticUpdates = Backend.prefGet(category, "automaticUpdates", automaticUpdates)
            _loaded = true }
        onAutomaticUpdatesChanged: if (_loaded) Backend.prefSet(category, "automaticUpdates", automaticUpdates)
    }

    component ValueRow: Item {
        id: row
        property string label: ""
        property string value: ""
        property bool last: false
        width: parent ? parent.width : 520
        implicitHeight: Math.max(42, valueText.implicitHeight + 18)
        Text { anchors.left: parent.left; anchors.leftMargin: 14
               anchors.verticalCenter: parent.verticalCenter
               text: row.label; color: Theme.text
               font.family: Theme.font; font.pixelSize: Theme.fontSize }
        Text { id: valueText
               anchors.right: parent.right; anchors.rightMargin: 14
               anchors.verticalCenter: parent.verticalCenter
               width: Math.max(140, parent.width - 210)
               horizontalAlignment: Text.AlignRight
               elide: Text.ElideMiddle
               text: row.value; color: Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.fontSize }
        Rectangle { visible: !row.last; anchors.bottom: parent.bottom
                    anchors.left: parent.left; anchors.leftMargin: 14
                    anchors.right: parent.right
                    height: 1; color: Theme.separator }
    }

    component NavRow: Item {
        id: nav
        property string label: ""
        property string detail: ""
        property bool last: false
        width: parent ? parent.width : 520; implicitHeight: 46
        Column { anchors.left: parent.left; anchors.leftMargin: 14
                 anchors.verticalCenter: parent.verticalCenter; spacing: 1
            Text { text: nav.label; color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.fontSize }
            Text { visible: nav.detail.length > 0; text: nav.detail
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.subhead } }
        GlassIcon { anchors.right: parent.right; anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    name: root.expanded === nav.label ? "chevron-down"
                                                      : "chevron-right"
                    width: 13; height: 13; color: Theme.muted }
        Rectangle { visible: !nav.last; anchors.bottom: parent.bottom
                    anchors.left: parent.left; anchors.leftMargin: 14
                    anchors.right: parent.right
                    height: 1; color: Theme.separator }
        MouseArea { anchors.fill: parent
            onClicked: root.expanded = root.expanded === nav.label
                                       ? "" : nav.label }
        Accessible.role: Accessible.Button; Accessible.name: nav.label
    }

    Column { id: col; anchors.left: parent.left; anchors.right: parent.right
             anchors.leftMargin: 28; anchors.rightMargin: 28
             y: 6; spacing: 22
        // Hero: gear disc, General, subtitle.
        Row { spacing: 16
            Rectangle { width: 56; height: 56; radius: 14
                anchors.verticalCenter: parent.verticalCenter
                gradient: Gradient {
                    GradientStop { position: 0; color: "#8e8e93" }
                    GradientStop { position: 1; color: "#48484a" } }
                border.color: Qt.rgba(1,1,1,0.28); border.width: 1
                GlassIcon { anchors.centerIn: parent; name: "gear"
                            width: 30; height: 30; color: "white" } }
            Column { anchors.verticalCenter: parent.verticalCenter; spacing: 2
                Text { text: qsTr("General"); color: Theme.text
                       font.family: Theme.font; font.pixelSize: Theme.title2
                       font.weight: Font.DemiBold }
                Text { text: qsTr("About, updates, storage and this computer")
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.fontSize } } }

        GroupedSection {
            NavRow { label: qsTr("About"); detail: Backend.hostName }
            // About expanded: device picture + name + grouped specs.
            Column { visible: root.expanded === "About"
                     width: parent.width; spacing: 10
                     topPadding: 14; bottomPadding: 6
                Canvas { anchors.horizontalCenter: parent.horizontalCenter
                         width: 132; height: 92
                    onPaint: {
                        var ctx = getContext("2d"); ctx.reset()
                        var g = ctx.createLinearGradient(0, 0, 0, 68)
                        g.addColorStop(0, "#7db8f0"); g.addColorStop(1, "#2b6cb0")
                        ctx.fillStyle = g
                        ctx.beginPath()
                        ctx.moveTo(16, 4); ctx.lineTo(116, 4)
                        ctx.quadraticCurveTo(124, 4, 124, 12)
                        ctx.lineTo(124, 60)
                        ctx.quadraticCurveTo(124, 68, 116, 68)
                        ctx.lineTo(16, 68)
                        ctx.quadraticCurveTo(8, 68, 8, 60)
                        ctx.lineTo(8, 12)
                        ctx.quadraticCurveTo(8, 4, 16, 4); ctx.fill()
                        ctx.strokeStyle = "rgba(255,255,255,0.5)"
                        ctx.lineWidth = 1; ctx.stroke()
                        ctx.fillStyle = Theme.dark ? "#3a3a3c" : "#d1d1d6"
                        ctx.fillRect(58, 68, 16, 10)
                        ctx.beginPath(); ctx.ellipse(66, 82, 26, 4, 0, 0,
                                                     Math.PI * 2); ctx.fill()
                    } }
                Text { anchors.horizontalCenter: parent.horizontalCenter
                       text: Backend.hostName; color: Theme.text
                       font.family: Theme.font; font.pixelSize: Theme.title2
                       font.weight: Font.DemiBold }
                ValueRow { label: qsTr("Name"); value: Backend.hostName }
                ValueRow { label: qsTr("Processor"); value: Backend.processor }
                ValueRow { label: qsTr("Graphics"); value: Backend.graphics }
                ValueRow { label: qsTr("Memory"); value: Backend.memory }
                ValueRow { label: qsTr("Operating system")
                           value: Backend.osName }
                ValueRow { label: qsTr("Kernel"); value: Backend.kernel }
                ValueRow { label: qsTr("Displays")
                           value: Backend.displaySummary; last: true } }
            NavRow { label: qsTr("Software Update")
                     detail: Backend.systemUpdateChecked
                             ? Backend.systemUpdateStatus
                             : qsTr("Arch system updates — check here") }
            Column { visible: root.expanded === "Software Update"
                     width: parent.width; spacing: 0
                ValueRow { label: qsTr("Installed")
                           value: Backend.osName + " · " + Backend.kernel }
                ValueRow { label: qsTr("Snapshot")
                           value: Backend.snapshotStatus }
                Item { width: parent.width; implicitHeight: 64
                    Column { anchors.left: parent.left; anchors.leftMargin: 14
                             anchors.right: updateBtns.left
                             anchors.rightMargin: 12
                             anchors.verticalCenter: parent.verticalCenter
                             spacing: 1
                        Text { text: qsTr("Arch system updates")
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.fontSize }
                        Text { width: parent.width; wrapMode: Text.Wrap
                               text: Backend.systemUpdateStatus
                                     || qsTr("Kernel and core packages update here; app updates also appear in the Store. Checking is read-only.")
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.subhead } }
                    Row { id: updateBtns; anchors.right: parent.right
                          anchors.rightMargin: 14
                          anchors.verticalCenter: parent.verticalCenter
                          spacing: 8
                        GlassButton { label: qsTr("Check")
                                      enabled: !Backend.systemUpdateBusy
                                      onClicked: Backend.checkSystemUpdates() }
                        GlassButton { label: root.updateArmed
                                                 ? qsTr("Confirm update")
                                                 : qsTr("Update Now…")
                                      primary: true
                                      enabled: !Backend.systemUpdateBusy
                                               && Backend.systemUpdates.length > 0
                                      onClicked: {
                                          if (!root.updateArmed) {
                                              root.updateArmed = true
                                              return
                                          }
                                          root.updateArmed = false
                                          Backend.applySystemUpdates()
                                      } } } }
                Repeater { model: Backend.systemUpdates
                    delegate: Item { id: updRow; required property var modelData
                        width: parent.width; implicitHeight: 36
                        Text { anchors.left: parent.left; anchors.leftMargin: 14
                               anchors.verticalCenter: parent.verticalCenter
                               text: updRow.modelData.name
                                     + (updRow.modelData.core
                                        ? qsTr("  · kernel/core") : "")
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.fontSize
                               font.weight: updRow.modelData.core
                                            ? Font.DemiBold : Font.Normal }
                        Text { anchors.right: parent.right
                               anchors.rightMargin: 14
                               anchors.verticalCenter: parent.verticalCenter
                               text: updRow.modelData.from + " → "
                                     + updRow.modelData.to
                               color: Theme.muted; font.family: Theme.monoFont
                               font.pixelSize: Theme.callout } } }
                SettingsRow { label: qsTr("Automatic updates")
                    detail: qsTr("Saved preference")
                    last: true
                    GlassToggle { on: gprefs.automaticUpdates
                        onToggled: v => gprefs.automaticUpdates = v } } }
            NavRow { label: qsTr("Storage"); detail: Backend.storageSummary }
            Column { visible: root.expanded === "Storage"
                     width: parent.width; spacing: 10
                     topPadding: 12; bottomPadding: 8
                Rectangle { anchors.left: parent.left; anchors.leftMargin: 14
                            anchors.right: parent.right; anchors.rightMargin: 14
                            height: 14; radius: 7; color: Theme.off; clip: true
                    Rectangle { height: parent.height; radius: 7
                        color: Theme.accent
                        width: Backend.storageUsedFraction >= 0
                            ? parent.width * Backend.storageUsedFraction : 0 } }
                Row { anchors.left: parent.left; anchors.leftMargin: 14
                      spacing: 16
                    Row { spacing: 6
                        Rectangle { width: 9; height: 9; radius: 4.5
                                    color: Theme.accent
                                    anchors.verticalCenter: parent.verticalCenter }
                        Text { text: qsTr("Used"); color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.callout } }
                    Row { spacing: 6
                        Rectangle { width: 9; height: 9; radius: 4.5
                                    color: Theme.off
                                    anchors.verticalCenter: parent.verticalCenter }
                        Text { text: Backend.storageSummary
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.callout } } }
                Text { anchors.left: parent.left; anchors.leftMargin: 14
                       text: qsTr("Recommendations"); color: Theme.text
                       font.family: Theme.font; font.pixelSize: Theme.fontSize
                       font.weight: Font.DemiBold }
                Row { anchors.left: parent.left; anchors.leftMargin: 14
                      spacing: 12
                    Rectangle { width: 210; height: 76; radius: 12
                        color: Theme.grouped
                        border.color: Theme.hairline; border.width: 1
                        Column { anchors.fill: parent; anchors.margins: 12
                                 spacing: 3
                            Text { text: qsTr("Empty Trash")
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.fontSize
                                   font.weight: Font.DemiBold }
                            Text { text: Backend.trashSize
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout } } }
                    Rectangle { width: 210; height: 76; radius: 12
                        color: Theme.grouped
                        border.color: Theme.hairline; border.width: 1
                        Column { anchors.fill: parent; anchors.margins: 12
                                 spacing: 3
                            Text { text: qsTr("Review Downloads")
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.fontSize
                                   font.weight: Font.DemiBold }
                            Text { text: qsTr("Large files you may no longer need")
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout
                                   wrapMode: Text.Wrap; width: parent.width } } } }
                Repeater { model: Backend.storageCategories
                    delegate: ValueRow { required property var modelData
                        label: modelData.name; value: modelData.size } } }
            NavRow { label: qsTr("Date & Time"); detail: Backend.dateTime }
            Column { visible: root.expanded === "Date & Time"
                     width: parent.width; spacing: 0
                ValueRow { label: qsTr("Set date and time automatically"); value: qsTr("Backend pending") }
                ValueRow { label: qsTr("Time zone"); value: Backend.timeZone }
                ValueRow { label: qsTr("24-hour time"); value: qsTr("Saved in Language & Region") }
            }
            NavRow { label: qsTr("Language & Region")
                     detail: Backend.language }
            Column { visible: root.expanded === "Language & Region"
                     width: parent.width; spacing: 0
                ValueRow { label: qsTr("Preferred languages"); value: Backend.language + qsTr(" · language backend pending") }
                ValueRow { label: qsTr("Region"); value: qsTr("Backend pending") }
                ValueRow { label: qsTr("First day of week"); value: qsTr("Backend pending") }
                ValueRow { label: qsTr("Temperature"); value: qsTr("Backend pending") }
                ValueRow { label: qsTr("Measurement system"); value: qsTr("Backend pending") }
            }
            NavRow { label: qsTr("Login Items")
                     detail: qsTr("Not available yet") }
            Column { visible: root.expanded === "Login Items"
                     width: parent.width; spacing: 0
                ValueRow { label: qsTr("Open at login"); value: qsTr("No items — backend pending") }
                ValueRow { label: qsTr("Allow in background"); value: qsTr("Per-app list — backend pending") }
                ValueRow { label: qsTr("Extensions"); value: qsTr("Backend pending") }
            }
            NavRow { label: qsTr("Sharing")
                     detail: qsTr("Not available yet") }
            Column { visible: root.expanded === "Sharing"
                     width: parent.width; spacing: 0
                ValueRow { label: qsTr("Computer name"); value: qsTr("See About") }
                ValueRow { label: qsTr("File sharing"); value: qsTr("Backend pending — not read yet") }
                ValueRow { label: qsTr("Screen sharing"); value: qsTr("Backend pending — not read yet") }
                ValueRow { label: qsTr("Remote login (SSH)"); value: qsTr("Backend pending — not read yet") }
                ValueRow { label: qsTr("Media sharing"); value: qsTr("Backend pending — not read yet") }
                ValueRow { label: qsTr("Printer sharing"); value: qsTr("Backend pending — not read yet") }
                ValueRow { label: qsTr("Internet sharing"); value: qsTr("Backend pending — not read yet") }
            }
            NavRow { label: qsTr("Startup Disk")
                     detail: qsTr("This system disk") }
            Column { visible: root.expanded === "Startup Disk"
                     width: parent.width; spacing: 0
                ValueRow { label: qsTr("Boot volume"); value: qsTr("This system disk") }
                ValueRow { label: qsTr("Restart from another disk"); value: qsTr("Backend pending") }
            }
            NavRow { label: qsTr("Backup")
                     detail: qsTr("Snapshot backup is planned — not available yet")
                     last: true } }
            Column { visible: root.expanded === "Backup"
                     width: parent.width; spacing: 0
                ValueRow { label: qsTr("Back up automatically"); value: qsTr("Snapshot backup planned — not available yet") }
                ValueRow { label: qsTr("Backup disk"); value: qsTr("Backend pending") }
                ValueRow { label: qsTr("Last backup"); value: qsTr("Backend pending") }
                ValueRow { label: qsTr("Restore"); value: qsTr("Backend pending") }
            }

        GroupedSection { title: qsTr("More")
            NavRow { label: qsTr("Nearby Sharing"); detail: qsTr("Send files to nearby devices") }
            Column { visible: root.expanded === "Nearby Sharing"
                     width: parent.width; spacing: 0
                ValueRow { label: qsTr("Receive from"); value: qsTr("Contacts only — backend pending") }
                ValueRow { label: qsTr("Handoff"); value: qsTr("Off until a device is paired") } }
            NavRow { label: qsTr("Transfer or Reset"); detail: qsTr("Migration and erase") }
            Column { visible: root.expanded === "Transfer or Reset"
                     width: parent.width; spacing: 0
                ValueRow { label: qsTr("Transfer from another computer"); value: qsTr("Backend pending") }
                ValueRow { label: qsTr("Erase all content and settings"); value: qsTr("Lives in the installer — not available here") } }
            NavRow { label: qsTr("Device Management"); detail: qsTr("Profiles"); last: true }
            Column { visible: root.expanded === "Device Management"
                     width: parent.width; spacing: 0
                ValueRow { label: qsTr("Profiles"); value: qsTr("Backend pending"); last: true } } }
        GroupedSection { title: qsTr("Account")
            ValueRow { label: qsTr("Signed in as"); value: Backend.userName }
            ValueRow { label: qsTr("Home folder"); value: Backend.homePath }
            ValueRow { label: qsTr("Uptime"); value: Backend.uptime
                       last: true } } }
}
