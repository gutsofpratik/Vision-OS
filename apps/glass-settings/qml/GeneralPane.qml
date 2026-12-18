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
