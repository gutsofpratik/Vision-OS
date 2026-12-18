pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
import GlassSettings
// Real screens (QScreen) + real backlights (/sys/class/backlight).
// Resolution/arrangement is NOT wired: that needs the KWin output
// backend, and this pane says so instead of faking a picker.
Flickable {
    id: root
    contentHeight: col.implicitHeight + 48; clip: true
    QtObject { id: dprefs
        property string category: "glass-settings-displays"
        property bool showAllResolutions: false
        property string colourProfile: "Glass Display"
        property bool nightShift: false
        property bool trueTone: true
        property bool _loaded: false
        Component.onCompleted: {
            showAllResolutions = Backend.prefGet(category, "showAllResolutions", showAllResolutions)
            colourProfile = Backend.prefGet(category, "colourProfile", colourProfile)
            nightShift = Backend.prefGet(category, "nightShift", nightShift)
            trueTone = Backend.prefGet(category, "trueTone", trueTone)
            _loaded = true }
        onShowAllResolutionsChanged: if (_loaded) Backend.prefSet(category, "showAllResolutions", showAllResolutions)
        onColourProfileChanged: if (_loaded) Backend.prefSet(category, "colourProfile", colourProfile)
        onNightShiftChanged: if (_loaded) Backend.prefSet(category, "nightShift", nightShift)
        onTrueToneChanged: if (_loaded) Backend.prefSet(category, "trueTone", trueTone)
    }
    onVisibleChanged: if (visible) Backend.refreshDisplay()
    Component.onCompleted: if (visible) Backend.refreshDisplay()
    // Debounced brightness write; after it lands the backend re-reads
    // sysfs and the replaced model recreates the slider at the
    // confirmed value.
    Timer { id: brightTimer; interval: 180
        property string deviceName: ""
        property real fraction: 0
        function schedule(name, v) { deviceName = name; fraction = v; restart() }
        onTriggered: Backend.setBrightness(deviceName,
                                           Math.round(fraction * 100)) }
    Column { id: col; anchors.left: parent.left; anchors.right: parent.right
             anchors.leftMargin: 28; anchors.rightMargin: 28; y: 6; spacing: 22
        // Screen preview cards: quiet monitor picture + name + mode.
        Flow { width: parent.width; spacing: 18
            Repeater { model: Backend.screens
                delegate: Column { id: card
                    required property var modelData
                    spacing: 7
                    Rectangle { width: 196; height: 118; radius: 12; clip: true
                        gradient: Gradient {
                            GradientStop { position: 0; color: "#2b3a67" }
                            GradientStop { position: 0.55; color: "#5b7fc4" }
                            GradientStop { position: 1; color: "#c8a2c8" } }
                        border.color: card.modelData.primary ? Theme.accent
                                                             : Theme.hairline
                        border.width: card.modelData.primary ? 2 : 1
                        Rectangle { x: 14; y: 12; width: 52; height: 94; radius: 8
                            color: Qt.rgba(1,1,1,0.20)
                            border.color: Qt.rgba(1,1,1,0.35); border.width: 1 }
                        Rectangle { anchors.bottom: parent.bottom
                            anchors.bottomMargin: 14
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: 92; height: 22; radius: 11
                            color: Qt.rgba(1,1,1,0.28)
                            border.color: Qt.rgba(1,1,1,0.4); border.width: 1 } }
                    Text { anchors.horizontalCenter: parent.horizontalCenter
                        text: card.modelData.name
                              + (card.modelData.primary
                                 ? " · " + qsTr("Main") : "")
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.fontSize
                        font.weight: Font.DemiBold }
                    Text { anchors.horizontalCenter: parent.horizontalCenter
                        text: qsTr("%1 × %2 @ %3 Hz").arg(card.modelData.width)
                                  .arg(card.modelData.height)
                                  .arg(card.modelData.refreshHz)
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.callout } } } }
        GroupedSection { title: qsTr("Screens")
            Repeater { model: Backend.screens
                delegate: SettingsRow { id: scr
                    required property var modelData
                    label: scr.modelData.name
                           + (scr.modelData.primary ? " · " + qsTr("Main") : "")
                    detail: qsTr("%1 × %2 @ %3 Hz").arg(scr.modelData.width)
                                .arg(scr.modelData.height)
                                .arg(scr.modelData.refreshHz)
                                + (scr.modelData.scale > 1
                                   ? qsTr(" · %1× scale").arg(scr.modelData.scale) : "") } } }
        GroupedSection { title: qsTr("Brightness")
            visible: Backend.backlights.length > 0
            Repeater { model: Backend.backlights
                delegate: SettingsRow { id: light
                    required property var modelData
                    label: light.modelData.name
                    detail: qsTr("%1%").arg(light.modelData.percent)
                            + (light.modelData.writable ? ""
                               : " · " + qsTr("not writable by your user"))
                    GlassSlider { from: 0.01; to: 1
                        value: light.modelData.percent / 100
                        onMoved: v => brightTimer.schedule(light.modelData.name, v) }
                    } } }
        BackendError { message: Backend.displayError }
        Text { visible: Backend.backlights.length === 0
               text: qsTr("This display has no brightness control here. Desktop monitors are usually adjusted on the monitor itself.")
               color: Theme.muted; font.family: Theme.font; font.pixelSize: Theme.subhead
               wrapMode: Text.WordWrap; width: parent.width }
        GroupedSection { title: qsTr("Resolution")
            SettingsRow { label: qsTr("Show all resolutions")
                detail: qsTr("Changing resolution needs the compositor backend — not available yet")
                last: true
                GlassToggle { on: dprefs.showAllResolutions
                    onToggled: v => dprefs.showAllResolutions = v } } }
        GroupedSection { title: qsTr("Colour")
            SettingsRow { label: qsTr("Colour profile")
                detail: dprefs.colourProfile
                GlassSegmented {
                    options: [{ label: qsTr("Glass"), value: "Glass Display" },
                              { label: qsTr("sRGB"), value: "sRGB" },
                              { label: qsTr("P3"), value: "Display P3" }]
                    value: dprefs.colourProfile
                    onChanged: v => dprefs.colourProfile = v } }
            SettingsRow { label: qsTr("Night Shift")
                detail: qsTr("Saved preference; compositor integration pending")
                GlassToggle { on: dprefs.nightShift
                    onToggled: v => dprefs.nightShift = v } }
            SettingsRow { label: qsTr("True Tone")
                detail: qsTr("Saved preference; sensor integration pending")
                last: true
                GlassToggle { on: dprefs.trueTone
                    onToggled: v => dprefs.trueTone = v } } }
        Text { text: qsTr("Resolution and arrangement aren't available yet.")
               color: Theme.muted; font.family: Theme.font; font.pixelSize: Theme.subhead
               wrapMode: Text.WordWrap; width: parent.width }
        GlassButton { label: Backend.displayBusy ? qsTr("Working…") : qsTr("Refresh")
                      enabled: !Backend.displayBusy
                      onClicked: Backend.refreshDisplay() } }
}
