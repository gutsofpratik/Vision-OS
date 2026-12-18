pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
import GlassSettings
// Real sound via wpctl (WirePlumber). Sliders settle on the volume
// wpctl confirms by re-reading; drags are debounced + coalesced in
// the backend so a drag does not spawn a process per pixel.
Flickable {
    id: root
    QtObject { id: sprefs
        property string category: "glass-settings-sound"
        property string alertSound: "Glass"
        property bool uiSounds: true
        property bool startupSound: true
        property bool _loaded: false
        Component.onCompleted: {
            alertSound = Backend.prefGet(category, "alertSound", alertSound)
            uiSounds = Backend.prefGet(category, "uiSounds", uiSounds)
            startupSound = Backend.prefGet(category, "startupSound", startupSound)
            _loaded = true }
        onAlertSoundChanged: if (_loaded) Backend.prefSet(category, "alertSound", alertSound)
        onUiSoundsChanged: if (_loaded) Backend.prefSet(category, "uiSounds", uiSounds)
        onStartupSoundChanged: if (_loaded) Backend.prefSet(category, "startupSound", startupSound)
    }    contentHeight: col.implicitHeight + 48; clip: true
    onVisibleChanged: if (visible) Backend.refreshSound()
    Component.onCompleted: if (visible) Backend.refreshSound()
    Connections { target: Backend
        function onSoundChanged() {
            if (Backend.outputVolume >= 0) outSlider.value = Backend.outputVolume
            if (Backend.inputVolume >= 0) inSlider.value = Backend.inputVolume
        } }
    Timer { id: outTimer; interval: 180
            onTriggered: Backend.setOutputVolume(outSlider.value) }
    Timer { id: inTimer; interval: 180
            onTriggered: Backend.setInputVolume(inSlider.value) }
    Column { id: col; anchors.left: parent.left; anchors.right: parent.right
             anchors.leftMargin: 28; anchors.rightMargin: 28; y: 6; spacing: 22
        GroupedSection { title: qsTr("Sound Effects")
            SettingsRow { label: qsTr("Alert sound")
                detail: sprefs.alertSound
                GlassSegmented {
                    options: [{ label: qsTr("Glass"), value: "Glass" },
                              { label: qsTr("Chime"), value: "Chime" },
                              { label: qsTr("None"), value: "None" }]
                    value: sprefs.alertSound
                    onChanged: v => sprefs.alertSound = v } }
            SettingsRow { label: qsTr("Play user interface sound effects")
                GlassToggle { on: sprefs.uiSounds
                    onToggled: v => sprefs.uiSounds = v } }
            SettingsRow { label: qsTr("Play sound on startup")
                detail: qsTr("Saved preferences; sound theme integration pending")
                last: true
                GlassToggle { on: sprefs.startupSound
                    onToggled: v => sprefs.startupSound = v } } }
        GroupedSection { title: qsTr("Output")
            SettingsRow { label: qsTr("Output volume")
                detail: Backend.outputVolume < 0 ? qsTr("Unknown — see below")
                      : qsTr("%1%").arg(Math.round(Backend.outputVolume * 100))
                        + (Backend.outputMuted ? " · " + qsTr("Muted") : "")
                GlassSlider { id: outSlider; from: 0; to: 1
                    value: Backend.outputVolume >= 0 ? Backend.outputVolume : 0
                    onMoved: outTimer.restart() } }
            SettingsRow { label: qsTr("Mute output"); last: true
                GlassToggle { on: Backend.outputMuted
                    onToggled: v => Backend.setOutputMuted(v) } } }
        GroupedSection { title: qsTr("Input")
            SettingsRow { label: qsTr("Input volume")
                detail: Backend.inputVolume < 0
                      ? qsTr("No input device found")
                      : qsTr("%1%").arg(Math.round(Backend.inputVolume * 100))
                        + (Backend.inputMuted ? " · " + qsTr("Muted") : "")
                GlassSlider { id: inSlider; from: 0; to: 1
                    value: Backend.inputVolume >= 0 ? Backend.inputVolume : 0
                    onMoved: inTimer.restart() } }
            SettingsRow { label: qsTr("Mute input"); last: true
                GlassToggle { on: Backend.inputMuted
                    onToggled: v => Backend.setInputMuted(v) } } }
        BackendError { message: Backend.soundError }
        GroupedSection { title: qsTr("Output Device")
            Repeater { model: Backend.soundSinks
                delegate: SettingsRow { id: sink
                    required property var modelData
                    label: sink.modelData.name
                    detail: sink.modelData.isDefault ? qsTr("Default output")
                                                     : qsTr("Click to make default")
                    GlassIcon { visible: sink.modelData.isDefault; name: "check"
                        width: 15; height: 15; color: Theme.accent }
                    GlassIcon { visible: !sink.modelData.isDefault
                        name: "chevron-right"; width: 13; height: 13
                        color: Theme.muted }
                    MouseArea { anchors.fill: parent
                        onClicked: if (!sink.modelData.isDefault)
                                       Backend.setDefaultSoundDevice(sink.modelData.id) } } } }
        GroupedSection { title: qsTr("Input Device")
            Repeater { model: Backend.soundSources
                delegate: SettingsRow { id: source
                    required property var modelData
                    label: source.modelData.name
                    detail: source.modelData.isDefault ? qsTr("Default input")
                                                       : qsTr("Click to make default")
                    GlassIcon { visible: source.modelData.isDefault; name: "check"
                        width: 15; height: 15; color: Theme.accent }
                    GlassIcon { visible: !source.modelData.isDefault
                        name: "chevron-right"; width: 13; height: 13
                        color: Theme.muted }
                    MouseArea { anchors.fill: parent
                        onClicked: if (!source.modelData.isDefault)
                                       Backend.setDefaultSoundDevice(source.modelData.id) } } } }
        GlassButton { label: Backend.soundBusy ? qsTr("Working…") : qsTr("Refresh")
                      enabled: !Backend.soundBusy
                      onClicked: Backend.refreshSound() } }
}
