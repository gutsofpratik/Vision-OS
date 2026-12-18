pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
import GlassSettings
// Real Bluetooth via bluetoothctl. No pairing agent UI yet: pairing
// that needs a confirmation code times out and says so exactly.
Flickable {
    id: root
    contentHeight: col.implicitHeight + 48; clip: true
    onVisibleChanged: if (visible) Backend.refreshBluetooth()
    Component.onCompleted: if (visible) Backend.refreshBluetooth()
    Column { id: col; anchors.left: parent.left; anchors.right: parent.right
             anchors.leftMargin: 28; anchors.rightMargin: 28; y: 6; spacing: 22
        GroupedSection { title: qsTr("Bluetooth")
            SettingsRow { label: qsTr("Bluetooth")
                detail: !Backend.bluetoothPowerKnown ? qsTr("State unknown — see below")
                      : Backend.bluetoothBusy ? qsTr("Working…")
                      : (Backend.bluetoothPowered ? qsTr("On") : qsTr("Off"))
                        + (Backend.bluetoothController.length > 0
                           ? " · " + Backend.bluetoothController : "")
                GlassToggle { on: Backend.bluetoothPowered
                    onToggled: v => Backend.setBluetoothPowered(v) } }
            SettingsRow { label: qsTr("Discoverable")
                detail: Backend.bluetoothDiscoverable
                        ? qsTr("Nearby devices can find this computer")
                        : qsTr("Hidden from nearby devices")
                GlassToggle { on: Backend.bluetoothDiscoverable
                    onToggled: v => Backend.setBluetoothDiscoverable(v) } }
            SettingsRow { label: qsTr("Scan for devices"); last: true
                detail: qsTr("Looks for nearby devices for 10 seconds")
                GlassButton { label: Backend.bluetoothBusy ? qsTr("Working…")
                                                           : qsTr("Scan")
                    enabled: !Backend.bluetoothBusy && Backend.bluetoothPowered
                    onClicked: Backend.scanBluetooth() } } }
        BackendError { message: Backend.bluetoothError }
        GroupedSection { title: qsTr("My Devices")
            Repeater { model: Array.from(Backend.bluetoothDevices).filter(d => d.paired)
                delegate: SettingsRow { id: dev
                    required property var modelData
                    label: dev.modelData.name
                    detail: dev.modelData.address
                            + (dev.modelData.connected ? " · " + qsTr("Connected")
                               : dev.modelData.paired ? " · " + qsTr("Paired")
                               : " · " + qsTr("Not paired"))
                    GlassButton {
                        visible: dev.modelData.connected
                        label: qsTr("Disconnect"); enabled: !Backend.bluetoothBusy
                        onClicked: Backend.bluetoothDeviceAction(
                                       "disconnect", dev.modelData.address) }
                    GlassButton {
                        visible: !dev.modelData.connected && dev.modelData.paired
                        label: qsTr("Connect"); enabled: !Backend.bluetoothBusy
                        onClicked: Backend.bluetoothDeviceAction(
                                       "connect", dev.modelData.address) }
                    GlassButton {
                        visible: !dev.modelData.paired
                        label: qsTr("Pair"); enabled: !Backend.bluetoothBusy
                        onClicked: Backend.bluetoothDeviceAction(
                                       "pair", dev.modelData.address) }
                    GlassButton {
                        visible: dev.modelData.paired
                        label: qsTr("Forget"); enabled: !Backend.bluetoothBusy
                        onClicked: Backend.bluetoothDeviceAction(
                                       "remove", dev.modelData.address) } } } }
        GroupedSection { title: qsTr("Nearby Devices")
            Repeater { model: Array.from(Backend.bluetoothDevices).filter(d => !d.paired)
                delegate: SettingsRow { id: near
                    required property var modelData
                    label: near.modelData.name
                    detail: near.modelData.address + " · " + qsTr("Not paired")
                    GlassButton { label: qsTr("Pair")
                        enabled: !Backend.bluetoothBusy
                        onClicked: Backend.bluetoothDeviceAction(
                                       "pair", near.modelData.address) } } } }
        Text { visible: !Backend.bluetoothBusy
                       && Backend.bluetoothDevices.length === 0
                       && Backend.bluetoothPowerKnown
               text: Backend.bluetoothPowered
                   ? qsTr("No devices known yet. Scan to discover nearby devices.")
                   : qsTr("Bluetooth is off. Turn it on to see devices.")
               color: Theme.muted; font.family: Theme.font; font.pixelSize: Theme.subhead
               wrapMode: Text.WordWrap; width: parent.width } }
}
