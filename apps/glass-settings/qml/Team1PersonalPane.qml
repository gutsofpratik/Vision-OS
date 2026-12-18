
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassSettings
// Team1 Personal: General, Accessibility, Appearance, Menu Bar, Desktop & Dock, Displays, Search, Wallpaper, Notifications.
// Grouped inset mac grammar: hero card, floating grouped cards,
// 13px Inter, hairline separators, blue-ON toggles, pickers,
// subpages with interruptible slide. Real backend rows call only
// existing Backend invokables; everything else persists via
// Backend.prefGet/prefSet and is labelled backend-pending in its
// detail — no row fakes an effect.
Flickable {
    id: root
    property string pane: "General"
    property string sub: ""
    property int prefRev: 0 // bumped on prefSet so row values re-read
    property string subTitle: ""
    property var stack: []
    property bool helpOpen: false
    property bool qaApplied: false
    readonly property var generalTitles: {"about": "About", "update": "Software Update",
        "storage": "Storage", "warranty": "Vision Care & Warranty",
        "handoff": "Nearby Sharing & Continuity", "autofill": "AutoFill & Passwords",
        "datetime": "Date & Time", "language": "Language & Region",
        "login-items": "Login Items & Extensions", "sharing": "Sharing",
        "startup-disk": "Startup Disk", "backup": "Backup",
        "transfer": "Transfer or Reset", "profiles": "Device Management",
        "dictionary": "Dictionary"}
    function applyQa() {
        if (root.qaApplied) return
        root.qaApplied = true
        var qa = Backend.initialSub.length > 0 ? Backend.initialSub
                 : Backend.prefGet("qa", "general-sub", "")
        if (qa.length > 0 && root.subpages[qa]) {
            root.sub = qa
            root.subTitle = root.generalTitles[qa]
                || (Backend.initialSubTitle.length > 0
                    ? Backend.initialSubTitle : qa)
        }
    }
    contentHeight: col.implicitHeight + 48; clip: true
    boundsBehavior: Flickable.DragAndOvershootBounds
    flickDeceleration: 2200; maximumFlickVelocity: 4200
    readonly property var pages: {"General": [["", [["About", "", "nav", "", "", "about", "display", "#8e8e93"], ["Software Update", "", "nav", "", "", "update", "gear", "#8e8e93"], ["Storage", "", "nav", "", "", "storage", "disk", "#8e8e93"]]], ["", [["Vision Care & Warranty", "", "nav", "", "", "warranty", "heart", "#ff3b30"]]], ["", [["Nearby Sharing & Continuity", "", "nav", "", "", "handoff", "radio", "#0a84ff"]]], ["", [["AutoFill & Passwords", "", "nav", "", "", "autofill", "lock", "#636366"], ["Date & Time", "", "nav", "", "", "datetime", "calendar", "#0a84ff"], ["Language & Region", "", "nav", "", "", "language", "globe", "#0a84ff"], ["Login Items & Extensions", "", "nav", "", "", "login-items", "list", "#8e8e93"], ["Sharing", "", "nav", "", "", "sharing", "share", "#0a84ff"], ["Startup Disk", "", "nav", "", "", "startup-disk", "disk", "#636366"], ["Backup", "", "nav", "", "", "backup", "repeat", "#30b0c7"], ["Transfer or Reset", "", "nav", "", "", "transfer", "refresh", "#8e8e93"], ["Device Management", "", "nav", "", "", "profiles", "privacy", "#636366"], ["Dictionary", "", "nav", "", "", "dictionary", "note", "#5e5ce6"]]]], "Accessibility": [["Vision", [["Screen reader", "Spoken interface for the whole system · Saved preference · backend pending", "toggle", "accessibility-screen-reader", false, ""], ["Zoom…", "Magnify the screen with keyboard or scroll", "nav", "", "", "a11y-zoom"], ["Hover text", "Show large text while hovering with a modifier key · Saved preference · backend pending", "toggle", "accessibility-hover-text", false, ""], ["Display…", "Contrast, colour, motion and pointer", "nav", "", "", "a11y-display"], ["Spoken Content…", "Speak selection and typing feedback", "nav", "", "", "a11y-speech"], ["Audio descriptions", "Play descriptions when available · Saved preference · backend pending", "toggle", "accessibility-audio-descriptions", false, ""]]], ["Hearing", [["Captions…", "Caption style and live captions", "nav", "", "", "a11y-captions"], ["Flash the screen for alerts", "Saved preference · backend pending", "toggle", "accessibility-flash-the-screen-for-alerts", false, ""], ["Mono audio", "Saved preference · backend pending", "toggle", "accessibility-mono-audio", false, ""], ["Balance", "Left–right audio balance · Saved preference · backend pending", "slider", "accessibility-balance", 0.5, ""], ["Headphone accommodations", "Saved preference · backend pending", "toggle", "accessibility-headphone-accommodations", false, ""]]], ["Motor", [["Voice control", "Control this computer with your voice · Saved preference · backend pending", "toggle", "accessibility-voice-control", false, ""], ["Keyboard…", "Sticky Keys, Slow Keys and full keyboard access", "nav", "", "", "a11y-keyboard"], ["Pointer Control…", "Mouse keys, dwell and alternative pointers", "nav", "", "", "a11y-pointer"], ["Switch control", "Saved preference · backend pending", "toggle", "accessibility-switch-control", false, ""]]], ["General", [["Accessibility Shortcut…", "Quickly turn features on or off", "nav", "", "", "a11y-shortcut"], ["Per-app settings", "Different accessibility settings per app", "info", "", "Backend pending", ""], ["Type to speak", "Saved preference · backend pending", "toggle", "accessibility-type-to-speak", false, ""]]]], "Appearance": [["Theme", [["Text highlight colour", "Saved preference · backend pending", "picker", "appearance-text-