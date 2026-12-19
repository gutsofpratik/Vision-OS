.pragma library
// Shared Vision-name -> Phosphor glyph map. Pragma library = ONE
// instance for every GlassIcon in the process; as an inline object
// literal each icon allocated its own 169-entry JS object.
var map = {
        "accessibility": "person-arms-spread", "airplane": "airplane", "app-window": "app-window", "appearance": "circle-half",
        "alarm": "alarm", "archive": "archive", "at": "at", "battery": "battery-full", "battery-charging": "battery-charging",
        "battery-empty": "battery-empty", "battery-full": "battery-full", "battery-high": "battery-high", "battery-low": "battery-low",
        "battery-medium": "battery-medium", "backspace": "backspace", "battery-warning": "battery-warning", "bell": "bell", "book": "book-open", "bell-off": "bell-slash",
        "bluetooth": "bluetooth", "bluetooth-off": "bluetooth-slash", "brightness": "sun-dim", "calculator": "calculator",
        "calendar": "calendar", "camera": "camera", "check": "check", "chevron-down": "caret-down",
        "chevron-left": "caret-left", "chevron-right": "caret-right", "chevron-up": "caret-up", "clock": "clock",
        "cloud": "cloud", "code": "code", "collections": "squares-four", "columns": "columns", "control-centre": "sliders-horizontal",
        "copy": "copy", "copy-stack": "files", "cursor-click": "cursor-click", "devices": "devices",
        "disc": "disc", "disk": "hard-drive", "display": "monitor", "document": "file-text", "download": "download-simple",
        "downloads": "download-simple", "drag": "hand-grabbing", "duplicates": "files", "edit": "pencil-simple",
        "eject": "eject", "expand": "arrows-out", "eye": "eye", "eye-off": "eye-slash",
        "file": "file", "file-plus": "file-plus", "film": "film-strip", "filter": "funnel", "first-aid": "first-aid", "flag": "flag",
        "flashlight": "flashlight", "focus": "moon", "fog": "cloud-fog", "folder": "folder", "folder-open": "folder-open", "font": "text-aa", "gallery": "images",
        "gear": "gear", "gear-six": "gear-six", "globe": "globe", "grid": "squares-four",
        "headphones": "headphones", "heart": "heart", "help": "question", "home": "house", "hourglass": "hourglass",
        "image": "image", "import": "download-simple", "info": "info", "invitations": "tray", "key": "key",
        "keyboard": "keyboard", "library": "books", "lightning": "lightning", "list": "list",
        "livetext": "scan", "lock": "lock", "lyrics": "list-dashes", "mail": "envelope-simple", "map": "map-trifold",
        "mic": "microphone", "mic-off": "microphone-slash", "mini": "picture-in-picture", "minus": "minus", "mirror": "screencast",
        "monitor": "pulse", "more": "dots-three", "mouse": "mouse", "music": "music-note",
        "mute": "speaker-simple-slash", "nearby": "broadcast", "next": "skip-forward", "night": "moon-stars", "note": "note",
        "paste": "clipboard-text", "pause": "pause", "pen": "pen", "people": "users",
        "play": "play", "plug": "plug", "plus": "plus", "power": "power", "presentation": "presentation-chart", "prev": "skip-back",
        "printer": "printer", "privacy": "shield-check", "queue": "queue", "radio": "radio", "rain": "cloud-rain",
        "recents": "clock-counter-clockwise", "record": "record", "redo": "arrow-clockwise", "refresh": "arrows-clockwise", "repeat": "repeat",
        "save": "floppy-disk", "screenshot": "frame-corners", "search": "magnifying-glass", "share": "export",
        "shield": "shield", "shuffle": "shuffle", "sidebar": "sidebar-simple", "snow": "cloud-snow", "snowflake": "snowflake", "sort": "sort-ascending",
        "sort-ascending": "sort-ascending", "sort-descending": "sort-descending", "sound": "speaker-simple-high", "sound-low": "speaker-simple-low",
        "sound-mute": "speaker-simple-slash", "split-below": "split-horizontal", "split-right": "split-vertical", "spreadsheet": "table", "star": "star", "storm": "cloud-lightning",
        "stop": "stop", "store": "storefront", "sun": "sun", "tag": "tag",
        "terminal": "terminal-window", "translate": "translate", "trash": "trash", "undo": "arrow-counter-clockwise", "unlock": "lock-open",
        "usb": "usb", "user": "user", "users": "users", "video": "video-camera", "vpn": "shield",
        "warning": "warning", "weather": "cloud-sun", "widgets": "squares-four", "wind": "wind", "wifi": "wifi-high",
        "wifi-high": "wifi-high", "wifi-low": "wifi-low", "wifi-medium": "wifi-medium", "wifi-none": "wifi-none",
        "wifi-off": "wifi-slash", "wrench": "wrench", "x": "x"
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
            // the whole cache: glyphs x weights x tints can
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
