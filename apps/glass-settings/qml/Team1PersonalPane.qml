
import QtQuick
import QtQuick.Window
import QtQuick.Layouts
import QtQuick.Shapes
import QtQuick.Dialogs
import GlassUI
import GlassSettings
// Team1 Personal: General, Accessibility, Appearance, Menu Bar, Desktop & Dock, Displays, Search, Wallpaper, Notifications.
// Grouped inset mac grammar: hero card, floating grouped cards,
// 13px Inter, hairline separators, blue-ON toggles, pickers,
// subpages with interruptible slide. Real backend rows call
// Backend / PersonalInput invokables or shared-store keys the shell
// consumes; everything else persists via
// Backend.prefGet/prefSet and is labelled backend-pending in its
// detail — no row fakes an effect.
Flickable {
    id: root
    // batch1022 F10: mirror the whole pane under RTL locales
    // (anchors flip; chevrons rotate at their sites).
    LayoutMirroring.enabled:
        Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    property string pane: "General"
    property string sub: ""
    property int prefRev: 0
    property double _lastRefreshMs: 0 // bumped on prefSet so row values re-read
    // Wallpaper (shared store, common/glasswallpaper.h): the shell
    // desktop + lock screen render exactly these keys, live.
    property string wpError: ""
    property string wpTarget: "desktop" // desktop | lock (file picker)
    function wpGet(key, fallback) {
        var rev = root.prefRev
        return Backend.sharedGet("wallpaper/" + key, fallback)
    }
    function wpSet(key, value) {
        Backend.sharedSet("wallpaper/" + key, value)
        // Built-in / lockSame picks: the SDDM greeter mirror
        // must follow the effective lock picture too.
        Backend.syncGreeterWallpaper()
        root.wpError = ""
        root.prefRev++
    }
    function wpBool(key, fallback) {
        var v = root.wpGet(key, "")
        return v === "" || v === undefined || v === null ? fallback
            : (v === true || v === "true" || v === 1 || v === "1")
    }
    function wpDark() {
        var variant = String(root.wpGet("variant", "auto"))
        return variant === "dark" || (variant !== "light" && Theme.dark)
    }
    function wpSource(which) {
        var id = String(root.wpGet(which + "Id", "first-light"))
        if (id === "custom") {
            var path = String(root.wpGet(which + "Custom", ""))
            return Theme.fileUrl(path)
        }
        var list = Backend.wallpaperBuiltins()
        for (var i = 0; i < list.length; ++i)
            if (list[i].id === id)
                return root.wpDark() ? list[i].darkUrl : list[i].lightUrl
        return list.length > 0
            ? (root.wpDark() ? list[0].darkUrl : list[0].lightUrl) : ""
    }
    function wpName(which) {
        var id = String(root.wpGet(which + "Id", "first-light"))
        if (id === "custom") return qsTr("Your picture")
        var list = Backend.wallpaperBuiltins()
        for (var i = 0; i < list.length; ++i)
            if (list[i].id === id) return list[i].name
        return qsTr("First Light")
    }
    // batch1022 F4: file-dialog URL -> local path. A literal
    // "%" in a name must not throw in decodeURIComponent, and
    // file://host/path is not a local path (empty -> the
    // backend reports it visibly, never a silent no-op).
    function localPathFromUrl(url) {
        var s = String(url)
        if (s.indexOf("file://") !== 0) return s
        var rest = s.slice(7)
        var path
        if (rest.charAt(0) === "/") path = rest
        else {
            var slash = rest.indexOf("/")
            if (slash < 0) return ""
            var host = rest.slice(0, slash)
            if (host !== "" && host !== "localhost") return ""
            path = rest.slice(slash)
        }
        try { return decodeURIComponent(path) }
        catch (e) { return path }
    }
    // batch1022 F5: real calendar date, backend's year range.
    function validManualDate(text) {
        var m = /^(\d{4})-(\d{2})-(\d{2}) (\d{2}):(\d{2})(?::(\d{2}))?$/
            .exec(String(text).trim())
        if (!m) return false
        var y = +m[1], mo = +m[2], d = +m[3]
        var h = +m[4], mi = +m[5], se = m[6] ? +m[6] : 0
        if (y < 2000 || y > 2100) return false
        var dt = new Date(y, mo - 1, d, h, mi, se)
        return dt.getFullYear() === y && dt.getMonth() === mo - 1
            && dt.getDate() === d && dt.getHours() === h
            && dt.getMinutes() === mi && dt.getSeconds() === se
    }
    // batch1022 F6: one Tab stop per radio group; arrows move
    // selection + focus among siblings exposing pick().
    function stepRadio(item, dir, vertical) {
        if (!item || !item.parent) return
        if (!vertical
                && Qt.application.layoutDirection === Qt.RightToLeft)
            dir = -dir
        var sib = []
        var kids = item.parent.children
        for (var i = 0; i < kids.length; ++i)
            if (typeof kids[i].pick === "function") sib.push(kids[i])
        var idx = sib.indexOf(item)
        if (idx < 0 || sib.length === 0) return
        var n = sib[(idx + dir + sib.length) % sib.length]
        n.pick(); n.forceActiveFocus()
    }
    // Checklist VPN row writes the shared vpn key (T1Row
    // sharedKey); tiles/reset must use the same key.
    function menuSharedKey(key) {
        return key === "menu-bar-vpn"
            ? "vpn-show-vpn-status-in-menu-bar" : key
    }
    property string subTitle: ""
    property string pendingRestore: "" // snapshot label awaiting confirm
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

    // Tabbing rows walked focus below the Flickable fold, clipped
    // and invisible; reveal the focused control (Clock grammar).
    Connections { target: root.Window.window
        function onActiveFocusItemChanged() {
            var item = root.Window.window
                       ? root.Window.window.activeFocusItem : null
            if (!item || !root.visible) return
            for (var n = item; n; n = n.parent)
                if (n === col) {
                    var y = item.mapToItem(col, 0, 0).y
                    if (y < root.contentY)
                        root.contentY = Math.max(0, y - 8)
                    else if (y + item.height
                             > root.contentY + root.height)
                        root.contentY = y + item.height
                                        - root.height + 8
                    return
                }
        } }
    boundsBehavior: Flickable.StopAtBounds
    flickDeceleration: 6000; maximumFlickVelocity: 1400
    // Native scroll (Pratik, told 3x -- Dec 22): interactive
    // Flickable like Files, wheel + drag + flick from Qt itself.
    // The old interactive:false + custom WheelHandler killed drag
    // scroll by design and its delta maths clamped dead on
    // Wayland/VMware. pressDelay lets a drag steal from rows
    // before they press; a plain tap still clicks the row.
    flickableDirection: Flickable.VerticalFlick
    pressDelay: 50

    readonly property var pages: {"General":[["",[["About","","nav","","","about","display","#8e8e93"],["Software Update","","nav","","","update","gear","#8e8e93"],["Storage","","nav","","","storage","disk","#8e8e93"]]],["",[["Vision Care & Warranty","","nav","","","warranty","heart","#ff3b30"]]],["",[["Nearby Sharing & Continuity","","nav","","","handoff","radio","#0a84ff"]]],["",[["AutoFill & Passwords","","nav","","","autofill","lock","#636366"],["Date & Time","","nav","","","datetime","calendar","#0a84ff"],["Language & Region","","nav","","","language","globe","#0a84ff"],["Login Items & Extensions","","nav","","","login-items","list","#8e8e93"],["Sharing","","nav","","","sharing","share","#0a84ff"],["Startup Disk","","nav","","","startup-disk","disk","#636366"],["Backup","","nav","","","backup","repeat","#30b0c7"],["Transfer or Reset","","nav","","","transfer","refresh","#8e8e93"],["Device Management","","nav","","","profiles","privacy","#636366"],["Dictionary","","nav","","","dictionary","note","#5e5ce6"]]],["Default Apps",[["Default web browser","Links open in this browser · xdg-settings","defaultApp","browser","",""],["Default mail app","Mail links open in this app · xdg-mime","defaultApp","mail","",""],["Default file manager","Folders open in this app · xdg-mime","defaultApp","fileManager","",""]]]],"Accessibility":[["Vision",[["Screen Reader","Spoken feedback for everything on screen","nav","","","a11y-screenreader","accessibility","#0a84ff"],["Zoom","Magnify the screen with keyboard or scroll","nav","","","a11y-zoom","search","#0a84ff"],["Hover Text","Show text large while hovering","nav","","","a11y-hover","eye","#0a84ff"],["Display","Contrast, colour and pointer","nav","","","a11y-display","display","#0a84ff"],["Motion","Reduce motion and flashing lights","nav","","","a11y-motion","play","#0a84ff"],["Read & Speak","Speak selection, typing feedback and typed text","nav","","","a11y-speech","sound","#0a84ff"],["Audio Descriptions","Spoken descriptions for photos and media","nav","","","a11y-audiodesc","headphones","#0a84ff"]]],["Hearing",[["Audio","Flash alerts, mono audio, balance and headphones","nav","","","a11y-audio","headphones","#5e5ce6"],["Captions","Caption style and live captions","nav","","","a11y-captions","note","#5e5ce6"]]],["Motor",[["Voice Control","Control this computer with your voice","nav","","","a11y-voice","mic","#30b0c7"],["Keyboard","Sticky Keys, Slow Keys and full keyboard access","nav","","","a11y-keyboard","keyboard","#30b0c7"],["Pointer Control","Mouse keys, dwell and alternative pointers","nav","","","a11y-pointer","cursor-click","#30b0c7"],["Switch Control","Scan controls and press Space to choose","nav","","","a11y-switch","control-centre","#30b0c7"]]],["General",[["Accessibility Shortcut","Quickly turn features on or off","nav","","","a11y-shortcut","accessibility","#636366"],["Per-App Settings","Window rules applied per app","nav","","","a11y-perapp","grid","#636366"]]]],"Appearance":[["Theme",[["Text highlight colour","","realPicker","textHighlight",["Automatic","Accent","Graphite"],""],["Icon & widget style","","picker","appearance-icon-widget-style",["Default","Dark","Clear","Tinted"],""],["Folder colour","","picker","appearance-folder-colour",["Automatic","Accent","Graphite"],""]]],["Windows",[["Sidebar icon size","","picker","appearance-sidebar-icon-size",["Medium","Small","Large"],""],["Tint windows with wallpaper colour","Glass takes on the colour of your wallpaper","toggle","appearance-tint-windows-with-wallpaper-colour",true,""],["Show scroll bars","When scroll bars appear","picker","appearance-show-scroll-bars",["Automatic","When scrolling","Always"],""],["Click in the scroll bar to","","picker","appearance-click-in-the-scroll-bar-to",["Jump to the next page","Jump to the spot that's clicked"],""]]]],"Menu Bar":[["Menu Bar",[["Automatically hide and show the menu bar","Bar slides away; hover the top edge to reveal it","picker","menu-bar-automatically-hide-and-show-the-menu-bar",["Always","On Desktop Only","In Full Screen Only","Never"],""],["Show menu bar background","Off keeps the top bar fully transparent over the wallpaper","toggle","menu-bar-show-menu-bar-background",false,""],["Recent documents, applications and servers","How many recent items menus show","realPicker","recentMax",["0","5","10","20"],""]]],["Menu Bar Controls",[["Add Controls…","Choose controls for Control Centre and the menu bar","nav","","","sheet:add-controls"],["Clock Options…","Clock style, date, seconds and announcements","nav","","","sheet:clock-options"]]],["Controls",[["Wi-Fi","","check","menu-bar-wi-fi",true,""],["Bluetooth","","check","menu-bar-bluetooth",true,""],["Nearby Sharing","Sharing icon in the menu bar","check","menu-bar-airdrop-nearby-sharing",false,""],["Focus","Focus mode name in the menu bar while a Focus is on","check","menu-bar-focus",true,""],["Stage Manager","Stage icon in the menu bar","check","menu-bar-stage-manager",false,""],["Screen Mirroring","Mirroring icon in the menu bar","check","menu-bar-screen-mirroring",false,""],["Display","Brightness control in the menu bar","check","menu-bar-display",false,""],["Sound","","check","menu-bar-sound",true,""],["Now Playing","Music icon while media plays","check","menu-bar-now-playing",true,""],["Accessibility shortcuts","Accessibility icon in the menu bar","check","menu-bar-accessibility-shortcuts",false,""],["Battery","","check","menu-bar-battery",true,""],["Show battery percentage","","toggle","menu-bar-show-battery-percentage",true,""],["Spotlight","","check","menu-bar-search",true,""],["VPN","VPN pill in the menu bar while a VPN is active","check","menu-bar-vpn",false,""],["Backup","Backup icon in the menu bar","check","menu-bar-time-machine-backup",false,""],["Fast user switching menu","User menu at the right of the menu bar","picker","menu-bar-fast-user-switching-menu",["Icon","Full name","Account name","Off"],""],["Show when active","When Active shows the user menu only while another session is signed in","picker","menu-bar-show-when-active",["Always","When Active","Never"],""],["Timer","Timer in the menu bar while a timer runs","check","menu-bar-timer",false,""],["Weather","Weather in the menu bar","check","menu-bar-weather",false,""],["Reset Control Centre…","Restore the default menu bar controls","action","","","reset-menu-controls"]]]],"Desktop & Dock":[["Dock",[["Size","Small to Large · applied live","slider","desktop-dock-size",0.5,""],["Magnification","","toggle","desktop-dock-magnification",true,""],["Magnification amount","Small to Large while Magnification is on","slider","desktop-dock-magnification-amount",0.5,""],["Position on screen","Bottom, left or right edge · applied live","picker","desktop-dock-position-on-screen",["bottom","left","right"],""],["Minimized window animation","Effect when a window minimises","realPicker","minimiseEffect",["Genie","Scale"],""],["Double-click a window's title bar to","KWin title-bar action · kwinrc","realPicker","titlebarDblClick",["Zoom","Minimise","Do Nothing"],""],["Minimise windows into application icon","Clicking the front app’s Dock icon minimises its window into the icon; click again to bring it back · enforced by the Dock","toggle","desktop-dock-minimise-windows-into-application-icon",false,""],["Automatically hide and show the Dock","Space stays reserved for now","toggle","desktop-dock-automatically-hide-and-show-the-dock",false,""],["Animate opening applications","Bounce the Dock icon while an app opens, applied live","toggle","desktop-dock-animate-opening-applications",true,""],["Show indicators for open applications","","toggle","desktop-dock-show-indicators-for-open-applications",true,""],["Show suggested and recent apps in Dock","Recent apps you launched appear after the pinned Dock apps, applied live","toggle","desktop-dock-show-suggested-and-recent-apps-in-dock",true,""]]],["Desktop & Stage Manager",[["Show items in Stage Manager","Downloads and Trash in the Stage Manager strip · applied live","check","desktop-dock-show-items-in-stage-manager",false,""],["Click wallpaper to show desktop","Clicking the empty desktop reveals it · enforced by the shell","picker","desktop-dock-click-wallpaper-to-reveal-desktop",["Always","Only in Stage Manager","Never"],""],["Stage Manager","Recent-apps strip on the desktop edge · enforced by the shell, applied live","toggle","desktop-dock-stage-manager",false,""],["Show recent apps in Stage Manager","Recently launched apps in the Stage Manager strip · applied live","toggle","desktop-dock-show-recent-apps-in-stage-manager",true,""],["Show windows from an application","Window switcher shows every window or one per application · kwinrc [TabBox]","realPicker","showWindowsMode",["All at Once","One at a Time"],""]]],["Widgets",[["Show widgets on Desktop","Menu bar widgets panel","check","desktop-dock-show-widgets-on-desktop",true,""],["Show widgets in Stage Manager","Clock and battery card in the Stage strip · applied live","check","desktop-dock-show-widgets-in-stage-manager",false,""],["Dim widgets on desktop","Widgets panel dimming in the shell, applied live","picker","desktop-dock-dim-widgets-on-desktop",["Automatically","Always","Never"],""]]],["Windows",[["Prefer tabs when opening documents","Folders opened from other apps open in a new tab · Dolphin (dolphinrc)","realToggle","preferTabs","",""],["Close windows when quitting an application","Start with an empty session instead of restoring windows · ksmserverrc, next sign-in","realToggle","closeWindowsOnQuit","",""],["Tile windows by dragging to screen edges","KWin electric-border tiling · kwinrc","realToggle","tiling","",""],["Hold Option while dragging to tile","Edge tiling only while Option is held · enforced by the shell (KWin tiling follows Option)","toggle","desktop-dock-hold-option-while-dragging-to-tile",false,""],["Tiled windows have margins","8px gap around tiled windows · kwinrc [Tiling] padding","realToggle","tiledMargins","",""]]],["Mission Control",[["Automatically rearrange Spaces based on most recent use","Switching Spaces goes to your most recently used Space first · enforced by the shell (KWin’s own Space order is unchanged)","toggle","desktop-dock-automatically-rearrange-spaces-based-on-most-recent-use",true,""],["When switching to an application, switch to a Space with open windows","Window switcher includes windows from every Space and switches to theirs","realToggle","switchToSpace","",""],["Group windows by application","KWin groups similar windows into one tabbed window ·  [Windows]","realToggle","groupWindows","",""],["Displays have separate Spaces","Each display switches Spaces independently · KWin per-output virtual desktops (6.7+; older KWin ignores this)","realToggle","separateSpaces","",""],["Hot Corners…","Actions for each screen corner","nav","","","sheet:hot-corners"],["Mission Control shortcut","Mission Control binding · kglobalshortcutsrc","realInfo","overviewShortcut","",""],["Shortcuts…","Keyboard shortcuts for Mission Control and Spaces","nav","","","sheet:shortcuts","keyboard","#636366"]]]],"Displays":[["Resolution & Refresh",[["Display","Live outputs from KScreen below — resolution, refresh, scale, rotation, HDR and mirroring apply immediately","realInfo","displaySummary","",""]]],["Comfort",[["Night Shift…","Warmer colours after dark","nav","","","night-shift"],["True Tone","Ambient-light sensor sets the display white point via KWin NightColor · overrides Night Shift while on, no sensor means no change · enforced by the shell","toggle","displays-true-tone",true,""],["Automatically adjust brightness","Ambient-light sensor drives brightness when one is present · enforced by the shell","toggle","displays-automatically-adjust-brightness",true,""]]],["Arrangement & Advanced",[["Arrangement","Position and mirroring are set per display below","info","","",""],["Allow resolution changes from the menu bar","Menu-bar Display icon lists resolutions (kscreen) · show the icon in Menu Bar settings · enforced by the shell","toggle","displays-allow-resolution-changes-from-the-menu-bar",false,""]]]],"Search":[["Suggestions",[["Show related content","Same-category apps as your top hit appear as Related in Search, applied live","toggle","search-show-related-content",true,""],["Show search history","Recent searches in Search, applied live · turning off clears them","toggle","search-show-search-history",true,""],["Help improve Search","Search runs on this computer · no usage data is sent, so there is nothing to share","info","","Off — nothing sent",""],["Clipboard history in Search","Copied text in Search results, applied live · turning off clears it","toggle","search-clipboard-history-in-search",true,""]]],["Results From",[["Applications","Show apps in Search results, applied live","check","search-applications",true,""],["Files and folders","Show files and folders in Search results, applied live","check","search-files-and-folders",true,""],["System settings","Show Settings panes in Search results, applied live","check","search-system-settings",true,""],["Clipboard history","Show copied text in Search results, applied live","check","search-clipboard-history",true,""],["Contacts","Contacts appear in Search results, applied live","check","search-contacts",true,""],["Calendar events","Events from Calendar appear in Search, applied live","check","search-calendar-events",true,""],["Mail and messages","Mail drafts and Messages conversations in Search, applied live","check","search-mail-and-messages",false,""],["Web suggestions","A Search row that opens a web search in your default browser · nothing is sent until you choose it","check","search-web-suggestions",false,""],["Calculator and conversions","Show calculator results in Search, applied live","check","search-calculator-and-conversions",true,""],["Dictionary definitions","Your Dictionary words and definitions in Search, applied live","check","search-dictionary-definitions",true,""]]],["Search Privacy",[["Private folders…","Excluded from Baloo/Dolphin file search · choose a folder to add or remove it · Vision Search does not use the Baloo index","action","","","private-folder"],["Search encrypted volumes","Also search mounted encrypted and removable volumes in Search, applied live","toggle","search-search-encrypted-volumes",false,""],["Rebuild search index","Purge the Baloo file index (balooctl6) · Dolphin search re-indexes in the background","action","","","rebuild-index"]]],["Keyboard",[["Show Search shortcut","KRunner search binding · kglobalshortcutsrc","realInfo","searchShortcut","",""],["Show Finder search window","Search shortcut · kglobalshortcutsrc (KRunner)","realInfo","searchShortcut","",""]]]],"Wallpaper":[["Collection",[["Collection…","Shuffle wallpapers and change schedule","nav","","","wallpaper-col"]]],["Screen Saver",[["Screen Saver…","Saver style and clock","nav","","","screensaver"],["Start screen saver when inactive","Never disables automatic locking","realPicker","screenSaverIdle",["Never","5 minutes","10 minutes","20 minutes"],""],["Clock appearance","Lock screen clock style, applied live","picker","lock-screen-clock-appearance",["Glass","Bold","Thin"],""]]]],"Notifications":[["Show Previews",[["Show previews","When notification previews show their content · enforced by the shell","sharedPicker","notifications-show-previews",["When unlocked","Always","Never"],""],["Hide previews while screen sharing","Notification bodies are hidden while a screencast, mirror or remote-desktop session is active · enforced by the shell","sharedToggle","notifications-hide-previews-while-screen-sharing",true,""]]],["Allow Notifications",[["When the display is sleeping","Allow banners while the display sleeps; off holds them until wake, enforced by the shell","sharedToggle","notifications-when-the-display-is-sleeping",false,""],["When the screen is locked","Show notifications on the Lock Screen · enforced by the shell","sharedToggle","notifications-when-the-screen-is-locked",true,""],["When mirroring or sharing the display","Allow banners while mirroring or sharing; off holds them until sharing ends · enforced by the shell","sharedToggle","notifications-when-mirroring-or-sharing-the-display",false,""]]],["Summaries",[["Scheduled summary","Less urgent banners held and delivered together at the scheduled hour, enforced by the shell","sharedToggle","notifications-scheduled-summary",false,""],["Summary schedule","How often held banners deliver together · enforced by the shell","sharedPicker","notifications-summary-schedule",["Every hour","Every 2 hours","Every 4 hours"],""]]]]}
    readonly property var subpages: {"about":[["",[["Name","","realInfo","hostname","",""],["Processor","","realInfo","processor","",""],["Graphics","","realInfo","graphics","",""],["Memory","","realInfo","memory","",""],["Display","","realInfo","displaySummary","",""],["Storage","","realInfo","storageSummary","",""]]],["",[["Operating system","","realInfo","os","",""],["Kernel","","realInfo","kernel","",""],["Architecture","","realInfo","arch","",""],["Qt version","","realInfo","qt","",""],["Uptime","","realInfo","uptime","",""],["Signed in as","","realInfo","user","",""],["Home folder","","realInfo","home","",""]]],["",[["Serial number","Read from firmware (DMI)","realInfo","serial","",""],["System report…","Operating system, kernel and processor, read live","realInfo","systemReport","",""],["Regulatory information","Wireless regulatory domain reported by the cfg80211 driver stack","realInfo","regulatoryInfo","",""]]]],"update":[],"storage":[],"warranty":[["",[["Coverage status","Proof of purchase kept in Documents/Vision Care · no Vision Care cover record exists, so nothing here claims cover","realInfo","warrantyCoverage","",""],["This device","","realInfo","hostname","",""],["Serial number","Read from firmware (DMI)","realInfo","serial","",""]]],["",[["Check coverage…","No Vision Care backend exists to look cover up with · shows the proof of purchase, device name and serial on this computer","realInfo","warrantyCheck","",""],["Add a proof of purchase…","Copies the file into Documents/Vision Care and reads it back","action","","","add-proof"],["Remind me before cover ends","Monthly check notifies 30 days before the proof-of-purchase anniversary · cover length is not recorded, so check whether cover still runs","realToggle","warrantyRemind","",""],["Repair & service options","No Vision Care service network · repair goes through the seller or manufacturer with your proof of purchase and serial","realInfo","warrantyRepair","",""]]]],"autofill":[["",[["AutoFill passwords","KDE Wallet subsystem apps read saved passwords from · kwalletrc; already-open wallets stay open until sign-out","realToggle","walletFill","",""],["AutoFill passkeys","Firefox WebAuthn switch · off also stops security-key sign-in in Firefox · applies at next Firefox start","realToggle","autofillPasskeys","",""],["AutoFill credit cards","Your browser's own switch (Firefox/Chromium profile) · applies at the next browser start","realToggle","autofillCards",false,""],["AutoFill contact information","Shell text fields ghost-complete contact e-mail addresses as you type; Tab accepts · enforced by the shell","toggle","autofill-contact",false,""]]],["",[["Verification codes","Codes in notifications are copied for pasting · Delete after use clears the clipboard after 30 seconds, Ask adds a Copy code button instead · enforced by the shell","picker","autofill-codes",["Delete after use","Keep","Ask"],""],["Password manager","Saved to shared settings · Open Passwords… below opens this manager","picker","autofill-manager",["Glass Passwords","System keyring"],""],["Set up AutoFill…","Summary of the choices above, read back from shared settings · passkeys follow the Firefox WebAuthn switch above and credit cards the browser switch; per-app choices are not implemented","realInfo","autofillSummary","",""],["Open Passwords…","Opens the password manager chosen above (Glass Passwords, or the system keyring manager); Settings never reads secret material","action","","","open-passwords"]]]],"handoff":[["Nearby Sharing",[["Device name","Name other devices see","realInfo","hostname","",""],["Receive from","Who can send you files over Bluetooth · OBEX receiving + controller discoverability","realPicker","receiveFrom",["Contacts Only","Everyone for 10 Minutes","No One"],""],["Show in menu bar","Nearby Sharing icon in the menu bar, applied live","toggle","handoff-menu-bar",false,""]]],["Continuity",[["Handoff","Share files and links to a paired device via the KDE Connect share plugin — not app-state handoff · pair your phone first in KDE Connect","realToggle","handoffShare","",""],["Shared clipboard","KDE Connect clipboard plugin for each paired device · pair your phone first in KDE Connect (KDE Connect app on the phone); the plugin must also be on there","realToggle","sharedClipboard","",""],["Use watch/phone to unlock","While your paired phone is reachable (KDE Connect) the screen will not auto-lock on idle · a manual lock still asks for your password · enforced by the shell","toggle","handoff-unlock",false,""]]],["AirPlay Receiver",[["AirPlay receiver","Let other devices stream to this computer as “Vision OS” · UxPlay user service; fails honestly when UxPlay is not installed (AUR)","realToggle","airplayReceiver","",""],["Allow AirPlay from","Only allowed devices = device IDs listed with allow lines in ~/.uxplayrc (empty list blocks everyone); no peer-to-peer mode exists","realPicker","airplayAllow",["Anyone on the Same Network","Only allowed devices"],""],["Require password for AirPlay","One-time PIN printed to the service journal (journalctl --user -u glass-airplay)","realToggle","airplayRequirePin","",""]]]],"login-items":[["Allow in Background",[["Per-app background activity","User background services · ~/.config/systemd/user","realInfo","backgroundServices","",""],["Notify when background items are added","Banner when a new login item is added, enforced by the shell","toggle","login-items-notify",true,""]]],["Extensions",[["Extensions","Files, share, action and quick-look extensions","info","","None installed",""],["Added extensions","Files service-menu extensions in ~/.local/share/kio/servicemenus","realInfo","addedExtensions","",""]]]],"sharing":[["",[["Computer name","Name other devices see","realInfo","hostname","",""],["Local hostname","This computer's name on the local network","realInfo","hostname","",""]]],["",[["File sharing","Samba file sharing (smb + nmb services) · shared folders come from Samba configuration · administrator approval may be asked","realToggle","fileSharing","",""],["Media sharing","Share media to DLNA devices on the local network (Rygel user service)","realToggle","mediaSharing","",""],["Screen sharing","Runs gnome-remote-desktop, or wayvnc when that is installed instead · turning it on names the install fix when neither exists","realToggle","screenSharing","",""],["Printer sharing","Share printers on this network · CUPS cupsctl, confirmed by re-reading","realToggle","printerSharing","",""],["Internet sharing","Share this connection as a Wi-Fi hotspot · NetworkManager","realToggle","hotspot","",""],["Bluetooth sharing","Receive files over Bluetooth · obex user service, confirmed by systemctl","realToggle","bluetoothSharing","",""]]],["",[["Remote login (SSH)","Allow SSH login · starts/stops sshd, administrator approval may be asked","realToggle","ssh","",""],["Remote management","Cockpit web console (cockpit.socket) for administering this computer from a browser · turning it on names the install fix when Cockpit is absent","realToggle","remoteMgmt","",""],["Shared folders","Samba usershares on this computer","realInfo","sharedFolders","",""]]]],"datetime":[["",[["Date and time","Current system date and time","realInfo","dateTime","",""],["Time zone","","realInfo","timezone","",""],["Set date and time automatically","Network time via systemd-timesyncd · administrator approval may be asked","realToggle","ntp","",""],["Time source","Network time server in use, from timedatectl","realInfo","timeSource","",""]]],["",[["Set time zone automatically using location","Checks network (IP) location every 6 hours and sets the system time zone · your IP address is sent to ipapi.co · administrator approval may be asked","realToggle","autoTimeZone","",""],["Time zone","System time zone · timedatectl, administrator approval may be asked","realPicker","timeZone","",""]]],["",[["24-hour time","Menu bar and lock clock use 24-hour time, applied live","toggle","datetime-24-hour-time",true,""],["Date format","Date shown beside the menu bar clock, applied live","picker","datetime-date-format",["d MMM yyyy","dd/MM/yyyy","MM/dd/yyyy"],""],["Set date and time manually…","Turns network time off and sets the system clock · administrator approval may be asked","action","","","manual-datetime"]]]],"language":[["Preferred Languages",[["Language","System language in use","realInfo","language","",""],["Preferred languages","Language fallback list for new sessions · plasma-localerc","realInfo","preferredLanguages","",""],["Add language…","Append to the language fallback list · plasma-localerc, next sign-in","realPicker","addLanguage",["English","Hindi","Marathi"],""],["Applications","Apps use the preferred-language list · plasma-localerc, next sign-in","realInfo","preferredLanguages","",""]]],["Region",[["Region","Locale for new sessions · plasma-localerc, applies at next sign-in","realPicker","localeRegion",["India","United States","United Kingdom"],""],["Calendar","Calendar system for KDE apps · kdeglobals, applies to new sessions","realPicker","calendarSystem",["Gregorian","Buddhist","Islamic"],""],["Temperature","Temperature unit for new sessions · plasma-localerc LC_MEASUREMENT","realPicker","localeTemp",["°C","°F"],""],["Measurement system","Measurement locale for new sessions · plasma-localerc LC_MEASUREMENT","realPicker","localeMeasure",["Metric","US","UK"],""],["First day of week","Calendar week start · kdeglobals Locale WeekStartDay","realPicker","localeFirstDay",["Monday","Sunday","Saturday"],""],["Number format","Number grouping for new sessions · plasma-localerc LC_NUMERIC","realPicker","localeNumber",["1,00,000","100,000"],""]]],["",[["Live Text","Select and copy text in photos · tesseract OCR in Photos, enforced there — off hides Live Text in Photos","toggle","language-live-text",true,""],["Translation languages","Offline language data installed on this computer · tesseract","realInfo","translationLanguages","",""]]]],"dictionary":[["",[["English (India)","Hunspell dictionary on disk","realInfo","dictEnglish","",""],["हिन्दी","Hunspell dictionary on disk","realInfo","dictHindi","",""],["मराठी","Hunspell dictionary on disk","realInfo","dictMarathi","",""],["Thesaurus","Mythes thesaurus on disk","realInfo","thesaurus","",""]]],["",[["Look up in Dictionary","Dictionary definitions in Search · shared with Search settings, applied live","toggle","dictionary-lookup",true,""],["Download dictionaries","Installs the English dictionary and thesaurus from system packages (pacman) for offline look-up · Hindi and Marathi have no official package · administrator approval may be asked","action","","","download-dictionaries"]]]],"backup":[["",[["Backup disk","Snapshots live on the root volume · snapper config root","realInfo","rootVolume","",""],["Add backup disk…","Opens the Disks app to prepare another volume · snapshots stay on the root volume","action","","","open-disks"],["Back up automatically","Snapper snapshot on a system timer · administrator approval may be asked","realPicker","backupAuto",["Hourly","Daily","Manually"],""],["Encrypt backups","Snapshots inherit the root volume encryption · no separate backup password exists, encrypting the disk is an installer choice","realInfo","backupEncryption","",""]]],["",[["Back up on battery power","Off waits for mains power before automatic snapshots · Back up now works any time · administrator approval may be asked","realToggle","backupOnBattery","",""],["Notify after old backups are deleted","Checked hourly · you are notified when a snapshot is no longer kept","realToggle","backupNotifyOld","",""],["Last backup","Newest snapper snapshot","realInfo","lastBackup","",""],["Oldest backup","Oldest snapper snapshot still kept","realInfo","oldestBackup","",""]]],["",[["Back up now","Take a snapper snapshot now · administrator approval may be asked","action","","","backup-now"],["Exclude folders","Snapper snapshots the whole root volume; only folders on their own Btrfs subvolume are left out","realInfo","backupExcludeFolders","",""],["Restore…","Roll back to a snapshot · takes effect at the next restart · administrator approval may be asked","realPicker","backupRestore",[],""]]]],"startup-disk":[["",[["Boot volume","Root volume this system booted from","realInfo","rootVolume","",""],["Storage","","realInfo","storageSummary","",""]]],["",[["Restart from another disk…","One-time next boot only · efibootmgr BootNext, administrator approval may be asked","realPicker","efiBootNext",[],""],["Target disk mode","USB device-mode (gadget) controller detection · a present controller alone does not share this disk","realInfo","targetDiskMode","",""],["Startup security…","Secure Boot state read from EFI variables","realInfo","secureBoot","",""]]]],"transfer":[["",[["Transfer from another computer","Opens the Vision OS installer, where transfer lives","action","","","open-installer"],["Transfer from a backup","Opens the Vision OS installer, where restore from a snapshot lives","action","","","open-installer"]]],["",[["Erase all content and settings","Opens the Vision OS installer, where erase lives · nothing is erased from here","action","","","open-installer"],["Prepare for sale or trade-in","Opens the Vision OS installer, where sign-out, erase and reset live · nothing is erased from here","action","","","open-installer"]]]],"profiles":[["",[["Profiles","Profile files in /etc/vision/profiles, read live","realInfo","deviceProfiles","",""],["Enrolment status","Whether an organisation manages this computer","realInfo","enrolmentStatus","",""]]],["",[["Add profile…","Install a configuration profile from your organisation into /etc/vision/profiles · no enrolment agent applies its payloads yet · administrator approval may be asked","action","","","add-profile"],["Managed by","Organisation named in the installed profile","realInfo","managedBy","",""]]]],"a11y-zoom":[["Zoom",[["Use keyboard shortcuts to zoom","KWin zoom effect · kwinrc, Meta+= and Meta+-","realToggle","zoomEffect","",""],["Use scroll gesture with modifier key to zoom","Hold Meta+Ctrl and scroll · KWin zoom effect, needs zoom on above","realToggle","zoomScrollGesture","",""],["Zoom style","Full-screen zoom or a magnified region · KWin zoom/magnifier effects, kwinrc","realPicker","zoomStyle",["Full screen","Magnify region","Off"],""],["Follow keyboard focus","Magnified view follows keyboard focus · KWin zoom effect, kwinrc [Effect-zoom]","realToggle","zoomFocusTracking","",""],["Zoom step","How much each zoom press magnifies (1.05–2.0x) · kwinrc [Effect-zoom] ZoomFactor","realSlider","zoomStep","",""]]]],"a11y-display":[["Display",[["Invert colours","KWin invert effect · kwinrc","realToggle","invertColours","",""],["Colour filters","KWin colour-blindness correction effect · kwinrc [Plugins]","realToggle","colourFilters","",""],["Filter type","Shell accent and alert colours while Colour filters is on · applied live","picker","a11y-display-filter-type",["Greyscale","Red/Green","Green/Red","Blue/Yellow"],""],["Filter intensity","How strongly the shell colour filter applies · applied live","slider","a11y-display-filter-intensity",0.5,""],["Reduce transparency","More solid glass surfaces — applies immediately","realToggle","reduceTransparency","",""],["Increase contrast","Stronger text, borders and glass in the shell, applied live","toggle","a11y-display-increase-contrast",false,""],["Differentiate without colour","Shape and word cues instead of colour alone in the shell, applied live","toggle","a11y-display-differentiate-without-colour",false,""],["Pointer size","Cursor size · kcminputrc, KWin applies it","realSlider","pointerSize","",""],["Pointer colour","Shell focus ring and dwell pointer bar · system cursor colour needs a cursor theme · applied live","picker","a11y-display-pointer-colour",["Accent","White","Black"],""]]]],"a11y-speech":[["Read & Speak",[["Speak selection","Speaks text you select, via spd-say/espeak · enforced by the shell","toggle","a11y-speech-speak-selection",false,""],["Speak typing feedback","Speaks each completed word in shell search fields, via spd-say/espeak · enforced by the shell","toggle","a11y-speech-speak-typing-feedback",false,""],["System voice","Language for spoken announcements and selection · enforced by the shell","picker","a11y-speech-system-voice",["Default","Hindi","Marathi"],""],["Speaking rate","How fast announcements and selection are spoken · enforced by the shell","slider","a11y-speech-speaking-rate",0.5,""],["Speak announcements","Speaks notification summaries that banner, via spd-say/espeak · enforced by the shell","toggle","a11y-speech-speak-announcements",false,""],["Type to speak","Type in the shell Accessibility panel and press Enter to hear it spoken · enforced by the shell","toggle","accessibility-type-to-speak",false,""]]]],"a11y-captions":[["Captions",[["Caption style","Style of the shell banners that caption spoken announcements · applied live","picker","a11y-captions-caption-style",["Default","Large text","Classic","Transparent background"],""],["Live captions","Captions system audio in ~6-second chunks via on-device whisper.cpp, shown as notifications · needs whisper-cli and a ggml model","realToggle","liveCaptions",false,""],["Prefer closed captions and subtitles","Music opens lyrics automatically when a track has them · enforced in Music","toggle","a11y-captions-prefer-closed-captions-and-subtitles",true,""]]]],"a11y-keyboard":[["Keyboard",[["Sticky Keys","Press modifier keys one at a time · kaccessrc, KWin applies it","realToggle","stickyKeys","",""],["Slow Keys","Delay before a key press registers · kaccessrc, KWin applies it","realToggle","slowKeys","",""],["Key repeat delay","Pause before a held key repeats · kcminputrc, KWin applies it","realSlider","keyDelay","",""],["Key repeat rate","How fast a held key repeats · kcminputrc, KWin applies it","realSlider","keyRate","",""],["Full Keyboard Access","Tab moves through shell panels and controls with a strong focus ring, applied live","toggle","a11y-keyboard-full-keyboard-access",false,""],["Press the fn key to show accessibility controls","Pressing fn opens the shell Accessibility panel · needs a readable keyboard device (input group) · enforced by the shell","toggle","a11y-keyboard-press-the-fn-key-to-show-accessibility-controls",false,""]]]],"a11y-pointer":[["Pointer Control",[["Mouse Keys","Move the pointer with the numeric keypad · kaccessrc, KWin applies it","realToggle","mouseKeys","",""],["Dwell control","Resting the pointer on a Dock icon or shell control clicks it after a pause · enforced by the shell","toggle","a11y-pointer-dwell-control",false,""],["Head pointer","Move the pointer with head movement · eviacam tracks you with the camera and starts at sign-in","realToggle","headPointer",false,""],["Ignore built-in trackpad when a mouse is present","Checked every 20s · trackpad off in kcminputrc while a mouse is connected","realToggle","trackpadGuard","",""],["Double-click speed","How quickly two clicks count as one · kdeglobals DoubleClickInterval","realSlider","dblClick","",""],["Scrolling speed","Wheel scroll factor on detected mice · libinput via kcminputrc","realSlider","mouseScroll","",""]]]],"a11y-shortcut":[["Accessibility Shortcut",[["Screen reader","Shown in the shell Accessibility panel, where it turns Orca on or off","check","a11y-shortcut-screen-reader",false,""],["Zoom","Shown in the shell Accessibility panel, where it turns the KWin zoom effect on or off","check","a11y-shortcut-zoom",true,""],["Colour filters","Shown in the shell Accessibility panel, where it turns KWin colour-blindness correction on or off","check","a11y-shortcut-colour-filters",false,""],["Reduce motion","Shown in the shell Accessibility panel, where it calms shell animations live","check","a11y-shortcut-reduce-motion",false,""],["Voice control","Shown in the shell Accessibility panel, where it turns Voice control on or off and listens for a command","check","a11y-shortcut-voice-control",false,""],["Shortcut","Opens the shell Accessibility panel with the features checked above · no triple-press power key or Option–Command–F5 shortcut is implemented","realInfo","accessibilityShortcut","",""]]]],"hot-corners":[["Hot Corners",[["Top-left corner","KWin screen edge · kwinrc ElectricBorders","realPicker","hotTL",["Mission Control","Search","Desktop","Lock Screen","—"],""],["Top-right corner","KWin screen edge · kwinrc ElectricBorders","realPicker","hotTR",["Search","Mission Control","Desktop","Lock Screen","—"],""],["Bottom-left corner","KWin screen edge · kwinrc ElectricBorders","realPicker","hotBL",["Desktop","Mission Control","Search","Lock Screen","—"],""],["Bottom-right corner","KWin screen edge · kwinrc ElectricBorders","realPicker","hotBR",["Lock Screen","Desktop","Mission Control","Search","—"],""],["Require modifier key","Corners fire only with Option held over the desktop · KWin borders are parked while on and restored when off · enforced by the shell","toggle","hot-corners-require-modifier-key",false,""]]]],"night-shift":[["Night Shift",[["Schedule","Warm the display at night · KWin Night Color in kwinrc","realPicker","nightSchedule","",""],["Turn on until tomorrow","Warm now until you turn it off or pick a schedule","realToggle","nightUntil","",""],["Colour temperature","Less warm to more warm · KWin Night Color temperature","realSlider","nightTemp","",""]]]],"wallpaper-col":[["Collection",[["Wallpapers","Pictures are chosen in the Wallpaper pane and apply immediately","info","","",""],["Shuffle wallpapers","Rotates built-in wallpapers; a custom picture is never replaced","toggle","wallpaper-col-shuffle-wallpapers",false,""],["Change picture","How often shuffled wallpapers change, applied live","picker","wallpaper-col-change-picture",["Every hour","Every day","At login"],""]]]],"screensaver":[["Screen Saver",[["Style","Lock-screen saver style · enforced by the shell","picker","screensaver-style",["Photos","Glass Drift","Aerials","Clock"],""],["Show clock on screen saver","Date and time on the Lock Screen · enforced by the shell","toggle","screensaver-show-clock-on-screen-saver",true,""],["Start when inactive","KDE screen locker (kscreenlockerrc) · Never disables automatic locking","realPicker","screenSaverIdle",["Never","5 minutes","10 minutes","20 minutes"],""]]]],"notif-app":[["",[["Allow notifications","Allow {app} to send notifications · enforced by the shell","sharedToggle","notif-app-allow-notifications-{app}",true,""]]],["Show on",[["Desktop","Banner on the desktop · enforced by the shell","sharedToggle","notif-app-{app}-desktop",true,""],["Notification Centre","Listed in Notification Centre · enforced by the shell","sharedToggle","notif-app-{app}-notification-centre",true,""],["Lock Screen","Listed on the Lock Screen · enforced by the shell","sharedToggle","notif-app-{app}-lock-screen",true,""]]],["Alert Style",[["Style","Temporary banners disappear automatically; persistent stay until dismissed; None shows no banner · enforced by the shell","sharedPicker","notif-app-{app}-style",["Temporary","Persistent","None"],""]]],["Options",[["Time sensitive notifications","Break through Focus when urgent · enforced by the shell","sharedToggle","notif-app-{app}-time-sensitive",true,""],["Badge app icon","Counts this app in the menu-bar notification badge · enforced by the shell","sharedToggle","notif-app-{app}-badge-app-icon",true,""],["Play sound for notifications","Alert earcon when this app banners · enforced by the shell","sharedToggle","notif-app-{app}-play-sound-for-notifications",true,""],["Show previews","Overrides the global Show previews for {app} once changed · enforced by the shell","sharedPicker","notif-app-{app}-show-previews",["When unlocked","Always","Never"],""],["Notification grouping","Automatic and By app group in Notification Centre; Off lists each separately · enforced by the shell","sharedPicker","notif-app-{app}-notification-grouping",["Automatic","By app","Off"],""]]]],"a11y-screenreader":[["Screen Reader",[["Screen reader","Orca screen reader, ships with Vision OS · autostart + kaccessrc","realToggle","screenReader","",""]]]],"a11y-hover":[["Hover Text",[["Hover text","Hold Option while hovering a Dock icon to show its label large · enforced by the shell","toggle","accessibility-hover-text",false,""]]]],"a11y-audiodesc":[["Audio Descriptions",[["Audio descriptions","Photos speaks a photo’s embedded description, or its name, date and camera details, when you open it · enforced in Photos","toggle","accessibility-audio-descriptions",false,""]]]],"a11y-motion":[["Motion",[["Reduce motion","Calmer animations across the system — applies immediately","realToggle","reduceMotion","",""],["Reduce flashing lights","No flashing clock separators or sliding banners in the shell, applied live","toggle","a11y-display-reduce-flashing-lights",false,""],["Auto-play animated images","Animated wallpaper and lock-screen pictures play, or hold on the first frame · enforced by the shell","toggle","a11y-display-auto-play-animated-images",true,""]]]],"a11y-audio":[["Audio",[["Flash the screen for alerts","Visible bell · kaccessrc, KDE session applies it","realToggle","flashAlerts","",""],["Mono audio","Combine left and right into one channel · PipeWire remap sink via pactl","realToggle","mono","",""],["Balance","Left–right audio balance, confirmed by the audio server","realSlider","soundBalance","",""],["Headphone accommodations","Adds a Vision Headphones output with a presence-lift EQ (PipeWire) · select it as the output device · audio restarts when toggled","realToggle","headphoneAccommodations","",""]]]],"a11y-voice":[["Voice Control",[["Voice control","Listen in the shell Accessibility panel and say lock, show desktop, next Space, mute or open a named app · on-device whisper, enforced by the shell","toggle","accessibility-voice-control",false,""]]]],"a11y-switch":[["Switch Control",[["Switch control","The shell Accessibility panel scans its controls; press Space to choose · enforced by the shell","toggle","accessibility-switch-control",false,""]]]],"a11y-perapp":[["Per-App Settings",[["Per-app settings","Per-app window rules KWin applies · kwinrulesrc","realInfo","perAppRules","",""]]]],"shortcuts":[["Shortcuts",[["Mission Control","Show all open windows","info","","Overview shortcut",""],["Switch Space","Move between Spaces","info","","Ctrl + Left / Right Arrow",""],["Show desktop","Reveal the desktop","info","","F11",""]]]],"clock-options":[["Clock",[["Clock style","Glass, text or analogue clock in the menu bar, applied live","picker","menu-bar-clock-style",["Glass","Text","Analogue"],""],["Show date","","toggle","menu-bar-show-date",true,""],["Show day of the week","","toggle","menu-bar-show-day-of-the-week",true,""],["Show seconds","","toggle","menu-bar-show-seconds",false,""],["Flash the time separators","Blink the clock separators every second, applied live","toggle","menu-bar-flash-the-time-separators",false,""],["Announce the time","Spoken hourly by a systemd user timer · spd-say ships with Vision OS","realToggle","announceTime","",""]]]]}
    readonly property var sections: root.sub.length > 0
        ? (root.subpages[root.sub] || []) : (root.pages[root.pane] || [])
    property real slide: 0
    property real fade: 1
    Behavior on slide { id: slideBehavior
        NumberAnimation { duration: Theme.paneMs
                          easing.type: Easing.OutCubic } }
    Behavior on fade { id: fadeBehavior
        NumberAnimation { duration: Theme.fadeMs
                          easing.type: Easing.OutCubic } }
    // Offset frame painted, then settle (see Team1SystemPane):
    // same-tick set/reset retargeted the Behaviors from their start
    // values, so pane/subpage changes were hard cuts. Reduce
    // Motion: no travel, opacity only.
    function enterFrom(dir, travel) {
        slideBehavior.enabled = false; fadeBehavior.enabled = false
        root.slide = Theme.reduceMotion ? 0 : dir * travel
        root.fade = 0.35
        slideBehavior.enabled = true; fadeBehavior.enabled = true
        Qt.callLater(function() { root.slide = 0; root.fade = 1 })
    }
    // Sheets are opened by the owning pane file (only where macOS
    // grammar calls for one); goSub routes "sheet:<id>" targets here.
    signal sheetRequested(string id, string title)
    function goSub(title, target) {
        if (target.indexOf("sheet:") === 0) {
            root.sheetRequested(target.slice(6), title); return }
        root.stack = root.stack.concat([{ sub: root.sub, title: root.subTitle }])
        root.helpOpen = false
        root.subTitle = title; root.sub = target
        root.contentY = 0
        root.enterFrom(1, Theme.subpageTravel)
        root.refreshReal()
    }
    function handleNav(title, target) {
        if (target === "private-folder") {
            privateFolderDialog.open(); return }
        if (target === "rebuild-index") {
            PersonalInput.rebuildSearchIndex(); return }
        if (target === "backup-now") {
            PersonalInput.backupNow(); return }
        if (target === "open-passwords") {
            PersonalInput.openPasswordManager(); return }
        if (target === "open-installer") {
            PersonalInput.openInstaller(); return }
        if (target === "open-disks") {
            PersonalInput.openDisks(); return }
        if (target === "manual-datetime") {
            manualDateInput.text = Qt.formatDateTime(
                new Date(), "yyyy-MM-dd HH:mm")
            manualDateSheet.open(); return }
        if (target === "download-dictionaries") {
            PersonalInput.downloadDictionaries(); return }
        if (target === "add-profile") {
            profileDialog.open(); return }
        if (target === "add-proof") {
            proofDialog.open(); return }
        if (target === "sheet:add-controls") {
            addControlsSheet.open(); return }
        if (target.indexOf("sheet:") === 0) {
            root.openSheetSub(target.slice(6), title); return }
        if (target === "reset-menu-controls") {
            // batch1022 F2: ellipsis = dialog first; a stray
            // Space must not wipe the menu bar instantly.
            resetControlsDialog.open(); return }
        root.goSub(title, target)
    }
    // Deep link from the sidebar Software Update row.
    function openSub(name, title) {
        root.stack = []
        root.sub = name; root.subTitle = title
        root.contentY = 0; root.refreshReal()
    }
    property string sheetSub: ""
    property string sheetTitle: ""
    function openSheetSub(name, title) {
        root.sheetSub = name; root.sheetTitle = title
        genericSheet.open()
    }
    function resetSub() {
        root.stack = []; root.sub = ""; root.subTitle = ""
        root.contentY = 0; root.refreshReal() }
    function goBack() {
        // Empty stack with a sub open = deep link / openSub entry
        // (Software Update): pop to the pane root, never strand.
        if (root.stack.length === 0) {
            if (root.sub.length > 0) root.resetSub()
            return }
        var prev = root.stack[root.stack.length - 1]
        root.stack = root.stack.slice(0, -1)
        root.sub = prev.sub; root.subTitle = prev.title
        root.contentY = 0
        root.enterFrom(-1, Theme.subpageTravel)
        root.refreshReal()
    }
    onPaneChanged: { root.sub = ""; root.subTitle = ""; root.stack = []
                     root.helpOpen = false
                     root.contentY = 0
                     root.enterFrom(1, Theme.paneTravel)
                     root.applyQa(); root.refreshReal() }
    onVisibleChanged: if (visible) root.refreshReal()
    Component.onCompleted: { root.applyQa(); root.refreshReal()
        if (Backend.initialSheet === "add-controls")
            Qt.callLater(function() { addControlsSheet.open() })
        else if (Backend.initialSheet.length > 0
                 && root.subpages[Backend.initialSheet])
            Qt.callLater(function() {
                root.openSheetSub(Backend.initialSheet,
                                  Backend.initialSheet) }) }
    // Default apps (xdg-settings/xdg-mime via Backend): role is the
    // row key — "browser" | "mail" | "fileManager".
    function defaultAppsFor(role) {
        return role === "browser" ? Backend.browserApps
             : role === "mail" ? Backend.mailApps
             : Backend.fileManagerApps
    }
    function defaultAppId(role) {
        return role === "browser" ? Backend.defaultBrowserId
             : role === "mail" ? Backend.defaultMailId
             : Backend.defaultFileManagerId
    }
    function defaultAppName(role) {
        var n = role === "browser" ? Backend.defaultBrowser
              : role === "mail" ? Backend.defaultMail
              : Backend.defaultFileManager
        return n.length > 0 ? n : qsTr("Not set")
    }
    function inList(v, list) { return list.indexOf(v) >= 0 }
    // First paint before probes: refreshReal spawns subprocess
    // chains that starve QML incubation/layout on slow CPUs and
    // the pane sat blank (Dec 23 VM: General blank >3 min TCG).
    // Defer until the column has real height, then refresh once;
    // values update live via changed() when probes land.
    property bool _firstPaintDone: false
    // Real first frame, not contentHeight: height flips during
    // incubation, before paint, and probes then competed with
    // first paint (Dec 23 audit). frameSwapped = painted.
    Connections { target: root.Window.window
        function onFrameSwapped() {
            if (!root._firstPaintDone && root.visible
                    && root.contentHeight > 200) {
                root._firstPaintDone = true
                root.refreshReal() } } }
    function refreshReal() {
        if (!root.visible) return
        if (!root._firstPaintDone && root.contentHeight <= 200)
            return
        if (!root._firstPaintDone) return
        // onPaneChanged + onVisibleChanged both fire on a
        // cross-group select; without this guard every select
        // spawned the backend refresh set twice (Dec 20 2026
        // select lag). One refresh per 120 ms is plenty: the
        // pane/sub it reads cannot legitimately change faster.
        var nowMs = Date.now()
        if (nowMs - root._lastRefreshMs < 120) return
        root._lastRefreshMs = nowMs
        // General root is nav rows + hero: none of the probe
        // chains below feed it. Defer to subpage entry (goSub
        // calls refreshReal) instead of cold-open (Dec 23).
        var generalRoot = root.pane === "General"
                          && root.sub.length === 0
        if (!generalRoot) PersonalInput.refresh()
        if (root.sub === "login-items") Backend.refreshLoginItems()
        if (root.pane === "Appearance" || root.pane === "Desktop & Dock"
                || (root.pane === "General" && !generalRoot))
            Backend.refreshDefaultApps()
        else if (root.pane === "Displays") { Backend.refreshDisplay(); Backend.refreshKScreen() }
        // Accessibility balance is the live audio balance.
        if (root.pane === "Accessibility") Backend.refreshSound()
        if (root.inList(root.pane, ["Accessibility", "Displays",
                                    "Wallpaper"])
                || (root.pane === "General" && !generalRoot))
            Backend.refreshWired()
        if (root.pane === "General" && !generalRoot)
            Backend.refreshNetwork()
        if (root.sub === "sharing") Backend.refreshSharingExtras()
        if (root.sub === "handoff") {
            Backend.refreshBluetooth(); Backend.refreshNetwork() }
    }

    // macOS Settings popup: plain label + circular double-chevron badge (video f-1145); click opens a real
    // popover menu (GlassContextMenu: checkmark on the current
    // value, hover, Up/Down/Home/End, type-select, Esc/click-away
    // dismiss). It never cycles values on click.
    component Picker: Rectangle {
        id: pk
        property var options: []
        // Optional parallel ids (default-app / login pickers): the
        // menu shows option labels but picked() carries the id, so
        // two apps with the same name cannot be confused.
        property var optionIds: []
        property string value: ""
        property string valueId: ""
        property bool enabled: true
        // Add-style pickers (no current value, batch442 F1):
        // arrows must open the menu, never instantly pick.
        property bool pickOnArrow: true
        // Row-label context for AT: the value alone ("On",
        // "100%") does not say which setting this is.
        property string label: ""
        // No options = nothing to pick: read as
        // disabled, not as a live capsule that
        // swallows clicks and Tab stops.
        readonly property bool _usable: pk.options.length > 0
        signal picked(string v)
        implicitWidth: Math.min(pkText.implicitWidth + 38, 264,
            pk.Window ? pk.Window.width * 0.45 : 264)
        implicitHeight: 28
        // Video Settings grammar (f-1145 Wi-Fi): plain label +
        // circular double-chevron badge, NO grey pill/border/
        // shadow at rest. Sheet popups (f-0484) are the grey
        // soft-rect GlassPopupButton shape, not this row control.
        radius: Theme.radiusField
        color: "transparent"
        border.width: 1
        border.color: pk.activeFocus ? Theme.focusRing : "transparent"
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
        Behavior on border.color {
            ColorAnimation { duration: Theme.fadeMs } }
        Text { textFormat: Text.PlainText; id: pkText
               anchors.left: parent.left; anchors.leftMargin: 4
               anchors.right: pkChev.left; anchors.rightMargin: 8
               anchors.verticalCenter: parent.verticalCenter
               text: pk.value; elide: Text.ElideRight
                color: pk.enabled && pk._usable ? Theme.text
                                        : Theme.disabledText
               font.family: Theme.font; font.pixelSize: Theme.fontSize }
        Rectangle { id: pkChev
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: 22; height: 22; radius: 11
                    color: !(pk.enabled && pk._usable) ? Theme.disabledCapsule
                         : pkArea.pressed ? Theme.selection
                         : pkArea.containsMouse || pk.activeFocus
                           ? Theme.capsuleHover : Theme.capsule
                    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                    GlassIcon { anchors.horizontalCenter: parent.horizontalCenter
                                y: 3; name: "chevron-up"; width: 9; height: 9
                                color: pk.enabled && pk._usable ? Theme.muted
                                                  : Theme.disabledText }
                    GlassIcon { anchors.horizontalCenter: parent.horizontalCenter
                                y: 10; name: "chevron-down"; width: 9; height: 9
                                color: pk.enabled && pk._usable ? Theme.muted
                                                  : Theme.disabledText } }
        function currentIndex() {
            var list = pk.optionIds.length > 0 ? pk.optionIds : pk.options
            var want = pk.optionIds.length > 0 ? pk.valueId : pk.value
            for (var i = 0; i < list.length; ++i)
                if (String(list[i]) === want) return i
            return -1
        }
        // Live gate (batch442 F5): custom `enabled` shadows
        // Item.enabled, so ancestor disabled/hidden/opacity-0
        // must be walked explicitly for mouse/keys/AT.
        function _live() {
            if (!pk.enabled || !pk.visible || pk.opacity <= 0)
                return false
            for (var n = pk.parent; n; n = n.parent) {
                if (n.visible === false || n.opacity === 0)
                    return false
                if (n.enabled === false) return false
            }
            return true
        }
        onEnabledChanged: if (!pk.enabled && pk.activeFocus)
                              pk.focus = false
        onVisibleChanged: if (!pk.visible && pk.activeFocus)
                              pk.focus = false
        onOpacityChanged: if (pk.opacity <= 0 && pk.activeFocus)
                              pk.focus = false
        function pickAt(i) {
            if (!pk._live() || pk.options.length === 0) return
            var n = pk.options.length
            var idx = ((i % n) + n) % n
            pk.picked(pk.optionIds.length > idx
                      ? String(pk.optionIds[idx])
                      : String(pk.options[idx]))
        }
        function openMenu() {
            if (!pk._live() || pk.options.length === 0) return
            menu.model = pk.options.map((o, i) => ({
                label: String(o),
                id: pk.optionIds.length > i ? String(pk.optionIds[i])
                                             : String(o),
                checked: pk.optionIds.length > i
                    ? String(pk.optionIds[i]) === pk.valueId
                    : String(o) === pk.value }))
            var p = pk.mapToItem(pk.Window.contentItem, 0, pk.height + 4)
            menu.openAt(p.x, p.y)
        }
        GlassContextMenu { id: menu
            onTriggered: (index, id) => pk.picked(id)
            // Overlay must cover the window, not this 28px capsule:
            // reparent to the window content item once laid out.
            Component.onCompleted: {
                menu.parent = pk.Window.contentItem
                menu.anchors.fill = menu.parent } }
        MouseArea { id: pkArea; anchors.fill: parent
                    hoverEnabled: pk.enabled && pk._usable
                    enabled: pk.enabled && pk._usable
                    cursorShape: Qt.ArrowCursor
                    onClicked: pk.openMenu() }
        activeFocusOnTab: pk.enabled && pk._usable
        Keys.onSpacePressed: (event) => { if (!event.isAutoRepeat) pk.openMenu() }
        Keys.onReturnPressed: (event) => { if (!event.isAutoRepeat) pk.openMenu() }
        Keys.onEnterPressed: (event) => { if (!event.isAutoRepeat) pk.openMenu() }
        scale: pkArea.pressed && !Theme.reduceMotion
               ? Theme.pressScale : 1
        Behavior on scale { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.pressMs
            easing.type: Easing.OutCubic } }
        Keys.onDownPressed: {
            if (!pk.pickOnArrow || pk.currentIndex() < 0)
                pk.openMenu()
            else pk.pickAt(pk.currentIndex() + 1) }
        Keys.onUpPressed: {
            if (!pk.pickOnArrow || pk.currentIndex() < 0)
                pk.openMenu()
            else pk.pickAt(pk.currentIndex() - 1) }
        Accessible.role: Accessible.ComboBox
        Accessible.name: pk.label.length > 0
            ? qsTr("%1, %2").arg(pk.label).arg(pk.value) : pk.value
        Accessible.onPressAction: pk.openMenu()
    }

    component T1Row: Item {
        id: rw
        property var row: []
        property bool last: false
        property string ctx: ""
        signal navClicked(string title, string target)
        readonly property string label: (rw.row[0] || "").split("{app}").join(rw.ctx)
        readonly property string detail: (rw.row[1] || "").split("{app}").join(rw.ctx)
        readonly property string kind: rw.row[2] || "info"
        readonly property string key: (rw.row[3] || "").split("{app}").join(rw.ctxSlug())
        readonly property var def: rw.row[4]
        readonly property string target: rw.row[5] || ""
        // batch832 (Testing829 F3/F7/F8/F10): RTL mirror, empty/
        // unknown fallback, double-activation dedupe, {app} slug
        // hash so non-ASCII app names never share one pref key.
        readonly property bool rtl:
            Qt.application.layoutDirection === Qt.RightToLeft
        readonly property bool emptyRow: rw.row.length === 0
                                         || rw.label.length === 0
        readonly property bool knownKind: ["nav", "action", "toggle",
            "realToggle", "sharedToggle", "focusToggle",
            "privacyMaster", "picker", "realPicker", "sharedPicker",
            "focusPicker", "defaultApp", "slider", "realSlider",
            "check", "realCheck", "info", "realInfo", "text",
            "realText", "formText"].indexOf(rw.kind) >= 0
        property real _lastNav: 0
        function ctxSlug() {
            var s = rw.ctx.toLowerCase().replace(/[^a-z0-9]+/g, "-")
            if (/[a-z0-9]/.test(s)) return s
            var h = 0
            for (var i = 0; i < rw.ctx.length; ++i)
                h = (h * 31 + rw.ctx.charCodeAt(i)) >>> 0
            return rw.ctx.length > 0 ? "app-" + h.toString(36) : s }
        function activateNav() {
            var now = Date.now()
            if (now - rw._lastNav < 350) return
            rw._lastNav = now
            rw.navClicked(rw.label, rw.target) }
        readonly property string icon: rw.row[6] || ""
        readonly property string chip: rw.row[7] || "#8e8e93"
        // Rows the shell actually consumes live in the shared store
        // (customize/<key>); everything else stays Settings-local and
        // keeps its "backend pending" detail. Keep in sync with the
        // shell readers (Dock/MenuBar/SearchOverlay/WidgetsPanel).
        // Prefix families live in the shared customize/* store.
        // Dock/MenuBar/SearchOverlay/WidgetsPanel already render
        // their keys live; the rest are there for the shell/apps
        // to enforce and keep their honest "backend pending"
        // detail until a consumer lands. Notifications rows use
        // sharedToggle/sharedPicker (notifications/*) instead.
        readonly property bool shared:
            rw.key === "lock-screen-clock-appearance"
            || rw.hasSharedPrefix(["desktop-dock-", "search-", "menu-bar-",
                "appearance-", "displays-", "autofill-", "handoff-",
                "sharing-", "dictionary-", "language-", "backup-",
                "login-items-", "hot-corners-", "wallpaper-col-",
                "screensaver-", "warranty-", "datetime-",
                ])
        readonly property bool a11y: rw.key.indexOf("accessibility-") === 0
            || rw.key.indexOf("a11y-") === 0
                function hasSharedPrefix(prefixes) {
            for (var i = 0; i < prefixes.length; ++i)
                if (rw.key.indexOf(prefixes[i]) === 0) return true
            return false
        }
        // Fast-user style is one setting with three rows (Menu Bar
        // here, Lock Screen + Users in System): all write the
        // lock-screen key; the old menu-bar key is read as the
        // migration fallback until first re-save.
        readonly property string sharedKey:
            rw.key === "menu-bar-fast-user-switching-menu"
                ? "lock-screen-fast-user-switching-menu"
            : rw.key === "menu-bar-vpn"
                ? "vpn-show-vpn-status-in-menu-bar"
            : rw.key === "dictionary-lookup"
                ? "search-dictionary-definitions" : rw.key
        function getPref(fallback) {
            if (rw.sharedKey !== rw.key) {
                var v = Backend.sharedGet(
                    "customize/" + rw.sharedKey, null)
                return v === null || v === undefined
                    ? Backend.sharedGet("customize/" + rw.key, fallback)
                    : v
            }
            if (rw.shared)
                return Backend.sharedGet("customize/" + rw.key, fallback)
            if (rw.a11y) {
                // Shared accessibility store; fall back to the old
                // Settings-local value until first re-save.
                var v = Backend.sharedGet("a11y/" + rw.key, null)
                return v === null || v === undefined
                    ? Backend.prefGet("glass-settings-team1", rw.key,
                                      fallback)
                    : v
            }
            return Backend.prefGet("glass-settings-team1", rw.key,
                                   fallback)
        }
        function setPref(value) {
            if (rw.shared)
                Backend.sharedSet("customize/" + rw.sharedKey, value)
            else if (rw.a11y) Backend.sharedSet("a11y/" + rw.key, value)
            else Backend.prefSet("glass-settings-team1", rw.key, value)
            root.prefRev++
            // Set up AutoFill summarises these choices from the
            // shared store; re-read so it never shows stale ones.
            if (rw.key.indexOf("autofill-") === 0)
                PersonalInput.refresh()
        }
        width: parent ? parent.width : 520
        visible: !rw.emptyRow
        LayoutMirroring.enabled: rw.rtl
        LayoutMirroring.childrenInherit: true
        implicitHeight: rw.emptyRow ? 0
            : Math.max(44, rwText.implicitHeight + 16)
        readonly property bool navRow: rw.kind === "nav"
                                       || rw.kind === "action"
        activeFocusOnTab: rw.navRow
        Keys.onSpacePressed: (event) => { if (!event.isAutoRepeat && rw.navRow) rw.activateNav() }
        Keys.onReturnPressed: (event) => { if (!event.isAutoRepeat && rw.navRow) rw.activateNav() }
        Keys.onEnterPressed: (event) => { if (!event.isAutoRepeat && rw.navRow) rw.activateNav() }
        Rectangle { anchors.fill: parent; radius: Theme.radiusRow
                    color: rwArea.pressed && rwArea.containsMouse ? Theme.selection
                         : rwArea.containsMouse ? Theme.hover
                                                : "transparent"
                    border.width: rw.activeFocus ? Theme.focusRingWidth : 0
                    border.color: Theme.focusRing
                    Behavior on color { ColorAnimation {
                        duration: Theme.fadeMs } } }
        function realValue(k) {
            if (k === "firewall") return Backend.firewallStatus
            if (k === "energy") return Backend.energyStatus
            if (k === "governor") return Backend.cpuGovernor
            if (k === "hostname") return Backend.hostName
            if (k === "os") return Backend.osName
            if (k === "kernel") return Backend.kernel
            if (k === "arch") return Backend.cpuArch
            if (k === "qt") return Backend.qtVersion
            if (k === "user") return Backend.userName
            if (k === "home") return Backend.homePath
            if (k === "uptime") return Backend.uptime
            if (k === "memory") return Backend.memory
            if (k === "processor") return Backend.processor
            if (k === "graphics") return Backend.graphics
            if (k === "displaySummary") return Backend.displaySummary
            if (k === "storageSummary") return Backend.storageSummary
            if (k === "dateTime") return Backend.dateTime
            if (k === "timezone") return Backend.timeZone
            if (k === "language") return Backend.language
            if (k === "trash") return Backend.trashSize
            if (k === "browser") return Backend.defaultBrowser
            if (k === "timeSource") return Backend.timeSource
            if (k === "serial") return Backend.serialNumber
            if (k === "overviewShortcut")
                return PersonalInput.overviewShortcut
            if (k === "systemReport")
                return Backend.osName + " · " + Backend.kernel
                    + " · " + Backend.processor
            if (k === "preferredLanguages")
                return PersonalInput.preferredLanguages
            if (k === "backgroundServices")
                return PersonalInput.backgroundServices
            if (k === "sharedFolders")
                return PersonalInput.sharedFolders
            if (k === "dictEnglish") return PersonalInput.dictEnglish
            if (k === "dictHindi") return PersonalInput.dictHindi
            if (k === "dictMarathi") return PersonalInput.dictMarathi
            if (k === "thesaurus") return PersonalInput.thesaurus
            if (k === "searchShortcut")
                return PersonalInput.searchShortcut
            if (k === "addedExtensions")
                return PersonalInput.addedExtensions
            if (k === "rootVolume") return PersonalInput.rootVolume
            if (k === "backupEncryption")
                return Backend.diskEncryption
            if (k === "updateHistory") return Backend.updateHistory
            if (k === "autoUpdateStatus")
                return Backend.autoUpdateStatus
            if (k === "warrantyCoverage")
                return PersonalInput.warrantyCoverage
            if (k === "warrantyCheck")
                return PersonalInput.warrantyCheck
            if (k === "warrantyRepair")
                return PersonalInput.warrantyRepair
            if (k === "autofillSummary")
                return PersonalInput.autofillSummary
            if (k === "backupExcludeFolders")
                return PersonalInput.backupExcludeFolders
            if (k === "targetDiskMode")
                return PersonalInput.targetDiskMode
            if (k === "accessibilityShortcut")
                return PersonalInput.accessibilityShortcut
            if (k === "lastBackup") return PersonalInput.lastBackup
            if (k === "oldestBackup")
                return PersonalInput.oldestBackup
            if (k === "perAppRules") return PersonalInput.perAppRules
            if (k === "deviceProfiles")
                return PersonalInput.deviceProfiles
            if (k === "enrolmentStatus")
                return PersonalInput.enrolmentStatus
            if (k === "managedBy") return PersonalInput.managedBy
            if (k === "regulatoryInfo")
                return PersonalInput.regulatoryInfo
            if (k === "translationLanguages")
                return PersonalInput.translationLanguages
            if (k === "secureBoot") return Backend.secureBoot
            if (k === "btController")
                return Backend.bluetoothController.length > 0
                    ? Backend.bluetoothController : qsTr("No controller found")
            if (k === "wifiState")
                return !Backend.wifiStateKnown ? qsTr("State unknown")
                    : Backend.wifiBusy ? qsTr("Working…")
                    : Backend.wifiEnabled
                      ? (Backend.wifiNetworks.length === 1
                         ? qsTr("1 network found")
                         : qsTr("%1 networks found")
                               .arg(Backend.wifiNetworks.length))
                      : qsTr("Wi-Fi is off")
            return ""
        }
        Rectangle { visible: rw.icon.length > 0
            width: 28; height: 28; radius: 8
            anchors.left: parent.left; anchors.leftMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.lighter(rw.chip, 1.18) }
                GradientStop { position: 1; color: rw.chip } }
            border.color: Qt.rgba(1, 1, 1, 0.28); border.width: 1
            GlassIcon { anchors.centerIn: parent; name: rw.icon
                        width: 16; height: 16; color: "white" } }
        Column { id: rwText
            anchors.left: parent.left
            anchors.leftMargin: rw.icon.length > 0 ? 52 : 14
            anchors.right: rwControl.left; anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter; spacing: 1
            Text { textFormat: Text.PlainText; width: parent.width; text: rw.label; color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   elide: Text.ElideRight }
            Text { textFormat: Text.PlainText; visible: rw.detail.length > 0; width: parent.width
                   text: rw.detail; color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   wrapMode: Text.WordWrap; maximumLineCount: 3
                   lineHeight: Theme.lineHeightBody
                   elide: Text.ElideRight } }
        Row { id: rwControl
            anchors.right: parent.right; anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter; spacing: 8
            Loader { active: rw.kind === "toggle"
                     sourceComponent: Component {
            GlassToggle { visible: rw.kind === "toggle"
                label: rw.label
                property bool val: { var rev = root.prefRev
                    return rw.kind === "toggle"
                    ? rw.getPref(rw.def) : false }
                on: val
                onToggled: v => {
                    rw.setPref(v) } }
                     } }
            Loader { active: rw.kind === "realToggle"
                     sourceComponent: Component {
            GlassToggle { visible: rw.kind === "realToggle"
                label: rw.label
                on: rw.key === "wifi" ? Backend.wifiEnabled
                  : rw.key === "bt" ? Backend.bluetoothPowered
                  : rw.key === "btdisc" ? Backend.bluetoothDiscoverable
                  : rw.key === "mono" ? Backend.monoAudio
                  : rw.key === "ntp" ? Backend.ntpEnabled
                  : rw.key === "ssh" ? Backend.sshActive
                  : rw.key === "autoUpdate" ? Backend.autoUpdateCheck
                  : rw.key === "backupOnBattery"
                      ? PersonalInput.backupOnBattery
                  : rw.key === "backupNotifyOld"
                      ? PersonalInput.backupNotifyOldDeleted
                  : rw.key === "updateDownload"
                      ? Backend.updateDownload
                  : rw.key === "updateInstallSystem"
                      ? Backend.updateInstallSystem
                  : rw.key === "updateInstallApps"
                      ? Backend.updateInstallApps
                  : rw.key === "updateSecurityResponses"
                      ? Backend.updateSecurityResponses
                  : rw.key === "warrantyRemind"
                      ? PersonalInput.warrantyRemind
                  : rw.key === "nightUntil"
                      ? Backend.nightShiftUntilTomorrow
                  : rw.key === "tiling" ? PersonalInput.tiling
                  : rw.key === "tiledMargins"
                      ? PersonalInput.tiledMargins
                  : rw.key === "screenReader"
                      ? PersonalInput.screenReader
                  : rw.key === "flashAlerts" ? PersonalInput.flashAlerts
                  : rw.key === "headphoneAccommodations"
                      ? PersonalInput.headphoneAccommodations
                  : rw.key === "stickyKeys" ? PersonalInput.stickyKeys
                  : rw.key === "slowKeys" ? PersonalInput.slowKeys
                  : rw.key === "mouseKeys" ? PersonalInput.mouseKeys
                  : rw.key === "zoomEffect" ? PersonalInput.zoomEffect
                  : rw.key === "invertColours"
                      ? PersonalInput.invertColours
                  : rw.key === "announceTime"
                      ? PersonalInput.announceTime
                  : rw.key === "fileSharing"
                      ? Backend.fileSharing
                  : rw.key === "mediaSharing"
                      ? Backend.mediaSharing
                  : rw.key === "printerSharing"
                      ? Backend.printerSharing
                  : rw.key === "bluetoothSharing"
                      ? Backend.bluetoothSharing
                  : rw.key === "hotspot" ? Backend.hotspotActive
                  : rw.key === "screenSharing"
                      ? Backend.screenSharing
                  : rw.key === "remoteMgmt"
                      ? Backend.remoteManagement
                  : rw.key === "soundOutMute" ? Backend.outputMuted
                  : rw.key === "colourFilters"
                      ? PersonalInput.colourFilters
                  : rw.key === "zoomFocusTracking"
                      ? PersonalInput.zoomFocusTracking
                  : rw.key === "zoomScrollGesture"
                      ? PersonalInput.zoomScrollGesture
                  : rw.key === "groupWindows"
                      ? PersonalInput.groupWindows
                  : rw.key === "separateSpaces"
                      ? PersonalInput.separateSpaces
                  : rw.key === "trackpadGuard"
                      ? PersonalInput.trackpadGuard
                  : rw.key === "walletFill" ? PersonalInput.walletFill
                  : rw.key === "sharedClipboard"
                      ? PersonalInput.sharedClipboard
                  : rw.key === "phoneNotifications"
                      ? PersonalInput.phoneNotifications
                  : rw.key === "handoffShare"
                      ? PersonalInput.handoffShare
                  : rw.key === "preferTabs" ? PersonalInput.preferTabs
                  : rw.key === "closeWindowsOnQuit"
                      ? PersonalInput.closeWindowsOnQuit
                  : rw.key === "switchToSpace"
                      ? PersonalInput.switchToSpace
                  : rw.key === "autoTimeZone"
                      ? PersonalInput.autoTimeZone
                  : rw.key === "airplayReceiver"
                      ? PersonalInput.airplayReceiver
                  : rw.key === "airplayRequirePin"
                      ? PersonalInput.airplayRequirePin
                  : rw.key === "autofillCards"
                      ? PersonalInput.autofillCards
                  : rw.key === "autofillPasskeys"
                      ? PersonalInput.autofillPasskeys
                  : rw.key === "liveCaptions"
                      ? PersonalInput.liveCaptions
                  : rw.key === "headPointer"
                      ? PersonalInput.headPointer
                  : rw.key === "reduceMotion" ? Prefs.reduceMotion
                  : rw.key === "reduceTransparency" ? Prefs.reduceTransparency
                  : rw.key === "soundInMute" ? Backend.inputMuted : false
                onToggled: v => {
                    if (rw.key === "wifi") Backend.setWifiEnabled(v)
                    else if (rw.key === "bt") Backend.setBluetoothPowered(v)
                    else if (rw.key === "btdisc") Backend.setBluetoothDiscoverable(v)
                    else if (rw.key === "mono") Backend.setMonoAudio(v)
                    else if (rw.key === "ntp") Backend.setNtpEnabled(v)
                    else if (rw.key === "ssh") Backend.setSshActive(v)
                    else if (rw.key === "autoUpdate") Backend.setAutoUpdateCheck(v)
                    else if (rw.key === "backupOnBattery")
                        PersonalInput.setBackupOnBattery(v)
                    else if (rw.key === "backupNotifyOld")
                        PersonalInput.setBackupNotifyOldDeleted(v)
                    else if (rw.key === "updateDownload")
                        Backend.setUpdateAutomation("download", v)
                    else if (rw.key === "updateInstallSystem")
                        Backend.setUpdateAutomation("installSystem", v)
                    else if (rw.key === "updateInstallApps")
                        Backend.setUpdateAutomation("installApps", v)
                    else if (rw.key === "updateSecurityResponses")
                        Backend.setUpdateAutomation(
                            "securityResponses", v)
                    else if (rw.key === "warrantyRemind")
                        PersonalInput.setWarrantyRemind(v)
                    else if (rw.key === "nightUntil") Backend.setNightShiftUntilTomorrow(v)
                    else if (rw.key === "tiling")
                        PersonalInput.setTiling(v)
                    else if (rw.key === "tiledMargins")
                        PersonalInput.setTiledMargins(v)
                    else if (rw.key === "headphoneAccommodations")
                        PersonalInput.setHeadphoneAccommodations(v)
                    else if (root.inList(rw.key, ["screenReader",
                             "flashAlerts", "stickyKeys", "slowKeys",
                             "mouseKeys", "zoomEffect", "invertColours",
                             "announceTime"]))
                        PersonalInput.setA11yToggle(rw.key, v)
                    else if (rw.key === "fileSharing")
                        Backend.setFileSharing(v)
                    else if (rw.key === "mediaSharing")
                        Backend.setMediaSharing(v)
                    else if (rw.key === "printerSharing")
                        Backend.setPrinterSharing(v)
                    else if (rw.key === "bluetoothSharing")
                        Backend.setBluetoothSharing(v)
                    else if (rw.key === "hotspot") Backend.setHotspot(v)
                    else if (rw.key === "screenSharing")
                        Backend.setScreenSharing(v)
                    else if (rw.key === "remoteMgmt")
                        Backend.setRemoteManagement(v)
                    else if (rw.key === "soundOutMute") Backend.setOutputMuted(v)
                    else if (root.inList(rw.key, ["colourFilters",
                             "zoomFocusTracking", "zoomScrollGesture",
                             "groupWindows", "separateSpaces"]))
                        PersonalInput.setKwinToggle(rw.key, v)
                    else if (rw.key === "trackpadGuard")
                        PersonalInput.setTrackpadGuard(v)
                    else if (rw.key === "walletFill")
                        PersonalInput.setWalletFill(v)
                    else if (rw.key === "sharedClipboard")
                        PersonalInput.setSharedClipboard(v)
                    else if (rw.key === "phoneNotifications")
                        PersonalInput.setPhoneNotifications(v)
                    else if (rw.key === "handoffShare")
                        PersonalInput.setHandoffShare(v)
                    else if (rw.key === "preferTabs")
                        PersonalInput.setPreferTabs(v)
                    else if (rw.key === "closeWindowsOnQuit")
                        PersonalInput.setCloseWindowsOnQuit(v)
                    else if (rw.key === "switchToSpace")
                        PersonalInput.setSwitchToSpace(v)
                    else if (rw.key === "autoTimeZone")
                        PersonalInput.setAutoTimeZone(v)
                    else if (rw.key === "airplayReceiver")
                        PersonalInput.setAirplayReceiver(v)
                    else if (rw.key === "airplayRequirePin")
                        PersonalInput.setAirplayRequirePin(v)
                    else if (rw.key === "autofillCards")
                        PersonalInput.setAutofillCards(v)
                    else if (rw.key === "autofillPasskeys")
                        PersonalInput.setAutofillPasskeys(v)
                    else if (rw.key === "liveCaptions")
                        PersonalInput.setLiveCaptions(v)
                    else if (rw.key === "headPointer")
                        PersonalInput.setHeadPointer(v)
                    else if (rw.key === "reduceMotion") {
                        Prefs.reduceMotion = v; Theme.reduceMotion = v }
                    else if (rw.key === "reduceTransparency") {
                        Prefs.reduceTransparency = v
                        Theme.reduceTransparency = v }
                    else if (rw.key === "soundInMute") Backend.setInputMuted(v) } }
                     } }
            Loader { active: rw.kind === "sharedToggle"
                     sourceComponent: Component {
            GlassToggle { visible: rw.kind === "sharedToggle"
                label: rw.label
                on: rw.kind === "sharedToggle"
                    ? Backend.sharedGet("notifications/" + rw.key, rw.def)
                    : false
                onToggled: v => { Backend.sharedSet(
                    "notifications/" + rw.key, v); root.prefRev++ } }
                     } }
            Loader { active: rw.kind === "sharedPicker"
                     sourceComponent: Component {
            Picker { visible: rw.kind === "sharedPicker"
                label: rw.label
                options: rw.kind === "sharedPicker" ? rw.def : []
                value: rw.kind === "sharedPicker"
                    ? Backend.sharedGet("notifications/" + rw.key,
                                        rw.def[0]) : ""
                onPicked: v => { Backend.sharedSet(
                    "notifications/" + rw.key, v); root.prefRev++ } }
                     } }
            Loader { active: rw.kind === "picker"
                     sourceComponent: Component {
            Picker { visible: rw.kind === "picker"
                label: rw.label
                options: rw.kind === "picker" ? rw.def : []
                property string val: { var rev = root.prefRev
                    return rw.kind === "picker"
                    ? rw.getPref(rw.def[0]) : "" }
                value: val
                onPicked: v => {
                    rw.setPref(v) } }
                     } }
            Loader { active: rw.kind === "defaultApp"
                     sourceComponent: Component {
            Picker { visible: rw.kind === "defaultApp"
                label: rw.label
                options: rw.kind === "defaultApp"
                    ? root.defaultAppsFor(rw.key).map(a => a.name) : []
                optionIds: rw.kind === "defaultApp"
                    ? root.defaultAppsFor(rw.key).map(a => a.id) : []
                value: rw.kind === "defaultApp"
                    ? root.defaultAppName(rw.key) : ""
                valueId: rw.kind === "defaultApp"
                    ? root.defaultAppId(rw.key) : ""
                enabled: !Backend.defaultsBusy
                onPicked: v => Backend.setDefaultApp(rw.key, v) }
                     } }
            Loader { active: rw.kind === "realPicker"
                     sourceComponent: Component {
            Picker { visible: rw.kind === "realPicker"
                label: rw.label
                options: rw.key === "efiBootNext"
                    ? PersonalInput.efiBootOptions
                    : rw.key === "backupRestore"
                    ? PersonalInput.snapshotOptions
                    : rw.key === "nightSchedule"
                    ? [qsTr("Off"), qsTr("Sunset to Sunrise"),
                       qsTr("Custom times"), qsTr("Always on")]
                    : (rw.def && rw.def.length > 0) ? rw.def
                    : rw.key === "timeZone" ? ["Asia/Kolkata", "Asia/Dubai", "Europe/London",
                       "Europe/Berlin", "America/New_York",
                       "America/Chicago", "America/Denver",
                       "America/Los_Angeles", "Australia/Sydney",
                       "Asia/Singapore", "Asia/Tokyo", "UTC"]
                    : (rw.def && rw.def.length > 0) ? rw.def : []
                value: rw.key === "nightSchedule"
                    ? Backend.nightShiftSchedule
                    : rw.key === "screenSaverIdle"
                        ? Backend.screenSaverIdle
                    : rw.key === "recentMax" ? PersonalInput.recentMax
                    : rw.key === "minimiseEffect"
                        ? PersonalInput.minimiseEffect
                    : rw.key === "titlebarDblClick"
                        ? PersonalInput.titlebarDoubleClick
                    : rw.key === "hotTL"
                        ? PersonalInput.hotCornerTopLeft
                    : rw.key === "hotTR"
                        ? PersonalInput.hotCornerTopRight
                    : rw.key === "hotBL"
                        ? PersonalInput.hotCornerBottomLeft
                    : rw.key === "hotBR"
                        ? PersonalInput.hotCornerBottomRight
                    : rw.key === "localeRegion"
                        ? PersonalInput.localeRegion
                    : rw.key === "localeTemp"
                        ? PersonalInput.localeTemperature
                    : rw.key === "localeMeasure"
                        ? PersonalInput.localeMeasurement
                    : rw.key === "localeFirstDay"
                        ? PersonalInput.localeFirstDay
                    : rw.key === "localeNumber"
                        ? PersonalInput.localeNumberFormat
                    : rw.key === "textHighlight"
                        ? PersonalInput.textHighlight
                    : rw.key === "addLanguage"
                        ? PersonalInput.preferredLanguages
                    : rw.key === "calendarSystem"
                        ? PersonalInput.calendarSystem
                    : rw.key === "backupAuto"
                        ? PersonalInput.backupAuto
                    : rw.key === "efiBootNext"
                        ? PersonalInput.efiBootNext
                    : rw.key === "backupRestore"
                        ? PersonalInput.snapshotRestore
                    : rw.key === "betaUpdates"
                        ? Backend.betaUpdates
                    : rw.key === "zoomStyle"
                        ? PersonalInput.zoomStyle
                    : rw.key === "showWindowsMode"
                        ? PersonalInput.showWindowsMode
                    : rw.key === "airplayAllow"
                        ? PersonalInput.airplayAllow
                    : rw.key === "receiveFrom"
                        ? (!Backend.bluetoothSharing
                               ? qsTr("No One")
                           : Backend.bluetoothDiscoverable
                               ? qsTr("Everyone for 10 Minutes")
                               : qsTr("Contacts Only"))
                    : rw.key === "timeZone"
                        ? (Backend.timeZoneName.length > 0
                           ? Backend.timeZoneName : Backend.timeZone)
                        : qsTr("Unknown")
                onPicked: v => {
                    if (rw.key === "nightSchedule")
                        Backend.setNightShiftSchedule(v)
                    else if (rw.key === "screenSaverIdle")
                        Backend.setScreenSaverIdle(v)
                    else if (rw.key === "recentMax")
                        PersonalInput.setRecentMax(v)
                    else if (rw.key === "minimiseEffect")
                        PersonalInput.setMinimiseEffect(v)
                    else if (rw.key === "titlebarDblClick")
                        PersonalInput.setTitlebarDoubleClick(v)
                    else if (rw.key === "hotTL")
                        PersonalInput.setHotCorner("topLeft", v)
                    else if (rw.key === "hotTR")
                        PersonalInput.setHotCorner("topRight", v)
                    else if (rw.key === "hotBL")
                        PersonalInput.setHotCorner("bottomLeft", v)
                    else if (rw.key === "hotBR")
                        PersonalInput.setHotCorner("bottomRight", v)
                    else if (rw.key === "localeRegion")
                        PersonalInput.setLocaleRegion(v)
                    else if (rw.key === "localeTemp")
                        PersonalInput.setLocaleTemperature(v)
                    else if (rw.key === "localeMeasure")
                        PersonalInput.setLocaleMeasurement(v)
                    else if (rw.key === "localeFirstDay")
                        PersonalInput.setLocaleFirstDay(v)
                    else if (rw.key === "localeNumber")
                        PersonalInput.setLocaleNumberFormat(v)
                    else if (rw.key === "textHighlight")
                        PersonalInput.setTextHighlight(v)
                    else if (rw.key === "addLanguage")
                        PersonalInput.addPreferredLanguage(v)
                    else if (rw.key === "calendarSystem")
                        PersonalInput.setCalendarSystem(v)
                    else if (rw.key === "backupAuto")
                        PersonalInput.setBackupAuto(v)
                    else if (rw.key === "efiBootNext")
                        PersonalInput.setEfiBootNext(v)
                    else if (rw.key === "backupRestore") {
                        if (v.indexOf("#") === 0) {
                            root.pendingRestore = v
                            restoreDialog.open() } }
                    else if (rw.key === "betaUpdates")
                        Backend.setBetaUpdates(v)
                    else if (rw.key === "zoomStyle")
                        PersonalInput.setZoomStyle(v)
                    else if (rw.key === "showWindowsMode")
                        PersonalInput.setShowWindowsMode(v)
                    else if (rw.key === "airplayAllow")
                        PersonalInput.setAirplayAllow(v)
                    else if (rw.key === "receiveFrom") {
                        PersonalInput.setReceiveFrom(v)
                        Backend.refreshBluetooth()
                        Backend.refreshNetwork() }
                    else if (rw.key === "timeZone") Backend.setTimeZone(v) } }
                     } }
            Loader { active: rw.kind === "slider"
                     sourceComponent: Component {
            GlassSlider { visible: rw.kind === "slider"
                width: Math.min(150, rw.width * 0.45)
                label: rw.label
                percentMode: "range"; defaultValue: rw.def
                from: 0; to: 1
                property real val: { var rev = root.prefRev
                    return rw.kind === "slider"
                    ? rw.getPref(rw.def) : 0 }
                Component.onCompleted: value = val
                onValChanged: value = val
                onMoved: v => {
                    rw.setPref(v) } }
                     } }
            Loader { active: rw.kind === "realSlider"
                     sourceComponent: Component {
            GlassSlider { visible: rw.kind === "realSlider"
                width: Math.min(150, rw.width * 0.45)
                label: rw.label
                percentMode: "range"
                from: 0; to: 1
                property real shown: rw.key === "soundOut"
                    ? Math.max(0, Backend.outputVolume)
                    : rw.key === "soundBalance"
                      ? (Backend.outputBalance >= 0
                         ? Backend.outputBalance : 0.5)
                    : rw.key === "nightTemp" ? Backend.nightShiftTemp
                    : rw.key === "keyRate" ? Backend.keyRepeatRate
                    : rw.key === "keyDelay" ? Backend.keyRepeatDelay
                    : rw.key === "pointerSize" ? Backend.pointerSize
                    : rw.key === "dblClick" ? Backend.doubleClickSpeed
                    : rw.key === "mouseScroll"
                        ? Backend.mouseScrollSpeed
                    : rw.key === "zoomStep" ? PersonalInput.zoomStep
                      : rw.key === "soundIn" ? Math.max(0, Backend.inputVolume) : 0
                Component.onCompleted: value = shown
                onShownChanged: value = shown
                onMoved: v => { if (rw.key === "soundOut")
                                    Backend.setOutputVolume(v)
                                else if (rw.key === "soundBalance")
                                    Backend.setOutputBalance(v)
                                else if (rw.key === "nightTemp")
                                    Backend.setNightShiftTemp(v)
                                else if (rw.key === "keyRate")
                                    Backend.setKeyRepeatRate(v)
                                else if (rw.key === "keyDelay")
                                    Backend.setKeyRepeatDelay(v)
                                else if (rw.key === "pointerSize")
                                    Backend.setPointerSize(v)
                                else if (rw.key === "dblClick")
                                    Backend.setDoubleClickSpeed(v)
                                else if (rw.key === "mouseScroll")
                                    Backend.setMouseScrollSpeed(v)
                                else if (rw.key === "zoomStep")
                                    PersonalInput.setZoomStep(v)
                                else if (rw.key === "soundIn") Backend.setInputVolume(v) } }
                     } }
            Loader { active: rw.kind === "check"
                     sourceComponent: Component {
            Rectangle { visible: rw.kind === "check"
                activeFocusOnTab: visible
                Keys.onSpacePressed: (event) => { if (!event.isAutoRepeat) checkArea.clicked(null) }
                Keys.onReturnPressed: (event) => { if (!event.isAutoRepeat) checkArea.clicked(null) }
                Keys.onEnterPressed: (event) => { if (!event.isAutoRepeat) checkArea.clicked(null) }
                Accessible.role: Accessible.CheckBox
                Accessible.name: rw.label
                Accessible.checkable: true
                Accessible.checked: val
                Accessible.onPressAction: checkArea.clicked(null)
                width: 20; height: 20; radius: 6
                anchors.verticalCenter: parent.verticalCenter
                property bool val: { var rev = root.prefRev
                    return rw.kind === "check"
                    ? rw.getPref(rw.def) : false }
                color: val ? (checkArea.pressed ? Theme.selection : Theme.accent)
                       : checkArea.pressed ? Theme.selection
                       : checkArea.containsMouse || activeFocus
                         ? Theme.hover : "transparent"
                border.color: activeFocus || val ? Theme.focusRing
                                                 : Theme.hairline
                border.width: activeFocus ? Theme.focusRingWidth : 1
                Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                GlassIcon { anchors.centerIn: parent; name: "check"
                    width: 12; height: 12; color: Theme.accentInk
                    visible: parent.val }
                MouseArea { id: checkArea; anchors.fill: parent
                    hoverEnabled: true; cursorShape: Qt.ArrowCursor
                    onClicked: {
                        rw.setPref(!parent.val) } } }
                     } }
            Loader { active: rw.kind === "info"
                     sourceComponent: Component {
            Rectangle { visible: rw.kind === "info"
                                 && rw.def === "Backend pending"
                anchors.verticalCenter: parent.verticalCenter
                implicitWidth: pendText.implicitWidth + 18
                implicitHeight: 22; radius: 11; color: Theme.capsule
                border.color: Theme.hairline; border.width: 1
                Text { textFormat: Text.PlainText; id: pendText; anchors.centerIn: parent
                       text: qsTr("Backend pending"); color: Theme.muted
                       font.family: Theme.font
                       font.pixelSize: Theme.subhead
                       font.weight: Font.DemiBold } }
                     } }
            Loader { active: rw.kind === "realInfo" || rw.kind === "info"
                     sourceComponent: Component {
            Text { textFormat: Text.PlainText; visible: rw.kind === "realInfo"
                            || (rw.kind === "info"
                                && rw.def !== "Backend pending")
                anchors.verticalCenter: parent.verticalCenter
                text: rw.kind === "realInfo" ? rw.realValue(rw.key)
                    : (typeof rw.def === "string" ? rw.def : "")
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.fontSize
                width: Math.min(implicitWidth, 280, rw.width * 0.45)
                elide: Text.ElideMiddle
                horizontalAlignment: rw.rtl ? Text.AlignLeft : Text.AlignRight }
                     } }
            Loader { active: !rw.knownKind
                     sourceComponent: Component {
            Text { textFormat: Text.PlainText; text: qsTr("Unknown")
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.fontSize } } }
            Loader { active: rw.kind === "nav" || rw.kind === "action"
                     sourceComponent: Component {
            GlassIcon { visible: rw.kind === "nav"
                                 || rw.kind === "action"
                anchors.verticalCenter: parent.verticalCenter
                name: rw.rtl ? "chevron-left" : "chevron-right"
                width: 13; height: 13
                color: Theme.muted
                // Translate, not x: the Row owns x positioning.
                transform: Translate {
                    x: rwArea.containsMouse && !Theme.reduceMotion
                       ? (rw.rtl ? -2 : 2) : 0
                    Behavior on x { NumberAnimation {
                        duration: Theme.reduceMotion ? 0
                                              : Theme.fadeMs
                        easing.type: Easing.OutCubic } } } } } } }
        Rectangle { visible: !rw.last; anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.leftMargin: rw.icon.length > 0 ? 52 : 14
            anchors.right: parent.right; height: 1; color: Theme.separator }
        MouseArea { id: rwArea; anchors.fill: parent
            enabled: rw.kind === "nav" || rw.kind === "action"
            hoverEnabled: enabled
            cursorShape: Qt.ArrowCursor
            onClicked: rw.activateNav() }
        Accessible.role: rw.navRow ? Accessible.Button
                                   : Accessible.ListItem
        Accessible.name: rw.kind === "realInfo"
            ? rw.label + ", " + rw.realValue(rw.key)
            : rw.kind === "info" && typeof rw.def === "string"
              && rw.def.length > 0 ? rw.label + ", " + rw.def
                                    : rw.label
        Accessible.description: rw.detail
        Accessible.ignored: !rw.navRow && rw.kind !== "info"
            && rw.kind !== "realInfo" && rw.knownKind
        Accessible.onPressAction: if (rw.navRow) rw.activateNav()
    }

    // Login items (Backend: ~/.config/autostart, system items from
    // /etc/xdg/autostart read-only). Toggle/remove/add are confirmed
    // by re-reading the autostart files; errors show verbatim.
    component LoginItemsSection: Column {
        id: loginSec
        spacing: 6
        property string removeName: ""
        property string removeFile: ""
        property int removeIndex: -1
        // One live gate (batch442 F5): disabled/hidden/opacity-0
        // section is faded, inert to mouse/keys/AT, drops focus.
        readonly property bool _live: loginSec.enabled
            && loginSec.visible && loginSec.opacity > 0
        property bool _refreshBusy: false
        property string _pendingFocusKind: ""
        property string _pendingFocusFile: ""
        property int _pendingFocusIndex: -1
        readonly property var addable: {
            var have = {}
            var items = Backend.loginItems || []
            for (var i = 0; i < items.length; ++i)
                if (items[i] && items[i].fileName)
                    have[items[i].fileName] = true
            return (Backend.loginApps || []).filter(
                a => a && a.id && a.name && !have[a.id])
        }
        // Duplicate app names disambiguated by id (batch442 F7).
        readonly property var addableLabels: {
            var counts = {}
            for (var i = 0; i < loginSec.addable.length; ++i)
                counts[loginSec.addable[i].name] =
                    (counts[loginSec.addable[i].name] || 0) + 1
            return loginSec.addable.map(a => counts[a.name] > 1
                ? qsTr("%1 (%2)").arg(a.name).arg(a.id) : a.name)
        }
        function _queueFocus(kind, file, index) {
            loginSec._pendingFocusKind = kind
            loginSec._pendingFocusFile = file || ""
            loginSec._pendingFocusIndex = index === undefined
                ? -1 : index
            Qt.callLater(loginSec._applyFocus)
        }
        function _applyFocus() {
            var kind = loginSec._pendingFocusKind
            if (kind.length === 0 || !loginSec._live) return
            loginSec._pendingFocusKind = ""
            if (kind === "picker") { loginPicker.forceActiveFocus(); return }
            var fallback = null
            for (var i = 0; i < loginRepeater.count; ++i) {
                var row = loginRepeater.itemAt(i)
                if (!row) continue
                var ctl = kind === "remove" ? row.removeRef
                                            : row.toggleRef
                if (ctl && ctl.visible && !fallback) fallback = ctl
                if (row.fileKey === loginSec._pendingFocusFile
                        && ctl && ctl.visible) {
                    ctl.forceActiveFocus(); return
                }
            }
            // Removed row: same index if it exists, else first
            // control, else Add picker / Refresh (batch442 F3).
            var idx = Math.min(loginSec._pendingFocusIndex,
                               loginRepeater.count - 1)
            if (idx >= 0) {
                var r2 = loginRepeater.itemAt(idx)
                var c2 = r2 ? (r2.toggleRef && r2.toggleRef.visible
                               ? r2.toggleRef : r2.removeRef) : null
                if (c2 && c2.visible) { c2.forceActiveFocus(); return }
            }
            if (fallback) { fallback.forceActiveFocus(); return }
            if (loginPicker.enabled) loginPicker.forceActiveFocus()
            else loginRefresh.forceActiveFocus()
        }
        Connections { target: Backend
            function onLoginChanged() {
                if (loginSec._pendingFocusKind.length > 0)
                    Qt.callLater(loginSec._applyFocus) } }
        on_LiveChanged: {
            if (loginSec._live) return
            var w = loginSec.Window.window
            var item = w ? w.activeFocusItem : null
            for (var n = item; n; n = n.parent)
                if (n === loginSec) { item.focus = false; break }
        }
        Timer { id: loginRefreshLatch; interval: 600
                onTriggered: loginSec._refreshBusy = false }
        Row { width: parent.width
            Text { textFormat: Text.PlainText; text: qsTr("Open at Login")
                   color: loginSec._live ? Theme.muted
                                         : Theme.disabledText
                   width: parent.width - loginRefresh.width
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   font.weight: Font.DemiBold; leftPadding: 14
                   anchors.verticalCenter: parent.verticalCenter }
            GlassButton { id: loginRefresh; label: qsTr("Refresh")
                          enabled: loginSec._live
                              && !loginSec._refreshBusy
                          onClicked: {
                              if (!loginSec._live
                                      || loginSec._refreshBusy) return
                              loginSec._refreshBusy = true
                              loginRefreshLatch.restart()
                              Backend.refreshLoginItems() } } }
        Rectangle { width: parent.width; radius: 12
            color: loginSec._live ? Theme.grouped
                                  : Theme.disabledCapsule
            border.color: Theme.separator; border.width: 1
            implicitHeight: loginCol.implicitHeight
            Column { id: loginCol; width: parent.width
                Text { textFormat: Text.PlainText; visible: (Backend.loginItems || []).length === 0
                    width: parent.width; leftPadding: 14; rightPadding: 14
                    topPadding: 14; bottomPadding: 14
                    wrapMode: Text.WordWrap
                    text: qsTr("No login items. Add an app below and it will open when you log in.")
                    color: loginSec._live ? Theme.muted
                                          : Theme.disabledText
                    font.family: Theme.font
                    font.pixelSize: Theme.fontSize }
                Repeater { id: loginRepeater
                    model: Backend.loginItems || []
                    delegate: Item { id: li
                        required property var modelData
                        required property int index
                        // Malformed rows degrade labelled (F8):
                        // no exec deref, unknown scope gets no
                        // controls and no "System" label.
                        readonly property string itemName:
                            li.modelData && li.modelData.name
                                ? String(li.modelData.name)
                                : qsTr("Unknown app")
                        readonly property string fileKey:
                            li.modelData && li.modelData.fileName
                                ? String(li.modelData.fileName) : ""
                        readonly property bool isUser:
                            !!li.modelData
                            && li.modelData.scope === "user"
                        readonly property bool isSystem:
                            !!li.modelData
                            && li.modelData.scope === "system"
                        readonly property bool itemEnabled:
                            !!li.modelData
                            && li.modelData.enabled === true
                        property var toggleRef: liToggle
                        property var removeRef: liRemove
                        width: parent ? parent.width : 520
                        implicitHeight: 52
                        Accessible.role: Accessible.ListItem
                        Accessible.name: qsTr("%1, %2, %3")
                            .arg(li.itemName)
                            .arg(li.itemEnabled
                                 ? qsTr("opens at login")
                                 : qsTr("disabled"))
                            .arg(li.isSystem ? qsTr("system")
                                 : li.isUser ? qsTr("user")
                                 : qsTr("unknown scope"))
                        Rectangle { id: liIcon
                            anchors.left: parent.left
                            anchors.leftMargin: 14
                            anchors.verticalCenter: parent.verticalCenter
                            width: 28; height: 28; radius: 7
                            color: loginSec._live ? Theme.capsule
                                                  : Theme.disabledCapsule
                            GlassIcon { anchors.centerIn: parent
                                name: "app-window"; width: 16; height: 16
                                color: loginSec._live ? Theme.muted
                                                      : Theme.disabledText } }
                        Column { anchors.left: liIcon.right
                            anchors.leftMargin: 10
                            anchors.right: liBtns.left
                            anchors.rightMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 1
                            Text { textFormat: Text.PlainText; id: liName; width: parent.width
                                   elide: Text.ElideRight
                                   text: li.itemName
                                   color: loginSec._live ? Theme.text
                                                         : Theme.disabledText
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize
                                   Accessible.role: Accessible.ListItem
                                   Accessible.name: li.Accessible.name
                                   MouseArea { id: liNameHover
                                       anchors.fill: parent
                                       hoverEnabled: true
                                       acceptedButtons: Qt.NoButton }
                                   GlassTooltip { text: li.itemName
                                       shown: liNameHover.containsMouse
                                           && liName.truncated } }
                            // No raw exec/path subtitle (F6).
                            Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                                   text: (li.itemEnabled
                                          ? qsTr("Opens at login")
                                          : qsTr("Disabled"))
                                       + (li.isSystem
                                           ? qsTr(" · System, read-only")
                                           : li.isUser ? ""
                                           : qsTr(" · Unknown scope"))
                                   color: loginSec._live ? Theme.muted
                                                         : Theme.disabledText
                                   font.family: Theme.font
                                   font.pixelSize: Theme.subhead } }
                        Row { id: liBtns; spacing: 8
                            anchors.right: parent.right
                            anchors.rightMargin: 14
                            anchors.verticalCenter: parent.verticalCenter
                            Text { textFormat: Text.PlainText; visible: !li.isUser
                                   text: li.isSystem ? qsTr("System")
                                                     : qsTr("Unknown")
                                   color: loginSec._live ? Theme.muted
                                                         : Theme.disabledText
                                   font.family: Theme.font
                                   font.pixelSize: Theme.subhead
                                   font.weight: Font.DemiBold
                                   anchors.verticalCenter: parent.verticalCenter }
                            GlassToggle { id: liToggle
                                visible: li.isUser
                                enabled: loginSec._live && li.isUser
                                on: li.itemEnabled
                                label: qsTr("%1, open at login")
                                    .arg(li.itemName)
                                anchors.verticalCenter: parent.verticalCenter
                                onToggled: v => {
                                    if (!loginSec._live) return
                                    loginSec._queueFocus(
                                        "toggle", li.fileKey, li.index)
                                    Backend.setLoginItemEnabled(
                                        li.fileKey, v) } }
                            GlassButton { id: liRemove
                                visible: li.isUser
                                enabled: loginSec._live && li.isUser
                                label: loginSec.width < 380
                                    ? qsTr("−") : qsTr("Remove…")
                                anchors.verticalCenter: parent.verticalCenter
                                Accessible.name: qsTr(
                                    "Remove %1 from login items")
                                    .arg(li.itemName)
                                onClicked: {
                                    if (!loginSec._live) return
                                    loginSec.removeName = li.itemName
                                    loginSec.removeFile = li.fileKey
                                    loginSec.removeIndex = li.index
                                    loginRemoveDialog.open() } } }
                        Rectangle { anchors.bottom: parent.bottom
                            anchors.left: parent.left; anchors.leftMargin: 14
                            anchors.right: parent.right; height: 1
                            color: Theme.separator
                            visible: li.index
                                < (Backend.loginItems || []).length - 1 } } }
                Item { width: parent.width; implicitHeight: 52
                    Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 14
                           anchors.verticalCenter: parent.verticalCenter
                           text: qsTr("Add item")
                           color: loginSec._live ? Theme.text
                                                 : Theme.disabledText
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize }
                    Picker { id: loginPicker
                        anchors.right: parent.right
                        anchors.rightMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.min(implicitWidth,
                            Math.max(110, loginSec.width - 124))
                        label: qsTr("Add item")
                        pickOnArrow: false
                        options: loginSec.addableLabels
                        optionIds: loginSec.addable.map(a => a.id)
                        value: loginSec.addable.length > 0
                            ? qsTr("Choose an app…")
                            : qsTr("No more apps to add")
                        enabled: loginSec._live
                            && loginSec.addable.length > 0
                        onPicked: v => {
                            if (!loginSec._live) return
                            loginSec._queueFocus("picker", "", -1)
                            Backend.addLoginItem(v) } }
                    Rectangle { anchors.top: parent.top
                        anchors.left: parent.left; anchors.leftMargin: 14
                        anchors.right: parent.right; height: 1
                        color: Theme.separator
                        visible: (Backend.loginItems || []).length > 0 } } } }
        BackendError { message: Backend.loginError }
        GlassDialog { id: loginRemoveDialog; destructive: true
            title: qsTr("Remove “%1” from login items?").arg(loginSec.removeName)
            message: qsTr("It will no longer open when you log in. The app itself is not removed, and you can add it again here.")
            confirmLabel: qsTr("Remove")
            Component.onCompleted: {
                loginRemoveDialog.parent = loginSec.Window.contentItem
                loginRemoveDialog.anchors.fill = loginRemoveDialog.parent }
            onConfirmed: {
                loginSec._queueFocus("toggle", "",
                                     loginSec.removeIndex)
                Backend.removeLoginItem(loginSec.removeFile) } }
    }

    component T1Section: Column {
        id: sec
        property string title: ""
        property var rows: []
        property string ctx: ""
        // Surface behind the card, for the corner cutouts that
        // keep row hover/pressed fill inside the card radius
        // (batch507 F2). Panes sit on contentSurface; the
        // Connect sheet passes Theme.panelColor.
        property color surfaceColor: Theme.contentSurface
        signal navClicked(string title, string target)
        width: parent ? parent.width : 520
        spacing: Theme.sectionHeaderGap
        Text { textFormat: Text.PlainText; visible: sec.title.length > 0
               // split/join: replace() substitutes only the
               // first {app} and expands $-patterns in ctx
               // (batch507 F3).
               text: sec.title.split("{app}").join(sec.ctx)
               color: sec.enabled ? Theme.text : Theme.disabledText
               font.family: Theme.font
               font.pixelSize: Theme.fontSize; font.weight: Font.DemiBold
               width: parent.width
               leftPadding: LayoutMirroring.enabled ? 14 : 2
               rightPadding: LayoutMirroring.enabled ? 2 : 14
               horizontalAlignment: LayoutMirroring.enabled
                   ? Text.AlignRight : Text.AlignLeft
               elide: LayoutMirroring.enabled ? Text.ElideLeft
                                              : Text.ElideRight
               Accessible.role: Accessible.Heading
               Accessible.name: text }
        Rectangle { width: parent.width; radius: 12
            color: sec.enabled ? Theme.grouped
                : Qt.rgba(Theme.grouped.r, Theme.grouped.g,
                          Theme.grouped.b, Theme.grouped.a * 0.5)
            border.color: sec.enabled ? Theme.separator
                                      : Theme.disabledGlyph
            border.width: 1
            implicitHeight: secCol.implicitHeight
            Accessible.ignored: true
            Column { id: secCol; width: parent.width
                Repeater { model: sec.rows
                    delegate: T1Row { id: r
                        required property var modelData
                        required property int index
                        row: r.modelData; ctx: sec.ctx
                        last: r.index === sec.rows.length - 1
                        onNavClicked: (t, tg) => sec.navClicked(t, tg) } } }
            // Corner cutouts + border overlay (batch507 F2): row
            // hover/pressed fill (radius Theme.radiusRow) poked
            // past the card's radius-12 corners and painted over
            // the hairline border. Cutouts repaint the surface
            // outside each corner arc; the overlay redraws the
            // border above the rows. No shader mask: MultiEffect
            // renders nothing under the software RHI backend
            // (GlassIcon.qml).
            Repeater { model: 4
                delegate: Shape {
                    required property int index
                    readonly property bool isRight: index % 2 === 1
                    readonly property bool isBottom: index >= 2
                    width: 12; height: 12; z: 2
                    x: isRight ? parent.width - width : 0
                    y: isBottom ? parent.height - height : 0
                    Accessible.ignored: true
                    ShapePath {
                        fillColor: sec.surfaceColor
                        strokeWidth: 0; strokeColor: "transparent"
                        startX: isRight ? 12 : 0
                        startY: isBottom ? 12 : 0
                        PathLine { x: isRight ? 0 : 12
                                   y: isBottom ? 12 : 0 }
                        PathArc { x: isRight ? 12 : 0
                                  y: isBottom ? 0 : 12
                                  radiusX: 12; radiusY: 12
                                  direction: (isRight === isBottom)
                                      ? PathArc.Counterclockwise
                                      : PathArc.Clockwise }
                        PathLine { x: isRight ? 12 : 0
                                   y: isBottom ? 12 : 0 } } } }
            Rectangle { anchors.fill: parent; radius: 12; z: 3
                color: "transparent"
                border.color: sec.enabled ? Theme.separator
                                          : Theme.disabledGlyph
                border.width: 1
                Accessible.ignored: true } }
    }

    FolderDialog { id: privateFolderDialog
        title: qsTr("Choose a private folder")
        onAccepted: PersonalInput.togglePrivateFolder(
            root.localPathFromUrl(selectedFolder)) }

    FileDialog { id: proofDialog
        title: qsTr("Choose a proof of purchase")
        onAccepted: PersonalInput.addProofOfPurchase(
            root.localPathFromUrl(selectedFile)) }

    FileDialog { id: profileDialog
        title: qsTr("Choose a configuration profile")
        nameFilters: [qsTr("Profiles (*.mobileconfig *.plist)")]
        onAccepted: PersonalInput.installProfile(
            root.localPathFromUrl(selectedFile)) }

    GlassDialog { id: resetControlsDialog; destructive: true
        title: qsTr("Reset Control Centre?")
        message: qsTr("Menu bar controls, clock style and fast user switching return to their defaults. Your other settings are not changed.")
        confirmLabel: qsTr("Reset")
        Component.onCompleted: {
            resetControlsDialog.parent = root.Window.contentItem
            resetControlsDialog.anchors.fill =
                resetControlsDialog.parent }
        onConfirmed: {
            // Every shell-consumed menu-bar key, incl. the
            // controls the old map omitted (batch1022 F2).
            var defaults = {
                "menu-bar-show-menu-bar-background": false,
                "menu-bar-clock-style": "Glass",
                "menu-bar-show-date": true,
                "menu-bar-show-day-of-the-week": true,
                "menu-bar-show-seconds": false,
                "menu-bar-flash-the-time-separators": false,
                "menu-bar-wi-fi": true, "menu-bar-bluetooth": true,
                "menu-bar-airdrop-nearby-sharing": false,
                "menu-bar-focus": true,
                "menu-bar-stage-manager": false,
                "menu-bar-screen-mirroring": false,
                "menu-bar-display": false,
                "menu-bar-sound": true,
                "menu-bar-now-playing": true,
                "menu-bar-accessibility-shortcuts": false,
                "menu-bar-battery": true,
                "menu-bar-show-battery-percentage": true,
                "menu-bar-search": true,
                "vpn-show-vpn-status-in-menu-bar": false,
                "menu-bar-vpn": false,
                "menu-bar-time-machine-backup": false,
                "menu-bar-fast-user-switching-menu": "Icon",
                "lock-screen-fast-user-switching-menu": "Icon",
                "menu-bar-show-when-active": "Always",
                "menu-bar-timer": false,
                "menu-bar-weather": false }
            for (var k in defaults)
                Backend.sharedSet("customize/" + k, defaults[k])
            root.prefRev++
        } }

    GlassDialog { id: restoreDialog; destructive: true
        title: qsTr("Restore snapshot %1?")
                   .arg(root.pendingRestore)
        message: qsTr("The system rolls back to this snapshot at the next restart. Work done since the snapshot stays in the current snapshot until then, and this cannot be undone from here after restarting.")
        confirmLabel: qsTr("Restore at Restart")
        Component.onCompleted: {
            restoreDialog.parent = root.Window.contentItem
            restoreDialog.anchors.fill = restoreDialog.parent }
        onConfirmed: PersonalInput.restoreSnapshot(
            root.pendingRestore) }

    // Manual date/time sheet: one field, validated in the
    // backend; setting it turns network time off.
    GlassSheet { id: manualDateSheet
        // batch1022 F5: validate inline; close only on a
        // confirmed success status, never ahead of an error.
        readonly property bool valid:
            root.validManualDate(manualDateInput.text)
        function submit() {
            if (!manualDateSheet.valid) return
            PersonalInput.setManualDateTime(
                manualDateInput.text.trim())
            if (PersonalInput.error.length === 0
                    && PersonalInput.status.length > 0) {
                manualDateSheet.close()
                Backend.refreshWired() } }
        title: qsTr("Set Date and Time Manually")
        sheetWidth: 460; sheetHeight: 250
        Component.onCompleted: {
            manualDateSheet.parent = root.Window.contentItem
            manualDateSheet.anchors.fill = manualDateSheet.parent }
        Column { anchors.fill: parent; spacing: 12
            Row { spacing: 12
                Text { text: qsTr("Date and time"); color: Theme.text
                       width: 118
                       horizontalAlignment: Text.AlignRight
                       anchors.verticalCenter: parent.verticalCenter
                       font.family: Theme.font
                       font.pixelSize: Theme.fontSize }
                Rectangle { width: 232; height: 30; radius: 15
                    color: Theme.capsule; border.width: 1
                    border.color: manualDateInput.activeFocus
                                  ? Theme.focusRing : Theme.hairline
                    TextInput { id: manualDateInput
                        maximumLength: 19
                        Accessible.role: Accessible.EditableText
                        Accessible.name: qsTr("Date and time, yyyy-MM-dd HH:mm")
                        Keys.onReturnPressed: manualDateSheet.submit()
                        Keys.onEnterPressed: manualDateSheet.submit()
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        verticalAlignment: TextInput.AlignVCenter
                        clip: true; color: Theme.text
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSize }
                    Text { visible: manualDateInput.text.length === 0
                        anchors.left: parent.left
                        anchors.leftMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("yyyy-MM-dd HH:mm")
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.fontSize } } }
            Text { width: parent.width; wrapMode: Text.WordWrap
                   text: qsTr("Network time is turned off and the system clock is set to this time. Administrator approval may be asked.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout; lineHeight: 1.18 }
            Text { visible: manualDateInput.text.length > 0
                       && !manualDateSheet.valid
                   width: parent.width; wrapMode: Text.WordWrap
                   text: qsTr("Enter a real date and time as yyyy-MM-dd HH:mm.")
                   color: Theme.dangerText; font.family: Theme.font
                   font.pixelSize: Theme.callout }
            BackendError { message: PersonalInput.error }
            Row { anchors.right: parent.right; spacing: 10
                GlassButton { label: qsTr("Cancel")
                    onClicked: manualDateSheet.close() }
                GlassButton { primary: true
                    label: qsTr("Set Date and Time")
                    enabled: manualDateSheet.valid
                    onClicked: manualDateSheet.submit() } } } }

    // Sheet instead of subpage-push where video grammar is a
    // modal card (Hot Corners, Clock Options, Shortcuts): same
    // real rows, dimmed window behind, Done bottom-right.
    GlassSheet { id: genericSheet
        title: root.sheetTitle
        sheetWidth: 520; sheetHeight: 460
        Component.onCompleted: {
            genericSheet.parent = root.Window.contentItem
            genericSheet.anchors.fill = genericSheet.parent }
        Column { anchors.fill: parent; spacing: 12
            Flickable { width: parent.width
                        height: parent.height - 52; clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        flickableDirection: Flickable.VerticalFlick
                        pressDelay: 50
                        contentHeight: sheetCol.implicitHeight
                Column { id: sheetCol; width: parent.width; spacing: 14
                    Repeater { model: root.subpages[root.sheetSub] || []
                        delegate: T1Section { id: ss
                            required property var modelData
                            title: ss.modelData[0]
                            rows: ss.modelData[1]; ctx: root.sheetTitle
                            onNavClicked: (t, tg) => {
                                genericSheet.close()
                                root.handleNav(t, tg) } } } } }
            Row { anchors.right: parent.right
                GlassButton { primary: true; label: qsTr("Done")
                              onClicked: genericSheet.close() } } } }
    // Add Controls picker (video 02:00 / 26:43): search +
    // categories + tiles. Tiles toggle the same shared menu-bar
    // keys as the checklist below, applied live by the shell.
    GlassSheet { id: addControlsSheet
        title: qsTr("Add Controls")
        sheetWidth: 640; sheetHeight: 520
        property string query: ""
        property string category: "All Controls"
        // batch1022 F10: never reopen pre-filtered.
        onShownChanged: if (shown) {
            addControlsSheet.query = ""
            addControlsSheet.category = "All Controls"
            acSearch.text = "" }
        readonly property var controls: [
            { name: "Wi-Fi", cat: "Connectivity", icon: "wifi",
              key: "menu-bar-wi-fi", def: true },
            { name: "Bluetooth", cat: "Connectivity", icon: "bluetooth",
              key: "menu-bar-bluetooth", def: true },
            { name: "Nearby Sharing", cat: "Connectivity", icon: "nearby",
              key: "menu-bar-airdrop-nearby-sharing", def: false },
            { name: "VPN", cat: "Connectivity", icon: "vpn",
              key: "menu-bar-vpn", def: false },
            { name: "Display", cat: "Display & Brightness",
              icon: "brightness", key: "menu-bar-display", def: false },
            { name: "Sound", cat: "Sounds", icon: "sound",
              key: "menu-bar-sound", def: true },
            { name: "Now Playing", cat: "Now Playing", icon: "play",
              key: "menu-bar-now-playing", def: true },
            { name: "Focus", cat: "Focus", icon: "focus",
              key: "menu-bar-focus", def: true },
            { name: "Screen Mirroring", cat: "Display & Brightness",
              icon: "mirror", key: "menu-bar-screen-mirroring",
              def: false },
            { name: "Battery", cat: "Utilities", icon: "battery",
              key: "menu-bar-battery", def: true },
            { name: "Spotlight", cat: "Utilities", icon: "search",
              key: "menu-bar-search", def: true },
            { name: "Timer", cat: "Clock", icon: "clock",
              key: "menu-bar-timer", def: false },
            { name: "Weather", cat: "Utilities", icon: "weather",
              key: "menu-bar-weather", def: false },
            { name: "Accessibility", cat: "Accessibility",
              icon: "accessibility",
              key: "menu-bar-accessibility-shortcuts", def: false },
            { name: "Stage Manager", cat: "Desktop",
              icon: "grid", key: "menu-bar-stage-manager",
              def: false } ]
        Component.onCompleted: {
            addControlsSheet.parent = root.Window.contentItem
            addControlsSheet.anchors.fill = addControlsSheet.parent }
        Column { anchors.fill: parent; spacing: 12
            Rectangle { width: 260; height: 32; radius: 16
                color: Theme.capsule; border.width: 1
                border.color: acSearch.activeFocus ? Theme.accent
                                                   : Theme.hairline
                GlassIcon { anchors.left: parent.left
                    anchors.leftMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    name: "search"; width: 14; height: 14
                    color: Theme.muted }
                TextInput { id: acSearch
                    // batch1022 F1: placeholder is visual only.
                    Accessible.role: Accessible.EditableText
                    Accessible.name: qsTr("Search Controls")
                    anchors.fill: parent
                    anchors.leftMargin: 30; anchors.rightMargin: 12
                    verticalAlignment: TextInput.AlignVCenter
                    clip: true; color: Theme.text
                    font.family: Theme.font
                    font.pixelSize: Theme.fontSize
                    onTextChanged: addControlsSheet.query = text }
                Text { visible: acSearch.text.length === 0
                    anchors.left: parent.left; anchors.leftMargin: 30
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Search Controls"); color: Theme.muted
                    font.family: Theme.font
                    font.pixelSize: Theme.fontSize } }
            Row { width: parent.width
                  height: parent.height - 108; spacing: 16
                Column { width: 168; spacing: 2
                    Repeater { model: ["All Controls", "Clock",
                                       "Connectivity", "Desktop",
                                       "Display & Brightness", "Focus",
                                       "Now Playing", "Sounds",
                                       "Utilities", "Accessibility"]
                        delegate: Rectangle { id: catRow
                            required property string modelData
                            // batch1022 F1: keyboard/AT reachable.
                            function pick() {
                                addControlsSheet.category =
                                    catRow.modelData }
                            activeFocusOnTab: true
                            Keys.onSpacePressed: catRow.pick()
                            Keys.onReturnPressed: catRow.pick()
                            Keys.onEnterPressed: catRow.pick()
                            Keys.onUpPressed:
                                root.stepRadio(catRow, -1, true)
                            Keys.onDownPressed:
                                root.stepRadio(catRow, 1, true)
                            Accessible.role: Accessible.RadioButton
                            Accessible.name: catRow.modelData
                            Accessible.checkable: true
                            Accessible.checked:
                                addControlsSheet.category
                                === catRow.modelData
                            Accessible.onPressAction: catRow.pick()
                            width: 168; height: 30; radius: 8
                            border.width: catRow.activeFocus ? 2 : 0
                            border.color: Theme.focusRing
                            color: addControlsSheet.category
                                   === catRow.modelData
                                   ? Theme.selection
                                   : catArea.containsMouse ? Theme.hover
                                                           : "transparent"
                            Text { anchors.left: parent.left
                                   anchors.leftMargin: 10
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: catRow.modelData
                                   color: Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize }
                            MouseArea { id: catArea
                                anchors.fill: parent; hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: catRow.pick() } } } }
                Flickable { width: parent.width - 184
                            height: parent.height; clip: true
                            boundsBehavior: Flickable.StopAtBounds
                            flickableDirection: Flickable.VerticalFlick
                            pressDelay: 50
                            contentHeight: acFlow.implicitHeight
                    Flow { id: acFlow; width: parent.width; spacing: 14
                        Repeater { model: addControlsSheet.controls
                            delegate: Column { id: tile
                                required property var modelData
                                spacing: 5
                                visible: (addControlsSheet.category
                                              === "All Controls"
                                          || addControlsSheet.category
                                              === tile.modelData.cat)
                                    && tile.modelData.name.toLowerCase()
                                        .indexOf(addControlsSheet.query
                                                 .toLowerCase()) >= 0
                                readonly property bool on: {
                                    var rev = root.prefRev
                                    return Backend.sharedGet(
                                        "customize/"
                                        + root.menuSharedKey(
                                            tile.modelData.key),
                                        tile.modelData.def) === true }
                                // batch1022 F1: keyboard/AT toggle.
                                function pick() {
                                    Backend.sharedSet(
                                        "customize/"
                                        + root.menuSharedKey(
                                            tile.modelData.key),
                                        !tile.on)
                                    root.prefRev++ }
                                activeFocusOnTab: tile.visible
                                Keys.onSpacePressed: tile.pick()
                                Keys.onReturnPressed: tile.pick()
                                Keys.onEnterPressed: tile.pick()
                                Keys.onRightPressed: {
                                    var n = tile.nextItemInFocusChain(true)
                                    if (n) n.forceActiveFocus() }
                                Keys.onLeftPressed: {
                                    var n = tile.nextItemInFocusChain(false)
                                    if (n) n.forceActiveFocus() }
                                Keys.onDownPressed: {
                                    var n = tile.nextItemInFocusChain(true)
                                    if (n) n.forceActiveFocus() }
                                Keys.onUpPressed: {
                                    var n = tile.nextItemInFocusChain(false)
                                    if (n) n.forceActiveFocus() }
                                Accessible.role: Accessible.CheckBox
                                Accessible.name: tile.modelData.name
                                Accessible.checkable: true
                                Accessible.checked: tile.on
                                Accessible.onPressAction: tile.pick()
                                Rectangle { width: 118; height: 62
                                    radius: 31
                                    color: tile.on ? Theme.accent
                                                   : Theme.capsule
                                    border.width: tile.activeFocus
                                        ? 3 : 1
                                    border.color: tile.activeFocus
                                        ? Theme.focusRing
                                        : tile.on ? Theme.accent
                                                  : Theme.hairline
                                    Behavior on color { ColorAnimation {
                                        duration: Theme.fadeMs } }
                                    Row { anchors.centerIn: parent
                                          spacing: 7
                                        GlassIcon {
                                            name: tile.modelData.icon
                                            width: 18; height: 18
                                            color: tile.on
                                                ? Theme.accentInk
                                                : Theme.text
                                            anchors.verticalCenter: parent.verticalCenter }
                                        Text { text: tile.on
                                                   ? qsTr("On")
                                                   : qsTr("Off")
                                               color: tile.on
                                                   ? Theme.accentInk
                                                   : Theme.muted
                                               font.family: Theme.font
                                               font.pixelSize: Theme.callout
                                               anchors.verticalCenter: parent.verticalCenter } }
                                    MouseArea { anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: tile.pick() } }
                                Text { anchors.horizontalCenter: parent.horizontalCenter
                                       text: tile.modelData.name
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.callout } } } } } }
            Row { width: parent.width
                Text { width: parent.width - 110
                       wrapMode: Text.WordWrap
                       text: qsTr("Tap a control to show or hide it in the menu bar. Changes apply immediately.")
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.subhead
                       anchors.verticalCenter: parent.verticalCenter }
                GlassButton { primary: true; label: qsTr("Done")
                    anchors.verticalCenter: parent.verticalCenter
                    onClicked: addControlsSheet.close() } } } }
    FileDialog { id: wpFileDialog
        title: qsTr("Choose a picture")
        nameFilters: [qsTr("Pictures (*.jpg *.jpeg *.png *.webp *.bmp)")]
        onAccepted: {
            // One apply: copy + wallpaper/* keys in a single
            // sync (a lock pick also clears lockSame, else the
            // lock would keep showing the desktop picture).
            var r = Backend.applyWallpaper(root.wpTarget,
                                           selectedFile.toString())
            if (r.ok) {
                root.wpError = r.warning || ""
                root.prefRev++
            } else root.wpError = r.error
        } }

    // Built-in grid + your-picture tile for one surface (desktop/lock).
    component WallpaperPicker: Flow {
        id: wpk
        property string which: "desktop"
        width: parent ? parent.width : 520; spacing: 14
        // Tiles scale down with a narrow pane (aspect kept)
        // instead of clipping at a fixed 152px (batch429 F6).
        readonly property real tileW: Math.min(152, Math.max(0, width))
        readonly property real tileH: tileW * 95 / 152
        // One live gate for mouse, keys and AT: a disabled,
        // hidden or opacity-0 picker picks nothing (F3).
        readonly property bool live: enabled && visible && opacity > 0
        property bool _chooseLatch: false
        Timer { id: chooseLatchTimer; interval: 600
                onTriggered: wpk._chooseLatch = false }
        onLiveChanged: if (!live) wpk._dropFocus()
        function _collect(item, out) {
            for (var i = 0; i < item.children.length; ++i) {
                out.push(item.children[i])
                wpk._collect(item.children[i], out)
            }
        }
        function _dropFocus() {
            var ds = []
            wpk._collect(wpk, ds)
            for (var i = 0; i < ds.length; ++i)
                if (ds[i].activeFocus) ds[i].focus = false
        }
        function _valid(m) {
            return !!m && !!m.exists && String(m.id) !== ""
        }
        // Roving tabindex (F1): the radio group is ONE Tab
        // stop — the selected tile, else the first pickable
        // one (custom when no builtin qualifies).
        function _tabId() {
            var rev = root.prefRev
            var cur = String(root.wpGet(wpk.which + "Id", "first-light"))
            var list = Backend.wallpaperBuiltins()
            var i
            for (i = 0; i < list.length; ++i)
                if (wpk._valid(list[i]) && String(list[i].id) === cur)
                    return cur
            if (cur === "custom"
                    && String(root.wpGet(wpk.which + "Custom", "")) !== "")
                return "custom"
            for (i = 0; i < list.length; ++i)
                if (wpk._valid(list[i])) return String(list[i].id)
            return String(root.wpGet(wpk.which + "Custom", "")) !== ""
                   ? "custom" : ""
        }
        function _tiles() {
            var out = []
            var list = Backend.wallpaperBuiltins()
            for (var i = 0; i < list.length; ++i) {
                if (!wpk._valid(list[i])) continue
                var d = wpRep.itemAt(i)
                if (d) out.push({ rect: d.tileRectRef,
                                  name: String(list[i].name) })
            }
            if (customTileCol.visible)
                out.push({ rect: customTileRect, name: qsTr("Your picture") })
            return out
        }
        // Arrows move focus AND selection in Flow geometry,
        // skipping missing/empty tiles (F1/F2).
        function _move(fromRect, dx, dy) {
            if (!wpk.live) return
            var ts = wpk._tiles()
            if (ts.length === 0) return
            var idx = -1
            for (var i = 0; i < ts.length; ++i)
                if (ts[i].rect === fromRect) idx = i
            if (idx < 0) {
                ts[0].rect.forceActiveFocus()
                ts[0].rect.pick()
                return
            }
            var cols = Math.max(1, Math.floor((wpk.width + wpk.spacing)
                                               / (wpk.tileW + wpk.spacing)))
            var next = Math.max(0, Math.min(ts.length - 1,
                                            idx + dx + dy * cols))
            ts[next].rect.forceActiveFocus()
            ts[next].rect.pick()
        }
        function _typeAhead(fromRect, text) {
            if (!wpk.live || !text || text.length !== 1) return false
            var ts = wpk._tiles()
            var idx = -1
            for (var i = 0; i < ts.length; ++i)
                if (ts[i].rect === fromRect) idx = i
            for (var k = 1; k <= ts.length; ++k) {
                var j = (idx + k) % ts.length
                if (ts[j].name.toLowerCase()
                        .indexOf(text.toLowerCase()) === 0) {
                    ts[j].rect.forceActiveFocus()
                    ts[j].rect.pick()
                    return true
                }
            }
            return false
        }
        Repeater { id: wpRep
            model: { var rev = root.prefRev
                     return Backend.wallpaperBuiltins() }
            delegate: Item { id: wpTile
                required property var modelData
                property var tileRectRef: tileRect
                width: wpk.tileW; height: wpCol.height
                readonly property bool isSelected:
                    String(root.wpGet(wpk.which + "Id", "first-light"))
                    === wpTile.modelData.id
                readonly property bool pickable: wpk._valid(wpTile.modelData)
                readonly property string shownName:
                    String(wpTile.modelData.name) !== ""
                    ? String(wpTile.modelData.name) : qsTr("Unavailable")
                Column { id: wpCol; spacing: 5
                    Rectangle { id: tileRect
                        width: wpk.tileW; height: wpk.tileH
                        radius: 12; clip: true
                        color: wpk.enabled ? Theme.capsule
                                           : Theme.disabledCapsule
                        // Focus ring is wider than the selected ring,
                        // so the two states never read as one.
                        border.color: tileRect.activeFocus
                                      || wpTile.isSelected ? Theme.accentText
                                                    : Theme.hairline
                        border.width: tileRect.activeFocus ? 3
                                      : wpTile.isSelected ? 2 : 1
                        activeFocusOnTab: wpTile.pickable
                            && wpk._tabId() === String(wpTile.modelData.id)
                        // Space fires on release, focus loss cancels,
                        // auto-repeat never re-fires (F4).
                        property bool _spaceArmed: false
                        onActiveFocusChanged:
                            if (!activeFocus) tileRect._spaceArmed = false
                        Keys.onSpacePressed: (event) => {
                            if (!event.isAutoRepeat)
                                tileRect._spaceArmed = true
                            event.accepted = true }
                        Keys.onReleased: (event) => {
                            if (event.key === Qt.Key_Space
                                    && tileRect._spaceArmed) {
                                tileRect._spaceArmed = false
                                tileRect.pick()
                                event.accepted = true } }
                        Keys.onReturnPressed: tileRect.pick()
                        Keys.onEnterPressed: tileRect.pick()
                        Keys.onRightPressed: wpk._move(tileRect, 1, 0)
                        Keys.onLeftPressed: wpk._move(tileRect, -1, 0)
                        Keys.onDownPressed: wpk._move(tileRect, 0, 1)
                        Keys.onUpPressed: wpk._move(tileRect, 0, -1)
                        Keys.onPressed: (event) => {
                            if (wpk._typeAhead(tileRect, event.text))
                                event.accepted = true }
                        function pick() {
                            if (!wpk.live || !wpTile.pickable
                                    || wpTile.isSelected) return
                            root.wpSet(wpk.which + "Id",
                                       wpTile.modelData.id) }
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: qsTr("%1 wallpaper for %2")
                            .arg(wpTile.shownName)
                            .arg(wpk.which === "lock"
                                 ? qsTr("lock screen") : qsTr("desktop"))
                        Accessible.selected: wpTile.isSelected
                        Accessible.checkable: true
                        Accessible.checked: wpTile.isSelected
                        Accessible.onPressAction: tileRect.pick()
                        Image { id: tileImg
                            anchors.fill: parent; asynchronous: true
                            fillMode: Image.PreserveAspectCrop
                            opacity: wpk.enabled && wpTile.pickable
                                     ? 1 : 0.45
                            source: root.wpDark() ? wpTile.modelData.darkUrl
                                                  : wpTile.modelData.lightUrl }
                        Text { anchors.centerIn: parent
                            // Missing file OR a load error: name the
                            // tile instead of a blank grey box (F2).
                            visible: !wpTile.modelData.exists
                                     || tileImg.status === Image.Error
                            width: parent.width - 16
                            elide: Text.ElideRight
                            horizontalAlignment: Text.AlignHCenter
                            text: wpTile.shownName
                            color: wpk.enabled && wpTile.pickable
                                   ? Theme.muted : Theme.disabledText
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSize }
                        // Ring above the image (tile border is
                        // under the photo) + hover state.
                        Rectangle { anchors.fill: parent; radius: 12
                            color: "transparent"
                            border.width: tileRect.activeFocus ? 3
                                          : wpTile.isSelected ? 2 : 1
                            border.color: !wpk.enabled ? Theme.hairline
                                          : tileRect.activeFocus
                                          || wpTile.isSelected
                                          ? Theme.focusRing
                                          : tileArea.containsMouse
                                            && wpTile.pickable
                                          ? Theme.muted : Theme.hairline
                            Behavior on border.color {
                                ColorAnimation {
                                    // Reduce Motion: no fade at all,
                                    // never a longer one (F7).
                                    duration: Theme.reduceMotion
                                              ? 0 : Theme.fadeMs } } } }
                    Text { id: tileLabel
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: wpk.tileW; elide: Text.ElideRight
                        horizontalAlignment: Text.AlignHCenter
                        text: wpTile.shownName
                        color: wpk.enabled && wpTile.pickable
                               ? Theme.text : Theme.disabledText
                        font.family: Theme.font; font.pixelSize: Theme.fontSize
                        font.weight: wpTile.isSelected ? Font.DemiBold
                                                   : Font.Normal } }
                // Tile + name label are one control (F1); click
                // focuses as well as picks.
                MouseArea { id: tileArea; anchors.fill: parent
                    hoverEnabled: true
                    enabled: wpk.live && wpTile.pickable
                    onClicked: { tileRect.forceActiveFocus()
                                 tileRect.pick() } }
                GlassTooltip { text: wpTile.shownName
                    shown: tileLabel.truncated && wpk.live
                           && (tileArea.containsMouse
                               || tileRect.activeFocus) } } }
        // Your picture (once chosen) + choose tile.
        Item { id: customTileCol
            width: wpk.tileW; height: customCol.height
            visible: String(root.wpGet(wpk.which + "Custom", "")) !== ""
            readonly property bool isSelected:
                String(root.wpGet(wpk.which + "Id", "")) === "custom"
            onVisibleChanged:
                if (!visible && customTileRect.activeFocus)
                    customTileRect.focus = false
            Column { id: customCol; spacing: 5
                Rectangle { id: customTileRect
                    width: wpk.tileW; height: wpk.tileH
                    radius: 12; clip: true
                    color: wpk.enabled ? Theme.capsule
                                       : Theme.disabledCapsule
                    border.color: customTileRect.activeFocus
                                  || customTileCol.isSelected ? Theme.accentText
                                                     : Theme.hairline
                    border.width: customTileRect.activeFocus ? 3
                                  : customTileCol.isSelected ? 2 : 1
                    activeFocusOnTab: wpk._tabId() === "custom"
                    property bool _spaceArmed: false
                    onActiveFocusChanged:
                        if (!activeFocus) customTileRect._spaceArmed = false
                    Keys.onSpacePressed: (event) => {
                        if (!event.isAutoRepeat)
                            customTileRect._spaceArmed = true
                        event.accepted = true }
                    Keys.onReleased: (event) => {
                        if (event.key === Qt.Key_Space
                                && customTileRect._spaceArmed) {
                            customTileRect._spaceArmed = false
                            customTileRect.pick()
                            event.accepted = true } }
                    Keys.onReturnPressed: customTileRect.pick()
                    Keys.onEnterPressed: customTileRect.pick()
                    Keys.onRightPressed: wpk._move(customTileRect, 1, 0)
                    Keys.onLeftPressed: wpk._move(customTileRect, -1, 0)
                    Keys.onDownPressed: wpk._move(customTileRect, 0, 1)
                    Keys.onUpPressed: wpk._move(customTileRect, 0, -1)
                    Keys.onPressed: (event) => {
                        if (wpk._typeAhead(customTileRect, event.text))
                            event.accepted = true }
                    function pick() {
                        if (!wpk.live || !customTileCol.visible
                                || customTileCol.isSelected) return
                        root.wpSet(wpk.which + "Id", "custom") }
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: qsTr("Your picture, %1 wallpaper")
                        .arg(wpk.which === "lock" ? qsTr("lock screen")
                                                  : qsTr("desktop"))
                    Accessible.selected: customTileCol.isSelected
                    Accessible.checkable: true
                    Accessible.checked: customTileCol.isSelected
                    Accessible.onPressAction: customTileRect.pick()
                    Image { id: customImg
                        anchors.fill: parent; asynchronous: true
                        cache: false; fillMode: Image.PreserveAspectCrop
                        sourceSize.width: 640
                        opacity: wpk.enabled ? 1 : 0.45
                        source: Theme.fileUrl(String(root.wpGet(wpk.which + "Custom", ""))) }
                    Text { anchors.centerIn: parent
                        visible: customImg.status === Image.Error
                        width: parent.width - 16
                        elide: Text.ElideRight
                        horizontalAlignment: Text.AlignHCenter
                        text: qsTr("Your picture")
                        color: wpk.enabled ? Theme.muted
                                           : Theme.disabledText
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSize }
                    Rectangle { anchors.fill: parent; radius: 12
                        color: "transparent"
                        border.width: customTileRect.activeFocus ? 3
                                      : customTileCol.isSelected ? 2 : 1
                        border.color: !wpk.enabled ? Theme.hairline
                                      : customTileRect.activeFocus
                                      || customTileCol.isSelected
                                      ? Theme.focusRing
                                      : customTileArea.containsMouse
                                      ? Theme.muted : Theme.hairline
                        Behavior on border.color {
                            ColorAnimation {
                                duration: Theme.reduceMotion
                                          ? 0 : Theme.fadeMs } } } }
                Text { anchors.horizontalCenter: parent.horizontalCenter
                    width: wpk.tileW; elide: Text.ElideRight
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("Your picture")
                    color: wpk.enabled ? Theme.text : Theme.disabledText
                    font.family: Theme.font; font.pixelSize: Theme.fontSize
                    font.weight: customTileCol.isSelected ? Font.DemiBold : Font.Normal } }
            MouseArea { id: customTileArea; anchors.fill: parent
                hoverEnabled: true
                enabled: wpk.live
                onClicked: { customTileRect.forceActiveFocus()
                             customTileRect.pick() } } }
        Item { id: chooseTileCol
            width: wpk.tileW; height: chooseCol.height
            Column { id: chooseCol; spacing: 5
                Rectangle { id: chooseTileRect
                    width: wpk.tileW; height: wpk.tileH; radius: 12
                    color: !wpk.enabled ? Theme.disabledCapsule
                         : chooseTileArea.pressed ? Theme.selection
                         : chooseTileArea.containsMouse
                         ? Theme.capsuleHover : Theme.capsule
                    Behavior on color { ColorAnimation {
                        duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
                    border.color: chooseTileRect.activeFocus
                                  ? Theme.focusRing
                                  : chooseTileArea.containsMouse
                                    && wpk.enabled
                                  ? Theme.muted : Theme.hairline
                    // Same 3px focus ring as the tiles (F5).
                    border.width: chooseTileRect.activeFocus ? 3 : 1
                    activeFocusOnTab: true
                    property bool _spaceArmed: false
                    onActiveFocusChanged:
                        if (!activeFocus) chooseTileRect._spaceArmed = false
                    Keys.onSpacePressed: (event) => {
                        if (!event.isAutoRepeat)
                            chooseTileRect._spaceArmed = true
                        event.accepted = true }
                    Keys.onReleased: (event) => {
                        if (event.key === Qt.Key_Space
                                && chooseTileRect._spaceArmed) {
                            chooseTileRect._spaceArmed = false
                            chooseTileRect.pick()
                            event.accepted = true } }
                    Keys.onReturnPressed: chooseTileRect.pick()
                    Keys.onEnterPressed: chooseTileRect.pick()
                    function pick() {
                        // Single-instance dialog (F4): a double-click
                        // or key repeat opens it once.
                        if (!wpk.live || wpk._chooseLatch
                                || wpFileDialog.visible) return
                        wpk._chooseLatch = true
                        chooseLatchTimer.restart()
                        root.wpTarget = wpk.which
                        wpFileDialog.open() }
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Choose your own %1 picture")
                        .arg(wpk.which === "lock" ? qsTr("lock screen")
                                                  : qsTr("desktop"))
                    Accessible.onPressAction: chooseTileRect.pick()
                    GlassIcon { anchors.centerIn: parent; name: "plus"
                        width: 30; height: 30
                        color: wpk.enabled ? Theme.muted
                                           : Theme.disabledText } }
                Text { anchors.horizontalCenter: parent.horizontalCenter
                    width: wpk.tileW; elide: Text.ElideRight
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("Choose your own…")
                    color: wpk.enabled ? Theme.text : Theme.disabledText
                    font.family: Theme.font; font.pixelSize: Theme.fontSize } }
            MouseArea { id: chooseTileArea; anchors.fill: parent
                hoverEnabled: true
                enabled: wpk.live
                onClicked: { chooseTileRect.forceActiveFocus()
                             chooseTileRect.pick() } } }
    }

    Column { id: col
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: 20; anchors.rightMargin: 20
        opacity: root.fade
        y: 10; spacing: root.pane === "General" ? 16 : 22
        // Translate, not x: left+right anchors own x.
        transform: Translate { x: root.slide }
        // Subpage title (mac grammar: no in-content back button;
        // top chevron / sidebar re-click pop the subpage)
        Row { visible: root.sub.length > 0; spacing: 10
            Text { text: root.subTitle; color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.title3
                   font.weight: Font.DemiBold
                   width: Math.min(implicitWidth, root.width - 240)
                   elide: Text.ElideRight
                   anchors.verticalCenter: parent.verticalCenter } }
        // Hero card
        Column { visible: root.pane === "General" && root.sub.length === 0
                 width: parent.width; spacing: 8; topPadding: 10; bottomPadding: 6
            Rectangle { width: 64; height: 64; radius: 16
                anchors.horizontalCenter: parent.horizontalCenter
                gradient: Gradient {
                    GradientStop { position: 0; color: "#aeaeb2" }
                    GradientStop { position: 1; color: "#636366" } }
                border.color: Qt.rgba(1, 1, 1, 0.35); border.width: 1
                GlassIcon { anchors.centerIn: parent; name: "gear"
                            width: 38; height: 38; color: "white"
                            strokeWidth: 1.6 } }
            Text { anchors.horizontalCenter: parent.horizontalCenter
                   text: qsTr("General"); color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.title1
                   font.weight: Font.Bold }
            Text { width: Math.min(parent.width, 460)
                   anchors.horizontalCenter: parent.horizontalCenter
                   horizontalAlignment: Text.AlignHCenter
                   wrapMode: Text.WordWrap
                   text: qsTr("Manage your overall setup and preferences for Vision OS, such as software updates, device language, nearby sharing, and more.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout } }
        // General › Software Update (ref: update card, Installed,
        // Automatic Updates, licence note, ? help). Real check/apply,
        // snapshot-first; nothing claims an update exists unchecked.
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.pane === "General" && root.sub === "update"
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { id: updSection
                 visible: root.pane === "General" && root.sub === "update"
                 width: parent.width; spacing: 16
            property bool moreOpen: false
            property bool autoOpen: false
            property bool licenceOpen: false
            Rectangle { width: parent.width; radius: 12; color: Theme.grouped
                border.color: Theme.separator; border.width: 1
                implicitHeight: updCol.implicitHeight
                Column { id: updCol; width: parent.width
                    // Height follows the wrapped status: fixed
                    // 64 clipped it over More Info at the 860
                    // minimum (buttons squeeze text to ~240px).
                    Item { width: parent.width
                           implicitHeight: Math.max(64,
                               updTextCol.implicitHeight + 20)
                        Rectangle { width: 36; height: 36; radius: 9
                            anchors.left: parent.left; anchors.leftMargin: 14
                            anchors.verticalCenter: parent.verticalCenter
                            gradient: Gradient {
                                GradientStop { position: 0; color: "#aeaeb2" }
                                GradientStop { position: 1; color: "#636366" } }
                            border.color: Qt.rgba(1, 1, 1, 0.28); border.width: 1
                            GlassIcon { anchors.centerIn: parent; name: "gear"
                                        width: 21; height: 21; color: "white" } }
                        Column { id: updTextCol
                                 anchors.left: parent.left; anchors.leftMargin: 62
                                 anchors.right: updBtns.left
                                 anchors.rightMargin: 12
                                 anchors.verticalCenter: parent.verticalCenter
                                 spacing: 1
                            Text { text: Backend.systemUpdates.length > 0
                                         ? qsTr("Vision Update")
                                         : qsTr("Software Update")
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.fontSize
                                   font.weight: Font.DemiBold }
                            Text { width: parent.width; wrapMode: Text.WordWrap
                                   text: Backend.systemUpdateChecking
                                         ? qsTr("Checking…")
                                         : Backend.systemUpdateBusy
                                           ? qsTr("Updating…")
                                         : Backend.systemUpdateStatus.length > 0
                                           ? Backend.systemUpdateStatus
                                           : qsTr("Check for Vision OS updates. Checking is read-only; applying takes a snapshot first.")
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.subhead } }
                        Row { id: updBtns; anchors.right: parent.right
                              anchors.rightMargin: 14
                              anchors.verticalCenter: parent.verticalCenter
                              spacing: 8
                            // One button at a time (Pratik Dec 22,
                            // same machine as Store): checking ->
                            // neither; updates exist -> Update Now
                            // only; none / not checked / check
                            // failed -> Check for Updates only.
                            // Never both, never Update Now with
                            // zero known updates.
                            Text { visible: Backend.systemUpdateChecking
                                   text: qsTr("Checking for updates…")
                                   color: Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: Theme.callout
                                   anchors.verticalCenter: parent.verticalCenter }
                            GlassButton { label: qsTr("Check for Updates")
                                          visible: !Backend.systemUpdateChecking
                                              && (Backend.systemUpdateCheckFailed
                                                  || Backend.systemUpdates.length === 0)
                                          enabled: !Backend.systemUpdateBusy
                                          onClicked: Backend.checkSystemUpdates() }
                            GlassButton { label: qsTr("Update Now")
                                          primary: true
                                          visible: !Backend.systemUpdateChecking
                                              && !Backend.systemUpdateCheckFailed
                                              && Backend.systemUpdates.length > 0
                                          enabled: !Backend.systemUpdateBusy
                                          onClicked: Backend.applySystemUpdates() }
                            // Mouse-only twin of More Info below:
                            // both toggled moreOpen under the same
                            // Accessible name, so keyboard/AT users
                            // hit the identical control twice in
                            // the tab order. More Info is the one
                            // tabbable/announced control; this (i)
                            // stays as a pointer shortcut only.
                            Rectangle { id: updInfoBtn
                                        width: 16; height: 16; radius: 8
                                        color: "transparent"
                                        anchors.verticalCenter: parent.verticalCenter
                                function toggle() { updSection.moreOpen
                                    = !updSection.moreOpen }
                                GlassIcon { anchors.centerIn: parent
                                            name: "info"
                                            width: 16; height: 16
                                            color: Theme.muted }
                                MouseArea { anchors.fill: parent
                                            anchors.margins: -6
                                            hoverEnabled: true
                                            cursorShape:
                                                Qt.PointingHandCursor
                                            onClicked:
                                                updInfoBtn.toggle()
                                } } } }
                    Rectangle { visible: updSection.moreOpen
                        anchors.left: parent.left; anchors.leftMargin: 14
                        anchors.right: parent.right; anchors.rightMargin: 14
                        height: 1; color: Theme.separator }
                    Text { visible: updSection.moreOpen
                           width: parent.width; leftPadding: 14
                           rightPadding: 14; topPadding: 8; bottomPadding: 4
                           wrapMode: Text.WordWrap
                           text: Backend.snapshotStatus
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead }
                    Repeater { model: updSection.moreOpen
                                      ? Backend.systemUpdates : []
                        delegate: Item { id: updRow
                            required property var modelData
                            width: parent.width; implicitHeight: 32
                            Text { anchors.left: parent.left
                                   anchors.leftMargin: 14
                                   anchors.right: updVer.left
                                   anchors.rightMargin: 12
                                   elide: Text.ElideRight
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: updRow.modelData.name
                                         + (updRow.modelData.core
                                            ? qsTr("  · kernel/core") : "")
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.fontSize }
                            Text { id: updVer
                                   anchors.right: parent.right
                                   anchors.rightMargin: 14
                                   width: Math.min(implicitWidth,
                                                   parent.width * 0.45)
                                   elide: Text.ElideLeft
                                   horizontalAlignment: Text.AlignRight
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: updRow.modelData.from + " → "
                                         + updRow.modelData.to
                                   color: Theme.muted; font.family: Theme.monoFont
                                   font.pixelSize: Theme.callout } } }
                    Text { id: moreInfoText
                           width: parent.width; leftPadding: 14
                           topPadding: 2; bottomPadding: 12
                           text: updSection.moreOpen ? qsTr("Less Info…")
                                                     : qsTr("More Info…")
                           color: Theme.accentText; font.family: Theme.font
                           font.pixelSize: Theme.callout
                           activeFocusOnTab: true
                           Keys.onSpacePressed: moreInfoText.toggle()
                           Keys.onReturnPressed: moreInfoText.toggle()
                           Keys.onEnterPressed: moreInfoText.toggle()
                           function toggle() { updSection.moreOpen
                               = !updSection.moreOpen }
                           Accessible.role: Accessible.Button
                           Accessible.name: qsTr(
                               "More information about "
                               + "software updates")
                           Accessible.checkable: true
                           Accessible.checked: updSection.moreOpen
                           Accessible.onPressAction: moreInfoText.toggle()
                        Rectangle { z: -1; anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            radius: Theme.radiusRow
                            color: moreInfoArea.containsMouse
                                   ? Theme.hover : "transparent"
                            border.width:
                                moreInfoText.activeFocus ? 2 : 0
                            border.color: Theme.focusRing
                            Behavior on color { ColorAnimation {
                                duration: Theme.fadeMs } } }
                        MouseArea { id: moreInfoArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: moreInfoText.toggle()
                        } } } }
            Rectangle { width: parent.width; radius: 12; color: Theme.grouped
                border.color: Theme.separator; border.width: 1
                implicitHeight: 48
                Text { anchors.left: parent.left; anchors.leftMargin: 14
                       anchors.verticalCenter: parent.verticalCenter
                       text: qsTr("Installed"); color: Theme.text
                       font.family: Theme.font; font.pixelSize: Theme.fontSize }
                Text { anchors.left: parent.left; anchors.leftMargin: 120
                       anchors.right: parent.right; anchors.rightMargin: 14
                       elide: Text.ElideRight
                       horizontalAlignment: Text.AlignRight
                       anchors.verticalCenter: parent.verticalCenter
                       text: Backend.osName + " · " + Backend.kernel
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.fontSize } }
            // Failed automatic install banner (Lane A Dec 22):
            // the status file failure is shown with a real Retry,
            // never left silent in the journal.
            Rectangle { visible: Backend.autoUpdateFailed
                width: parent.width; radius: 12; color: Theme.grouped
                border.color: Theme.separator; border.width: 1
                implicitHeight: autoFailText.implicitHeight + 28
                Text { id: autoFailText
                       anchors.left: parent.left; anchors.leftMargin: 14
                       anchors.right: autoRetryBtn.left
                       anchors.rightMargin: 12
                       anchors.verticalCenter: parent.verticalCenter
                       wrapMode: Text.WordWrap
                       text: Backend.autoUpdateStatus
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: Theme.fontSize }
                GlassButton { id: autoRetryBtn
                              anchors.right: parent.right
                              anchors.rightMargin: 14
                              anchors.verticalCenter: parent.verticalCenter
                              label: qsTr("Retry")
                              enabled: !Backend.wiredBusy
                              onClicked: Backend.retryAutoUpdate() } }
            Rectangle { width: parent.width; radius: 12; color: Theme.grouped
                border.color: Theme.separator; border.width: 1
                implicitHeight: 48
                Text { anchors.left: parent.left; anchors.leftMargin: 14
                       anchors.verticalCenter: parent.verticalCenter
                       text: qsTr("Automatic Updates"); color: Theme.text
                       font.family: Theme.font; font.pixelSize: Theme.fontSize }
                Row { anchors.right: parent.right; anchors.rightMargin: 14
                      anchors.verticalCenter: parent.verticalCenter; spacing: 8
                    Text { anchors.verticalCenter: parent.verticalCenter
                           // batch1022 F7: same store as the
                           // expander toggle (realToggle autoUpdate).
                           text: Backend.autoUpdateCheck
                               ? qsTr("Vision OS updates") : qsTr("Off")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.fontSize }
                    Rectangle { id: autoInfoBtn
                                width: 16; height: 16; radius: 8
                                color: "transparent"
                                border.width:
                                    autoInfoBtn.activeFocus ? 2 : 0
                                border.color: Theme.focusRing
                                anchors.verticalCenter: parent.verticalCenter
                        activeFocusOnTab: true
                        Keys.onSpacePressed: autoInfoBtn.toggle()
                        Keys.onReturnPressed: autoInfoBtn.toggle()
                        Keys.onEnterPressed: autoInfoBtn.toggle()
                        function toggle() { updSection.autoOpen
                            = !updSection.autoOpen }
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr(
                            "More information about automatic updates")
                        Accessible.checkable: true
                        Accessible.checked: updSection.autoOpen
                        Accessible.onPressAction: autoInfoBtn.toggle()
                        GlassIcon { anchors.centerIn: parent; name: "info"
                                    width: 16; height: 16
                                    color: Theme.muted }
                        MouseArea { anchors.fill: parent; anchors.margins: -6
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: autoInfoBtn.toggle()
                        } } } }
            T1Section { visible: updSection.autoOpen; title: ""
                rows: [["Check for updates automatically", "Daily checkupdates run by a systemd user timer · nothing installs automatically", "realToggle", "autoUpdate", "", ""],
                       ["Download new updates when available", "Daily system timer downloads packages only (pacman -Syuw) · nothing installs · administrator approval may be asked", "realToggle", "updateDownload", "", ""],
                       ["Install system updates automatically", "Daily system timer: snapshot first, then a full pacman update · administrator approval may be asked", "realToggle", "updateInstallSystem", "", ""],
                       ["Install app updates automatically", "Daily user timer updates Flatpak apps (flatpak update --user)", "realToggle", "updateInstallApps", "", ""],
                       ["Install security responses automatically", "Daily system timer installs firmware security updates (fwupd) · system packages are covered by Install system updates · administrator approval may be asked", "realToggle", "updateSecurityResponses", "", ""],
                       ["Beta updates", "Arch testing repositories (core-testing/extra-testing) in pacman.conf · pre-release packages, applies on the next update · administrator approval may be asked", "realPicker", "betaUpdates", ["Off", "Arch testing repositories"], ""],
                       ["Automatic update status", "Last daily automatic install, from the system status file", "realInfo", "autoUpdateStatus", "", ""],
                       ["Update history", "From the pacman log on this computer", "realInfo", "updateHistory", "", ""]] }
            Rectangle { width: parent.width; radius: 12; color: Theme.grouped
                border.color: Theme.separator; border.width: 1
                implicitHeight: licenceText.implicitHeight + 24
                Text { id: licenceText
                       anchors.left: parent.left; anchors.leftMargin: 14
                       anchors.right: parent.right; anchors.rightMargin: 14
                       anchors.verticalCenter: parent.verticalCenter
                       wrapMode: Text.WordWrap
                       text: qsTr("Use of this software is subject to the licence that accompanied the software being updated. ")
                             + (updSection.licenceOpen
                                ? qsTr("Vision OS is built from open-source components, each under its own licence as shipped in /usr/share/licenses. Installing an update accepts the licences of the packages it installs.")
                                : qsTr("Learn more…"))
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.subhead
                       activeFocusOnTab: true
                       Keys.onSpacePressed: licenceText.toggle()
                       Keys.onReturnPressed: licenceText.toggle()
                       Keys.onEnterPressed: licenceText.toggle()
                       function toggle() { updSection.licenceOpen
                           = !updSection.licenceOpen }
                       Accessible.role: Accessible.Button
                       Accessible.name: qsTr(
                           "Learn more about the software licence")
                       Accessible.checkable: true
                       Accessible.checked: updSection.licenceOpen
                       Accessible.onPressAction: licenceText.toggle()
                    Rectangle { z: -1; anchors.fill: parent
                        anchors.margins: -6; radius: Theme.radiusRow
                        color: licenceArea.containsMouse
                               ? Theme.hover : "transparent"
                        border.width: licenceText.activeFocus ? 1 : 0
                        border.color: Theme.focusRing
                        Behavior on color { ColorAnimation {
                            duration: Theme.fadeMs } } }
                    MouseArea { id: licenceArea; anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: licenceText.toggle()
                    } } } }
                 } }
        // Appearance: Auto/Light/Dark + Clear/Tinted thumbnails
        // (video 24:45), Color dots with Multicolor + name caption.
        // Auto = Light 07:00-19:00, Dark otherwise (Main.qml timer
        // re-applies every minute; Prefs.dark persists the result).
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.pane === "Appearance" && root.sub.length === 0
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { id: appearanceCol
                 visible: root.pane === "Appearance" && root.sub.length === 0
                 width: parent.width; spacing: 22
            readonly property string mode: {
                var rev = root.prefRev
                return String(Backend.prefGet("glass-settings-team1",
                    "appearance-mode", Theme.dark ? "dark" : "light")) }
            function setMode(v) {
                Backend.prefSet("glass-settings-team1",
                                "appearance-mode", v)
                var dark = v === "dark"
                    || (v === "auto" && (new Date().getHours() >= 19
                                         || new Date().getHours() < 7))
                Prefs.dark = dark; Theme.dark = dark
                root.prefRev++
            }
            Rectangle { width: parent.width; radius: 12; color: Theme.grouped
                border.color: Theme.separator; border.width: 1
                implicitHeight: appCol.implicitHeight
                Column { id: appCol; width: parent.width
                    Item { width: parent.width; height: 118
                        Column { id: appearanceLabelCol
                                 anchors.left: parent.left
                                 anchors.leftMargin: 14
                                 anchors.verticalCenter: parent.verticalCenter
                                 spacing: 2
                                 // batch1022 F10: never run under thumbs.
                                 width: Math.max(90, Math.min(150,
                                     parent.width - modeRow.width - 42))
                            Text { text: qsTr("Appearance")
                                   width: parent.width
                                   wrapMode: Text.WordWrap
                                   color: Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize }
                            Text { width: parent.width
                                   wrapMode: Text.WordWrap
                                   text: qsTr("Automatically switch between light and dark.")
                                   color: Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: Theme.subhead } }
                        Row { id: modeRow
                              anchors.right: parent.right
                              anchors.rightMargin: 14
                              anchors.verticalCenter: parent.verticalCenter
                              spacing: 14
                            Repeater { model: [
                                    { label: qsTr("Auto"), value: "auto" },
                                    { label: qsTr("Light"), value: "light" },
                                    { label: qsTr("Dark"), value: "dark" } ]
                                delegate: Item { id: thumb
                                    required property var modelData
                                    implicitWidth: 76; implicitHeight: 75
                                    readonly property bool selected:
                                        appearanceCol.mode
                                            === thumb.modelData.value
                                    Column { spacing: 5
                                    Rectangle { width: 76; height: 54
                                        radius: 9; clip: true
                                        color: thumb.modelData.value
                                               === "dark" ? "#232323"
                                               : "#f4f4f7"
                                        border.width: thumb.activeFocus
                                            ? 3 : thumb.selected ? 2 : 1
                                        border.color: thumb.activeFocus
                                            ? Theme.focusRing
                                            : thumb.selected
                                              ? Theme.accent
                                              : Theme.hairline
                                        Rectangle { visible: thumb.modelData.value === "auto"
                                            anchors.right: parent.right
                                            width: parent.width / 2
                                            height: parent.height
                                            color: "#232323" }
                                        // Mac window, not a phone:
                                        // sidebar, traffic lights,
                                        // content lines. Auto keeps
                                        // its sidebar on the light
                                        // half, content on the dark.
                                        Rectangle { x: 0; y: 0; width: 30
                                            height: parent.height
                                            color: thumb.modelData.value
                                                   === "dark"
                                                   ? "#2e2e34" : "#e8e8ee" }
                                        Repeater { model: ["#ff5f57",
                                                "#febc2e", "#28c840"]
                                            delegate: Rectangle {
                                                required property string modelData
                                                required property int index
                                                x: 6 + index * 8; y: 6
                                                width: 5; height: 5
                                                radius: 2.5
                                                color: modelData } }
                                        Repeater { model: [22, 31, 40]
                                            delegate: Rectangle {
                                                required property int modelData
                                                x: 6; y: modelData
                                                width: 18; height: 4
                                                radius: 2
                                                color: thumb.modelData.value
                                                       === "dark"
                                                       ? "#48484f"
                                                       : "#c9c9d2" } }
                                        Rectangle { x: 38; y: 10; width: 40
                                            height: 6; radius: 3
                                            color: thumb.modelData.value
                                                   === "light"
                                                   ? "#aeaeb8" : "#8e8e96" }
                                        Rectangle { x: 38; y: 23; width: 28
                                            height: 6; radius: 3
                                            color: Theme.accent }
                                        Rectangle { x: 38; y: 36; width: 40
                                            height: 5; radius: 2.5
                                            color: thumb.modelData.value
                                                   === "light"
                                                   ? "#d8d8e0" : "#48484f" }
                                        Rectangle { x: 38; y: 47; width: 30
                                            height: 5; radius: 2.5
                                            color: thumb.modelData.value
                                                   === "light"
                                                   ? "#d8d8e0" : "#48484f" }
                                        MouseArea { anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: thumb.pick() } }
                                    Text { anchors.horizontalCenter: parent.horizontalCenter
                                           text: thumb.modelData.label
                                           color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.callout
                                           font.weight: thumb.selected
                                               ? Font.DemiBold : Font.Normal } }
                                    // Caption is part of the control
                                    // (video): clicking "Light" text
                                    // must switch, not just the image.
                                    MouseArea { anchors.fill: parent
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: thumb.pick() }
                                    // batch1022 F6: one Tab stop,
                                    // arrows move in the group.
                                    function pick() { appearanceCol
                                        .setMode(thumb.modelData.value) }
                                    activeFocusOnTab: thumb.selected
                                    Keys.onSpacePressed: thumb.pick()
                                    Keys.onReturnPressed: thumb.pick()
                                    Keys.onEnterPressed: thumb.pick()
                                    Keys.onLeftPressed:
                                        root.stepRadio(thumb, -1, false)
                                    Keys.onRightPressed:
                                        root.stepRadio(thumb, 1, false)
                                    Accessible.role: Accessible.RadioButton
                                    Accessible.name: thumb.modelData.label
                                    Accessible.checkable: true
                                    Accessible.checked: thumb.selected
                                    Accessible.onPressAction: thumb.pick()
                                    } } } }
                    Rectangle { width: parent.width - 14; height: 1
                                x: 14; color: Theme.separator }
                    Item { width: parent.width; height: 104
                        Column { id: glassLabelCol
                                 anchors.left: parent.left
                                 anchors.leftMargin: 14
                                 anchors.verticalCenter: parent.verticalCenter
                                 spacing: 2
                                 width: Math.max(90, Math.min(190,
                                     parent.width - glassRow.width - 42))
                            Text { text: qsTr("Liquid Glass")
                                   width: parent.width
                                   wrapMode: Text.WordWrap
                                   color: Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize }
                            Text { width: parent.width
                                   wrapMode: Text.WordWrap
                                   text: qsTr("Choose your preferred look for Liquid Glass.")
                                   color: Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: Theme.subhead } }
                        Row { id: glassRow
                              anchors.right: parent.right
                              anchors.rightMargin: 14
                              anchors.verticalCenter: parent.verticalCenter
                              spacing: 14
                            Repeater { model: [
                                    { label: qsTr("Clear"), value: "clear" },
                                    { label: qsTr("Tinted"), value: "tinted" } ]
                                delegate: Item { id: gthumb
                                    required property var modelData
                                    implicitWidth: 76; implicitHeight: 71
                                    readonly property bool selected:
                                        (Prefs.glassAlpha < 0.5)
                                            === (gthumb.modelData.value
                                                 === "clear")
                                    Column { spacing: 5
                                    Rectangle { width: 76; height: 50
                                        radius: 9; clip: true
                                        gradient: Gradient {
                                            orientation: Gradient.Horizontal
                                            GradientStop { position: 0
                                                color: "#7fc4e8" }
                                            GradientStop { position: 0.55
                                                color: "#a8d8a0" }
                                            GradientStop { position: 1
                                                color: "#e8c8d8" } }
                                        border.width: gthumb.activeFocus
                                            ? 3 : gthumb.selected ? 2 : 1
                                        border.color: gthumb.activeFocus
                                            ? Theme.focusRing
                                            : gthumb.selected
                                              ? Theme.accent
                                              : Theme.hairline
                                        // Preview the milky rule
                                        // (Pratik Dec 19): Clear =
                                        // light whisper / dark
                                        // translucent; Tinted =
                                        // milky white ONLY in
                                        // light, dark tint in dark.
                                        Rectangle { anchors.fill: parent
                                            color: gthumb.modelData.value
                                                   === "clear"
                                                   ? (Theme.dark
                                                      ? Qt.rgba(0.07,0.08,0.10,0.30)
                                                      : Qt.rgba(1,1,1,0.18))
                                                   : (Theme.dark
                                                      ? Qt.rgba(0.07,0.08,0.10,0.72)
                                                      : Qt.rgba(1,1,1,0.78)) }
                                        Repeater { model: ["#ff5f57",
                                                "#febc2e", "#28c840"]
                                            delegate: Rectangle {
                                                required property string modelData
                                                required property int index
                                                x: 8 + index * 9; y: 8
                                                width: 6; height: 6
                                                radius: 3
                                                color: modelData } }
                                        Rectangle { x: 10; y: 26; width: 40
                                            height: 8; radius: 4
                                            color: Qt.rgba(1,1,1,0.85) }
                                        Rectangle { x: 10; y: 40; width: 58
                                            height: 8; radius: 4
                                            color: Qt.rgba(1,1,1,0.55) }
                                        MouseArea { anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: gthumb.pick() } }
                                    Text { anchors.horizontalCenter: parent.horizontalCenter
                                           text: gthumb.modelData.label
                                           color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.callout
                                           font.weight: gthumb.selected
                                               ? Font.DemiBold : Font.Normal } }
                                    MouseArea { anchors.fill: parent
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: gthumb.pick() }
                                    // batch1022 F6: Return/Enter/AT
                                    // press + arrows, one Tab stop.
                                    function pick() {
                                        Prefs.glassAlpha =
                                            gthumb.modelData.value
                                            === "clear" ? 0.2 : 0.78
                                        Theme.glassAlpha = Prefs.glassAlpha }
                                    activeFocusOnTab: gthumb.selected
                                    Keys.onSpacePressed: gthumb.pick()
                                    Keys.onReturnPressed: gthumb.pick()
                                    Keys.onEnterPressed: gthumb.pick()
                                    Keys.onLeftPressed:
                                        root.stepRadio(gthumb, -1, false)
                                    Keys.onRightPressed:
                                        root.stepRadio(gthumb, 1, false)
                                    Accessible.role: Accessible.RadioButton
                                    Accessible.name: gthumb.modelData.label
                                    Accessible.checkable: true
                                    Accessible.checked: gthumb.selected
                                    Accessible.onPressAction: gthumb.pick()
                                    } } } } } }
            Rectangle { width: parent.width; radius: 12; color: Theme.grouped
                border.color: Theme.separator; border.width: 1
                implicitHeight: accentCol.implicitHeight
                Column { id: accentCol; width: parent.width
                    Item { width: parent.width; height: 64
                        Column { anchors.left: parent.left
                                 anchors.leftMargin: 14
                                 anchors.right: accentRow.left
                                 anchors.rightMargin: 12
                                 anchors.verticalCenter: parent.verticalCenter
                                 spacing: 2
                            Text { text: qsTr("Color"); color: Theme.text
                                   width: parent.width
                                   elide: Text.ElideRight
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize }
                            Text { text: { var rev = root.prefRev
                                       return Backend.prefGet(
                                           "glass-settings-team1",
                                           "accent-multicolor", false)
                                           ? qsTr("Multicolor")
                                           : ({ "#0a84ff": qsTr("Blue"),
                                                "#5e5ce6": qsTr("Indigo"),
                                                "#bf5af2": qsTr("Purple"),
                                                "#ff375f": qsTr("Pink"),
                                                "#ff453a": qsTr("Red"),
                                                "#ff9f0a": qsTr("Orange"),
                                                "#ffd60a": qsTr("Yellow"),
                                                "#30d158": qsTr("Green"),
                                                "#64d2ff": qsTr("Cyan"),
                                                "#8e8e93": qsTr("Graphite")
                                              })[Theme.accent] || "" }
                                   color: Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: Theme.subhead } }
                        Row { id: accentRow
                              anchors.right: parent.right
                              anchors.rightMargin: 14
                              anchors.verticalCenter: parent.verticalCenter
                              spacing: 8
                            Rectangle { id: multiSw
                                // batch1022 F6: full radio, like
                                // the accent swatches beside it.
                                readonly property bool selected: {
                                    var rev = root.prefRev
                                    return Backend.prefGet(
                                        "glass-settings-team1",
                                        "accent-multicolor", false) }
                                function pick() {
                                    Backend.prefSet(
                                        "glass-settings-team1",
                                        "accent-multicolor", true)
                                    Prefs.accent = "#0a84ff"
                                    Theme.accent = "#0a84ff"
                                    root.prefRev++ }
                                activeFocusOnTab: multiSw.selected
                                Keys.onSpacePressed: multiSw.pick()
                                Keys.onReturnPressed: multiSw.pick()
                                Keys.onEnterPressed: multiSw.pick()
                                Keys.onLeftPressed:
                                    root.stepRadio(multiSw, -1, false)
                                Keys.onRightPressed:
                                    root.stepRadio(multiSw, 1, false)
                                Accessible.role: Accessible.RadioButton
                                Accessible.name: qsTr("Accent colour Multicolor")
                                Accessible.checkable: true
                                Accessible.checked: multiSw.selected
                                Accessible.onPressAction: multiSw.pick()
                                width: 20; height: 20; radius: 10
                                gradient: Gradient {
                                    orientation: Gradient.Horizontal
                                    GradientStop { position: 0; color: "#ff453a" }
                                    GradientStop { position: 0.35; color: "#ffd60a" }
                                    GradientStop { position: 0.65; color: "#30d158" }
                                    GradientStop { position: 1; color: "#0a84ff" } }
                                border.width: multiSw.activeFocus
                                    ? 3 : multiSw.selected ? 2 : 1
                                border.color: multiSw.activeFocus
                                    ? Theme.focusRing
                                    : border.width === 2
                                      ? Theme.text : Theme.hairline
                                MouseArea { anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: multiSw.pick() } }
                            Repeater { model: ["#0a84ff", "#5e5ce6", "#bf5af2",
                                               "#ff375f", "#ff453a", "#ff9f0a",
                                               "#ffd60a", "#30d158", "#64d2ff",
                                               "#8e8e93"]
                                delegate: Rectangle { id: sw
                                    required property string modelData
                                    readonly property string colourName:
                                        ({ "#0a84ff": qsTr("Blue"),
                                           "#5e5ce6": qsTr("Indigo"),
                                           "#bf5af2": qsTr("Purple"),
                                           "#ff375f": qsTr("Pink"),
                                           "#ff453a": qsTr("Red"),
                                           "#ff9f0a": qsTr("Orange"),
                                           "#ffd60a": qsTr("Yellow"),
                                           "#30d158": qsTr("Green"),
                                           "#64d2ff": qsTr("Teal"),
                                           "#8e8e93": qsTr("Grey") })
                                        [sw.modelData] || sw.modelData
                                    readonly property bool selected:
                                        Theme.accent === sw.modelData
                                        && !Backend.prefGet(
                                            "glass-settings-team1",
                                            "accent-multicolor", false)
                                    width: 20; height: 20; radius: 10
                                    color: sw.modelData
                                    // Focus ring wider than the
                                    // selected ring (text colour).
                                    border.width: sw.activeFocus ? 3
                                        : Theme.accent === sw.modelData
                                        && !Backend.prefGet(
                                            "glass-settings-team1",
                                            "accent-multicolor", false)
                                        ? 2 : 1
                                    border.color: sw.activeFocus
                                        ? Theme.focusRing
                                        : border.width === 2
                                        ? Theme.text : Theme.hairline
                                    activeFocusOnTab: sw.selected
                                    Keys.onSpacePressed: sw.pick()
                                    Keys.onReturnPressed: sw.pick()
                                    Keys.onEnterPressed: sw.pick()
                                    Keys.onLeftPressed:
                                        root.stepRadio(sw, -1, false)
                                    Keys.onRightPressed:
                                        root.stepRadio(sw, 1, false)
                                    function pick() {
                                        Backend.prefSet(
                                            "glass-settings-team1",
                                            "accent-multicolor", false)
                                        Prefs.accent = sw.modelData
                                        Theme.accent = sw.modelData
                                        root.prefRev++ }
                                    Accessible.role: Accessible.RadioButton
                                    Accessible.name: qsTr("Accent colour %1")
                                        .arg(sw.colourName)
                                    Accessible.checkable: true
                                    Accessible.checked: sw.selected
                                    Accessible.onPressAction: sw.pick()
                                    GlassIcon { anchors.centerIn: parent
                                        name: "check"; width: 12; height: 12
                                        color: sw.modelData === "#ffd60a"
                                               || sw.modelData === "#64d2ff"
                                               || sw.modelData === "#ff9f0a"
                                               || sw.modelData === "#30d158"
                                               ? "#1c1c20" : "white"
                                        visible: sw.border.width === 2 }
                                    MouseArea { anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            Backend.prefSet(
                                                "glass-settings-team1",
                                                "accent-multicolor", false)
                                            Prefs.accent = sw.modelData
                                            Theme.accent = sw.modelData
                                            root.prefRev++ } } } } } } } } }
                 } }
        // Displays: live screens + backlights
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.pane === "Displays" && root.sub.length === 0
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.pane === "Displays" && root.sub.length === 0
                 width: parent.width; spacing: 22
            Flow { width: parent.width; spacing: 18
                Repeater { model: Backend.screens
                    delegate: Column { id: card
                        required property var modelData
                        spacing: 7
                        Rectangle { width: 196; height: 118
                            radius: Theme.radiusMedia
                            clip: true
                            gradient: Gradient {
                                GradientStop { position: 0; color: "#2b3a67" }
                                GradientStop { position: 0.55; color: "#5b7fc4" }
                                GradientStop { position: 1; color: "#c8a2c8" } }
                            border.width: card.modelData.primary ? 2 : 1
                            border.color: card.modelData.primary
                                ? Theme.accentText : Theme.hairline
                            Rectangle { x: 14; y: 12; width: 52; height: 94
                                radius: 8; color: Qt.rgba(1,1,1,0.20)
                                border.color: Qt.rgba(1,1,1,0.35)
                                border.width: 1 }
                            Rectangle { anchors.bottom: parent.bottom
                                anchors.bottomMargin: 14
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: 92; height: 22; radius: 11
                                color: Qt.rgba(1,1,1,0.28)
                                border.color: Qt.rgba(1,1,1,0.4)
                                border.width: 1 } }
                        Text { anchors.horizontalCenter: parent.horizontalCenter
                            width: 196; horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: card.modelData.name
                                + (card.modelData.primary
                                   ? " · " + qsTr("Main") : "")
                            color: Theme.text; font.family: Theme.font
                            font.pixelSize: Theme.fontSize
                            font.weight: Font.DemiBold }
                        Text { anchors.horizontalCenter: parent.horizontalCenter
                            width: 196; horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: qsTr("%1 × %2 @ %3 Hz")
                                .arg(card.modelData.width)
                                .arg(card.modelData.height)
                                .arg(card.modelData.refreshHz)
                            color: Theme.muted; font.family: Theme.font
                            font.pixelSize: Theme.callout } } } }
            Column { width: parent.width; spacing: 6
                visible: Backend.backlights.length > 0
                Text { text: qsTr("Brightness"); color: Theme.muted
                       font.family: Theme.font; font.pixelSize: Theme.subhead
                       font.weight: Font.DemiBold; leftPadding: 14 }
                Rectangle { width: parent.width; radius: 14
                    color: Theme.grouped; border.color: Theme.separator
                    border.width: 1; implicitHeight: blCol.implicitHeight
                    Column { id: blCol; width: parent.width
                        Repeater { model: Backend.backlights
                            delegate: Item { id: light
                                required property var modelData
                                width: parent ? parent.width : 520
                                implicitHeight: 48
                                Column { anchors.left: parent.left
                                    anchors.leftMargin: 14
                                    anchors.right: parent.right
                                    anchors.rightMargin: 206
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 1
                                    Text { text: light.modelData.name
                                           width: parent.width
                                           elide: Text.ElideRight
                                           color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.fontSize }
                                    Text { text: qsTr("%1%").arg(light.modelData.percent)
                                               + (light.modelData.writable ? ""
                                                  : " · " + qsTr("not writable by your user"))
                                           width: parent.width
                                           elide: Text.ElideRight
                                           color: Theme.muted
                                           font.family: Theme.font
                                           font.pixelSize: Theme.subhead } }
                                GlassSlider { anchors.right: parent.right
                                    anchors.rightMargin: 14; width: 180
                                    anchors.verticalCenter: parent.verticalCenter
                                    from: 0.01; to: 1
                                    percentMode: "value"
                                    label: qsTr("Brightness")
                                    value: light.modelData.percent / 100
                                    onMoved: v => Backend.setBrightness(
                                        light.modelData.name,
                                        Math.round(v * 100)) } } } } } }
            BackendError { message: Backend.displayError }
            GlassButton { label: Backend.displayBusy ? qsTr("Working…")
                                                     : qsTr("Refresh")
                          enabled: !Backend.displayBusy
                          onClicked: Backend.refreshDisplay() } }
                 } }
        // General › Storage (ref: disk + used/total + All Volumes,
        // segmented bar with free label inside, legend, Recommendations
        // cards, category rows). All figures are real Backend reads.
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.pane === "General" && root.sub === "storage"
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { id: storeSection
                 visible: root.pane === "General" && root.sub === "storage"
                 width: parent.width; spacing: 16
            property bool volumesOpen: false
            // batch1022 F8: unit-aware parse (TB/MB, decimal
            // comma, digits elsewhere never mislabel units).
            function parseStorage() {
                var m = /([0-9]+(?:[.,][0-9]+)?)\s*(TB|GB|MB|KB)\b[^0-9]*([0-9]+(?:[.,][0-9]+)?)\s*(TB|GB|MB|KB)\b/i
                    .exec(Backend.storageSummary)
                if (!m) return null
                function toGB(v, u) {
                    v = parseFloat(v.replace(",", "."))
                    u = u.toUpperCase()
                    return u === "TB" ? v * 1000
                         : u === "GB" ? v
                         : u === "MB" ? v / 1000 : v / 1000000 }
                return { free: toGB(m[1], m[2]),
                         total: toGB(m[3], m[4]) } }
            function fmtStorage(gb) {
                if (gb >= 1000)
                    return (Math.round(gb / 100) / 10) + " TB"
                if (gb >= 1)
                    return (Math.round(gb * 10) / 10) + " GB"
                return Math.round(gb * 1000) + " MB" }
            readonly property var parsed: storeSection.parseStorage()
            readonly property string freeText: storeSection.parsed
                ? storeSection.fmtStorage(storeSection.parsed.free)
                : ""
            readonly property string usedText: storeSection.parsed
                ? storeSection.fmtStorage(Math.max(0,
                      storeSection.parsed.total
                      - storeSection.parsed.free))
                  + " of "
                  + storeSection.fmtStorage(storeSection.parsed.total)
                  + " used"
                : Backend.storageSummary
            readonly property bool emptyTrashEnabled:
                !/^(Empty|0 MB|0\.0 GB)$/.test(
                    Backend.trashSize.trim())
            Rectangle { width: parent.width; radius: 12; color: Theme.grouped
                border.color: Theme.separator; border.width: 1
                implicitHeight: storeHead.implicitHeight + 28
                Column { id: storeHead
                    anchors.left: parent.left; anchors.leftMargin: 14
                    anchors.right: parent.right; anchors.rightMargin: 14
                    anchors.verticalCenter: parent.verticalCenter; spacing: 10
                    Item { width: parent.width; implicitHeight: 30
                        Text { anchors.left: parent.left
                               anchors.verticalCenter: parent.verticalCenter
                               text: Backend.hostName.length > 0
                                     ? Backend.hostName : qsTr("Vision HD")
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.fontSize
                               font.weight: Font.DemiBold }
                        Row { anchors.right: parent.right
                              anchors.verticalCenter: parent.verticalCenter
                              spacing: 10
                            Text { anchors.verticalCenter: parent.verticalCenter
                                   text: storeSection.usedText
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout }
                            GlassButton { label: qsTr("All Volumes…")
                                          onClicked: storeSection.volumesOpen
                                                     = !storeSection.volumesOpen } } }
                    Rectangle { width: parent.width; height: 18; radius: 6
                        color: Theme.off; clip: true
                        Rectangle { height: parent.height
                            color: Theme.accent
                            width: Backend.storageUsedFraction >= 0
                                ? parent.width * Backend.storageUsedFraction : 0 }
                        Text { anchors.right: parent.right
                               anchors.rightMargin: 10
                               anchors.verticalCenter: parent.verticalCenter
                               visible: storeSection.freeText.length > 0
                                        && Backend.storageUsedFraction < 0.82
                               text: storeSection.freeText
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               font.weight: Font.DemiBold } }
                    Row { spacing: 16
                        Row { spacing: 6
                            Rectangle { width: 8; height: 8; radius: 4
                                        color: Theme.accent
                                        anchors.verticalCenter: parent.verticalCenter }
                            Text { text: qsTr("Used"); color: Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: Theme.subhead } }
                        Row { spacing: 6
                            Rectangle { width: 8; height: 8; radius: 4
                                        color: Theme.off
                                        border.color: Theme.hairline; border.width: 1
                                        anchors.verticalCenter: parent.verticalCenter }
                            Text { text: qsTr("Free"); color: Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: Theme.subhead } }
                        }
                    Text { visible: storeSection.volumesOpen
                           width: parent.width
                           wrapMode: Text.WordWrap
                           text: Backend.storageSummary
                                 + qsTr(" · other volumes: backend pending")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead } } } }
            Text { text: qsTr("Recommendations"); color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   font.weight: Font.DemiBold; leftPadding: 14 }
            Rectangle { width: parent.width; radius: 12; color: Theme.grouped
                border.color: Theme.separator; border.width: 1
                implicitHeight: recCol.implicitHeight
                Column { id: recCol; width: parent.width
                    Item { width: parent.width
                           implicitHeight: Math.max(76, rec1.implicitHeight + 24)
                        Rectangle { width: 32; height: 32; radius: 8
                            anchors.left: parent.left; anchors.leftMargin: 14
                            anchors.verticalCenter: parent.verticalCenter
                            color: "#0a84ff"
                            GlassIcon { anchors.centerIn: parent; name: "cloud"
                                        width: 18; height: 18; color: "white" } }
                        Column { id: rec1
                            anchors.left: parent.left; anchors.leftMargin: 58
                            anchors.right: recBtn1.left; anchors.rightMargin: 12
                            anchors.verticalCenter: parent.verticalCenter; spacing: 1
                            Text { text: qsTr("Store in Vision Cloud")
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.fontSize }
                            Text { width: parent.width; wrapMode: Text.WordWrap
                                   text: qsTr("Store files, photos and messages in Vision Cloud and save space by keeping only recent files on this computer. Cloud storage backend pending.")
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.subhead } }
                        GlassButton { id: recBtn1; label: qsTr("Backend pending")
                                      enabled: false
                                      anchors.right: parent.right
                                      anchors.rightMargin: 14
                                      anchors.verticalCenter: parent.verticalCenter } }
                    Rectangle { anchors.left: parent.left; anchors.leftMargin: 58
                                anchors.right: parent.right; height: 1
                                color: Theme.separator }
                    Item { width: parent.width
                           implicitHeight: Math.max(76, rec2.implicitHeight + 24)
                        Rectangle { width: 32; height: 32; radius: 8
                            anchors.left: parent.left; anchors.leftMargin: 14
                            anchors.verticalCenter: parent.verticalCenter
                            color: "#1c1c20"
                            GlassIcon { anchors.centerIn: parent; name: "disk"
                                        width: 18; height: 18; color: "white" } }
                        Column { id: rec2
                            anchors.left: parent.left; anchors.leftMargin: 58
                            anchors.right: recBtn2.left; anchors.rightMargin: 12
                            anchors.verticalCenter: parent.verticalCenter; spacing: 1
                            Text { text: qsTr("Optimise Storage")
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.fontSize }
                            Text { width: parent.width; wrapMode: Text.WordWrap
                                   text: qsTr("Save space by automatically removing films and shows you have already watched. Saved preference · backend pending.")
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.subhead } }
                        GlassButton { id: recBtn2
                            property bool val: { var rev = root.prefRev
                                return Backend.prefGet("glass-settings-team1",
                                    "storage-optimise-storage", false) }
                            label: val ? qsTr("Turn Off…") : qsTr("Optimise…")
                            anchors.right: parent.right; anchors.rightMargin: 14
                            anchors.verticalCenter: parent.verticalCenter
                            onClicked: { Backend.prefSet("glass-settings-team1",
                                             "storage-optimise-storage", !val)
                                         root.prefRev++ } } }
                    Rectangle { anchors.left: parent.left; anchors.leftMargin: 58
                                anchors.right: parent.right; height: 1
                                color: Theme.separator }
                    Item { width: parent.width
                           implicitHeight: Math.max(76, rec3.implicitHeight + 24)
                        Rectangle { width: 32; height: 32; radius: 8
                            anchors.left: parent.left; anchors.leftMargin: 14
                            anchors.verticalCenter: parent.verticalCenter
                            color: "#8e8e93"
                            GlassIcon { anchors.centerIn: parent; name: "trash"
                                        width: 18; height: 18; color: "white" } }
                        Column { id: rec3
                            anchors.left: parent.left; anchors.leftMargin: 58
                            anchors.right: recBtns3.left; anchors.rightMargin: 12
                            anchors.verticalCenter: parent.verticalCenter; spacing: 1
                            Text { text: qsTr("Empty Trash automatically")
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.fontSize }
                            Text { width: parent.width; wrapMode: Text.WordWrap
                                   text: qsTr("Save space by automatically erasing items that have been in the Trash for more than 30 days, via a daily systemd user timer. Trash now: ")
                                         + Backend.trashSize
                                         + qsTr(".")
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.subhead } }
                        Row { id: recBtns3
                              anchors.right: parent.right
                              anchors.rightMargin: 14
                              anchors.verticalCenter: parent.verticalCenter
                              spacing: 8
                            GlassButton { label: qsTr("Empty Now…")
                                enabled: storeSection.emptyTrashEnabled
                                onClicked: emptyTrashDialog.open() }
                            GlassButton { id: recBtn3
                                label: Backend.autoEmptyTrash
                                    ? qsTr("Turn Off…") : qsTr("Turn On…")
                                enabled: !Backend.wiredBusy
                                onClicked: Backend.setAutoEmptyTrash(
                                    !Backend.autoEmptyTrash) } } } } }
            Rectangle { width: parent.width; radius: 12; color: Theme.grouped
                border.color: Theme.separator; border.width: 1
                implicitHeight: catCol.implicitHeight
                Column { id: catCol; width: parent.width
                    Repeater { model: Backend.storageCategories
                        delegate: Item { id: cat
                            required property var modelData
                            required property int index
                            width: parent.width; implicitHeight: 48
                            Rectangle { width: 28; height: 28; radius: 8
                                anchors.left: parent.left; anchors.leftMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                color: cat.modelData.name === "Applications" ? "#5e5ce6"
                                     : cat.modelData.name === "Documents" ? "#0a84ff"
                                     : cat.modelData.name === "Pictures" ? "#ff9f0a"
                                     : cat.modelData.name === "Music" ? "#ff375f"
                                     : cat.modelData.name === "Downloads" ? "#30b0c7"
                                     : "#8e8e93"
                                GlassIcon { anchors.centerIn: parent
                                    name: cat.modelData.name === "Applications" ? "grid"
                                        : cat.modelData.name === "Documents" ? "file"
                                        : cat.modelData.name === "Pictures" ? "image"
                                        : cat.modelData.name === "Music" ? "music"
                                        : cat.modelData.name === "Downloads" ? "download"
                                        : "trash"
                                    width: 16; height: 16; color: "white" } }
                            Text { anchors.left: parent.left; anchors.leftMargin: 52
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: cat.modelData.name
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.fontSize }
                            // batch1022 F8: no dead info icon.
                            Text { anchors.right: parent.right
                                   anchors.rightMargin: 14
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: cat.modelData.size
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.fontSize }
                            Rectangle { visible: cat.index
                                                 < Backend.storageCategories.length - 1
                                anchors.bottom: parent.bottom
                                anchors.left: parent.left; anchors.leftMargin: 52
                                anchors.right: parent.right; height: 1
                                color: Theme.separator } } } } }
            GlassDialog { id: emptyTrashDialog; destructive: true
                title: qsTr("Empty the Trash?")
                message: qsTr("Everything in the Trash (%1) is erased permanently. This cannot be undone.")
                    .arg(Backend.trashSize)
                confirmLabel: qsTr("Empty Trash")
                Component.onCompleted: {
                    emptyTrashDialog.parent =
                        emptyTrashDialog.Window.contentItem
                    emptyTrashDialog.anchors.fill =
                        emptyTrashDialog.parent }
                onConfirmed: Backend.emptyTrash() }
            Text { width: parent.width; wrapMode: Text.WordWrap; leftPadding: 4
                   text: qsTr("Review large files and downloads before deleting — review tool backend pending. Nothing is deleted from here.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.subhead } }
                 } }
        // Wallpaper: compact current-picture header (video
        // 27:10), then category grids below.
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.pane === "Wallpaper" && root.sub.length === 0
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.pane === "Wallpaper" && root.sub.length === 0
                 width: parent.width; spacing: 16
            Row { width: parent.width; spacing: 16
                Rectangle { width: 148; height: 92; radius: 12; clip: true
                    color: Theme.capsule
                    border.color: Theme.hairline; border.width: 1
                    Image { anchors.fill: parent; asynchronous: true
                        cache: false; source: root.wpSource("desktop")
                        fillMode: Image.PreserveAspectCrop } }
                Column { spacing: 8
                         anchors.verticalCenter: parent.verticalCenter
                    Text { text: root.wpName("desktop")
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.title3
                           font.weight: Font.DemiBold }
                    Text { text: qsTr("Desktop picture")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead }
                    Row { spacing: 8
                        GlassButton { label: qsTr("Screen Saver…")
                            onClicked: root.goSub(qsTr("Screen Saver"),
                                                  "screensaver") }
                        GlassButton { label: qsTr("Collection…")
                            onClicked: root.goSub(qsTr("Collection"),
                                                  "wallpaper-col") } } } }
            Text { text: qsTr("Vision Wallpapers"); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   font.weight: Font.DemiBold; leftPadding: 14 }
            WallpaperPicker { which: "desktop" }
            Rectangle { width: parent.width; radius: 12
                color: Theme.grouped
                border.color: Theme.separator; border.width: 1
                implicitHeight: wpOpts.implicitHeight
                Column { id: wpOpts; width: parent.width
                    Item { width: parent.width; height: 52
                        Text { anchors.left: parent.left
                            anchors.leftMargin: 14
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Dark and light variant")
                            color: Theme.text; font.family: Theme.font
                            font.pixelSize: Theme.fontSize }
                        GlassSegmented {
                            label: qsTr("Dark and light variant")
anchors.right: parent.right
                            anchors.rightMargin: 14
                            anchors.verticalCenter: parent.verticalCenter
                            options: [{ label: qsTr("Auto"), value: "auto" },
                                      { label: qsTr("Dark"), value: "dark" },
                                      { label: qsTr("Light"),
                                        value: "light" }]
                            value: String(root.wpGet("variant", "auto"))
                            onChanged: v => root.wpSet("variant", v) } }
                    Item { width: parent.width; height: 52
                        Text { anchors.left: parent.left
                            anchors.leftMargin: 14
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Fill"); color: Theme.text
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSize }
                        Picker { anchors.right: parent.right
                            anchors.rightMargin: 14
                            anchors.verticalCenter: parent.verticalCenter
                            label: qsTr("Fill")
                            options: ["Fill Screen", "Fit to Screen",
                                      "Stretch", "Centre"]
                            value: ({ fill: "Fill Screen",
                                      fit: "Fit to Screen",
                                      stretch: "Stretch",
                                      centre: "Centre" })[
                                String(root.wpGet("desktopFill", "fill"))]
                                || "Fill Screen"
                            onPicked: v => root.wpSet("desktopFill",
                                ({ "Fill Screen": "fill",
                                   "Fit to Screen": "fit",
                                   "Stretch": "stretch",
                                   "Centre": "centre" })[v]) } }
                    Item { width: parent.width; height: 52
                        Text { anchors.left: parent.left
                            anchors.leftMargin: 14
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Use desktop picture on lock screen")
                            color: Theme.text; font.family: Theme.font
                            font.pixelSize: Theme.fontSize }
                        GlassToggle { anchors.right: parent.right
                            anchors.rightMargin: 14
                            anchors.verticalCenter: parent.verticalCenter
                            on: root.wpBool("lockSame", true)
                            onToggled: v => root.wpSet("lockSame", v) } } } }
            Column { visible: !root.wpBool("lockSame", true)
                     width: parent.width; spacing: 16
                Text { text: qsTr("Lock screen picture")
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.subhead
                       font.weight: Font.DemiBold; leftPadding: 14 }
                WallpaperPicker { which: "lock" }
                Rectangle { width: parent.width; radius: 12
                    color: Theme.grouped
                    border.color: Theme.separator; border.width: 1
                    height: 52
                    Text { anchors.left: parent.left; anchors.leftMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Lock screen fill"); color: Theme.text
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSize }
                    Picker { anchors.right: parent.right
                        anchors.rightMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        label: qsTr("Lock screen fill")
                        options: ["Fill Screen", "Fit to Screen",
                                  "Stretch", "Centre"]
                        value: ({ fill: "Fill Screen",
                                  fit: "Fit to Screen",
                                  stretch: "Stretch",
                                  centre: "Centre" })[
                            String(root.wpGet("lockFill", "fill"))]
                            || "Fill Screen"
                        onPicked: v => root.wpSet("lockFill",
                            ({ "Fill Screen": "fill",
                               "Fit to Screen": "fit",
                               "Stretch": "stretch",
                               "Centre": "centre" })[v]) } } }
            Text { visible: root.wpError !== ""
                   width: parent.width; wrapMode: Text.WordWrap
                   leftPadding: 14; text: root.wpError
                   color: Theme.dangerText
                   font.family: Theme.font
                   font.pixelSize: Theme.subhead }
            Text { width: parent.width; wrapMode: Text.WordWrap
                   leftPadding: 14
                   text: qsTr("Applies immediately to the desktop and "
                              + "lock screen. Your own picture is copied "
                              + "into Vision, so moving the original "
                              + "won't break it. Built-ins follow the "
                              + "dark/light variant above.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.subhead } }
                 } }
        // Notifications: per-app list, identical page per app
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.pane === "Notifications" && root.sub.length === 0
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { id: notifSection
                 visible: root.pane === "Notifications" && root.sub.length === 0
                 width: parent.width; spacing: 6
                 // batch1022 F9: only shipped apps (no
                 // Health/Wallet/News in apps/), roving focus.
                 property var notifApps: ["Files", "Calendar",
                     "Reminders", "Music", "Photos", "Store",
                     "Mail", "Messages", "Browser", "Notes",
                     "Clock", "Weather", "Maps", "Terminal",
                     "Passwords"]
                 property int notifFocusIndex: 0
                 function focusApp(i) {
                     var n = notifSection.notifApps.length
                     i = ((i % n) + n) % n
                     notifSection.notifFocusIndex = i
                     var kids = notifCol.children
                     for (var k = 0; k < kids.length; ++k)
                         if (kids[k].index === i
                                 && kids[k].modelData !== undefined) {
                             kids[k].forceActiveFocus(); return } }
                 function typeAhead(ch, from) {
                     var apps = notifSection.notifApps
                     for (var s = 1; s <= apps.length; ++s) {
                         var i = (from + s) % apps.length
                         if (apps[i].charAt(0).toLowerCase()
                                 === ch.toLowerCase()) {
                             notifSection.focusApp(i); return } } }
            Text { text: qsTr("Application Notifications"); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   font.weight: Font.DemiBold; leftPadding: 14 }
            Rectangle { width: parent.width; radius: 12; color: Theme.grouped
                border.color: Theme.separator; border.width: 1
                implicitHeight: notifCol.implicitHeight
                Column { id: notifCol; width: parent.width
                    Repeater { model: notifSection.notifApps
                        delegate: Item { id: appRow
                            required property string modelData
                            required property int index
                            width: parent ? parent.width : 520
                            implicitHeight: 48
                            activeFocusOnTab: appRow.index
                                === notifSection.notifFocusIndex
                            onActiveFocusChanged: if (activeFocus)
                                notifSection.notifFocusIndex =
                                    appRow.index
                            Keys.onSpacePressed: appRow.activate()
                            Keys.onReturnPressed: appRow.activate()
                            Keys.onEnterPressed: appRow.activate()
                            Keys.onDownPressed:
                                notifSection.focusApp(appRow.index + 1)
                            Keys.onUpPressed:
                                notifSection.focusApp(appRow.index - 1)
                            Keys.onPressed: event => {
                                if (event.text.length === 1
                                        && /[a-zA-Z]/.test(event.text)) {
                                    notifSection.typeAhead(
                                        event.text, appRow.index)
                                    event.accepted = true } }
                            function activate() { root.goSub(
                                appRow.modelData, "notif-app") }
                            Accessible.role: Accessible.Button
                            Accessible.name: qsTr(
                                "%1 notification settings")
                                .arg(appRow.modelData)
                            Accessible.onPressAction: appRow.activate()
                            Rectangle { z: -1; anchors.fill: parent
                                anchors.margins: 3
                                radius: Theme.radiusRow
                                color: appArea.pressed
                                       ? Theme.selection
                                       : appArea.containsMouse
                                       ? Theme.hover : "transparent"
                                border.width:
                                    appRow.activeFocus ? 2 : 0
                                border.color: Theme.focusRing
                                Behavior on color { ColorAnimation {
                                    duration: Theme.fadeMs } } }
                            Rectangle { width: 30; height: 30; radius: 8
                                anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.verticalCenter: parent.verticalCenter
                                color: Theme.accent
                                Text { anchors.centerIn: parent
                                    text: appRow.modelData.charAt(0)
                                    // Pale accent: dark initial.
                                    color: Theme.accentInk
                                    font.family: Theme.font
                                    font.pixelSize: Theme.fontSize
                                    font.weight: Font.DemiBold } }
                            Column { anchors.left: parent.left
                                anchors.leftMargin: 56
                                anchors.right: parent.right
                                anchors.rightMargin: 40
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 1
                                Text { text: appRow.modelData; color: Theme.text
                                       width: parent.width
                                       elide: Text.ElideRight
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize }
                                Text { width: parent.width
                                       elide: Text.ElideRight
                                       text: {
                                        var rev = root.prefRev
                                        // Same slug as the subpage
                                        // ctx keys (batch1022 F9).
                                        var slug = appRow.modelData
                                            .toLowerCase()
                                            .replace(/[^a-z0-9]+/g, "-")
                                        var allow = Backend.sharedGet(
                                            "notifications/notif-app-allow-"
                                            + "notifications-" + slug, null)
                                        if (allow === null
                                                || allow === undefined)
                                            allow = Backend.prefGet(
                                                "glass-settings-team1",
                                                "notif-app-allow-"
                                                + "notifications-" + slug,
                                                true)
                                        if (!allow) return qsTr("Off")
                                        var style = Backend.sharedGet(
                                            "notifications/notif-app-"
                                            + slug + "-style", "Temporary")
                                        var desktop = Backend.sharedGet(
                                            "notifications/notif-app-"
                                            + slug + "-desktop", true)
                                        return (!desktop
                                                || style === "None")
                                            ? qsTr("Notification Centre only")
                                            : style === "Persistent"
                                              ? qsTr("Persistent banners")
                                              : qsTr("Banners") }
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.subhead } }
                            GlassIcon { name: "chevron-right"; width: 13
                                height: 13; color: Theme.muted
                                rotation: Qt.application
                                    .layoutDirection
                                    === Qt.RightToLeft ? 180 : 0
                                anchors.right: parent.right
                                anchors.rightMargin: 14
                                anchors.verticalCenter: parent.verticalCenter }
                            Rectangle { anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.leftMargin: 56
                                anchors.right: parent.right; height: 1
                                color: Theme.separator
                                visible: appRow.index
                                    < notifSection.notifApps.length - 1 }
                            MouseArea { id: appArea; anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: appRow.activate()
                            } } } } } }
                 } }

        // General › About hero (centred device identity, real facts)
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.pane === "General" && root.sub === "about"
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.pane === "General" && root.sub === "about"
                 width: parent.width; spacing: 6; topPadding: 8; bottomPadding: 4
            Rectangle { width: 72; height: 72; radius: 18
                anchors.horizontalCenter: parent.horizontalCenter
                gradient: Gradient {
                    GradientStop { position: 0; color: "#aeaeb2" }
                    GradientStop { position: 1; color: "#48484a" } }
                border.color: Qt.rgba(1, 1, 1, 0.35); border.width: 1
                GlassIcon { anchors.centerIn: parent; name: "display"
                            width: 42; height: 42; color: "white"
                            strokeWidth: 1.5 } }
            Text { anchors.horizontalCenter: parent.horizontalCenter
                   text: Backend.hostName; color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.title1
                   font.weight: Font.Bold }
            Text { anchors.horizontalCenter: parent.horizontalCenter
                   text: Backend.osName + " · " + Backend.kernel
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout }
            Text { anchors.horizontalCenter: parent.horizontalCenter
                   text: Backend.processor + " · " + Backend.memory
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout } }
                 } }
        // General › Vision Care & Warranty hero (honest: no cover backend)
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.pane === "General" && root.sub === "warranty"
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.pane === "General" && root.sub === "warranty"
                 width: parent.width; spacing: 6; topPadding: 8; bottomPadding: 4
            Rectangle { width: 64; height: 64; radius: 16
                anchors.horizontalCenter: parent.horizontalCenter
                gradient: Gradient {
                    GradientStop { position: 0; color: "#ff6961" }
                    GradientStop { position: 1; color: "#ff3b30" } }
                border.color: Qt.rgba(1, 1, 1, 0.35); border.width: 1
                GlassIcon { anchors.centerIn: parent; name: "heart"
                            width: 36; height: 36; color: "white"
                            strokeWidth: 1.6 } }
            Text { anchors.horizontalCenter: parent.horizontalCenter
                   text: qsTr("Vision Care & Warranty"); color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.title1
                   font.weight: Font.Bold }
            Text { width: Math.min(parent.width, 460)
                   anchors.horizontalCenter: parent.horizontalCenter
                   horizontalAlignment: Text.AlignHCenter
                   wrapMode: Text.WordWrap
                   text: qsTr("Coverage for this device. Vision Care has no backend yet, so no cover is claimed here — status will appear when it lands.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout } }
                 } }
        BackendError { messages: [
            root.sub.length === 0
                && (root.pane === "Appearance"
                    || root.pane === "Desktop & Dock"
                    || root.pane === "General")
                ? Backend.defaultsError : "",
            root.inList(root.pane, ["Accessibility", "Displays", "General", "Wallpaper"])
                ? Backend.wiredError : "",
            root.pane === "General" ? Backend.networkError : "",
            PersonalInput.error ] }
        Text { visible: PersonalInput.status.length > 0
               width: parent.width; wrapMode: Text.WordWrap
               leftPadding: 14; rightPadding: 14
               text: PersonalInput.status; color: Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.callout }
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.pane === "General" && root.sub === "login-items"
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        LoginItemsSection { width: parent.width
            visible: root.pane === "General" && root.sub === "login-items" }
                 } }

        // Displays: live KScreen outputs (kscreen-doctor). Every
        // control applies immediately and re-reads compositor truth.
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.pane === "Displays" && root.sub.length === 0
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.pane === "Displays" && root.sub.length === 0
                 width: parent.width; spacing: 6
            Text { text: qsTr("Outputs"); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   font.weight: Font.DemiBold; leftPadding: 14 }
            Rectangle { width: parent.width; radius: 14
                color: Theme.grouped; border.color: Theme.separator
                border.width: 1; implicitHeight: ksCol.implicitHeight
                Column { id: ksCol; width: parent.width
                    Text { visible: Backend.kscreenOutputs.length === 0
                        width: parent.width; leftPadding: 14
                        rightPadding: 14; topPadding: 14; bottomPadding: 14
                        wrapMode: Text.WordWrap
                        text: Backend.displayBusy
                            ? qsTr("Reading displays…")
                            : qsTr("No KScreen outputs read — see error below.")
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.fontSize }
                    Repeater { model: Backend.kscreenOutputs
                        delegate: Column { id: ks
                            required property var modelData
                            required property int index
                            width: parent ? parent.width : 520
                            spacing: 8; topPadding: 12; bottomPadding: 12
                            readonly property var out: ks.modelData
                            // batch1022 F3: disconnected/off
                            // outputs keep no live controls.
                            readonly property bool usable:
                                ks.out.connected && ks.out.enabled
                            function mirrorTarget() {
                                if (!ks.usable) return ""
                                var all = Backend.kscreenOutputs
                                for (var i = 0; i < all.length; i++)
                                    if (all[i].name !== ks.out.name
                                            && all[i].connected
                                            && all[i].enabled
                                            && all[i].posX === ks.out.posX
                                            && all[i].posY === ks.out.posY)
                                        return all[i].name
                                return "" }
                            function scaleOptions() {
                                var o = ["100%", "125%", "150%",
                                         "175%", "200%"]
                                var cur = Math.round(
                                    ks.out.scale * 100) + "%"
                                if (o.indexOf(cur) < 0) {
                                    o.push(cur)
                                    o.sort(function(a, b) {
                                        return parseInt(a)
                                               - parseInt(b) }) }
                                return o }
                            function modeLabel(m) {
                                return m.width + "×" + m.height
                                       + " @ " + m.refresh + " Hz" }
                            function modeValue(m) {
                                return m.width + "x" + m.height
                                       + "@" + m.refresh }
                            // Duplicate WxH@Hz timings get their
                            // mode id in the label + optionIds,
                            // so a pick is never first-match.
                            function modeLabelUnique(m) {
                                var label = ks.modeLabel(m)
                                var dup = 0
                                for (var i = 0;
                                     i < ks.out.modes.length; i++)
                                    if (ks.modeLabel(
                                            ks.out.modes[i]) === label)
                                        dup++
                                return dup > 1
                                    ? label + " · " + m.id : label }
                            Item { anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.right: parent.right
                                anchors.rightMargin: 14
                                height: ksHead.implicitHeight
                                Column { id: ksHead
                                         anchors.left: parent.left
                                         anchors.right: ksToggle.left
                                         anchors.rightMargin: 12
                                         anchors.verticalCenter: parent.verticalCenter
                                         spacing: 1
                                    Text { text: ks.out.name
                                               + (ks.out.primary
                                                  ? " · " + qsTr("Main") : "")
                                           width: parent.width
                                           elide: Text.ElideRight
                                           color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.fontSize
                                           font.weight: Font.DemiBold }
                                    Text { text: ks.out.connected
                                               ? (ks.out.enabled
                                                  ? qsTr("Connected")
                                                  : qsTr("Connected · off"))
                                               : qsTr("Disconnected")
                                           width: parent.width
                                           elide: Text.ElideRight
                                           color: Theme.muted
                                           font.family: Theme.font
                                           font.pixelSize: Theme.subhead } }
                                GlassToggle { id: ksToggle
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    label: qsTr("%1 enabled").arg(ks.out.name)
                                    enabled: ks.out.connected
                                    on: ks.out.enabled
                                    onToggled: v => Backend.setKScreen(
                                        ks.out.name, "enable",
                                        v ? "on" : "off") } }
                            Flow { anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.right: parent.right
                                anchors.rightMargin: 14
                                spacing: Theme.space8
                                Picker { label: qsTr("%1 resolution").arg(ks.out.name)
                                    enabled: ks.usable
                                    options: {
                                        var o = []
                                        for (var i = 0;
                                             i < ks.out.modes.length; i++)
                                            o.push(ks.modeLabelUnique(
                                                ks.out.modes[i]))
                                        return o }
                                    optionIds: {
                                        var o = []
                                        for (var i = 0;
                                             i < ks.out.modes.length; i++)
                                            o.push(String(
                                                ks.out.modes[i].id))
                                        return o }
                                    valueId: String(ks.out.currentMode)
                                    value: {
                                        for (var i = 0;
                                             i < ks.out.modes.length; i++)
                                            if (ks.out.modes[i].current)
                                                return ks.modeLabelUnique(
                                                    ks.out.modes[i])
                                        return "" }
                                    onPicked: v => {
                                        for (var i = 0;
                                             i < ks.out.modes.length; i++)
                                            if (String(ks.out.modes[i].id)
                                                    === v) {
                                                var m = ks.out.modes[i]
                                                // Unique label: proven
                                                // WxH@Hz arg. Duplicate
                                                // timing: mode id, the
                                                // only unambiguous arg.
                                                Backend.setKScreen(
                                                    ks.out.name, "mode",
                                                    ks.modeLabelUnique(m)
                                                        === ks.modeLabel(m)
                                                    ? ks.modeValue(m)
                                                    : String(m.id)) } } }
                                Picker { label: qsTr("%1 scale").arg(ks.out.name)
                                    enabled: ks.usable
                                    options: ks.scaleOptions()
                                    value: Math.round(ks.out.scale * 100)
                                           + "%"
                                    onPicked: v => Backend.setKScreen(
                                        ks.out.name, "scale",
                                        String(parseInt(v) / 100)) }
                                Picker { label: qsTr("%1 rotation").arg(ks.out.name)
                                    enabled: ks.usable
                                    options: ["Standard", "90°",
                                                   "180°", "270°"]
                                    value: ks.out.rotation === 2 ? "90°"
                                         : ks.out.rotation === 4 ? "180°"
                                         : ks.out.rotation === 8 ? "270°"
                                         : "Standard"
                                    onPicked: v => Backend.setKScreen(
                                        ks.out.name, "rotation",
                                        v === "90°" ? "left"
                                        : v === "180°" ? "inverted"
                                        : v === "270°" ? "right"
                                        : "normal") }
                                Picker { label: qsTr("%1 mirror").arg(ks.out.name)
                                    enabled: ks.usable
                                    options: {
                                        var o = [qsTr("Mirror: Off")]
                                        for (var i = 0;
                                             i < Backend.kscreenOutputs.length;
                                             i++) {
                                            var t = Backend.kscreenOutputs[i]
                                            if (t.name !== ks.out.name
                                                    && t.connected
                                                    && t.enabled)
                                                o.push(qsTr("Mirror: %1")
                                                           .arg(t.name)) }
                                        return o }
                                    // Live mirror truth: same
                                    // position as another output.
                                    value: ks.mirrorTarget().length > 0
                                        ? qsTr("Mirror: %1")
                                              .arg(ks.mirrorTarget())
                                        : qsTr("Mirror: Off")
                                    onPicked: v => Backend.setKScreen(
                                        ks.out.name, "mirror",
                                        v === qsTr("Mirror: Off") ? ""
                                            : v.replace(
                                                qsTr("Mirror: "), "")) } }
                            Row { anchors.left: parent.left
                                anchors.leftMargin: 14; spacing: 14
                                Row { spacing: 8
                                    anchors.verticalCenter: parent.verticalCenter
                                    Text { text: qsTr("HDR")
                                           color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.fontSize
                                           anchors.verticalCenter:
                                               parent.verticalCenter }
                                    GlassToggle { on: ks.out.hdr
                                        label: qsTr("%1 HDR").arg(ks.out.name)
                                        enabled: ks.usable
                                        onToggled: v => Backend.setKScreen(
                                            ks.out.name, "hdr",
                                            v ? "on" : "off") } }
                                GlassButton {
                                    label: qsTr("Make Main Display")
                                    anchors.verticalCenter: parent.verticalCenter
                                    enabled: ks.usable
                                    visible: !ks.out.primary
                                    onClicked: Backend.setKScreen(
                                        ks.out.name, "primary", "") } }
                            Rectangle { anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.right: parent.right; height: 1
                                color: Theme.separator
                                visible: ks.index
                                    < Backend.kscreenOutputs.length - 1 } } } } }
            BackendError { message: Backend.displayError }
            GlassButton { label: Backend.displayBusy
                              ? qsTr("Working…") : qsTr("Refresh")
                          enabled: !Backend.displayBusy
                          onClicked: Backend.refreshKScreen() } }
                 } }

        Repeater { model: root.sections
            delegate: T1Section { id: s
                required property var modelData
                title: s.modelData[0]; rows: s.modelData[1]
                ctx: root.subTitle
                onNavClicked: (t, tg) => root.handleNav(t, tg) } }
        Text { visible: root.pane === "General" && root.sub.length > 0
                        && root.helpOpen
               width: parent.width; wrapMode: Text.WordWrap; leftPadding: 4
               text: qsTr("Help: rows marked “backend pending” save your choice and take effect when that backend lands. Nothing here fakes a result.")
               color: Theme.muted; font.family: Theme.font
               font.pixelSize: Theme.subhead }
        Item { visible: root.pane === "General" && root.sub.length > 0
               width: parent.width; implicitHeight: 30
            Rectangle { id: helpBtn
                        width: 26; height: 26; radius: 13
                        anchors.right: parent.right
                        color: helpArea.pressed ? Theme.selection
                             : helpArea.containsMouse ? Theme.capsuleHover
                                                      : Theme.capsule
                        border.color: helpBtn.activeFocus ? Theme.focusRing
                                                          : Theme.hairline
                        border.width: helpBtn.activeFocus ? 1 : 1
                        Behavior on color { ColorAnimation {
                            duration: Theme.fadeMs } }
                activeFocusOnTab: true
                Keys.onSpacePressed: root.helpOpen = !root.helpOpen
                Keys.onReturnPressed: root.helpOpen = !root.helpOpen
                Keys.onEnterPressed: root.helpOpen = !root.helpOpen
                GlassIcon { anchors.centerIn: parent; name: "help"
                       width: 15; height: 15
                       color: root.helpOpen ? Theme.accentText : Theme.muted }
                MouseArea { id: helpArea; anchors.fill: parent
                            hoverEnabled: true
                            onClicked: root.helpOpen = !root.helpOpen }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Help")
                Accessible.checkable: true
                Accessible.checked: root.helpOpen
                Accessible.onPressAction: root.helpOpen = !root.helpOpen } }
        Text { visible: root.pane !== "General"
               width: parent.width; wrapMode: Text.WordWrap
            text: qsTr("Rows marked “backend pending” save your choice and take effect when that backend lands. Nothing here fakes a result.")
            color: Theme.muted; font.family: Theme.font
            font.pixelSize: Theme.subhead; leftPadding: 14
            rightPadding: 14; lineHeight: Theme.lineHeightBody }
    }
