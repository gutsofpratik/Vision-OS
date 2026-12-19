.pragma library
// Vision name -> MacTahoe symbolic glyph (GPL-3.0, vendored subset
// assets/system-icons/mactahoe/<vision-name>.svg). ONE icon family:
// MacTahoe app icons + MacTahoe symbolic system glyphs.
var map = {
        "accessibility": "preferences-desktop-accessibility-symbolic", "airplane": "airplane-mode-symbolic", "alarm": "alarm-symbolic", "app-window": "window-new-symbolic", "appearance": "dark-mode-symbolic", "archive": "package-x-generic-symbolic", "at": "mail-unread-symbolic", "backspace": "edit-clear-symbolic", "backup": "document-save-symbolic", "battery": "battery-full-symbolic", "battery-charging": "battery-full-charging-symbolic", "battery-empty": "battery-empty-symbolic", "battery-full": "battery-full-symbolic", "battery-high": "battery-good-symbolic", "battery-low": "battery-low-symbolic", "battery-medium": "battery-medium-symbolic", "battery-warning": "battery-caution-symbolic", "bell": "notifications-symbolic", "bell-off": "notifications-disabled-symbolic", "bluetooth": "bluetooth-active-symbolic", "bluetooth-off": "bluetooth-disabled-symbolic", "brightness": "display-brightness-symbolic", "calculator": "calculator-symbolic", "calendar": "calendar-symbolic", "camera": "camera-photo-symbolic", "capslock": "input-keyboard-capslock-symbolic", "check": "object-select-symbolic", "chevron-down": "pan-down-symbolic", "chevron-left": "pan-start-symbolic", "chevron-right": "pan-end-symbolic", "chevron-up": "pan-up-symbolic", "clock": "alarm-symbolic", "cloud": "weather-overcast-symbolic", "code": "text-x-script-symbolic", "collections": "view-grid-symbolic", "columns": "view-column-symbolic", "control-centre": "gnome-control-center-symbolic", "copy": "edit-copy-symbolic", "copy-stack": "edit-copy-symbolic", "cursor-click": "input-mouse-symbolic", "devices": "devices-symbolic", "disc": "media-optical-symbolic", "disk": "drive-harddisk-symbolic", "display": "video-display-symbolic", "document": "text-x-generic-symbolic", "download": "download-symbolic", "downloads": "folder-download-symbolic", "drag": "input-mouse-symbolic", "duplicates": "edit-copy-symbolic", "edit": "document-edit-symbolic", "eject": "media-eject-symbolic", "expand": "view-fullscreen-symbolic", "eye": "view-reveal-symbolic", "eye-off": "view-conceal-symbolic", "file": "text-x-generic-symbolic", "file-plus": "document-new-symbolic", "film": "video-x-generic-symbolic", "filter": "filter-symbolic", "first-aid": "dialog-information-symbolic", "flag": "flag-symbolic", "flashlight": "display-brightness-high-symbolic", "focus": "weather-clear-night-symbolic", "fog": "weather-fog-symbolic", "folder": "folder-symbolic", "folder-open": "folder-open-symbolic", "font": "preferences-desktop-font-symbolic", "gallery": "emblem-photos-symbolic", "gear": "preferences-system-symbolic", "gear-six": "preferences-system-symbolic", "globe": "web-browser-symbolic", "grid": "view-grid-symbolic", "headphones": "audio-headphones-symbolic", "heart": "emblem-favorite-symbolic", "help": "help-symbolic", "home": "go-home-symbolic", "hourglass": "workspacelistentryicon-hourglass-symbolic", "image": "image-x-generic-symbolic", "import": "document-import-symbolic", "info": "dialog-information-symbolic", "invitations": "mail-unread-symbolic", "key": "dialog-password-symbolic", "keyboard": "input-keyboard-symbolic", "library": "library-symbolic", "lightning": "battery-full-charging-symbolic", "list": "view-list-bullet-symbolic", "livetext": "edit-find-symbolic", "lock": "system-lock-screen-symbolic", "lyrics": "view-list-bullet-symbolic", "mail": "mail-unread-symbolic", "map": "map-symbolic", "mic": "audio-input-microphone-symbolic", "mic-off": "audio-input-microphone-muted-symbolic", "mini": "view-restore-symbolic", "minus": "list-remove-symbolic", "mirror": "video-display-symbolic", "monitor": "utilities-system-monitor-symbolic", "more": "open-menu-symbolic", "mouse": "input-mouse-symbolic", "music": "audio-x-generic-symbolic", "mute": "audio-volume-muted-symbolic", "nearby": "network-wireless-signal-excellent-symbolic", "next": "media-skip-forward-symbolic", "night": "weather-clear-night-symbolic", "note": "note-symbolic", "paste": "edit-paste-symbolic", "pause": "media-playback-pause-symbolic", "pen": "document-edit-symbolic", "people": "system-users-symbolic", "play": "media-playback-start-symbolic", "plug": "battery-full-charging-symbolic", "plus": "list-add-symbolic", "power": "system-shutdown-symbolic", "presentation": "x-office-presentation-symbolic", "prev": "media-skip-backward-symbolic", "printer": "printer-symbolic", "privacy": "security-high-symbolic", "queue": "media-playlist-consecutive-symbolic", "radio": "radio-symbolic", "rain": "weather-showers-symbolic", "recents": "folder-recent-symbolic", "record": "media-record-symbolic", "redo": "edit-redo-symbolic", "refresh": "view-refresh-symbolic", "repeat": "media-playlist-repeat-symbolic", "save": "document-save-symbolic", "screenshot": "camera-photo-symbolic", "search": "system-search-symbolic", "share": "share-symbolic", "shield": "security-high-symbolic", "shuffle": "media-playlist-shuffle-symbolic", "sidebar": "sidebar-show-symbolic", "snow": "weather-snow-symbolic", "snowflake": "weather-snow-symbolic", "sort": "view-sort-ascending-symbolic", "sort-ascending": "view-sort-ascending-symbolic", "sort-descending": "view-sort-descending-symbolic", "sound": "audio-volume-high-symbolic", "sound-low": "audio-volume-low-symbolic", "sound-mute": "audio-volume-muted-symbolic", "split-below": "view-dual-symbolic", "split-right": "view-dual-symbolic", "spreadsheet": "x-office-spreadsheet-symbolic", "stage": "view-grid-symbolic", "star": "starred-symbolic", "stop": "media-playback-stop-symbolic", "store": "software-store-symbolic", "sun": "weather-clear-symbolic", "tag": "tag-symbolic", "terminal": "terminal-symbolic", "translate": "accessories-dictionary-symbolic", "trash": "user-trash-symbolic", "undo": "edit-undo-symbolic", "unlock": "changes-allow-symbolic", "usb": "drive-removable-media-usb-symbolic", "user": "avatar-default-symbolic", "users": "system-users-symbolic", "video": "camera-video-symbolic", "vpn": "network-vpn-symbolic", "warning": "dialog-warning-symbolic", "weather": "weather-few-clouds-symbolic", "widgets": "view-grid-symbolic", "wifi": "network-wireless-signal-excellent-symbolic", "wifi-high": "network-wireless-signal-excellent-symbolic", "wifi-low": "network-wireless-signal-weak-symbolic", "wifi-medium": "network-wireless-signal-ok-symbolic", "wifi-none": "network-wireless-signal-none-symbolic", "wifi-off": "network-wireless-offline-symbolic", "wind": "weather-windy-symbolic", "wrench": "applications-utilities-symbolic", "x": "window-close-symbolic"
};


// Tinted-glyph cache: url+hex -> data URI with the placeholder
// white (#ffffff fill/stroke in every vendored SVG) swapped for
// the exact tint. Shared process-wide via pragma library, so a
// list of 100 muted icons reads each SVG once.
var _tintCache = {};
var _tintCount = 0;
// Single-entry memo: lists rebind the same glyph+tint row after
// row; identity hit skips the key concat + hash lookup entirely.
var _lastUrl = "", _lastHex = "", _lastOut = "";
// Placeholder white in any spelling a vendored SVG might
// ship: #ffffff / #FFFFFF / #fff / white. The old exact
// "#ffffff" check cached the plain url (white glyph) forever
// for the other spellings.
var _whiteRe = /#ffffff|#fff(?![0-9a-fA-F])|\bwhite\b/gi;
var _hexRe = /^#[0-9a-fA-F]{6}$/;
function tintedSource(url, hex) {
    if (!_hexRe.test(hex))
        return url; // never splice an unvalidated tint into SVG
    if (url === _lastUrl && hex === _lastHex)
        return _lastOut;
    var key = url + "|" + hex;
    var hit = _tintCache[key];
    if (hit !== undefined) {
        _lastUrl = url; _lastHex = hex; _lastOut = hit;
        return hit;
    }
    var out = url;
    var ok = false;
    try {
        var xhr = new XMLHttpRequest();
        xhr.open("GET", url, false);
        xhr.send();
        if (xhr.responseText && xhr.responseText.search(_whiteRe) >= 0) {
            out = "data:image/svg+xml;utf8," + encodeURIComponent(
                      xhr.responseText.replace(_whiteRe, hex));
            ok = true;
        } else if (xhr.responseText) {
            // Readable file with no placeholder white (a future
            // original that ships its own colours): definitive,
            // so cache the plain url -- the uncached path re-ran
            // a synchronous XHR on every delegate rebind. An
            // EMPTY response stays uncached (transient failure).
            ok = true;
        }
    } catch (e) {
        // Unreadable source: fall back to the white glyph rather
        // than no glyph at all.
    }
    // Bounded: a long session cycling accent colours would
    // otherwise grow this cache (full SVG text per entry) forever.
    // Failures are not cached: one transient unreadable read
    // used to pin that glyph+tint to white until eviction.
    if (ok) {
        if (_tintCount >= 512) {
            // Evict the oldest quarter (insertion order), not
            // the whole cache: glyphs x tints can
            // exceed 512 in a long session, and a full clear
            // re-ran the synchronous XHR for every visible
            // glyph on the next frame.
            var drop = 128;
            for (var k in _tintCache) {
                delete _tintCache[k];
                _tintCount--;
                if (--drop <= 0) break;
            }
        }
        _tintCache[key] = out;
        _tintCount++;
        _lastUrl = url; _lastHex = hex; _lastOut = out;
    }
    return out;
}
