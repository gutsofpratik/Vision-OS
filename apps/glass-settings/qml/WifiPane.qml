pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
import GlassSettings
// Real Wi-Fi via nmcli. The toggle only moves after nmcli confirms;
// failures show nmcli's exact message (BackendError).
Flickable {
    id: root
    contentHeight: col.implicitHeight + 48; clip: true
    property string selectedSsid: ""
    property bool showNetworks: true
    QtObject { id: wifiPrefs
        property string category: "glass-settings-wifi"
        property string askJoin: "Notify"
        property string askHotspots: "Never"
        property bool _loaded: false
        Component.onCompleted: {
            askJoin = Backend.prefGet(category, "askJoin", askJoin)
            askHotspots = Backend.prefGet(category, "askHotspots", askHotspots)
            _loaded = true }
        onAskJoinChanged: if (_loaded) Backend.prefSet(category, "askJoin", askJoin)
        onAskHotspotsChanged: if (_loaded) Backend.prefSet(category, "askHotspots", askHotspots)
    }
    component Picker: Rectangle {
        id: pk
        property var options: []
        property string value: ""
        signal picked(string v)
        implicitWidth: pkText.implicitWidth + 34; implicitHeight: 28
        radius: 14; color: Theme.capsule
        border.color: Theme.hairline; border.width: 1
        Text { id: pkText; anchors.centerIn: parent
               anchors.horizontalCenterOffset: -6
               text: pk.value; color: Theme.text
               font.family: Theme.font; font.pixelSize: Theme.fontSize }
        GlassIcon { anchors.right: parent.right; anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    name: "chevron-down"; width: 11; height: 11
                    color: Theme.muted }
        MouseArea { anchors.fill: parent
            onClicked: pk.picked(pk.options[
                (pk.options.indexOf(pk.value) + 1) % pk.options.length]) }
    }
    onVisibleChanged: if (visible) Backend.refreshWifi(false)
    Component.onCompleted: if (visible) Backend.refreshWifi(false)
    Column { id: col; anchors.left: parent.left; anchors.right: parent.right
             anchors.leftMargin: 28; anchors.rightMargin: 28; y: 6; spacing: 22
        GroupedSection {
            Item { width: parent.width; implicitHeight: 74
                PaneIcon { pane: "Wi-Fi"; width: 34; height: 34; radius: 9
                           anchors.left: parent.left; anchors.leftMargin: 14
                           anchors.top: parent.top; anchors.topMargin: 14 }
                Column { anchors.left: parent.left; anchors.leftMargin: 60
                         anchors.right: parent.right; anchors.rightMargin: 76
                         anchors.top: parent.top; anchors.topMargin: 12
                         spacing: 2
                    Text { text: qsTr("Wi-Fi"); color: Theme.text
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize
                           font.weight: Font.DemiBold }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           text: qsTr("Set up Wi-Fi to wirelessly connect this computer to the internet. Turn on Wi-Fi, then choose a network to join.")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout } }
                GlassToggle { anchors.right: parent.right
                              anchors.rightMargin: 14
                              anchors.top: parent.top; anchors.topMargin: 14
                              on: Backend.wifiEnabled
                              onToggled: v => Backend.setWifiEnabled(v) }
                Rectangle { anchors.bottom: parent.bottom
                            anchors.left: parent.left; anchors.leftMargin: 14
                            anchors.right: parent.right
                            height: 1; color: Theme.separator } }
            Item { width: parent.width; implicitHeight: 44
                Row { anchors.left: parent.left; anchors.leftMargin: 14
                      anchors.verticalCenter: parent.verticalCenter
                      spacing: 8
                    Rectangle { width: 8; height: 8; radius: 4
                        anchors.verticalCenter: parent.verticalCenter
                        color: Backend.wifiEnabled ? "#34c759" : Theme.danger }
                    Text { text: !Backend.wifiStateKnown
                                 ? qsTr("Wi-Fi state unknown")
                                 : Backend.wifiBusy ? qsTr("Working…")
                                 : Backend.wifiEnabled
                                   ? qsTr("%1 network(s) found")
                                         .arg(Backend.wifiNetworks.length)
                                   : qsTr("Wi-Fi is off")
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.fontSize } }
                GlassButton { anchors.right: parent.right
                              anchors.rightMargin: 14
                              anchors.verticalCenter: parent.verticalCenter
                              label: root.showNetworks ? qsTr("Hide")
                                                       : qsTr("Details…")
                              onClicked: root.showNetworks = !root.showNetworks } } }
        GroupedSection {
            SettingsRow { label: qsTr("Ask to join networks")
                detail: qsTr("Known networks will be joined automatically")
                Picker { options: ["Notify", "Ask", "Off"]
                         value: wifiPrefs.askJoin
                         onPicked: v => wifiPrefs.askJoin = v } }
            SettingsRow { label: qsTr("Ask to join hotspots")
                detail: qsTr("Allow this computer to discover nearby personal hotspots")
                last: true
                Picker { options: ["Never", "Ask", "Automatic"]
                         value: wifiPrefs.askHotspots
                         onPicked: v => wifiPrefs.askHotspots = v } } }
        BackendError { message: Backend.wifiError }
        GroupedSection { title: qsTr("Nearby Networks")
            visible: Backend.wifiEnabled && root.showNetworks
            Repeater { model: Backend.wifiNetworks
                delegate: Column { id: net
                    required property var modelData
                    width: parent ? parent.width : 520
                    SettingsRow {
                        label: net.modelData.ssid.length > 0
                               ? net.modelData.ssid : qsTr("(hidden network)")
                        detail: qsTr("Signal %1%").arg(net.modelData.signal)
                                + (net.modelData.secured
                                   ? " · " + net.modelData.security
                                   : " · " + qsTr("Open"))
                                + (net.modelData.inUse ? " · " + qsTr("Connected") : "")
                        last: root.selectedSsid !== net.modelData.ssid
                        GlassIcon { visible: net.modelData.inUse; name: "check"
                            width: 15; height: 15; color: Theme.accent }
                        GlassIcon { visible: net.modelData.secured; name: "lock"
                            width: 14; height: 14; color: Theme.muted }
                        GlassIcon { name: "wifi"; width: 16; height: 16
                            color: net.modelData.signal >= 60 ? Theme.text
                                 : net.modelData.signal >= 35 ? Theme.muted
                                 : Theme.danger }
                        GlassButton {
                            visible: net.modelData.ssid.length > 0
                            label: net.modelData.inUse ? qsTr("Disconnect")
                                 : root.selectedSsid === net.modelData.ssid
                                   ? qsTr("Close") : qsTr("Join…")
                            enabled: !Backend.wifiBusy
                            onClicked: {
                                if (net.modelData.inUse) Backend.disconnectWifi()
                                else root.selectedSsid =
                                    root.selectedSsid === net.modelData.ssid
                                    ? "" : net.modelData.ssid
                            } } }
                    Row { visible: root.selectedSsid === net.modelData.ssid
                                   && !net.modelData.inUse
                          anchors.left: parent.left; anchors.leftMargin: 14
                          spacing: 8; height: visible ? 40 : 0
                        // Inline password field: GlassTextField has no echo
                        // mode, and a Wi-Fi password must not show in plain
                        // text on screen.
                        Rectangle { width: 220; height: 32; radius: 16
                            color: Theme.capsule; border.width: 1
                            border.color: pwInput.activeFocus ? Theme.accent : Theme.hairline
                            anchors.verticalCenter: parent.verticalCenter
                            TextInput { id: pwInput; anchors.fill: parent
                                anchors.leftMargin: 10; anchors.rightMargin: 10
                                verticalAlignment: TextInput.AlignVCenter; clip: true
                                echoMode: TextInput.Password
                                color: Theme.text; font.family: Theme.font
                                font.pixelSize: Theme.fontSize
                                onAccepted: joinButton.clicked() }
                            Text { visible: pwInput.text.length === 0
                                anchors.left: parent.left; anchors.leftMargin: 10
                                anchors.verticalCenter: parent.verticalCenter
                                text: net.modelData.secured ? qsTr("Password")
                                                            : qsTr("No password needed")
                                color: Theme.muted; font.family: Theme.font
                                font.pixelSize: Theme.fontSize } }
                        GlassButton { id: joinButton; label: qsTr("Join")
                            primary: true; enabled: !Backend.wifiBusy
                            anchors.verticalCenter: parent.verticalCenter
                            onClicked: {
                                Backend.connectWifi(net.modelData.ssid, pwInput.text)
                                pwInput.text = ""; root.selectedSsid = ""
                            } } } } } }
        Row { spacing: 10
            GlassButton { label: qsTr("Advanced…")
                          enabled: !Backend.wifiBusy
                          onClicked: { root.showNetworks = true
                                       Backend.refreshWifi(true) } }
            GlassButton { label: qsTr("Rescan"); enabled: !Backend.wifiBusy
                          onClicked: Backend.refreshWifi(true) } }
        Text { visible: Backend.wifiEnabled && !Backend.wifiBusy
                       && Backend.wifiNetworks.length === 0
               text: qsTr("No networks listed. Rescan, or check that a Wi-Fi adapter exists.")
               color: Theme.muted; font.family: Theme.font; font.pixelSize: Theme.subhead
               wrapMode: Text.WordWrap; width: parent.width } }
}
