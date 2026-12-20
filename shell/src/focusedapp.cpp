#include "focusedapp.h"
#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTimer>
#include <functional>
#include <QStandardPaths>

static QVariantMap item(const QString& label, const QString& action,
                        bool enabled = true, const QString& detail = QString(),
                        int dbusId = -1) {
    QVariantMap m{{"label", label}, {"action", action},
                  {"enabled", enabled}, {"detail", detail}};
    if (dbusId >= 0) m["dbusId"] = dbusId;
    return m;
}
static QVariantMap sep() { return {{"sep", true}}; }
static QVariantMap menu(const QString& title, const QVariantList& items) {
    return {{"title", title}, {"items", items}};
}
static QString cleanLabel(const QString& s) {
    // dbusmenu mnemonics: _F -> F, __ -> _. Single pass: the
    // replace/remove/replace chain allocated three strings and
    // scanned the label three times per menu item.
    if (!s.contains(QLatin1Char('_'))) return s;
    QString out;
    out.reserve(s.size());
    for (int i = 0; i < s.size(); ++i) {
        if (s[i] != QLatin1Char('_')) { out += s[i]; continue; }
        if (i + 1 < s.size() && s[i + 1] == QLatin1Char('_')) {
            out += QLatin1Char('_'); ++i;
        } // a lone _ is a mnemonic marker: drop it
    }
    return out;
}

// Origin classification. resourceClass/resourceName are the strong
// signals (compositor-reported identity); caption is only trusted
// when identity is weak (empty/unknown) or the caption itself is a
// host marker ("Wine Desktop") -- a browser tab titled "Waydroid"
// or "foo.exe" must not reclassify Firefox.
QString FocusedApp::classifyOrigin(const QString& resourceClass,
                                   const QString& resourceName,
                                   const QString& caption) {
    const QString cls = resourceClass.trimmed().toLower();
    const QString name = resourceName.trimmed().toLower();
    const QString cap = caption.trimmed().toLower();
    const QString id = cls + QLatin1Char('\n') + name;
    const bool weakId = cls.isEmpty() || cls == QLatin1String("unknown");

    if (cls == QLatin1String("org.glassos.desktop")
        || cls == QLatin1String("org.glassos.shell")
        || cls == QLatin1String("glass-shell")
        || cls == QLatin1String("org.kde.plasmashell")
        || cls == QLatin1String("plasmashell"))
        return QStringLiteral("desktop");
    if (cls.startsWith(QStringLiteral("org.glassos."))
        || cls.startsWith(QStringLiteral("glass-"))
        || name.startsWith(QStringLiteral("glass-")))
        return QStringLiteral("glass");
    // Waydroid windows carry waydroid.<android-package> app ids;
    // a bare com.android.* / android.* class is an Android package
    // name, which only arrives here through the Waydroid host.
    if (id.contains(QStringLiteral("waydroid"))
        || cls.contains(QStringLiteral("com.android."))
        || cls.startsWith(QStringLiteral("android."))
        || (weakId && cap.contains(QStringLiteral("waydroid"))))
        return QStringLiteral("android-waydroid");
    // Darling windows report darling.* or the macOS bundle id
    // itself (com.apple.TextEdit); a weak-identity caption ending
    // in .app is the host marker.
    if (id.contains(QStringLiteral("darling"))
        || cls.startsWith(QStringLiteral("com.apple."))
        || (weakId && cap.contains(QStringLiteral(".app"))))
        return QStringLiteral("macos-darling");
    // Wine/Proton: the exe is the window class; Steam Proton games
    // report steam_app_<id>; gamescope hosts the game surface.
    if (cls.endsWith(QStringLiteral(".exe"))
        || cls.endsWith(QStringLiteral(".msi"))
        || name.endsWith(QStringLiteral(".exe"))
        || id.contains(QStringLiteral("wine"))
        || id.contains(QStringLiteral("proton"))
        || cls.startsWith(QStringLiteral("steam_app_"))
        || cls == QLatin1String("gamescope")
        || cap.contains(QStringLiteral("wine desktop"))
        || (weakId && cap.contains(QStringLiteral(".exe"))))
        return QStringLiteral("windows-wine");
    return QStringLiteral("linux");
}

// Human app name from a foreign window class: strip the runtime/
// exe decoration first (notepad.exe is Notepad, not "Exe";
// waydroid.com.whatsapp is WhatsApp), keep the segment's own
// casing (TextEdit), title-case only all-lower-case segments.
static QString displayNameFor(const QString& cls, const QString& caption,
                              const QString& origin) {
    // Steam Proton classes are opaque ids; the caption is the game.
    if (cls.startsWith(QStringLiteral("steam_app_"))
        && !caption.trimmed().isEmpty())
        return caption.trimmed();
    QString base = cls;
    if (base.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive)
        || base.endsWith(QStringLiteral(".msi"), Qt::CaseInsensitive))
        base.chop(4);
    for (const QString& prefix : {QStringLiteral("waydroid."),
                                  QStringLiteral("darling."),
                                  QStringLiteral("wine.")}) {
        if (base.startsWith(prefix, Qt::CaseInsensitive))
            base = base.mid(prefix.size());
    }
    QString name = base.section(QLatin1Char('.'), -1);
    // A generic tail (…apps.main, …window) names the toolkit, not
    // the app: fall back one segment.
    const QString lower = name.toLower();
    if ((lower == QStringLiteral("main")
         || lower == QStringLiteral("window")
         || lower == QStringLiteral("app"))
        && base.contains(QLatin1Char('.')))
        name = base.section(QLatin1Char('.'), -2, -2);
    if (name.isEmpty() || lower == QStringLiteral("unknown")
        || lower == QStringLiteral("desktop")
        || lower == QStringLiteral("shell")) {
        // Non-app tails (unknown class, the shell/desktop surface
        // itself) must never reach the menu bar as an app name:
        // use the window caption when there is one.
        const QString cap = caption.trimmed();
        if (!cap.isEmpty()) return cap;
        return origin == QLatin1String("android-waydroid")
            ? QStringLiteral("Android") : QStringLiteral("App");
    }
    // Well-known casing the class cannot carry.
    if (lower == QStringLiteral("whatsapp"))
        return QStringLiteral("WhatsApp");
    if (lower == QStringLiteral("textedit"))
        return QStringLiteral("TextEdit");
    name.replace(QLatin1Char('-'), QLatin1Char(' '));
    name.replace(QLatin1Char('_'), QLatin1Char(' '));
    if (name == name.toLower()) {
        // Title-case each word of an all-lower-case segment
        // (gnome text editor -> Gnome Text Editor); mixed-case
        // segments (TextEdit, Firefox) keep their casing.
        for (int i = 0; i < name.size(); ++i)
            if (i == 0 || name[i - 1] == QLatin1Char(' '))
                name[i] = name[i].toUpper();
    } else {
        name[0] = name[0].toUpper();
    }
    return name;
}

// Short lane name written next to "origin" in the profile JSON;
// same mapping as FocusedApp::runtime().
static QString runtimeForOrigin(const QString& origin) {
    if (origin == QLatin1String("windows-wine"))
        return QStringLiteral("wine");
    if (origin == QLatin1String("android-waydroid"))
        return QStringLiteral("waydroid");
    if (origin == QLatin1String("macos-darling"))
        return QStringLiteral("darling");
    return origin; // glass / linux / desktop
}


// ---- Broader compat: app-category menus (Pratik Dec 20) ----
// A browser is not a generic window: its top bar must carry
// History/Bookmarks/Tabs/Develop like macOS Safari/Chrome, an
// editor Selection/Go/Run, media Playback/Audio/Video/Subtitle,
// office Insert/Format/Tools, chat Conversation, and so on.
// dbusmenu apps already publish their real menus; these profile
// menus are for apps that export nothing (most Wine/Waydroid/
// Darling windows and non-KDE Linux apps). Items dispatch the
// app's own keyboard shortcut via wtype (Wayland virtual
// keyboard, same route dictation uses) -- real commands in the
// focused app, never faked shell actions. No wtype = items stay
// visible with their shortcut but disabled "In the app".
static bool wtypePresent() {
    static const bool present =
        !QStandardPaths::findExecutable(QStringLiteral("wtype")).isEmpty();
    return present;
}
static QVariantMap keyItem(const QString& label, const QString& shortcut,
                           const QString& keySpec) {
    QVariantMap m = item(label, QStringLiteral("app:key:") + keySpec,
                         wtypePresent(),
                         wtypePresent() ? QString()
                                        : QStringLiteral("In the app"));
    m[QStringLiteral("shortcut")] = shortcut;
    return m;
}
static QString categoryFor(const QString& appId, const QString& name,
                           const QString& origin) {
    const QString id = (appId + QLatin1Char(' ') + name).toLower();
    auto has = [&id](std::initializer_list<const char*> needles) {
        for (const char* n : needles)
            if (id.contains(QLatin1String(n))) return true;
        return false;
    };
    if (has({"firefox","chrome","chromium","brave","microsoft-edge",
             "msedge","opera","vivaldi","librewolf","waterfox","safari",
             "arcbrowser","zen-browser","torbrowser","epiphany","falkon"}))
        return QStringLiteral("browser");
    if (has({"code","cursor","zed","sublime","atom","kate","gedit",
             "textedit","notepad","nvim","neovim","vim","emacs","idea",
             "pycharm","webstorm","android-studio","xcode"}))
        return QStringLiteral("editor");
    if (has({"libreoffice","soffice","writer","calc","impress","winword",
             "excel","powerpnt","onlyoffice","pages","numbers","keynote"}))
        return QStringLiteral("office");
    if (has({"vlc","mpv","spotify","plex","jellyfin","obs","kodi",
             "audacious","rhythmbox","celluloid","totem","quicktime",
             "itunes","musicbee","foobar"}))
        return QStringLiteral("media");
    if (has({"whatsapp","telegram","discord","slack","signal","teams",
             "element","messenger","skype","zoom","facetime","messages"}))
        return QStringLiteral("chat");
    if (has({"thunderbird","outlook","evolution","kmail","geary","mail"}))
        return QStringLiteral("mail");
    if (has({"gimp","krita","photoshop","inkscape","illustrator",
             "affinity","darktable","rawtherapee","preview"}))
        return QStringLiteral("image");
    if (has({"dolphin","nautilus","thunar","nemo","pcmanfm","explorer",
             "finder","files"}))
        return QStringLiteral("files");
    if (has({"konsole","gnome-terminal","kitty","alacritty","wezterm",
             "iterm","terminal","powershell","cmd.exe","windowsterminal"}))
        return QStringLiteral("terminal");
    if (origin == QLatin1String("windows-wine")
        && has({"steam_app","gamescope","minecraft","roblox","valorant",
                "fortnite","genshin","game"}))
        return QStringLiteral("game");
    if (has({"steam","lutris","heroic","minecraft","roblox"}))
        return QStringLiteral("game");
    return QStringLiteral("generic");
}

FocusedApp::FocusedApp(QObject* parent) : QObject(parent) {
    m_menus = genericMenus(m_appId, m_appName, m_origin);
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        bus.registerObject(QStringLiteral("/org/glassos/ShellMenu"), this,
                           QDBusConnection::ExportAllSlots |
                           QDBusConnection::ExportAllSignals);
        bus.registerService(QStringLiteral("org.glassos.ShellMenu"));
        auto* registrar = new AppMenuRegistrar(this);
        bus.registerObject(QStringLiteral("/com/canonical/AppMenu/Registrar"),
                           registrar, QDBusConnection::ExportAllSlots);
        // Only claim the registrar name if free (KDE may already own it;
        // then its menus still reach us via SetFocusedWindow profiles).
        bus.registerService(QStringLiteral("com.canonical.AppMenu.Registrar"));
    }
    const QString qa = QString::fromLocal8Bit(qgetenv("GLASS_QA_FOCUSED"));
    if (!qa.isEmpty()) applyQaFixture(qa);
}

void FocusedApp::setIdentity(const QString& appId,
                             const QString& origin) {
    m_appId = appId;
    m_origin = origin;
    m_isGlass = origin == QLatin1String("glass");
}

QVariantList FocusedApp::genericMenus(const QString& appId,
                                      const QString& name,
                                      const QString& origin,
                                      bool fullScreen, bool minimized) {
    // Rebuilt on every focus/caption change before; the result
    // only depends on (appId, name, origin, window state), so
    // cache it. QVariantList copies are refcounted, handing the
    // cached list out is cheap.
    const QString cacheKey = appId + QLatin1Char('\x01') + name
                             + QLatin1Char('\x01') + origin
        + (fullScreen ? QStringLiteral("\x01" "fs") : QString())
        + (minimized ? QStringLiteral("\x01" "min") : QString());
    const auto cached = m_genericCache.constFind(cacheKey);
    if (cached != m_genericCache.constEnd()) return cached.value();
    const bool glass = origin == QLatin1String("glass");
    const bool desktop = origin == QLatin1String("desktop");
    // Foreign window verbs are real (one-shot KWin script on the
    // active window, see invokeAction); desktop has no window.
    const bool windowReal = !desktop;
    const QString noWindow = QStringLiteral("No window");
    const QString inApp = QStringLiteral("In the app");
    QVariantList file, edit, view, go, window, help, extra;
    const QString category = categoryFor(appId, name, origin);
    if (!glass && !desktop && category != QLatin1String("generic")) {
        // Category profile menus: app-specific grammar + the app's
        // own shortcuts (see keyItem). Window/Help appended below.
        if (category == QLatin1String("browser")) {
            file = {keyItem("New Tab", "Ctrl+T", "ctrl+t"),
                    keyItem("New Window", "Ctrl+N", "ctrl+n"),
                    keyItem("New Private Window", "Ctrl+Shift+P", "ctrl+shift+p"),
                    sep(),
                    keyItem("Open File…", "Ctrl+O", "ctrl+o"),
                    keyItem("Save Page As…", "Ctrl+S", "ctrl+s"),
                    keyItem("Print…", "Ctrl+P", "ctrl+p"), sep(),
                    keyItem("Close Tab", "Ctrl+W", "ctrl+w"),
                    item("Close Window", "app:close", windowReal,
                         windowReal ? QString() : noWindow)};
            edit = {keyItem("Cut", "Ctrl+X", "ctrl+x"),
                    keyItem("Copy", "Ctrl+C", "ctrl+c"),
                    keyItem("Paste", "Ctrl+V", "ctrl+v"), sep(),
                    keyItem("Find…", "Ctrl+F", "ctrl+f"),
                    keyItem("Find Next", "Ctrl+G", "ctrl+g"),
                    keyItem("Find Previous", "Ctrl+Shift+G", "ctrl+shift+g")};
            view = {keyItem("Reload Page", "Ctrl+R", "ctrl+r"),
                    keyItem("Force Reload", "Ctrl+Shift+R", "ctrl+shift+r"), sep(),
                    keyItem("Zoom In", "Ctrl++", "ctrl+plus"),
                    keyItem("Zoom Out", "Ctrl+-", "ctrl+minus"),
                    keyItem("Actual Size", "Ctrl+0", "ctrl+0"), sep(),
                    keyItem("Reader View", "F9", "F9"),
                    item("Full Screen", "app:fullscreen", windowReal,
                         windowReal ? QString() : noWindow)};
            extra = {
                menu("History", {
                    keyItem("Back", "Alt+Left", "alt+Left"),
                    keyItem("Forward", "Alt+Right", "alt+Right"), sep(),
                    keyItem("Reopen Closed Tab", "Ctrl+Shift+T", "ctrl+shift+t"),
                    keyItem("History", "Ctrl+H", "ctrl+h"), sep(),
                    keyItem("Clear Browsing Data…", "Ctrl+Shift+Delete",
                            "ctrl+shift+Delete")}),
                menu("Bookmarks", {
                    keyItem("Bookmark This Tab…", "Ctrl+D", "ctrl+d"),
                    keyItem("Bookmark All Tabs…", "Ctrl+Shift+D", "ctrl+shift+d"),
                    sep(),
                    keyItem("Bookmarks Manager", "Ctrl+Shift+O", "ctrl+shift+o"),
                    keyItem("Show Bookmarks Bar", "Ctrl+Shift+B", "ctrl+shift+b")}),
                menu("Tabs", {
                    keyItem("New Tab", "Ctrl+T", "ctrl+t"),
                    keyItem("Close Tab", "Ctrl+W", "ctrl+w"), sep(),
                    keyItem("Next Tab", "Ctrl+Tab", "ctrl+Tab"),
                    keyItem("Previous Tab", "Ctrl+Shift+Tab", "ctrl+shift+Tab"),
                    sep(),
                    keyItem("Reopen Closed Tab", "Ctrl+Shift+T", "ctrl+shift+t")}),
                menu("Develop", {
                    keyItem("Developer Tools", "F12", "F12"),
                    keyItem("View Source", "Ctrl+U", "ctrl+u"),
                    keyItem("JavaScript Console", "Ctrl+Shift+J", "ctrl+shift+j"),
                    keyItem("Inspect Element", "Ctrl+Shift+C", "ctrl+shift+c")})};
        } else if (category == QLatin1String("editor")) {
            file = {keyItem("New File", "Ctrl+N", "ctrl+n"),
                    keyItem("Open File…", "Ctrl+O", "ctrl+o"),
                    keyItem("Save", "Ctrl+S", "ctrl+s"),
                    keyItem("Save As…", "Ctrl+Shift+S", "ctrl+shift+s"), sep(),
                    keyItem("Close Editor", "Ctrl+W", "ctrl+w")};
            edit = {keyItem("Cut", "Ctrl+X", "ctrl+x"),
                    keyItem("Copy", "Ctrl+C", "ctrl+c"),
                    keyItem("Paste", "Ctrl+V", "ctrl+v"), sep(),
                    keyItem("Find…", "Ctrl+F", "ctrl+f"),
                    keyItem("Replace…", "Ctrl+H", "ctrl+h"),
                    keyItem("Find in Files…", "Ctrl+Shift+F", "ctrl+shift+f")};
            view = {keyItem("Command Palette…", "Ctrl+Shift+P", "ctrl+shift+p"),
                    sep(),
                    keyItem("Explorer", "Ctrl+Shift+E", "ctrl+shift+e"),
                    keyItem("Search", "Ctrl+Shift+F", "ctrl+shift+f"),
                    keyItem("Source Control", "Ctrl+Shift+G", "ctrl+shift+g"),
                    keyItem("Extensions", "Ctrl+Shift+X", "ctrl+shift+x"), sep(),
                    keyItem("Terminal", "Ctrl+`", "ctrl+grave")};
            extra = {
                menu("Selection", {
                    keyItem("Select All", "Ctrl+A", "ctrl+a"),
                    keyItem("Expand Selection", "Shift+Alt+Right", "shift+alt+Right"),
                    keyItem("Add Cursor Above", "Ctrl+Alt+Up", "ctrl+alt+Up"),
                    keyItem("Add Cursor Below", "Ctrl+Alt+Down", "ctrl+alt+Down"),
                    keyItem("Toggle Line Comment", "Ctrl+/", "ctrl+slash")}),
                menu("Go", {
                    keyItem("Go to File…", "Ctrl+P", "ctrl+p"),
                    keyItem("Go to Line…", "Ctrl+G", "ctrl+g"),
                    keyItem("Go to Symbol…", "Ctrl+Shift+O", "ctrl+shift+o"),
                    keyItem("Go Back", "Alt+Left", "alt+Left"),
                    keyItem("Go Forward", "Alt+Right", "alt+Right")}),
                menu("Run", {
                    keyItem("Start Debugging", "F5", "F5"),
                    keyItem("Run Without Debugging", "Ctrl+F5", "ctrl+F5"),
                    keyItem("Stop", "Shift+F5", "shift+F5"),
                    keyItem("Toggle Breakpoint", "F9", "F9")}),
                menu("Terminal", {
                    keyItem("New Terminal", "Ctrl+Shift+`", "ctrl+shift+grave"),
                    keyItem("Split Terminal", "Ctrl+Shift+5", "ctrl+shift+5"),
                    keyItem("Kill Terminal", "Ctrl+Shift+W", "ctrl+shift+w")})};
        } else if (category == QLatin1String("media")) {
            file = {keyItem("Open File…", "Ctrl+O", "ctrl+o"),
                    keyItem("Open Multiple Files…", "Ctrl+Shift+O", "ctrl+shift+o"),
                    keyItem("Open Network Stream…", "Ctrl+N", "ctrl+n"), sep(),
                    item("Close Window", "app:close", windowReal,
                         windowReal ? QString() : noWindow)};
            edit = {keyItem("Copy", "Ctrl+C", "ctrl+c"),
                    keyItem("Paste", "Ctrl+V", "ctrl+v"), sep(),
                    keyItem("Search…", "Ctrl+F", "ctrl+f")};
            view = {keyItem("Playlist", "Ctrl+L", "ctrl+l"),
                    keyItem("Minimal Interface", "Ctrl+H", "ctrl+h"), sep(),
                    item("Full Screen", "app:fullscreen", windowReal,
                         windowReal ? QString() : noWindow)};
            extra = {
                menu("Playback", {
                    keyItem("Play/Pause", "Space", "space"),
                    keyItem("Stop", "S", "s"), sep(),
                    keyItem("Next", "N", "n"),
                    keyItem("Previous", "P", "p"), sep(),
                    keyItem("Jump Forward", "Ctrl+Right", "ctrl+Right"),
                    keyItem("Jump Back", "Ctrl+Left", "ctrl+Left"), sep(),
                    keyItem("Faster", "]", "bracketright"),
                    keyItem("Slower", "[", "bracketleft"),
                    keyItem("Normal Speed", "=", "equal")}),
                menu("Audio", {
                    keyItem("Mute", "M", "m"),
                    keyItem("Volume Up", "Ctrl+Up", "ctrl+Up"),
                    keyItem("Volume Down", "Ctrl+Down", "ctrl+Down"), sep(),
                    keyItem("Cycle Audio Track", "B", "b")}),
                menu("Video", {
                    keyItem("Full Screen", "F", "f"),
                    keyItem("Cycle Aspect Ratio", "A", "a"),
                    keyItem("Cycle Crop", "C", "c"), sep(),
                    keyItem("Take Snapshot", "Shift+S", "shift+s")}),
                menu("Subtitle", {
                    keyItem("Toggle Subtitles", "V", "v"),
                    keyItem("Cycle Subtitle Track", "Shift+V", "shift+v"),
                    keyItem("Subtitle Delay +", "H", "h"),
                    keyItem("Subtitle Delay -", "G", "g")})};
        } else if (category == QLatin1String("office")) {
            file = {keyItem("New", "Ctrl+N", "ctrl+n"),
                    keyItem("Open…", "Ctrl+O", "ctrl+o"),
                    keyItem("Save", "Ctrl+S", "ctrl+s"),
                    keyItem("Save As…", "Ctrl+Shift+S", "ctrl+shift+s"),
                    keyItem("Export as PDF…", "Ctrl+Shift+E", "ctrl+shift+e"),
                    sep(), keyItem("Print…", "Ctrl+P", "ctrl+p")};
            edit = {keyItem("Cut", "Ctrl+X", "ctrl+x"),
                    keyItem("Copy", "Ctrl+C", "ctrl+c"),
                    keyItem("Paste", "Ctrl+V", "ctrl+v"), sep(),
                    keyItem("Find…", "Ctrl+F", "ctrl+f"),
                    keyItem("Find and Replace…", "Ctrl+H", "ctrl+h")};
            view = {keyItem("Zoom…", "Ctrl+Shift+J", "ctrl+shift+j"),
                    keyItem("Full Screen", "Ctrl+Shift+J", "ctrl+shift+j"),
                    sep(), keyItem("Sidebar", "Ctrl+F5", "ctrl+F5"),
                    keyItem("Styles", "F11", "F11")};
            extra = {
                menu("Insert", {
                    keyItem("Image…", "Alt+I", "alt+i"),
                    keyItem("Table…", "Ctrl+F12", "ctrl+F12"),
                    keyItem("Page Break", "Ctrl+Return", "ctrl+Return"),
                    keyItem("Hyperlink…", "Ctrl+K", "ctrl+k"),
                    keyItem("Special Character…", "Alt+I", "alt+i")}),
                menu("Format", {
                    keyItem("Bold", "Ctrl+B", "ctrl+b"),
                    keyItem("Italic", "Ctrl+I", "ctrl+i"),
                    keyItem("Underline", "Ctrl+U", "ctrl+u"), sep(),
                    keyItem("Align Left", "Ctrl+L", "ctrl+l"),
                    keyItem("Centre", "Ctrl+E", "ctrl+e"),
                    keyItem("Align Right", "Ctrl+R", "ctrl+r"),
                    keyItem("Justify", "Ctrl+J", "ctrl+j")}),
                menu("Tools", {
                    keyItem("Spelling…", "F7", "F7"),
                    keyItem("Word Count…", "Ctrl+Shift+C", "ctrl+shift+c"),
                    keyItem("Macros…", "Alt+F11", "alt+F11"),
                    keyItem("Options…", "Alt+F12", "alt+F12")})};
        } else if (category == QLatin1String("chat")) {
            file = {keyItem("New Message", "Ctrl+N", "ctrl+n"),
                    keyItem("New Group", "Ctrl+Shift+N", "ctrl+shift+n"), sep(),
                    item("Close Window", "app:close", windowReal,
                         windowReal ? QString() : noWindow)};
            edit = {keyItem("Cut", "Ctrl+X", "ctrl+x"),
                    keyItem("Copy", "Ctrl+C", "ctrl+c"),
                    keyItem("Paste", "Ctrl+V", "ctrl+v"), sep(),
                    keyItem("Search…", "Ctrl+F", "ctrl+f")};
            view = {keyItem("Search", "Ctrl+K", "ctrl+k"),
                    keyItem("Zoom In", "Ctrl++", "ctrl+plus"),
                    keyItem("Zoom Out", "Ctrl+-", "ctrl+minus")};
            extra = {menu("Conversation", {
                keyItem("Search in Conversation", "Ctrl+Shift+F", "ctrl+shift+f"),
                keyItem("Mute Conversation", "Ctrl+Shift+M", "ctrl+shift+m"),
                keyItem("Archive Chat", "Ctrl+Shift+A", "ctrl+shift+a"),
                sep(),
                keyItem("Voice Call", "Ctrl+Shift+C", "ctrl+shift+c"),
                keyItem("Video Call", "Ctrl+Shift+V", "ctrl+shift+v")})};
        } else if (category == QLatin1String("mail")) {
            file = {keyItem("New Message", "Ctrl+N", "ctrl+n"),
                    keyItem("Get Messages", "F5", "F5"), sep(),
                    keyItem("Print…", "Ctrl+P", "ctrl+p")};
            edit = {keyItem("Cut", "Ctrl+X", "ctrl+x"),
                    keyItem("Copy", "Ctrl+C", "ctrl+c"),
                    keyItem("Paste", "Ctrl+V", "ctrl+v"), sep(),
                    keyItem("Find…", "Ctrl+F", "ctrl+f")};
            view = {keyItem("Message Pane", "F8", "F8"),
                    keyItem("Zoom In", "Ctrl++", "ctrl+plus"),
                    keyItem("Zoom Out", "Ctrl+-", "ctrl+minus")};
            extra = {
                menu("Message", {
                    keyItem("Reply", "Ctrl+R", "ctrl+r"),
                    keyItem("Reply All", "Ctrl+Shift+R", "ctrl+shift+r"),
                    keyItem("Forward", "Ctrl+L", "ctrl+l"), sep(),
                    keyItem("Archive", "A", "a"),
                    keyItem("Delete", "Delete", "Delete"),
                    keyItem("Mark as Read", "M", "m")}),
                menu("Go", {
                    keyItem("Inbox", "Ctrl+Shift+I", "ctrl+shift+i"),
                    keyItem("Next Unread", "N", "n"),
                    keyItem("Previous Message", "P", "p")})};
        } else if (category == QLatin1String("image")) {
            file = {keyItem("New…", "Ctrl+N", "ctrl+n"),
                    keyItem("Open…", "Ctrl+O", "ctrl+o"),
                    keyItem("Save", "Ctrl+S", "ctrl+s"),
                    keyItem("Export As…", "Ctrl+Shift+E", "ctrl+shift+e")};
            edit = {keyItem("Cut", "Ctrl+X", "ctrl+x"),
                    keyItem("Copy", "Ctrl+C", "ctrl+c"),
                    keyItem("Paste", "Ctrl+V", "ctrl+v")};
            view = {keyItem("Zoom In", "+", "plus"),
                    keyItem("Zoom Out", "-", "minus"),
                    keyItem("Fit Image", "Ctrl+Shift+J", "ctrl+shift+j")};
            extra = {
                menu("Image", {
                    keyItem("Scale Image…", "Alt+I", "alt+i"),
                    keyItem("Crop to Selection", "Alt+I", "alt+i"),
                    keyItem("Flatten Image", "Alt+I", "alt+i")}),
                menu("Layer", {
                    keyItem("New Layer…", "Ctrl+Shift+N", "ctrl+shift+n"),
                    keyItem("Duplicate Layer", "Ctrl+Shift+D", "ctrl+shift+d"),
                    keyItem("Merge Down", "Ctrl+E", "ctrl+e")}),
                menu("Select", {
                    keyItem("All", "Ctrl+A", "ctrl+a"),
                    keyItem("None", "Ctrl+Shift+A", "ctrl+shift+a"),
                    keyItem("Invert", "Ctrl+I", "ctrl+i")}),
                menu("Filter", {
                    keyItem("Repeat Last Filter", "Ctrl+F", "ctrl+f"),
                    keyItem("Re-show Last Filter", "Ctrl+Shift+F", "ctrl+shift+f")})};
        } else if (category == QLatin1String("game")) {
            file = {item("Close Window", "app:close", windowReal,
                         windowReal ? QString() : noWindow)};
            edit = {item("Search…", "search")};
            view = {item("Full Screen", "app:fullscreen", windowReal,
                         windowReal ? QString() : noWindow),
                    item("Control Centre", "controls")};
            extra = {menu("Game", {
                keyItem("Pause / Menu", "Escape", "Escape"),
                keyItem("Screenshot", "F12", "F12"),
                keyItem("Overlay", "Shift+Tab", "shift+Tab"),
                keyItem("Record", "Ctrl+Shift+R", "ctrl+shift+r")})};
        } else if (category == QLatin1String("terminal")) {
            file = {keyItem("New Tab", "Ctrl+Shift+T", "ctrl+shift+t"),
                    keyItem("New Window", "Ctrl+Shift+N", "ctrl+shift+n"),
                    sep(), keyItem("Close Tab", "Ctrl+Shift+W", "ctrl+shift+w")};
            edit = {keyItem("Copy", "Ctrl+Shift+C", "ctrl+shift+c"),
                    keyItem("Paste", "Ctrl+Shift+V", "ctrl+shift+v"), sep(),
                    keyItem("Find…", "Ctrl+Shift+F", "ctrl+shift+f")};
            view = {keyItem("Split Right", "Ctrl+Shift+E", "ctrl+shift+e"),
                    keyItem("Split Below", "Ctrl+Shift+O", "ctrl+shift+o"),
                    sep(), keyItem("Zoom In", "Ctrl++", "ctrl+plus"),
                    keyItem("Zoom Out", "Ctrl+-", "ctrl+minus")};
            extra = {menu("Shell", {
                keyItem("Clear Scrollback", "Ctrl+Shift+K", "ctrl+shift+k"),
                keyItem("Interrupt", "Ctrl+C", "ctrl+c"),
                keyItem("Suspend", "Ctrl+Z", "ctrl+z")})};
        } else if (category == QLatin1String("files")) {
            file = {keyItem("New Folder", "Ctrl+Shift+N", "ctrl+shift+n"),
                    keyItem("New Tab", "Ctrl+T", "ctrl+t"),
                    keyItem("Open", "Return", "Return"), sep(),
                    keyItem("Move to Trash", "Delete", "Delete"),
                    keyItem("Close Tab", "Ctrl+W", "ctrl+w")};
            edit = {keyItem("Cut", "Ctrl+X", "ctrl+x"),
                    keyItem("Copy", "Ctrl+C", "ctrl+c"),
                    keyItem("Paste", "Ctrl+V", "ctrl+v"), sep(),
                    keyItem("Select All", "Ctrl+A", "ctrl+a"),
                    keyItem("Rename…", "F2", "F2")};
            view = {keyItem("as Icons", "Ctrl+1", "ctrl+1"),
                    keyItem("as List", "Ctrl+2", "ctrl+2"),
                    keyItem("Show Hidden Files", "Ctrl+H", "ctrl+h"),
                    keyItem("Sort…", "Ctrl+S", "ctrl+s")};
            go = {keyItem("Back", "Alt+Left", "alt+Left"),
                  keyItem("Forward", "Alt+Right", "alt+Right"), sep(),
                  keyItem("Home", "Alt+Home", "alt+Home"),
                  keyItem("Location…", "Ctrl+L", "ctrl+l")};
        }
    } else if (appId == QStringLiteral("org.glassos.files") && desktop) {
        // Desktop fallback (Pratik Dec 20: "Ye desktop kyu aara hai
        // top ke"): no window focused = Files is the active app,
        // Finder grammar File/Edit/View/Go/Window/Help. Enabled
        // items are real -- invokeAction launches Files at the
        // right location / with the verb; selection- and window-
        // gated items disable with the reason, mac-style.
        file = {item("New Folder…", "app:new-folder"),
                item("New Tab", "app:new-tab"), sep(),
                item("Open", "app:open", false,
                     QStringLiteral("Select an item")),
                item("Get Info", "app:info", false,
                     QStringLiteral("Select an item")),
                item("Duplicate", "app:duplicate", false,
                     QStringLiteral("Select an item")), sep(),
                item("Move to Trash", "app:trash", false,
                     QStringLiteral("Select an item")), sep(),
                item("Close Window", "app:close", false, noWindow)};
        edit = {item("Cut", "app:cut", false,
                     QStringLiteral("Select an item")),
                item("Copy", "app:copy", false,
                     QStringLiteral("Select an item")),
                item("Paste", "app:paste", false,
                     QStringLiteral("Copy a file first")), sep(),
                item("Select All", "app:select-all", false,
                     QStringLiteral("Select an item"))};
        view = {item("as Icons", "app:view-icons"),
                item("as List", "app:view-list"),
                item("as Columns", "app:view-columns"),
                item("as Gallery", "app:view-gallery"), sep(),
                item("Show Hidden Files", "app:hidden"),
                item("Show Inspector", "app:inspector"),
                item("Show Second Pane", "app:dual-pane")};
        go = {item("Back", "app:go-back", false,
                   QStringLiteral("Nowhere to go back to")),
              item("Forward", "app:go-forward", false,
                   QStringLiteral("Nowhere to go forward to")), sep(),
              item("Home", "app:go-home"),
              item("Desktop", "app:go-desktop"),
              item("Documents", "app:go-documents"),
              item("Downloads", "app:go-downloads"),
              item("Applications", "app:go-applications"),
              item("Computer", "app:go-computer"), sep(),
              item("Go to Folder…", "app:go-to-folder"),
              item("Trash", "app:go-trash")};
    } else if (appId == QStringLiteral("org.glassos.files")) {

        // Finder grammar, mirroring Files' own published appMenus
        // (apps/glass-files) action for action: this profile is
        // what the bar shows before Files publishes / if it ever
        // stops publishing, so the two must never drift apart.
        // No Undo/Redo rows: the menu bar strips them by design.
        file = {item("New Folder…", "app:new-folder"),
                item("New Tab", "app:new-tab"), sep(),
                item("Open", "app:open"), item("Get Info", "app:info"),
                item("Duplicate", "app:duplicate"), sep(),
                item("Move to Trash", "app:trash"), sep(),
                item("Close Window", "app:close")};
        edit = {item("Cut", "app:cut"), item("Copy", "app:copy"),
                item("Paste", "app:paste"), sep(),
                item("Select All", "app:select-all")};
        view = {item("as Icons", "app:view-icons"),
                item("as List", "app:view-list"),
                item("as Columns", "app:view-columns"),
                item("as Gallery", "app:view-gallery"), sep(),
                item("Show Hidden Files", "app:hidden"),
                item("Show Inspector", "app:inspector"),
                item("Show Second Pane", "app:dual-pane")};
        go = {item("Back", "app:go-back"),
              item("Forward", "app:go-forward"), sep(),
              item("Home", "app:go-home"),
              item("Desktop", "app:go-desktop"),
              item("Documents", "app:go-documents"),
              item("Downloads", "app:go-downloads"),
              item("Applications", "app:go-applications"),
              item("Computer", "app:go-computer"), sep(),
              item("Go to Folder…", "app:go-to-folder"),
              item("Trash", "app:go-trash")};
    } else if (appId == QStringLiteral("org.glassos.settings")) {
        file = {item("Close Window", "app:close")};
        edit = {item("Undo", "app:undo"), sep(), item("Copy", "app:copy"),
                item("Paste", "app:paste")};
        view = {item("Search Settings…", "app:search"), sep(),
                item("Light Appearance", "appearance")};
    } else if (appId == QStringLiteral("org.glassos.terminal")) {
        file = {item("New Tab", "app:new-tab"), item("New Window", "app:new-window"),
                sep(), item("Close Tab", "app:close-tab")};
        edit = {item("Copy", "app:copy"), item("Paste", "app:paste"),
                sep(), item("Find…", "app:find")};
        view = {item("Split Right", "app:split-right"),
                item("Split Below", "app:split-below")};
    } else {
        // Foreign app (Linux/Wine/Waydroid/Darling host window) or
        // desktop: the shell cannot inject in-app commands on
        // Wayland, so Edit/About stay honestly disabled ("In the
        // app"); shell actions and (foreign) window verbs are real.
        file = {item("Open Files", "files"), item("Open Terminal", "terminal"),
                sep(), item("Close Window", "app:close", windowReal,
                            windowReal ? QString() : noWindow)};
        // Foreign generic Edit dispatches the app's own shortcuts
        // via wtype when present (real Cut/Copy/Paste in the app);
        // desktop/glass keep their existing routes.
        edit = glass || desktop
            ? QVariantList{item("Undo", "app:undo", glass,
                     glass ? QString() : noWindow),
                item("Redo", "app:redo", glass,
                     glass ? QString() : noWindow), sep(),
                item("Cut", "app:cut", glass,
                     glass ? QString() : noWindow),
                item("Copy", "app:copy", glass,
                     glass ? QString() : noWindow),
                item("Paste", "app:paste", glass,
                     glass ? QString() : noWindow), sep(),
                item("Select All", "app:select-all", glass,
                     glass ? QString() : noWindow), sep(),
                item("Search…", "search")}
            : QVariantList{keyItem("Undo", "Ctrl+Z", "ctrl+z"),
                keyItem("Redo", "Ctrl+Shift+Z", "ctrl+shift+z"), sep(),
                keyItem("Cut", "Ctrl+X", "ctrl+x"),
                keyItem("Copy", "Ctrl+C", "ctrl+c"),
                keyItem("Paste", "Ctrl+V", "ctrl+v"), sep(),
                keyItem("Select All", "Ctrl+A", "ctrl+a"),
                keyItem("Find…", "Ctrl+F", "ctrl+f"), sep(),
                item("Search…", "search")};
        view = {item("Search", "search"), item("Control Centre", "controls"),
                item("Widgets", "widgets"), sep(),
                item("Light Appearance", "appearance")};
    }
    if (window.isEmpty())
        // Labels/state follow the reporter: a fullscreen window
        // offers Exit Full Screen, a minimized one cannot be
        // minimised again. The verbs themselves are real for
        // every non-desktop origin (KWin script / app signal).
        window = {item("Minimise", "app:minimise",
                       windowReal && !minimized,
                       minimized ? QStringLiteral("Minimised")
                                 : windowReal ? QString() : noWindow),
                  item("Zoom", "app:zoom", windowReal,
                       windowReal ? QString() : noWindow),
                  item(fullScreen ? "Exit Full Screen" : "Full Screen",
                       "app:fullscreen", windowReal,
                       windowReal ? QString() : noWindow),
                  sep(),
                  item("Close Window", "app:close", windowReal,
                       windowReal ? QString() : noWindow),
                  sep(), item("Close Shell Panels", "close-panels")};
    help = {item("About " + name, "app:about", glass || desktop,
                 (glass || desktop) ? QString() : inApp),
            item("Search Actions…", "search")};
    QVariantList menus = {menu("File", file), menu("Edit", edit),
                          menu("View", view)};
    if (!go.isEmpty()) menus << menu("Go", go);
    menus << extra;
    menus << menu("Window", window) << menu("Help", help);
    if (m_genericCache.size() >= 64) m_genericCache.clear();
    m_genericCache.insert(cacheKey, menus);
    return menus;
}

void FocusedApp::writeFirstRunProfile(const QString& appId,
                                      const QString& name,
                                      const QString& source,
                                      const QString& origin) {
    // Called on every focus publish: once an id is known to have
    // its profile, skip the mkpath + stat entirely.
    if (m_profileKnown.contains(appId)) return;
    // The id becomes a file name; a window class carrying a path
    // separator (or ..) must never write outside app-profiles.
    if (appId.isEmpty() || appId.contains(QLatin1Char('/'))
        || appId.contains(QStringLiteral(".."))) {
        m_profileKnown.insert(appId);
        return;
    }
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
                        + QStringLiteral("/glassos/app-profiles");
    QDir().mkpath(dir);
    QFile f(dir + QLatin1Char('/') + appId + QStringLiteral(".json"));
    // Compat policy per origin (Pratik: every app in the layer --
    // top bar, 3 traffic lights, shadow -- glass NOT forced).
    // Glass apps own their chrome; foreign windows get the KWin
    // server decoration (buttons-left traffic lights) + KWin
    // shadow and keep their own material (glassKind "none").
    const bool glass = origin == QLatin1String("glass");
    const bool desktop = origin == QLatin1String("desktop");
    const QJsonObject policy{
        {"origin", origin}, {"runtime", runtimeForOrigin(origin)},
        {"decoration", glass ? QStringLiteral("glass")
                             : desktop ? QStringLiteral("none")
                                       : QStringLiteral("kwin-traffic-lights")},
        {"shadow", glass ? QStringLiteral("soft")
                         : desktop ? QStringLiteral("none")
                                   : QStringLiteral("kwin")},
        {"glassKind", glass || desktop ? QStringLiteral("clear")
                                       : QStringLiteral("none")},
        // 3 traffic discs only (Dec 19 verdict; the 4th blue
        // fullscreen disc was reverted).
        {"trafficLights", !desktop}, {"fullscreenDisc", false},
        // Back capsule is injected by GlassWindow only; the shell
        // cannot overlay controls inside a foreign window.
        {"customControls", glass ? QJsonArray{"back"} : QJsonArray{}},
        {"windowActions", glass ? QStringLiteral("app")
                                : desktop ? QStringLiteral("none")
                                          : QStringLiteral("kwin-script")},
        // Broader compat integration (Dec 20): category drives the
        // app-specific top-bar grammar; the rest records how this
        // app rides shell services so nothing is a foreign island.
        {"category", categoryFor(appId, name, origin)},
        {"menuGrammar", glass ? QStringLiteral("published")
                              : QStringLiteral("category-profile")},
        {"shortcutDispatch", glass ? QStringLiteral("app-signal")
                                   : desktop ? QStringLiteral("none")
                                             : QStringLiteral("wtype")},
        {"notifications", QStringLiteral("shell-notification-server")},
        {"tray", QStringLiteral("status-notifier-host")},
        {"clipboard", QStringLiteral("wayland-shared")},
        {"dragDrop", QStringLiteral("wayland-data-device")},
        {"hidpi", QStringLiteral("compositor-scale")},
        {"fileAssociations", QStringLiteral("mimeapps-defaults")}};
    if (f.exists()) {
        // Migrate a pre-origin profile (machine-written, no
        // "origin" key -- its decoration:"glass" was the old
        // forced-glass default, not a user choice) to the policy
        // above. A profile that already carries origin is left
        // exactly as-is, user edits included.
        if (!f.open(QIODevice::ReadOnly)) return; // retry next publish
        QJsonObject existing =
            QJsonDocument::fromJson(f.readAll()).object();
        f.close();
        if (!existing.contains(QStringLiteral("origin"))) {
            for (auto it = policy.begin(); it != policy.end(); ++it)
                existing[it.key()] = it.value();
            if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
                return; // retry next publish
            f.write(QJsonDocument(existing).toJson(QJsonDocument::Indented));
        } else if (!existing.contains(QStringLiteral("runtime"))) {
            // Origin-carrying profile from before the runtime
            // alias: add only that key (derived from the profile's
            // own origin), user edits stay untouched.
            existing[QStringLiteral("runtime")] = runtimeForOrigin(
                existing.value(QStringLiteral("origin")).toString());
            if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
                return; // retry next publish
            f.write(QJsonDocument(existing).toJson(QJsonDocument::Indented));
        }
        m_profileKnown.insert(appId);
        return;
    }
    if (!f.open(QIODevice::WriteOnly)) return; // retry next publish
    QJsonObject profile{{"appId", appId}, {"name", name},
                        {"menuSource", source},
                        {"created", QDateTime::currentDateTimeUtc()
                                        .toString(Qt::ISODate)}};
    for (auto it = policy.begin(); it != policy.end(); ++it)
        profile[it.key()] = it.value();
    f.write(QJsonDocument(profile).toJson(QJsonDocument::Indented));
    m_profileKnown.insert(appId);
}

void FocusedApp::SetFocusedApp(const QString& appId, const QString& appName,
                               const QString& title, const QString& menusJson,
                               bool canBack, bool canUndo) {
    SetFocusedApp(appId, appName, title, menusJson, canBack, canUndo,
                  canUndo);
}

void FocusedApp::SetFocusedApp(const QString& appId, const QString& appName,
                               const QString& title, const QString& menusJson,
                               bool canBack, bool canUndo, bool canRedo) {
    // A shell/desktop surface publishing itself (or an empty /
    // "Desktop" name) is not an app: the desktop fallback owns
    // the bar instead (Files, Finder grammar). An empty name
    // from a real app derives from its id, never blank/Desktop.
    if (appId == QLatin1String("org.glassos.desktop")
        || appId == QLatin1String("org.glassos.shell")
        || appId == QLatin1String("glass-shell")
        || appId == QLatin1String("org.kde.plasmashell")
        || appId == QLatin1String("plasmashell")) {
        ClearFocusedWindow();
        return;
    }
    const QString shownName =
        (appName.trimmed().isEmpty()
         || appName.trimmed() == QLatin1String("Desktop"))
            ? displayNameFor(appId, title,
                             classifyOrigin(appId, appName, title))
            : appName;
    // Identical republish (activation + title/undo coalescing in
    // glass-ui can still double-send): no parse, no profile stat,
    // no changed() storm through every menu-bar binding.
    if (m_haveMenusJson && m_appId == appId && m_appName == shownName
        && m_title == title && m_lastMenusJson == menusJson
        && m_canBack == canBack && m_canUndo == canUndo
        && m_canRedo == canRedo
        && m_source == QLatin1String("glass"))
        return;
    const bool sameMenus = m_haveMenusJson && m_appId == appId
        && m_lastMenusJson == menusJson;
    // Glass self-reports carry no window state: keep the
    // reporter's fullscreen/minimized for the same app, reset it
    // for a different one (unknown until the reporter speaks).
    if (m_appId != appId)
        m_windowFullScreen = m_windowMinimized = false;
    // Self-reported: glass-ui senders are org.glassos.*, but
    // classify anyway so a foreign sender gets its real origin.
    setIdentity(appId, classifyOrigin(appId, shownName, title));
    m_appName = shownName; m_title = title;
    m_canBack = canBack; m_canUndo = canUndo; m_canRedo = canRedo;
    m_source = QStringLiteral("glass");
    if (!sameMenus) {
        // Title/canUndo-only flips keep the parsed menus: parsing
        // the same JSON on the typing path bought nothing.
        const QJsonDocument doc = QJsonDocument::fromJson(menusJson.toUtf8());
        m_menus = doc.isArray() ? doc.array().toVariantList()
                                : genericMenus(appId, shownName, m_origin);
        m_lastMenusJson = menusJson;
        m_haveMenusJson = true;
        writeFirstRunProfile(appId, shownName, m_source, m_origin);
    }
    emit changed();
}

void FocusedApp::ClearFocusedApp(const QString& appId) {
    if (m_appId != appId) return;
    if (m_origin == QLatin1String("desktop")
        && m_appId == QLatin1String("org.glassos.files")
        && m_source == QLatin1String("profile")
        && !m_canBack && !m_canUndo && !m_canRedo
        && !m_windowFullScreen && !m_windowMinimized)
        return; // already the desktop fallback; no binding storm
    // No focused window: Files owns the menu bar, exactly like
    // Finder on macOS -- never a "Desktop" app name, and the Go
    // menu stays. Origin stays "desktop" (no window verbs).
    setIdentity(QStringLiteral("org.glassos.files"),
                QStringLiteral("desktop"));
    m_haveMenusJson = false; m_lastMenusJson.clear();
    m_appName = QStringLiteral("Files"); m_title.clear();
    m_source = QStringLiteral("profile");
    m_windowFullScreen = m_windowMinimized = false;
    m_menus = genericMenus(m_appId, m_appName, m_origin);
    m_canBack = m_canUndo = m_canRedo = false;
    emit changed();
}

void FocusedApp::ClearFocusedWindow() {
    // Reuse the desktop reset; ClearFocusedApp only acts when
    // the id matches, so pass the current one.
    ClearFocusedApp(m_appId);
}

void FocusedApp::SetFocusedWindow(const QString& caption,
                                  const QString& resourceClass,
                                  const QString& resourceName, int pid) {
    // Original reporter signature (backward compat): no window
    // state was reported, so neither fullscreen nor minimized.
    SetFocusedWindow(caption, resourceClass, resourceName, pid,
                     false, false);
}

void FocusedApp::SetFocusedWindow(const QString& caption,
                                  const QString& resourceClass,
                                  const QString& resourceName, int /*pid*/,
                                  bool fullScreen, bool minimized) {
    QString cls = resourceClass.isEmpty() ? resourceName : resourceClass;
    if (cls.isEmpty()) cls = QStringLiteral("unknown");
    const QString origin = classifyOrigin(resourceClass, resourceName,
                                          caption);
    // The shell/desktop surface itself (or a window with no
    // identity at all) focused: that is the desktop, so Files
    // owns the bar -- "Shell"/"Unknown"/"Desktop" never leak in
    // as an app name.
    if (origin == QLatin1String("desktop")
        || (cls == QLatin1String("unknown")
            && caption.trimmed().isEmpty())) {
        ClearFocusedWindow();
        return;
    }
    // Glass app already self-reported richer menus: keep them, just
    // refresh the title and window state. Otherwise build the
    // first-run profile menus.
    if (isGlass() && cls.contains(m_appId.section(QLatin1Char('.'), -1),
                                   Qt::CaseInsensitive)) {
        if (m_title != caption || m_windowFullScreen != fullScreen
            || m_windowMinimized != minimized) {
            m_title = caption;
            m_windowFullScreen = fullScreen;
            m_windowMinimized = minimized;
            emit changed();
        }
        return;
    }
    // Same foreign window, new caption (browser tab titles flip
    // constantly) and/or new fullscreen/minimized state:
    // name/source cannot change, so skip the profile stat;
    // profile menus rebuild only when the state they display
    // changed -- or when the new caption reclassifies the window
    // (weak identity), in which case origin/profile/window
    // dispatch must follow.
    if (cls == m_appId && m_source != QLatin1String("glass")) {
        const bool reclassified = origin != m_origin;
        const bool stateChanged = m_windowFullScreen != fullScreen
            || m_windowMinimized != minimized;
        if (reclassified) {
            setIdentity(cls, origin);
            m_appName = displayNameFor(cls, caption, origin);
            writeFirstRunProfile(cls, m_appName, m_source, origin);
        }
        if ((reclassified || stateChanged)
            && m_source == QLatin1String("profile"))
            m_menus = genericMenus(cls, m_appName, m_origin,
                                   fullScreen, minimized);
        if (m_title != caption || stateChanged
            || m_canBack || m_canUndo || m_canRedo
            || reclassified) {
            m_title = caption;
            m_windowFullScreen = fullScreen;
            m_windowMinimized = minimized;
            m_canBack = m_canUndo = m_canRedo = false;
            emit changed();
        }
        return;
    }
    setIdentity(cls, origin);
    m_haveMenusJson = false; m_lastMenusJson.clear();
    m_appName = displayNameFor(cls, caption, origin);
    m_title = caption;
    m_windowFullScreen = fullScreen;
    m_windowMinimized = minimized;
    m_canBack = m_canUndo = m_canRedo = false;
    if (!m_dbusMenus.isEmpty()
        && m_dbusService.contains(cls.section(QLatin1Char('.'), -1),
                                  Qt::CaseInsensitive)) {
        m_source = QStringLiteral("dbusmenu"); m_menus = m_dbusMenus;
    } else {
        m_source = QStringLiteral("profile");
        m_menus = genericMenus(cls, m_appName, origin,
                               fullScreen, minimized);
    }
    writeFirstRunProfile(cls, m_appName, m_source, origin);
    emit changed();
}

bool FocusedApp::runKwinWindowAction(const QString& verb) {
    // One-shot KWin script on the compositor's active window:
    // loadScript(path, name) -> id, run() on /Scripting/Script<id>,
    // unloadScript(name). This is the real route for foreign
    // Window-menu verbs -- a Wayland client cannot move, minimise
    // or close another app's window itself.
    QString file = verb;
    if (file == QLatin1String("minimize")) file = QStringLiteral("minimise");
    if (file == QLatin1String("maximize")) file = QStringLiteral("zoom");
    file += QStringLiteral(".js");
    const QString rel = QStringLiteral("glassos/kwin/glass-window-action/")
                        + file;
    QString path;
    const QString envDir =
        QString::fromLocal8Bit(qgetenv("GLASS_KWIN_ACTION_DIR"));
    const QStringList candidates = {
        envDir.isEmpty() ? QString() : envDir + QLatin1Char('/') + file,
        QStandardPaths::locate(QStandardPaths::GenericDataLocation, rel),
        QCoreApplication::applicationDirPath()
            + QStringLiteral("/../share/") + rel,
        // Dev tree: build dir / repo root next to shell/data.
        QCoreApplication::applicationDirPath()
            + QStringLiteral("/../../shell/data/kwin/glass-window-action/")
            + file,
        QDir::currentPath()
            + QStringLiteral("/shell/data/kwin/glass-window-action/")
            + file};
    for (const QString& c : candidates) {
        if (!c.isEmpty() && QFile::exists(c)) {
            path = QFileInfo(c).absoluteFilePath();
            break;
        }
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (path.isEmpty() || !bus.isConnected()) return false;
    // Unique plugin name per shot: reloading a still-loaded name
    // fails in KWin, and rapid menu clicks must not collide.
    const QString scriptName =
        QStringLiteral("glass-window-action-") + verb
        + QLatin1Char('-')
        + QString::number(QCoreApplication::applicationPid())
        + QLatin1Char('-') + QString::number(++m_kwinActionCounter);
    QDBusMessage load = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting"),
        QStringLiteral("org.kde.kwin.Scripting"),
        QStringLiteral("loadScript"));
    load << path << scriptName;
    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(load), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, watcher, scriptName] {
        watcher->deleteLater();
        if (watcher->isError()) return;
        const QVariantList args = watcher->reply().arguments();
        const int scriptId = args.isEmpty() ? -1 : args.at(0).toInt();
        if (scriptId < 0) return;
        QDBusConnection bus = QDBusConnection::sessionBus();
        QDBusMessage run = QDBusMessage::createMethodCall(
            QStringLiteral("org.kde.KWin"),
            QStringLiteral("/Scripting/Script")
                + QString::number(scriptId),
            QStringLiteral("org.kde.kwin.Script"),
            QStringLiteral("run"));
        auto* runWatcher =
            new QDBusPendingCallWatcher(bus.asyncCall(run), this);
        connect(runWatcher, &QDBusPendingCallWatcher::finished, this,
                [runWatcher, scriptName] {
            runWatcher->deleteLater();
            QDBusMessage unload = QDBusMessage::createMethodCall(
                QStringLiteral("org.kde.KWin"),
                QStringLiteral("/Scripting"),
                QStringLiteral("org.kde.kwin.Scripting"),
                QStringLiteral("unloadScript"));
            unload << scriptName;
            QDBusConnection::sessionBus().asyncCall(unload);
        });
    });
    return true;
}

bool FocusedApp::invokeAction(const QString& actionId, int dbusMenuId) {
    if (dbusMenuId >= 0 && !m_dbusService.isEmpty()) {
        // Bare message, not QDBusInterface: constructing the
        // interface introspects the service on every menu click.
        QDBusMessage call = QDBusMessage::createMethodCall(
            m_dbusService, m_dbusPath,
            QStringLiteral("com.canonical.dbusmenu"),
            QStringLiteral("Event"));
        call << dbusMenuId << QStringLiteral("clicked")
             << QVariant::fromValue(0)
             << uint(QDateTime::currentSecsSinceEpoch());
        QDBusConnection::sessionBus().asyncCall(call);
        return true;
    }
    if (!actionId.startsWith(QStringLiteral("app:"))) return false;
    const QString verb = actionId.mid(4);
    if (verb.startsWith(QStringLiteral("key:")) && isForeign()) {
        // App-specific menu item: send the app's own shortcut via
        // wtype (virtual keyboard). Strict allowlist -- the spec
        // comes from our profile menus, never from the app.
        const QStringList parts = verb.mid(4).split(QLatin1Char('+'));
        if (parts.isEmpty() || parts.size() > 4) return false;
        static const QSet<QString> mods = {QStringLiteral("ctrl"),
            QStringLiteral("alt"), QStringLiteral("shift"),
            QStringLiteral("meta")};
        static const QSet<QString> named = {QStringLiteral("Tab"),
            QStringLiteral("Escape"), QStringLiteral("Return"),
            QStringLiteral("Delete"), QStringLiteral("Left"),
            QStringLiteral("Right"), QStringLiteral("Up"),
            QStringLiteral("Down"), QStringLiteral("Home"),
            QStringLiteral("End"), QStringLiteral("space"),
            QStringLiteral("plus"), QStringLiteral("minus"),
            QStringLiteral("equal"), QStringLiteral("slash"),
            QStringLiteral("grave"), QStringLiteral("bracketleft"),
            QStringLiteral("bracketright")};
        const QString key = parts.last();
        const bool keyOk = named.contains(key)
            || (key.size() == 1 && key.at(0).isLetterOrNumber())
            || (key.size() >= 2 && key.at(0) == QLatin1Char('F')
                && key.mid(1).toInt() >= 1 && key.mid(1).toInt() <= 12);
        if (!keyOk) return false;
        QStringList args;
        for (int i = 0; i + 1 < parts.size(); ++i) {
            if (!mods.contains(parts.at(i))) return false;
            args << QStringLiteral("-M") << parts.at(i);
        }
        args << QStringLiteral("-k") << key;
        for (int i = parts.size() - 2; i >= 0; --i)
            args << QStringLiteral("-m") << parts.at(i);
        const QString wtype =
            QStandardPaths::findExecutable(QStringLiteral("wtype"));
        if (wtype.isEmpty()) return false;
        // Let the menu close and focus settle back on the app
        // before the keystroke lands.
        QTimer::singleShot(140, this, [wtype, args] {
            QProcess::startDetached(wtype, args);
        });
        return true;
    }
    const bool windowVerb =
        verb == QLatin1String("minimise") || verb == QLatin1String("minimize")
        || verb == QLatin1String("zoom") || verb == QLatin1String("maximize")
        || verb == QLatin1String("fullscreen")
        || verb == QLatin1String("close");
    if (windowVerb && isForeign())
        return runKwinWindowAction(verb);
    if (m_origin == QLatin1String("desktop")) {
        // Desktop fallback: Files owns the bar but no Files window
        // is focused, so a menu click must still DO the thing --
        // launch Files at the right place, then deliver the verb
        // once it is listening (single delayed broadcast: toggle
        // verbs like Show Inspector must not fire twice). Window
        // verbs and Hide have no window: honestly refused (the
        // menus disable them with the reason).
        if (windowVerb || verb == QLatin1String("hide")
            || verb == QLatin1String("go-back")
            || verb == QLatin1String("go-forward"))
            return false;
        QString location;
        bool deliverVerb = true;
        if (verb.startsWith(QStringLiteral("go-"))) {
            const QString kind = verb.mid(3);
            if (kind == QLatin1String("trash"))
                location = QStringLiteral("trash://");
            else if (kind == QLatin1String("home"))
                location = QDir::homePath();
            else if (kind == QLatin1String("desktop"))
                location = QStandardPaths::writableLocation(
                    QStandardPaths::DesktopLocation);
            else if (kind == QLatin1String("documents"))
                location = QStandardPaths::writableLocation(
                    QStandardPaths::DocumentsLocation);
            else if (kind == QLatin1String("downloads"))
                location = QStandardPaths::writableLocation(
                    QStandardPaths::DownloadLocation);
            else if (kind == QLatin1String("applications"))
                location = QStringLiteral("/usr/share/applications");
            else if (kind == QLatin1String("computer"))
                location = QStringLiteral("/");
            // go-to-folder keeps deliverVerb: Files opens its
            // Go to Folder sheet in the new window.
            if (!location.isEmpty()) deliverVerb = false;
        } else if (verb == QLatin1String("new-folder")) {
            // Finder on the desktop: New Folder belongs on the
            // Desktop, so open Files there and raise its sheet.
            location = QStandardPaths::writableLocation(
                QStandardPaths::DesktopLocation);
        }
        const QString exe = QStandardPaths::findExecutable(
            QStringLiteral("glass-files"));
        if (exe.isEmpty()) return false;
        QStringList args;
        if (!location.isEmpty()) args << location;
        if (!QProcess::startDetached(exe, args)) return false;
        if (deliverVerb) {
            QTimer::singleShot(900, this, [this, verb] {
                QDBusMessage signal = QDBusMessage::createSignal(
                    QStringLiteral("/org/glassos/ShellMenu"),
                    QStringLiteral("org.glassos.ShellMenu"),
                    QStringLiteral("ActionInvoked"));
                signal << QStringLiteral("org.glassos.files") << verb;
                QDBusConnection::sessionBus().send(signal);
                emit ActionInvoked(QStringLiteral("org.glassos.files"),
                                   verb);
            });
        }
        return true;
    }
    QDBusMessage signal = QDBusMessage::createSignal(
        QStringLiteral("/org/glassos/ShellMenu"),
        QStringLiteral("org.glassos.ShellMenu"),
        QStringLiteral("ActionInvoked"));
    signal << m_appId << verb;
    QDBusConnection::sessionBus().send(signal);
    emit ActionInvoked(m_appId, verb);
    return true;
}

void FocusedApp::registerAppMenu(uint windowId, const QString& service,
                                 const QString& path) {
    m_registeredMenus.insert(windowId,
                             service + QLatin1Char('\n') + path);
    if (service == m_dbusService && path == m_dbusPath
        && !m_dbusMenus.isEmpty())
        return; // same menu re-registered; layout already fetched
    m_dbusService = service; m_dbusPath = path;
    fetchDbusMenu(service, path);
}

void FocusedApp::unregisterAppMenu(uint windowId) {
    const QString gone = m_registeredMenus.take(windowId);
    if (gone.isEmpty()) return;
    // The app that owned the live dbusmenu went away: its menu
    // must not stay in the menu bar (or be dispatched to).
    if (gone == m_dbusService + QLatin1Char('\n') + m_dbusPath) {
        m_dbusService.clear(); m_dbusPath.clear();
        m_dbusMenus.clear();
        if (m_source == QLatin1String("dbusmenu")) {
            m_source = QStringLiteral("profile");
            m_menus = genericMenus(m_appId, m_appName, m_origin);
            emit changed();
        }
    }
}

QString FocusedApp::menuPathForWindow(uint windowId) const {
    return m_registeredMenus.value(windowId)
        .section(QLatin1Char('\n'), 1);
}

// com.canonical.dbusmenu GetLayout -> [{title, items:[{label,action,
// enabled,detail,dbusId}]}]. Layout node: (ia{sv}av).
static QVariantMap parseDbusNode(QDBusArgument arg, int depth) {
    int id = 0; QVariantMap props; QVariantList children;
    arg.beginStructure();
    arg >> id >> props;
    arg.beginArray();
    while (!arg.atEnd()) {
        QDBusVariant v; arg >> v;
        QDBusArgument child = v.variant().value<QDBusArgument>();
        if (depth < 4) children << parseDbusNode(child, depth + 1);
    }
    arg.endArray();
    arg.endStructure();
    return {{"id", id}, {"props", props}, {"children", children}};
}

void FocusedApp::fetchDbusMenu(const QString& service, const QString& path) {
    // Bare message (see invokeAction): no introspection round-trip.
    QDBusMessage msg = QDBusMessage::createMethodCall(
        service, path, QStringLiteral("com.canonical.dbusmenu"),
        QStringLiteral("GetLayout"));
    msg << 0 << -1 << QStringList{};
    auto* watcher = new QDBusPendingCallWatcher(
        QDBusConnection::sessionBus().asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, watcher, service, path] {
        watcher->deleteLater();
        // A slower fetch for an app that has since unregistered
        // (or been replaced by another registration) must not
        // overwrite the current menu.
        if (service != m_dbusService || path != m_dbusPath) return;
        if (watcher->isError()) return;
        const QVariantList rargs = watcher->reply().arguments();
        if (rargs.size() < 2) return;
        const QVariantMap root =
            parseDbusNode(rargs.at(1).value<QDBusArgument>(), 0);
        // Recursive conversion: submenus, shortcuts, checkmarks,
        // icons and hidden rows survive (dbusmenu depth 4). A
        // browser/editor exporting dbusmenu keeps Bookmarks/
        // History/Selection etc. exactly as it published them.
        std::function<QVariantList(const QVariantList&)> convert =
            [&convert](const QVariantList& nodes) {
            QVariantList items;
            for (const QVariant& nv : nodes) {
                const QVariantMap n = nv.toMap();
                const QVariantMap p = n["props"].toMap();
                if (!p.value(QStringLiteral("visible"), true).toBool())
                    continue;
                if (p.value(QStringLiteral("type")).toString()
                    == QStringLiteral("separator")) { items << sep(); continue; }
                const QString label = cleanLabel(
                    p.value(QStringLiteral("label")).toString());
                if (label.isEmpty()) continue;
                QVariantMap it = item(label, QStringLiteral("app:dbusmenu"),
                    p.value(QStringLiteral("enabled"), true).toBool(),
                    QString(), n["id"].toInt());
                if (p.value(QStringLiteral("toggle-state"), -1).toInt() == 1)
                    it["checked"] = true;
                // shortcut: aas, e.g. [["Control","t"]] -> Ctrl+T
                const QVariantList sc =
                    p.value(QStringLiteral("shortcut")).toList();
                if (!sc.isEmpty()) {
                    QStringList combos;
                    for (const QVariant& combo : sc) {
                        QStringList keys;
                        for (const QVariant& k : combo.toList()) {
                            QString key = k.toString();
                            if (key == QLatin1String("Control"))
                                key = QStringLiteral("Ctrl");
                            else if (key.size() == 1)
                                key = key.toUpper();
                            keys << key;
                        }
                        if (!keys.isEmpty()) combos << keys.join(QLatin1Char('+'));
                    }
                    if (!combos.isEmpty())
                        it[QStringLiteral("shortcut")] = combos.first();
                }
                const QString icon =
                    p.value(QStringLiteral("icon-name")).toString();
                if (!icon.isEmpty()) it[QStringLiteral("glyph")] = icon;
                const QVariantList kids = n["children"].toList();
                if (!kids.isEmpty()) {
                    const QVariantList sub = convert(kids);
                    if (!sub.isEmpty()) it[QStringLiteral("submenu")] = sub;
                }
                items << it;
            }
            return items;
        };
        QVariantList menus;
        for (const QVariant& mv : root["children"].toList()) {
            const QVariantMap m = mv.toMap();
            const QString title = cleanLabel(
                m["props"].toMap().value(QStringLiteral("label")).toString());
            const QVariantList items = convert(m["children"].toList());
            if (!title.isEmpty() && !items.isEmpty())
                menus << menu(title, items);
        }
        if (menus.isEmpty()) return;
        m_dbusMenus = menus;
        // Swap in live ONLY if this app is the focused one: any
        // background app registering its menu used to hijack the
        // menu bar of whatever foreign app was actually focused.
        // Same identity heuristic SetFocusedWindow already uses.
        if (m_source != QStringLiteral("glass")
            && m_dbusService.contains(
                   m_appId.section(QLatin1Char('.'), -1),
                   Qt::CaseInsensitive)) {
            m_source = QStringLiteral("dbusmenu"); m_menus = menus;
            emit changed();
        }
    });
}

void FocusedApp::applyQaFixture(const QString& which) {
    // Screenshot QA only (GLASS_QA_FOCUSED=desktop|files|settings|terminal|
    // linux|wine|waydroid|darling, foreign = linux alias): same
    // code paths as live focus, labelled fixture data. The four
    // foreign fixtures use representative host-window classes for
    // each compat lane, so name/origin/runtime/profile derivation
    // is the real one, not a stub.
    if (which == QStringLiteral("desktop"))
        // Desktop focus: the real fallback path (Files owns the
        // bar, Finder grammar incl. Go) -- regression fixture for
        // the Dec 20 "Desktop in the top bar" defect.
        ClearFocusedWindow();
    else if (which == QStringLiteral("files"))
        SetFocusedApp(QStringLiteral("org.glassos.files"), QStringLiteral("Files"),
                      QStringLiteral("Documents"), QString(), true, true);
    else if (which == QStringLiteral("settings"))
        SetFocusedApp(QStringLiteral("org.glassos.settings"),
                      QStringLiteral("Settings"), QStringLiteral("Wi-Fi"),
                      QString(), true, false);
    else if (which == QStringLiteral("terminal"))
        SetFocusedApp(QStringLiteral("org.glassos.terminal"),
                      QStringLiteral("Terminal"), QStringLiteral("bash — 120×30"),
                      QString(), false, false);
    else if (which == QStringLiteral("foreign")
             || which == QStringLiteral("linux"))
        SetFocusedWindow(QStringLiteral("GitHub — Mozilla Firefox"),
                         QStringLiteral("org.mozilla.firefox"),
                         QStringLiteral("firefox"), 0, false, false);
    else if (which == QStringLiteral("wine"))
        SetFocusedWindow(QStringLiteral("Untitled — Notepad"),
                         QStringLiteral("notepad.exe"),
                         QStringLiteral("notepad.exe"), 0, false, false);
    else if (which == QStringLiteral("waydroid"))
        SetFocusedWindow(QStringLiteral("WhatsApp"),
                         QStringLiteral("waydroid.com.whatsapp"),
                         QStringLiteral("waydroid.com.whatsapp"),
                         0, false, false);
    else if (which == QStringLiteral("browser"))
        SetFocusedWindow(QStringLiteral("GitHub — Mozilla Firefox"),
                         QStringLiteral("org.mozilla.firefox"),
                         QStringLiteral("firefox"), 0, false, false);
    else if (which == QStringLiteral("editor"))
        SetFocusedWindow(QStringLiteral("main.cpp — Visual Studio Code"),
                         QStringLiteral("code"), QStringLiteral("code"),
                         0, false, false);
    else if (which == QStringLiteral("media"))
        SetFocusedWindow(QStringLiteral("movie.mkv — VLC"),
                         QStringLiteral("org.videolan.VLC"),
                         QStringLiteral("vlc"), 0, false, false);
    else if (which == QStringLiteral("office"))
        SetFocusedWindow(QStringLiteral("report.odt — LibreOffice Writer"),
                         QStringLiteral("libreoffice-writer"),
                         QStringLiteral("soffice"), 0, false, false);
    else if (which == QStringLiteral("chat"))
        SetFocusedWindow(QStringLiteral("Discord"),
                         QStringLiteral("discord"), QStringLiteral("discord"),
                         0, false, false);
    else if (which == QStringLiteral("game"))
        SetFocusedWindow(QStringLiteral("Example Game"),
                         QStringLiteral("steam_app_123456"),
                         QStringLiteral("steam_app_123456"), 0, false, false);
    else if (which == QStringLiteral("darling"))
        SetFocusedWindow(QStringLiteral("Untitled — TextEdit"),
                         QStringLiteral("com.apple.TextEdit"),
                         QStringLiteral("TextEdit"), 0, false, false);
}

void AppMenuRegistrar::RegisterWindow(uint windowId,
                                      const QDBusObjectPath& menuObjectPath) {
    const QDBusMessage msg = QDBusContext::message();
    m_owner->registerAppMenu(windowId, msg.service(), menuObjectPath.path());
}
void AppMenuRegistrar::UnregisterWindow(uint windowId) {
    m_owner->unregisterAppMenu(windowId);
}
QDBusObjectPath AppMenuRegistrar::GetMenuForWindow(uint windowId) {
    const QString path = m_owner->menuPathForWindow(windowId);
    return QDBusObjectPath(path.isEmpty() ? QStringLiteral("/")
                                          : path);
}
