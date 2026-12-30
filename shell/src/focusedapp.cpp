#include "focusedapp.h"
#include "trustedtool.h"
#include "glassqa.h"
#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimer>
#include <functional>
#include <QStandardPaths>
#include <unistd.h>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>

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
// Tiling grammar (prototype tileSubmenu, Dec 23): zones in
// prototype order, Ctrl+Alt+arrow shortcuts on left/right/fill,
// checkmark on the current zone, Pair, Restore previous size
// disabled until tiled. Actions app:tile-<zone> are shell/KWin
// verbs for EVERY origin (invokeAction), never forwarded to
// the app -- a client cannot place its own window on Wayland.
static const char* const kTileZones[] = {
    "left", "right", "third-l", "third-c", "third-r",
    "tl", "tr", "bl", "br", "fill", "center"};
static const char* const kTileLabels[] = {
    "Left half", "Right half", "Left third", "Centre third",
    "Right third", "Top-left quarter", "Top-right quarter",
    "Bottom-left quarter", "Bottom-right quarter", "Fill",
    "Centre"};
static bool isTileVerb(const QString& verb) {
    if (!verb.startsWith(QStringLiteral("tile-"))) return false;
    const QString zone = verb.mid(5);
    if (zone == QLatin1String("pair")
        || zone == QLatin1String("restore")) return true;
    for (const char* z : kTileZones)
        if (zone == QLatin1String(z)) return true;
    return false;
}
static QVariantList tileSubmenuItems(bool enabled,
                                     const QString& zone,
                                     bool hasPrev) {
    QVariantList items;
    for (int i = 0; i < 11; ++i) {
        QVariantMap m = item(QString::fromLatin1(kTileLabels[i]),
            QStringLiteral("app:tile-")
                + QString::fromLatin1(kTileZones[i]), enabled);
        if (zone == QLatin1String(kTileZones[i]))
            m[QStringLiteral("checked")] = true;
        const QString z = QString::fromLatin1(kTileZones[i]);
        if (z == QLatin1String("left"))
            m[QStringLiteral("shortcut")] = QStringLiteral("\u2303\u2325\u2190");
        else if (z == QLatin1String("right"))
            m[QStringLiteral("shortcut")] = QStringLiteral("\u2303\u2325\u2192");
        else if (z == QLatin1String("fill"))
            m[QStringLiteral("shortcut")] = QStringLiteral("\u2303\u2325\u2191");
        items << m;
    }
    items << sep();
    items << item(QStringLiteral("Pair with previous app"),
                  QStringLiteral("app:tile-pair"), enabled);
    items << item(QStringLiteral("Restore previous size"),
                  QStringLiteral("app:tile-restore"),
                  enabled && hasPrev);
    return items;
}
// Rewrite checkmark/Restore state in any Window > Tile submenu
// already built (glass-published, dbusmenu-appended, generic):
// the KWin tile manager is the only truth for zone/hasPrev.
static QVariantList patchTileState(QVariantList menus,
                                   const QString& zone,
                                   bool hasPrev) {
    for (QVariant& mv : menus) {
        QVariantMap m = mv.toMap();
        if (m.value(QStringLiteral("title")).toString()
                != QLatin1String("Window")) continue;
        QVariantList items = m.value(QStringLiteral("items")).toList();
        for (QVariant& iv : items) {
            QVariantMap it = iv.toMap();
            const QString action =
                it.value(QStringLiteral("action")).toString();
            if (action == QLatin1String("app:tile-restore")
                || action == QLatin1String("app:tile-return"))
                it[QStringLiteral("enabled")] = hasPrev;
            QVariantList sub =
                it.value(QStringLiteral("submenu")).toList();
            if (!sub.isEmpty()) {
                for (QVariant& sv : sub) {
                    QVariantMap sm = sv.toMap();
                    const QString sa = sm.value(
                        QStringLiteral("action")).toString();
                    if (sa.startsWith(QStringLiteral("app:tile-"))) {
                        const QString z = sa.mid(9);
                        if (z == QLatin1String("restore"))
                            sm[QStringLiteral("enabled")] = hasPrev;
                        else if (z != QLatin1String("pair"))
                            sm[QStringLiteral("checked")] =
                                (z == zone);
                    }
                    sv = sm;
                }
                it[QStringLiteral("submenu")] = sub;
            }
            iv = it;
        }
        m[QStringLiteral("items")] = items;
        mv = m;
    }
    return menus;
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

// ---- Compat menu publish auth (security) ----
// A menu action a published menu may carry: app:<verb> only,
// verb a bare kebab token. Anything else (recent:<exec>,
// display-mode:..., restart, sh -c payloads, ...) is stripped
// at publish time, so a click can never become shell execution
// or a shell verb the app was never granted. Shell-built menus
// (Vision/app/desktop) are constructed in-process and do not
// pass through here.
static bool validAppVerb(const QString& verb) {
    if (verb.isEmpty() || verb.size() > 64) return false;
    for (int i = 0; i < verb.size(); ++i) {
        const QChar c = verb.at(i);
        const bool ok = (c >= QLatin1Char('a') && c <= QLatin1Char('z'))
            || (c >= QLatin1Char('0') && c <= QLatin1Char('9'))
            || (i > 0 && c == QLatin1Char('-'));
        if (!ok) return false;
    }
    return true;
}
static bool validPublishedAction(const QString& action) {
    return action.startsWith(QStringLiteral("app:"))
        && validAppVerb(action.mid(4));
}
// Sanitize one published item list recursively: keep only the
// fields the menu bar renders, drop dbusId unconditionally
// (only a verified dbusmenu owner's own GetLayout ids may
// dispatch), and disable any row whose action is not an
// allowlisted app:<verb>. Bounded in depth and count so a
// hostile publish cannot balloon the bar.
static QVariantList sanitizeItems(const QVariantList& items, int depth) {
    QVariantList out;
    for (const QVariant& v : items) {
        if (out.size() >= 128) break;
        const QVariantMap in = v.toMap();
        if (in.value(QStringLiteral("sep")).toBool()) {
            out << sep();
            continue;
        }
        const QString label =
            in.value(QStringLiteral("label")).toString().left(256);
        if (label.isEmpty()) continue;
        QVariantMap it;
        it[QStringLiteral("label")] = label;
        const QString action =
            in.value(QStringLiteral("action")).toString();
        const bool actionOk = validPublishedAction(action);
        if (actionOk) it[QStringLiteral("action")] = action;
        QVariantList sub;
        if (depth < 4)
            sub = sanitizeItems(
                in.value(QStringLiteral("submenu")).toList(), depth + 1);
        if (!sub.isEmpty()) it[QStringLiteral("submenu")] = sub;
        it[QStringLiteral("enabled")] =
            in.value(QStringLiteral("enabled"), true).toBool()
            && (actionOk || !sub.isEmpty());
        const QString detail =
            in.value(QStringLiteral("detail")).toString().left(256);
        if (!detail.isEmpty()) it[QStringLiteral("detail")] = detail;
        if (in.value(QStringLiteral("checked")).toBool())
            it[QStringLiteral("checked")] = true;
        const QString shortcut =
            in.value(QStringLiteral("shortcut")).toString().left(32);
        if (!shortcut.isEmpty()) it[QStringLiteral("shortcut")] = shortcut;
        const QString glyph =
            in.value(QStringLiteral("glyph")).toString().left(64);
        // Glyph is an icon name, never a path/URL.
        if (!glyph.isEmpty() && !glyph.contains(QLatin1Char('/'))
            && !glyph.contains(QLatin1Char(':')))
            it[QStringLiteral("glyph")] = glyph;
        out << it;
    }
    return out;
}
static QVariantList sanitizePublishedMenus(const QVariantList& menus) {
    QVariantList out;
    for (const QVariant& v : menus) {
        if (out.size() >= 16) break;
        const QVariantMap in = v.toMap();
        const QString title =
            in.value(QStringLiteral("title")).toString().left(128);
        if (title.isEmpty()) continue;
        const QVariantList items = sanitizeItems(
            in.value(QStringLiteral("items")).toList(), 0);
        if (!items.isEmpty()) out << menu(title, items);
    }
    return out;
}
// Real executable of a pid, from /proc (kernel truth, not argv).
static QString exePathForPid(int pid) {
    if (pid <= 0) return QString();
    return QFileInfo(QStringLiteral("/proc/%1/exe").arg(pid))
        .symLinkTarget();
}
static bool trustedInstallPath(const QString& exePath) {
    return exePath.startsWith(QStringLiteral("/usr/"))
        || exePath.startsWith(QStringLiteral("/opt/"));
}
// The installed binary a Glass appId must be running as:
// org.glassos.files -> glass-files, org.glassos.Settings ->
// glass-settings; title-derived ids carry their exceptions.
static QString expectedGlassExe(const QString& appId) {
    QString slug = appId.section(QLatin1Char('.'), -1).toLower();
    if (slug == QLatin1String("activity-monitor")
        || slug == QLatin1String("activitymonitor"))
        slug = QStringLiteral("monitor");
    else if (slug == QLatin1String("fontbook")
             || slug == QLatin1String("font-book"))
        slug = QStringLiteral("fonts");
    else if (slug == QLatin1String("system-information"))
        slug = QStringLiteral("about");
    return QStringLiteral("glass-") + slug;
}
static bool validGlassAppId(const QString& appId) {
    if (!appId.startsWith(QStringLiteral("org.glassos."))
        || appId.size() > 96)
        return false;
    const QString slug = appId.mid(12);
    if (slug.isEmpty()) return false;
    for (const QChar c : slug)
        if (!c.isLetterOrNumber() && c != QLatin1Char('-'))
            return false;
    return true;
}
// Click-time publisher revalidation, mirroring the checks
// MenuAction applies to the shell on the receiving side:
// same uid (kernel truth from /proc, so pid reuse cannot
// inherit trust) and the exe must be the INSTALLED
// glass-<app> binary for the claimed appId -- basename alone
// would let a ~/glass-files copy receive menu verbs.
static bool isVerifiedGlassPublisher(int pid,
                                     const QString& exePath,
                                     const QString& appId) {
    return pid > 0
        && QFileInfo(QStringLiteral("/proc/%1").arg(pid)).ownerId()
               == uint(::getuid())
        && trustedInstallPath(exePath)
        && QFileInfo(exePath).fileName() == expectedGlassExe(appId);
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

// ---- Compat menus: only what exists (Pratik, Dec 20) ----
// "Ye unnecessary option build mat kro jo hai wahi kro": the top
// bar shows ONLY menus an app actually exports (native appMenus
// or real dbusmenu). No invented category grammar (no fabricated
// browser History/Bookmarks/Tabs/Develop, editor/media/office
// profiles) and no shortcut dispatch for items the app never
// published. A foreign app exporting nothing gets the honest
// minimum: its name in the bar + the real Window menu below.

FocusedApp::FocusedApp(QObject* parent) : QObject(parent) {
    m_menus = genericMenus(m_appId, m_appName, m_origin);
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        // Slots only, no exported signals: there is no
        // ActionInvoked broadcast for a squatter of this
        // well-known name (or anyone) to spoof -- verbs go
        // out as directed MenuAction calls (invokeAction).
        bus.registerObject(QStringLiteral("/org/glassos/ShellMenu"), this,
                           QDBusConnection::ExportAllSlots);
        bus.registerService(QStringLiteral("org.glassos.ShellMenu"));
        auto* registrar = new AppMenuRegistrar(this);
        bus.registerObject(QStringLiteral("/com/canonical/AppMenu/Registrar"),
                           registrar, QDBusConnection::ExportAllSlots);
        // Only claim the registrar name if free (KDE may already own it;
        // then its menus still reach us via SetFocusedWindow profiles).
        bus.registerService(QStringLiteral("com.canonical.AppMenu.Registrar"));
    }
    const QString qa = QString::fromLocal8Bit(qgetenv("GLASS_QA_FOCUSED"));
    // batch481: offscreen QA only; leaked env must not spoof
    // the focused app/menus in a real session.
    if (!qa.isEmpty() && glassQaHooksArmed()) applyQaFixture(qa);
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
        + (minimized ? QStringLiteral("\x01" "min") : QString())
        + QLatin1Char('\x01') + m_tileZone
        + (m_tileHasPrev ? QStringLiteral("\x01" "prev") : QString());
    const auto cached = m_genericCache.constFind(cacheKey);
    if (cached != m_genericCache.constEnd()) return cached.value();
    const bool glass = origin == QLatin1String("glass");
    const bool desktop = origin == QLatin1String("desktop");
    // Foreign window verbs are real (one-shot KWin script on the
    // active window, see invokeAction); desktop has no window.
    const bool windowReal = !desktop;
    QVariantList shell, file, edit, view, go, window, help;
    // App ids are case-carrying (org.glassos.Terminal /
    // org.glassos.Settings from the apps + desktop files, lower
    // case from QA fixtures): profile lookup must not depend on
    // that casing or Terminal/Settings fall through to the
    // generic profile and their real menus never show in the
    // bar before/without a publish (Dec 30 audit).
    const QString appIdLower = appId.toLower();
    if (!glass && !desktop) {
        // Foreign app exporting no menus (dbusmenu apps never
        // reach here -- their real menus replace this list):
        // honest minimum only. File/Edit/View/Go/Help stay
        // empty; the Window menu built below is real (KWin
        // verbs on the focused window).
    } else if (appIdLower == QStringLiteral("org.glassos.files") && desktop) {
        // Desktop fallback (Pratik Dec 20: "Ye desktop kyu aara hai
        // top ke"): no window focused = Files is the active app,
        // Finder grammar File/Edit/View/Go/Window/Help. Enabled
        // items are real -- invokeAction launches Files at the
        // right location / with the verb; selection- and window-
        // gated items disable with the reason, mac-style.
        file = {item("New Folder…", "app:new-folder"),
                item("New Tab", "app:new-tab"), sep(),
                item("Open", "app:open", false),
                item("Get Info", "app:info", false),
                item("Duplicate", "app:duplicate", false), sep(),
                item("Move to Trash", "app:trash", false), sep(),
                item("Close Window", "app:close", false)};
        edit = {item("Cut", "app:cut", false),
                item("Copy", "app:copy", false),
                item("Paste", "app:paste", false), sep(),
                item("Select All", "app:select-all", false)};
        view = {item("as Icons", "app:view-icons"),
                item("as List", "app:view-list"),
                item("as Columns", "app:view-columns"),
                item("as Gallery", "app:view-gallery"), sep(),
                item("Show Hidden Files", "app:hidden"),
                item("Show Inspector", "app:inspector"),
                item("Show Second Pane", "app:dual-pane")};
        go = {item("Back", "app:go-back", false),
              item("Forward", "app:go-forward", false), sep(),
              item("Home", "app:go-home"),
              item("Desktop", "app:go-desktop"),
              item("Documents", "app:go-documents"),
              item("Downloads", "app:go-downloads"),
              item("Applications", "app:go-applications"),
              item("Computer", "app:go-computer"), sep(),
              item("Go to Folder…", "app:go-to-folder"),
              item("Trash", "app:go-trash")};
    } else if (appIdLower == QStringLiteral("org.glassos.files")) {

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
    } else if (appIdLower == QStringLiteral("org.glassos.settings")) {
        // Mirror Settings' published appMenus action for action
        // (apps/glass-settings), like Files above: this profile
        // is what the bar shows before Settings publishes.
        file = {item("Search Settings", "app:search"), sep(),
                item("Close Window", "app:close")};
        edit = {item("Copy", "app:copy"), item("Paste", "app:paste"),
                item("Select All", "app:select-all")};
        view = {item("Back", "app:back"),
                item("General", "app:general"),
                item("Users", "app:users")};
    } else if (appIdLower == QStringLiteral("org.glassos.terminal")) {
        // Mirror Terminal's published appMenus action for
        // action (apps/glass-terminal): Shell (New Tab / Split
        // / Reopen / Save Transcript / Close Pane), Edit (Find
        // in Terminal), View (Profile). The old profile invented
        // New Window / Close Tab verbs Terminal never handles
        // and dropped Save Transcript + Profile (Dec 30 audit).
        shell = {item("New Tab", "app:new-tab"),
                 item("Split Right", "app:split-right"),
                 item("Split Below", "app:split-below"),
                 item("Reopen Closed Tab", "app:reopen-tab"), sep(),
                 item("Save Transcript…", "app:export"),
                 item("Close Pane", "app:close-pane"),
                 item("Close Window", "app:close")};
        edit = {item("Copy", "app:copy"), item("Paste", "app:paste"),
                item("Select All", "app:select-all"), sep(),
                item("Find in Terminal…", "app:find"),
                item("Clear Scrollback", "app:clear")};
        view = {item("Previous Prompt", "app:prev-prompt"),
                item("Next Prompt", "app:next-prompt"), sep(),
                item("Profile…", "app:profile"),
                item("Bigger Text", "app:bigger"),
                item("Smaller Text", "app:smaller"),
                item("Actual Size", "app:actual-size")};
    } else {
        // Glass app without a dedicated profile, or desktop:
        // Edit routes to the app itself (glass-ui edit fallback
        // genuinely handles undo/cut/copy/paste/select-all);
        // on desktop there is no app, so items stay disabled.
        file = {item("Open Files", "files"), item("Open Terminal", "terminal"),
                sep(), item("Close Window", "app:close", windowReal,
                            QString())};
        edit = {item("Undo", "app:undo", glass,
                     QString()),
                item("Redo", "app:redo", glass,
                     QString()), sep(),
                item("Cut", "app:cut", glass,
                     QString()),
                item("Copy", "app:copy", glass,
                     QString()),
                item("Paste", "app:paste", glass,
                     QString()), sep(),
                item("Select All", "app:select-all", glass,
                     QString()), sep(),
                item("Search…", "search")};
        view = {item("Search", "search"), item("Control Centre", "controls"),
                item("Widgets", "widgets"), sep(),
                item("Light Appearance", "appearance")};
    }
    if (window.isEmpty()) {
        // Labels/state follow the reporter: a fullscreen window
        // offers Exit Full Screen, a minimized one cannot be
        // minimised again. The verbs themselves are real for
        // every non-desktop origin (KWin script / app signal).
        QVariantMap tileItem;
        tileItem[QStringLiteral("label")] = QStringLiteral("Tile");
        tileItem[QStringLiteral("enabled")] = windowReal;
        tileItem[QStringLiteral("submenu")] =
            tileSubmenuItems(windowReal, m_tileZone, m_tileHasPrev);
        QVariantMap fillItem = item("Fill", "app:tile-fill",
                                    windowReal, QString());
        fillItem[QStringLiteral("shortcut")] =
            QStringLiteral("\u2303\u2325\u2191");
        window = {item("Minimise", "app:minimise",
                       windowReal && !minimized,
                       minimized ? QStringLiteral("Minimised")
                                 : QString()),
                  item("Zoom", "app:zoom", windowReal,
                       QString()),
                  fillItem,
                  item("Centre", "app:tile-center", windowReal,
                       QString()),
                  item(fullScreen ? "Exit Full Screen" : "Full Screen",
                       "app:fullscreen", windowReal,
                       QString()),
                  tileItem,
                  sep(),
                  item("Return to Previous Position",
                       "app:tile-restore",
                       windowReal && m_tileHasPrev, QString()),
                  sep(),
                  item("Close Window", "app:close", windowReal,
                       QString())};
    }
    // No explanatory detail text in the shortcut column
    // (mac grammar; batch2 Go "Nowhere to go back to" class).
    if (name != QStringLiteral("Files"))
        help << item("About " + name, "app:about", glass || desktop);
    help << item("Search Actions…", "search");
    QVariantList menus;
    if (!shell.isEmpty()) menus << menu("Shell", shell);
    if (!file.isEmpty()) menus << menu("File", file);
    if (!edit.isEmpty()) menus << menu("Edit", edit);
    if (!view.isEmpty()) menus << menu("View", view);
    if (!go.isEmpty()) menus << menu("Go", go);
    menus << menu("Window", window);
    if (glass || desktop) menus << menu("Help", help);
    if (m_genericCache.size() >= 64) m_genericCache.clear();
    m_genericCache.insert(cacheKey, menus);
    return menus;
}


namespace {
// Security batch476: the first-run profile lives in a same-uid
// writable config dir, but writeFirstRunProfile() runs on the
// shell's focus-publish path. A planted FIFO hung the shell on
// QFile open, a symlink to /dev/zero streamed unbounded into
// readAll(), a symlink to a victim file was truncated and
// overwritten with profile JSON, a dangling link blocked the
// profile forever, and a symlinked app-profiles dir redirected
// every profile into its target. Judge the opened fd, read
// bounded, and write by rename over the entry itself -- never
// through a planted link.
constexpr qint64 kMaxProfileBytes = 1024 * 1024;

bool lstatPath(const QString& path, struct stat* st) {
    return ::lstat(path.toUtf8().constData(), st) == 0;
}

// True when a bounded regular-file read landed in *out. Sets
// *exists for any entry at all (link/FIFO/device included) and
// *oversize for a regular file past the cap, so the caller can
// tell "absent, create" from "present but untrusted/oversize".
bool readBoundedProfile(const QString& path, QByteArray* out,
                        bool* exists, bool* oversize, bool* regular) {
    *exists = false;
    *oversize = false;
    *regular = false;
    struct stat st {};
    if (!lstatPath(path, &st)) {
        *exists = errno != ENOENT; // other errors: present, retry
        *regular = *exists;
        return false;
    }
    *exists = true;
    if (!S_ISREG(st.st_mode)) return false;
    *regular = true;
    if (st.st_size > kMaxProfileBytes) { *oversize = true; return false; }
    const int fd = ::open(path.toUtf8().constData(),
                          O_RDONLY | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) return false;
    struct stat fst {};
    bool ok = ::fstat(fd, &fst) == 0 && S_ISREG(fst.st_mode)
              && fst.st_size <= kMaxProfileBytes;
    QByteArray bytes;
    while (ok) {
        char buf[16384];
        const ssize_t n = ::read(fd, buf, sizeof(buf));
        if (n < 0) { if (errno == EINTR) continue; ok = false; break; }
        if (n == 0) break;
        bytes.append(buf, int(n));
        if (bytes.size() > kMaxProfileBytes) { *oversize = true; ok = false; }
    }
    ::close(fd);
    if (ok) *out = bytes;
    return ok;
}

// Rename-over write: a planted non-regular entry is unlinked
// itself (never its target) first; QSaveFile's rename then
// replaces the entry, so even a link planted mid-write is
// replaced, not followed. Short writes never commit.
bool writeProfileAtomic(const QString& path, const QByteArray& bytes) {
    struct stat st {};
    if (lstatPath(path, &st) && !S_ISREG(st.st_mode)
        && ::unlink(path.toUtf8().constData()) != 0)
        return false;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    if (f.write(bytes) != bytes.size() || !f.flush()) {
        f.cancelWriting();
        return false;
    }
    return f.commit();
}
} // namespace

void FocusedApp::writeFirstRunProfile(const QString& appId,
                                      const QString& name,
                                      const QString& source,
                                      const QString& origin) {
    // Called on every focus publish: once an id is known to have
    // its profile, skip the mkpath + stat entirely.
    if (m_profileKnown.contains(appId)) return;
    // The id becomes a file name; a window class carrying a path
    // separator (or ..) must never write outside app-profiles.
    bool badId = appId.isEmpty() || appId.contains(QLatin1Char('/'))
        || appId.contains(QStringLiteral(".."));
    for (const QChar c : appId)
        if (c.unicode() < 0x20 || c.unicode() == 0x7f) badId = true;
    if (badId) {
        m_profileKnown.insert(appId);
        return;
    }
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
                        + QStringLiteral("/glassos/app-profiles");
    // A symlinked app-profiles dir would redirect every profile
    // write into its target: drop the link entry itself (never
    // the target) and recreate a real directory. Any other
    // non-directory entry fails closed for this publish.
    struct stat dirSt {};
    if (lstatPath(dir, &dirSt) && !S_ISDIR(dirSt.st_mode)) {
        if (!S_ISLNK(dirSt.st_mode)
            || ::unlink(dir.toUtf8().constData()) != 0)
            return; // retry next publish
    }
    QDir().mkpath(dir);
    if (!lstatPath(dir, &dirSt) || !S_ISDIR(dirSt.st_mode)) return;
    const QString path = dir + QLatin1Char('/') + appId
                         + QStringLiteral(".json");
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
        // Menus: only what the app actually exports (Pratik,
        // Dec 20 -- no invented options). Glass apps publish
        // appMenus, foreign apps may export dbusmenu; anything
        // else gets name + real Window menu only.
        {"menuGrammar", glass ? QStringLiteral("published")
                              : QStringLiteral("exported-only")},
        {"shortcutDispatch", glass ? QStringLiteral("app-signal")
                                   : QStringLiteral("none")},
        {"notifications", QStringLiteral("shell-notification-server")},
        {"tray", QStringLiteral("status-notifier-host")},
        {"clipboard", QStringLiteral("wayland-shared")},
        {"dragDrop", QStringLiteral("wayland-data-device")},
        {"hidpi", QStringLiteral("compositor-scale")},
        {"fileAssociations", QStringLiteral("mimeapps-defaults")}};
    QByteArray raw;
    bool exists = false, oversize = false, regular = false;
    const bool readOk = readBoundedProfile(path, &raw, &exists,
                                           &oversize, &regular);
    if (exists && regular && !readOk && !oversize)
        return; // unreadable regular profile: retry, never overwrite
    if (exists && oversize) {
        // A huge regular profile is left byte-exact (user data,
        // never streamed or truncated); do not retry every publish.
        m_profileKnown.insert(appId);
        return;
    }
    if (exists && readOk) {
        // Migrate a pre-origin profile (machine-written, no
        // "origin" key -- its decoration:"glass" was the old
        // forced-glass default, not a user choice) to the policy
        // above. A profile that already carries origin is left
        // exactly as-is, user edits included.
        QJsonObject existing = QJsonDocument::fromJson(raw).object();
        bool dirty = false;
        if (!existing.contains(QStringLiteral("origin"))) {
            for (auto it = policy.begin(); it != policy.end(); ++it)
                existing[it.key()] = it.value();
            dirty = true;
        } else if (existing.contains(QStringLiteral("category"))
                   || existing.value(QStringLiteral("menuGrammar"))
                          == QLatin1String("category-profile")) {
            // Profile written by the invented category-menu
            // build: strip that grammar, keep user edits.
            existing.remove(QStringLiteral("category"));
            existing[QStringLiteral("menuGrammar")] =
                policy.value(QStringLiteral("menuGrammar"));
            existing[QStringLiteral("shortcutDispatch")] =
                policy.value(QStringLiteral("shortcutDispatch"));
            if (!existing.contains(QStringLiteral("runtime")))
                existing[QStringLiteral("runtime")] = runtimeForOrigin(
                    existing.value(QStringLiteral("origin")).toString());
            dirty = true;
        } else if (!existing.contains(QStringLiteral("runtime"))) {
            // Origin-carrying profile from before the runtime
            // alias: add only that key (derived from the profile's
            // own origin), user edits stay untouched.
            existing[QStringLiteral("runtime")] = runtimeForOrigin(
                existing.value(QStringLiteral("origin")).toString());
            dirty = true;
        }
        if (dirty && !writeProfileAtomic(
                path, QJsonDocument(existing).toJson(QJsonDocument::Indented)))
            return; // retry next publish, never mark a short write known
        m_profileKnown.insert(appId);
        return;
    }
    // Absent, or present-but-untrusted (FIFO/link/device: the
    // atomic write unlinks that entry itself, never its target,
    // and lands a fresh regular profile).
    QJsonObject profile{{"appId", appId}, {"name", name},
                        {"menuSource", source},
                        {"created", QDateTime::currentDateTimeUtc()
                                        .toString(Qt::ISODate)}};
    for (auto it = policy.begin(); it != policy.end(); ++it)
        profile[it.key()] = it.value();
    if (!writeProfileAtomic(
            path, QJsonDocument(profile).toJson(QJsonDocument::Indented)))
        return; // retry next publish
    m_profileKnown.insert(appId);
}

void FocusedApp::withAuthenticatedSender(
        const QString& service,
        std::function<void(int, const QString&)> cb) {
    if (service.isEmpty()) { cb(0, QString()); return; }
    const auto it = m_senderCreds.constFind(service);
    if (it != m_senderCreds.constEnd()) {
        if (it->uid != uint(::getuid())) { cb(0, QString()); return; }
        const QString exePath = exePathForPid(it->pid);
        cb(exePath.isEmpty() ? 0 : it->pid, exePath);
        return;
    }
    // Peer credentials from the bus daemon itself: the sender
    // cannot forge its pid/uid in the payload.
    QDBusMessage query = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.DBus"),
        QStringLiteral("/org/freedesktop/DBus"),
        QStringLiteral("org.freedesktop.DBus"),
        QStringLiteral("GetConnectionUnixProcessID"));
    query << service;
    auto* watcher = new QDBusPendingCallWatcher(
        QDBusConnection::sessionBus().asyncCall(query, 2000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, watcher, service, cb] {
        watcher->deleteLater();
        if (watcher->isError()) { cb(0, QString()); return; }
        const QVariantList args = watcher->reply().arguments();
        if (args.isEmpty()) { cb(0, QString()); return; }
        SenderCred cred;
        cred.pid = int(args.at(0).toUInt());
        // Same-user check from kernel truth: /proc/<pid> owner.
        cred.uid = QFileInfo(QStringLiteral("/proc/%1").arg(cred.pid))
                       .ownerId();
        if (cred.pid <= 0) { cb(0, QString()); return; }
        if (m_senderCreds.size() >= 256) m_senderCreds.clear();
        m_senderCreds.insert(service, cred);
        if (cred.uid != uint(::getuid())) { cb(0, QString()); return; }
        const QString exePath = exePathForPid(cred.pid);
        cb(exePath.isEmpty() ? 0 : cred.pid, exePath);
    });
}

void FocusedApp::authenticatedCall(
        std::function<void(int, const QString&, const QString&)> apply) {
    const QDBusMessage msg = message();
    const QString service = msg.service();
    setDelayedReply(true);
    withAuthenticatedSender(service,
        [apply, msg, service](int pid, const QString& exePath) {
            apply(pid, service, exePath);
            QDBusConnection::sessionBus().send(msg.createReply());
        });
}

// The focus reporter runs inside the compositor process; only
// the installed KWin binary may report focus. A same-named
// binary in a home directory is not KWin.
static bool isKwinExe(const QString& exePath) {
    const QString base = QFileInfo(exePath).fileName();
    return trustedInstallPath(exePath)
        && (base == QLatin1String("kwin_wayland")
            || base == QLatin1String("kwin_x11")
            || base == QLatin1String("kwin"));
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
    if (!calledFromDBus()) { // in-process QA/test: trusted
        applySetFocusedApp(appId, appName, title, menusJson, canBack,
                           canUndo, canRedo, 0, QString());
        return;
    }
    authenticatedCall([this, appId, appName, title, menusJson,
                       canBack, canUndo, canRedo](
                          int pid, const QString& service,
                          const QString& exePath) {
        if (pid <= 0 || !validGlassAppId(appId)) return;
        // Publisher identity: the process must BE the installed
        // Glass binary for the appId it claims (dev builds: same
        // tree as the shell binary). A script or foreign app
        // claiming org.glassos.files is rejected outright.
        const QString base = QFileInfo(exePath).fileName();
        const QString shellDir = QCoreApplication::applicationDirPath();
        const bool identityOk = base == expectedGlassExe(appId)
            && (trustedInstallPath(exePath)
                || QFileInfo(exePath).absolutePath() == shellDir
                || QFileInfo(exePath).absolutePath().startsWith(
                       QFileInfo(shellDir + QStringLiteral("/.."))
                           .absoluteFilePath() + QLatin1Char('/')));
        if (!identityOk) return;
        // Unbounded-input cap before parse/store: a real menu
        // tree is a few KB; anything huge is dropped, never
        // held raw in pending or materialised by the parser.
        if (menusJson.size() > 262144) return;
        if (pid != m_windowPid) {
            // Authenticated app, but focus is unconfirmed for
            // it: another window is focused, the reporter has
            // not spoken yet, the desktop was just cleared, or
            // the reporter is dead (m_windowPid==0 in the last
            // three). Hold pending -- never show a non-focused
            // app's menus, and no zero-pid fallback takeover --
            // and apply only when the reporter confirms this
            // exact pid is focused. Republishes (activation,
            // title/undo flips) refresh the pending timestamp.
            m_pending = {appId, appName.left(128), title.left(512),
                         menusJson, service, canBack, canUndo, canRedo,
                         pid, QDateTime::currentMSecsSinceEpoch()};
            m_havePending = true;
            return;
        }
        applySetFocusedApp(appId, appName.left(128), title.left(512),
                           menusJson, canBack, canUndo, canRedo, pid,
                           service);
    });
}

void FocusedApp::applySetFocusedApp(const QString& appId,
                                    const QString& appName,
                                    const QString& title,
                                    const QString& menusJson,
                                    bool canBack, bool canUndo,
                                    bool canRedo, int publisherPid,
                                    const QString& publisherService) {
    // A shell/desktop surface publishing itself (or an empty /
    // "Desktop" name) is not an app: the desktop fallback owns
    // the bar instead (Files, Finder grammar). An empty name
    // from a real app derives from its id, never blank/Desktop.
    if (appId == QLatin1String("org.glassos.desktop")
        || appId == QLatin1String("org.glassos.shell")
        || appId == QLatin1String("glass-shell")
        || appId == QLatin1String("org.kde.plasmashell")
        || appId == QLatin1String("plasmashell")) {
        applyClearFocusedWindow();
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
        && m_source == QLatin1String("glass")) {
        // Same payload from a new connection of the same app:
        // rebind click dispatch to the live publisher.
        if (publisherPid > 0) {
            m_publisherPid = publisherPid;
            m_publisherService = publisherService;
        }
        return;
    }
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
    m_publisherPid = publisherPid;
    m_publisherService = publisherService;
    if (m_havePending && m_pending.pid == publisherPid)
        m_havePending = false;
    if (!sameMenus) {
        // Title/canUndo-only flips keep the parsed menus: parsing
        // the same JSON on the typing path bought nothing.
        const QJsonDocument doc = QJsonDocument::fromJson(menusJson.toUtf8());
        // Published menus are untrusted input even from a
        // verified app: allowlist actions, strip dbusId.
        m_menus = patchTileState(doc.isArray()
            ? sanitizePublishedMenus(doc.array().toVariantList())
            : genericMenus(appId, shownName, m_origin),
            m_tileZone, m_tileHasPrev);
        if (doc.isArray() && m_menus.isEmpty())
            m_menus = genericMenus(appId, shownName, m_origin);
        m_lastMenusJson = menusJson;
        m_haveMenusJson = true;
        writeFirstRunProfile(appId, shownName, m_source, m_origin);
    }
    emit changed();
}

void FocusedApp::ClearFocusedApp(const QString& appId) {
    if (!calledFromDBus()) { applyClearFocusedApp(appId); return; }
    // Only the verified publisher (or KWin) may resign the
    // focused app; a forged clear must not blank the bar.
    authenticatedCall([this, appId](int pid, const QString& service,
                                    const QString& exePath) {
        const bool owner = pid > 0
            && ((m_publisherPid > 0 && pid == m_publisherPid
                 && service == m_publisherService)
                || (m_havePending && pid == m_pending.pid
                    && service == m_pending.service));
        if (!owner && !isKwinExe(exePath)) return;
        if (m_havePending && pid == m_pending.pid)
            m_havePending = false;
        applyClearFocusedApp(appId);
    });
}

void FocusedApp::applyClearFocusedApp(const QString& appId) {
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
    m_publisherPid = 0; m_publisherService.clear();
    m_haveMenusJson = false; m_lastMenusJson.clear();
    m_appName = QStringLiteral("Files"); m_title.clear();
    m_source = QStringLiteral("profile");
    m_windowFullScreen = m_windowMinimized = false;
    m_menus = genericMenus(m_appId, m_appName, m_origin);
    m_canBack = m_canUndo = m_canRedo = false;
    emit changed();
}

void FocusedApp::ClearFocusedWindow() {
    // D-Bus: only the compositor reporter may declare the
    // desktop focused. In-process QA/test calls are trusted.
    if (!calledFromDBus()) { applyClearFocusedWindow(); return; }
    authenticatedCall([this](int pid, const QString&,
                             const QString& exePath) {
        if (pid > 0 && isKwinExe(exePath))
            applyClearFocusedWindow();
    });
}

void FocusedApp::applyClearFocusedWindow() {
    m_windowPid = 0; m_windowClass.clear();
    // Reuse the desktop reset; it only acts when the id
    // matches, so pass the current one.
    applyClearFocusedApp(m_appId);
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
                                  const QString& resourceName, int pid,
                                  bool fullScreen, bool minimized) {
    // D-Bus: only the compositor itself may report focus.
    // Anything else claiming a focused window (fake app name,
    // fake pid binding for its menus) is rejected.
    if (!calledFromDBus()) {
        applySetFocusedWindow(caption, resourceClass, resourceName,
                              pid, fullScreen, minimized);
        return;
    }
    authenticatedCall([this, caption, resourceClass, resourceName,
                       pid, fullScreen, minimized](
                          int senderPid, const QString&,
                          const QString& exePath) {
        if (senderPid > 0 && isKwinExe(exePath))
            applySetFocusedWindow(caption, resourceClass,
                                  resourceName, pid, fullScreen,
                                  minimized);
    });
}

void FocusedApp::applySetFocusedWindow(const QString& caption,
                                       const QString& resourceClass,
                                       const QString& resourceName, int pid,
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
        applyClearFocusedWindow();
        return;
    }
    // Authoritative binding for everything below: this pid is
    // the real focused window process.
    if (pid != m_windowPid) {
        // New focused window: its tile state is the manager's
        // to report (windowActivated); never carry the last
        // window's checkmark/Restore across.
        m_tileZone.clear(); m_tileHasPrev = false;
    }
    m_windowPid = pid;
    m_windowClass = cls;
    // A verified Glass publish held during the activation race
    // applies now that its pid is confirmed focused.
    if (m_havePending && pid > 0 && m_pending.pid == pid) {
        const PendingPublish pending = m_pending;
        m_havePending = false;
        if (QDateTime::currentMSecsSinceEpoch() - pending.atMs < 10000) {
            applySetFocusedApp(pending.appId, pending.appName,
                               pending.title, pending.menusJson,
                               pending.canBack, pending.canUndo,
                               pending.canRedo, pending.pid,
                               pending.service);
            if (m_title != caption || m_windowFullScreen != fullScreen
                || m_windowMinimized != minimized) {
                m_title = caption;
                m_windowFullScreen = fullScreen;
                m_windowMinimized = minimized;
                emit changed();
            }
            return;
        }
    }
    // Glass app already self-reported richer menus: keep them, just
    // refresh the title and window state. Otherwise build the
    // first-run profile menus.
    // Keep self-reported menus only on an exact pid binding.
    // A pid==0 report (reporter cannot name the window) must
    // not keep them on a class-name resemblance: fall through
    // to profile menus and clear the publisher instead.
    if (isGlass() && m_source == QLatin1String("glass")
        && pid > 0 && m_publisherPid == pid) {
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
        if (m_source == QLatin1String("profile"))
            applyDbusMenuForFocused();
        else if (stateChanged
                 && m_source == QLatin1String("dbusmenu")) {
            // Exported menus stay verbatim; only the appended
            // Window menu carries fullscreen/minimized state.
            m_windowFullScreen = fullScreen;
            m_windowMinimized = minimized;
            applyDbusMenuForFocused();
        }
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
    m_publisherPid = 0; m_publisherService.clear();
    m_haveMenusJson = false; m_lastMenusJson.clear();
    m_appName = displayNameFor(cls, caption, origin);
    m_title = caption;
    m_windowFullScreen = fullScreen;
    m_windowMinimized = minimized;
    m_canBack = m_canUndo = m_canRedo = false;
    m_source = QStringLiteral("profile");
    m_menus = genericMenus(cls, m_appName, origin,
                           fullScreen, minimized);
    // Real exported menus only, and only from the process the
    // compositor says owns the focused window.
    applyDbusMenuForFocused();
    writeFirstRunProfile(cls, m_appName, m_source, origin);
    emit changed();
}


void FocusedApp::SetWindowList(const QString& windowsJson) {
    auto apply = [this, windowsJson] {
        const QJsonDocument doc =
            QJsonDocument::fromJson(windowsJson.toUtf8());
        if (!doc.isArray()) return;
        QVariantList out;
        for (const QJsonValue& v : doc.array()) {
            const QJsonObject o = v.toObject();
            const QString caption =
                o.value(QStringLiteral("caption")).toString().left(200);
            const int pid = o.value(QStringLiteral("pid")).toInt();
            if (pid <= 0) continue;
            out.append(QVariantMap{
                {QStringLiteral("caption"), caption},
                {QStringLiteral("resourceClass"),
                 o.value(QStringLiteral("resourceClass")).toString().left(128)},
                {QStringLiteral("desktopFileName"),
                 o.value(QStringLiteral("desktopFileName")).toString().left(128)},
                {QStringLiteral("pid"), pid},
                {QStringLiteral("minimized"),
                 o.value(QStringLiteral("minimized")).toBool()},
                {QStringLiteral("internalId"),
                 o.value(QStringLiteral("internalId")).toString().left(64)}});
            if (out.size() >= 64) break;
        }
        if (out != m_windows) {
            m_windows = out;
            emit windowsChanged();
        }
    };
    if (!calledFromDBus()) { apply(); return; }
    authenticatedCall([apply](int senderPid, const QString&,
                              const QString& exePath) {
        if (senderPid > 0 && isKwinExe(exePath)) apply();
    });
}

bool FocusedApp::runKwinWindowIdAction(const QString& internalId,
                                       bool close) {
    // UUID only: the id is embedded in a generated KWin
    // script, so anything else refuses before generation.
    static const QRegularExpression uuid(QStringLiteral(
        "^\\{?[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}"
        "-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}\\}?$"));
    if (!uuid.match(internalId).hasMatch()) return false;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return false;
    const QString script = QStringLiteral(
        "(function(){var id=\"%1\";"
        "var ws=workspace.windows||(workspace.windowList?workspace.windowList():[]);"
        "for(var i=0;i<ws.length;++i){var w=ws[i];"
        "if(!w||String(w.internalId)!==id)continue;"
        "%2 return;}})();")
        .arg(internalId,
             close ? QStringLiteral("w.closeWindow();")
                   : QStringLiteral(
                         "w.minimized=false;"
                         "workspace.activeWindow=w;"));
    const QString runtime = QStandardPaths::writableLocation(
        QStandardPaths::RuntimeLocation);
    if (runtime.isEmpty()) return false;
    const QString path = runtime
        + QStringLiteral("/glass-window-id-%1-%2.js")
              .arg(::getpid()).arg(++m_windowIdActionCounter);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    f.setPermissions(QFileDevice::ReadOwner
                     | QFileDevice::WriteOwner);
    f.write(script.toUtf8());
    f.close();
    const QString scriptName = QStringLiteral("glass-window-id-")
        + QString::number(::getpid()) + QLatin1Char('-')
        + QString::number(m_windowIdActionCounter);
    QDBusMessage load = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting"),
        QStringLiteral("org.kde.kwin.Scripting"),
        QStringLiteral("loadScript"));
    load << path << scriptName;
    auto* watcher = new QDBusPendingCallWatcher(
        bus.asyncCall(load), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [watcher, scriptName, path] {
        watcher->deleteLater();
        const QVariantList args = watcher->isError()
            ? QVariantList() : watcher->reply().arguments();
        const int scriptId = args.isEmpty() ? -1 : args.at(0).toInt();
        if (scriptId < 0) { QFile::remove(path); return; }
        QDBusMessage run = QDBusMessage::createMethodCall(
            QStringLiteral("org.kde.KWin"),
            QStringLiteral("/Scripting/Script")
                + QString::number(scriptId),
            QStringLiteral("org.kde.kwin.Script"),
            QStringLiteral("run"));
        auto* runWatcher = new QDBusPendingCallWatcher(
            QDBusConnection::sessionBus().asyncCall(run));
        connect(runWatcher, &QDBusPendingCallWatcher::finished,
                runWatcher, [runWatcher, scriptName, path] {
            runWatcher->deleteLater();
            QFile::remove(path);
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
bool FocusedApp::focusWindow(const QString& internalId) {
    return runKwinWindowIdAction(internalId, false);
}
bool FocusedApp::closeWindow(const QString& internalId) {
    return runKwinWindowIdAction(internalId, true);
}
void FocusedApp::patchTileMenuState() {
    m_menus = patchTileState(m_menus, m_tileZone, m_tileHasPrev);
}
void FocusedApp::SetTileState(const QString& zone, bool hasPrev) {
    // Only the compositor (glass-tile-manager inside KWin) may
    // report tile state; in-process calls are QA/tests.
    auto apply = [this, zone, hasPrev] {
        const QString z = isTileVerb(QStringLiteral("tile-") + zone)
                && zone != QLatin1String("pair")
                && zone != QLatin1String("restore")
            ? zone : QString();
        if (m_tileZone == z && m_tileHasPrev == hasPrev) return;
        m_tileZone = z;
        m_tileHasPrev = hasPrev;
        patchTileMenuState();
        emit changed();
    };
    if (!calledFromDBus()) { apply(); return; }
    authenticatedCall([apply](int pid, const QString&,
                              const QString& exePath) {
        if (pid > 0 && isKwinExe(exePath)) apply();
    });
}
void FocusedApp::SetTilePreview(const QString& zone,
                                const QString& label,
                                int x, int y, int width, int height) {
    // batch877 F8: (re)arm the tilePreview expiry timer on
    // every valid preview; the script re-reports on zone
    // change and clears on release, so 1.5 s of silence means
    // the drag ended without a clear -- drop the rect.
    if (!m_tilePreviewTimer.isActive()
            && m_tilePreviewTimer.interval() == 0) {
        m_tilePreviewTimer.setSingleShot(true);
        connect(&m_tilePreviewTimer, &QTimer::timeout, this,
                [this] {
            if (m_tilePreviewZone.isEmpty()) return;
            m_tilePreviewZone.clear();
            m_tilePreviewLabel.clear();
            m_tilePreviewWidth = 0;
            m_tilePreviewHeight = 0;
            emit changed();
        });
    }
    auto apply = [this, zone, label, x, y, width, height] {
        const bool valid = !zone.isEmpty() && width > 0 && height > 0
            && isTileVerb(QStringLiteral("tile-") + zone);
        m_tilePreviewZone = valid ? zone : QString();
        m_tilePreviewLabel = valid ? label.left(64) : QString();
        m_tilePreviewX = valid ? x : 0;
        m_tilePreviewY = valid ? y : 0;
        m_tilePreviewWidth = valid ? width : 0;
        m_tilePreviewHeight = valid ? height : 0;
        if (valid) m_tilePreviewTimer.start(1500);
        else m_tilePreviewTimer.stop();
        emit changed();
    };
    if (!calledFromDBus()) { apply(); return; }
    authenticatedCall([apply](int pid, const QString&,
                              const QString& exePath) {
        if (pid > 0 && isKwinExe(exePath)) apply();
    });
}
void FocusedApp::InvokeTileAction(const QString& zone) {
    const QString verb = QStringLiteral("tile-") + zone;
    if (!isTileVerb(verb)) return;
    if (!calledFromDBus()) { runTileAction(verb); return; }
    // Titlebar Tile button / green hold menu: only the process
    // owning the compositor-reported focused window may tile
    // it (a background app must not tile the foreground one).
    authenticatedCall([this, verb](int pid, const QString&,
                                   const QString& exePath) {
        Q_UNUSED(exePath);
        if (pid > 0 && pid == m_windowPid)
            runTileAction(verb);
    });
}
void FocusedApp::OpenTileMenuAt(int x, int y) {
    auto apply = [this, x, y] {
        m_tileMenuX = x;
        m_tileMenuY = y;
        m_tileMenuOpen = true;
        emit changed();
    };
    if (!calledFromDBus()) { apply(); return; }
    authenticatedCall([apply](int pid, const QString&,
                              const QString& exePath) {
        if (pid > 0 && isKwinExe(exePath)) apply();
    });
}
bool FocusedApp::runTileAction(const QString& verb) {
    // Fire the persistent manager's kglobalaccel action (same
    // action Ctrl+Alt+arrows fire). If it does not answer --
    // script not loaded on this install yet -- fall back to
    // the one-shot tile-<zone>.js (geometry identical, no
    // pre-tile memory). Async: a menu click never blocks.
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return false;
    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.kglobalaccel"),
        QStringLiteral("/component/kwin"),
        QStringLiteral("org.kde.kglobalaccel.Component"),
        QStringLiteral("invokeShortcut"));
    call << QStringLiteral("glass-") + verb;
    auto* watcher = new QDBusPendingCallWatcher(
        bus.asyncCall(call, 1500), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, watcher, verb] {
        watcher->deleteLater();
        const bool ok = !watcher->isError()
            && !watcher->reply().arguments().isEmpty()
            && watcher->reply().arguments().at(0).toBool();
        if (!ok) runKwinWindowAction(verb);
    });
    return true;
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
    // Trusted packaged copy only (security batch69): this file
    // is loaded INTO the compositor, so a ~/.local/share or
    // env-dir or cwd shadow must never be the one KWin runs.
    // Absent from trusted dirs = honest false, no fallback.
    const QString path =
        GlassTrusted::trustedKwinActionScript(file);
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
    if (dbusMenuId >= 0) {
        // Dispatch only ids the verified owner's own GetLayout
        // returned, only while that owner is the focused
        // window. A forged dbusId (e.g. smuggled through a
        // published menu) never reaches the bus.
        if (actionId != QLatin1String("app:dbusmenu")
            || m_source != QLatin1String("dbusmenu")
            || m_dbusService.isEmpty() || m_dbusPid <= 0
            || m_dbusPid != m_windowPid
            || !m_dbusIds.contains(dbusMenuId))
            return false;
        // Bare message, not QDBusInterface: constructing the
        // interface introspects the service on every menu click.
        QDBusMessage call = QDBusMessage::createMethodCall(
            m_dbusService, m_dbusPath,
            QStringLiteral("com.canonical.dbusmenu"),
            QStringLiteral("Event"));
        // QDBusVariant, not QVariant: a bare QVariant int
        // marshals as 'i', giving signature isiu, and every
        // real dbusmenu app rejects Event as UnknownMethod.
        call << dbusMenuId << QStringLiteral("clicked")
             << QVariant::fromValue(QDBusVariant(QVariant(0)))
             << uint(QDateTime::currentSecsSinceEpoch());
        QDBusConnection::sessionBus().asyncCall(call);
        return true;
    }
    if (!validPublishedAction(actionId)) return false;
    const QString verb = actionId.mid(4);
    // Hide is minimise for a foreign window (mac grammar, real
    // KWin verb) -- not a placeholder the app must provide.
    if (verb == QLatin1String("hide") && isForeign())
        return runKwinWindowAction(QStringLiteral("minimise"));
    const bool windowVerb =
        verb == QLatin1String("minimise") || verb == QLatin1String("minimize")
        || verb == QLatin1String("zoom") || verb == QLatin1String("maximize")
        || verb == QLatin1String("fullscreen")
        || verb == QLatin1String("close");
    if (windowVerb && isForeign())
        return runKwinWindowAction(verb);
    // Tile verbs are compositor verbs for glass and foreign
    // alike (prototype Window > Tile / Fill / Centre / Return);
    // desktop has no window to tile.
    if (isTileVerb(verb)) {
        if (m_origin == QLatin1String("desktop")) return false;
        return runTileAction(verb);
    }
    if (m_origin == QLatin1String("desktop")) {
        // Desktop fallback: Files owns the bar but no Files window
        // is focused, so a menu click must still DO the thing --
        // launch Files at the right place, then deliver the verb
        // directed to its verified publisher connection once it
        // publishes (exactly once: toggle verbs like Show
        // Inspector must not fire twice, and never as a
        // broadcast a ShellMenu squatter could spoof). Window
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
        // Trusted-only (batch59): a ~/.local/bin glass-files
        // shadow must not run as Files or receive the location;
        // absent from trusted dirs = honest refusal.
        QStringList args;
        if (!location.isEmpty()) args << location;
        if (!GlassTrusted::startDetachedTrusted(
                QStringLiteral("glass-files"), args))
            return false;
        if (deliverVerb)
            deliverDesktopFilesVerb(verb, 20);
        return true;
    }
    if (m_source == QLatin1String("glass")) {
        // Click-time focus binding, mirroring the dbusmenu
        // branch: the publisher must still be the exact
        // process the compositor reports focused. A stale
        // publisher (focus moved, reporter report still in
        // async auth, reporter dead with menus retained)
        // receives nothing.
        if (m_publisherService.isEmpty() || m_publisherPid <= 0
            || m_windowPid <= 0
            || m_publisherPid != m_windowPid
            || QFileInfo(QCoreApplication::applicationFilePath())
                       .fileName()
                   != QLatin1String("glass-shell"))
            return false;
        // Directed only, credential-rechecked at click time
        // (dispatchMenuAction) -- exactly one delivery, no
        // broadcast copy for listeners filtering by appId.
        dispatchMenuAction(m_publisherService, m_publisherPid,
                           m_appId, verb, nullptr);
        return true;
    }
    // No verified Glass publisher (profile/foreign menus):
    // there is nobody credential-checked to deliver to.
    // The old fallback broadcast the verb by appId for any
    // listener to claim -- refused instead, honestly.
    return false;
}

void FocusedApp::dispatchMenuAction(
        const QString& service, int pid, const QString& appId,
        const QString& verb, std::function<void()> onUndelivered) {
    withAuthenticatedSender(
        service, [this, service, pid, appId, verb, onUndelivered](
                     int authPid, const QString& exePath) {
        // The connection must still belong to the exact pid
        // that published, running as the installed binary
        // for this appId under this uid.
        if (authPid != pid
            || !isVerifiedGlassPublisher(pid, exePath, appId)) {
            if (onUndelivered) onUndelivered();
            return;
        }
        QDBusMessage call = QDBusMessage::createMethodCall(
            service, QStringLiteral("/org/glassos/AppMenu"),
            QStringLiteral("org.glassos.AppMenu"),
            QStringLiteral("MenuAction"));
        call << appId << verb;
        QDBusConnection::sessionBus().asyncCall(call);
    });
}

void FocusedApp::deliverDesktopFilesVerb(const QString& verb,
                                         int attemptsLeft) {
    // Candidate: the applied Files publisher, focus-bound to
    // the window the compositor reports; or a fresh pending
    // Files publish (identity-verified in SetFocusedApp,
    // held only for the activation race, same 10 s window)
    // when the reporter has not confirmed focus yet.
    QString service;
    int pid = 0;
    if (m_source == QLatin1String("glass")
        && m_appId == QLatin1String("org.glassos.files")
        && !m_publisherService.isEmpty() && m_publisherPid > 0
        && m_windowPid > 0 && m_publisherPid == m_windowPid) {
        service = m_publisherService;
        pid = m_publisherPid;
    } else if (m_havePending
               && m_pending.appId
                      == QLatin1String("org.glassos.files")
               && !m_pending.service.isEmpty()
               && m_pending.pid > 0
               && QDateTime::currentMSecsSinceEpoch()
                          - m_pending.atMs
                      < 10000) {
        service = m_pending.service;
        pid = m_pending.pid;
    }
    if (pid > 0) {
        // Credential recheck at delivery; on failure keep
        // polling briefly in case a fresh Files instance
        // publishes, then drop -- never broadcast.
        dispatchMenuAction(
            service, pid, QStringLiteral("org.glassos.files"),
            verb, [this, verb, attemptsLeft] {
                if (attemptsLeft > 0)
                    QTimer::singleShot(250, this, [this, verb,
                                                    attemptsLeft] {
                        deliverDesktopFilesVerb(verb,
                                                attemptsLeft - 1);
                    });
            });
        return;
    }
    if (attemptsLeft <= 0) return; // no verified Files: drop
    QTimer::singleShot(250, this, [this, verb, attemptsLeft] {
        deliverDesktopFilesVerb(verb, attemptsLeft - 1);
    });
}

void FocusedApp::registerAppMenu(uint windowId, const QString& service,
                                 const QString& path, int senderPid) {
    // A registration is only a claim until the compositor
    // reports senderPid as the focused window: registering a
    // menu never hijacks the bar by itself.
    RegisteredMenu reg;
    reg.service = service; reg.path = path; reg.pid = senderPid;
    reg.windowId = windowId;
    const QString key = service + QLatin1Char('\n')
                        + QString::number(windowId);
    const auto old = m_registeredMenus.constFind(key);
    if (old != m_registeredMenus.constEnd()
        && old->service == service && old->path == path
        && old->pid == senderPid && !old->menus.isEmpty())
        return; // same menu re-registered; layout already fetched
    if (m_registeredMenus.size() >= 128
        && !m_registeredMenus.contains(key))
        return;
    m_registeredMenus.insert(key, reg);
    // Menu changes under us (recent files, enabled states) arrive
    // as LayoutUpdated; without this the first layout was forever.
    QDBusConnection::sessionBus().connect(
        service, path, QStringLiteral("com.canonical.dbusmenu"),
        QStringLiteral("LayoutUpdated"), this,
        SLOT(onDbusLayoutUpdated(uint,int)));
    fetchDbusMenu(key, service, path);
}

QVariantList FocusedApp::withWindowMenu(const QVariantList& menus) {
    // Exported menus verbatim; the only additions are the real
    // Window menu (KWin verbs) when the app exported none --
    // otherwise a dbusmenu app lost Minimise/Zoom/Full Screen/
    // Close from the bar entirely -- and, into an exported
    // Window menu, the compositor tile verbs (Fill/Centre/
    // Tile submenu/Return, Dec 23 prototype grammar): tiling
    // is the window manager's, so every foreign window gets
    // it whatever its app exported.
    for (const QVariant& m : menus) {
        if (m.toMap().value(QStringLiteral("title")).toString()
                != QLatin1String("Window"))
            continue;
        QVariantList items =
            m.toMap().value(QStringLiteral("items")).toList();
        for (const QVariant& iv : items) {
            const QVariantMap it = iv.toMap();
            if (it.value(QStringLiteral("action")).toString()
                    == QLatin1String("app:tile-left")
                || it.value(QStringLiteral("label")).toString()
                    == QLatin1String("Tile"))
                return patchTileState(menus, m_tileZone,
                                      m_tileHasPrev);
        }
        const bool windowReal =
            m_origin != QLatin1String("desktop");
        QVariantMap tileItem;
        tileItem[QStringLiteral("label")] = QStringLiteral("Tile");
        tileItem[QStringLiteral("enabled")] = windowReal;
        tileItem[QStringLiteral("submenu")] =
            tileSubmenuItems(windowReal, m_tileZone, m_tileHasPrev);
        QVariantMap fillItem = item("Fill", "app:tile-fill",
                                    windowReal, QString());
        fillItem[QStringLiteral("shortcut")] =
            QStringLiteral("\u2303\u2325\u2191");
        const QVariantList extra = {
            fillItem,
            item("Centre", "app:tile-center", windowReal,
                 QString()),
            tileItem, sep(),
            item("Return to Previous Position",
                 "app:tile-restore",
                 windowReal && m_tileHasPrev, QString())};
        int at = items.size();
        for (int i = 0; i < items.size(); ++i)
            if (items.at(i).toMap()
                    .value(QStringLiteral("action")).toString()
                == QLatin1String("app:close")) { at = i; break; }
        for (int i = extra.size() - 1; i >= 0; --i)
            items.insert(at, extra.at(i));
        QVariantList out = menus;
        for (QVariant& mv : out)
            if (mv.toMap().value(QStringLiteral("title"))
                    .toString() == QLatin1String("Window")) {
                QVariantMap wm = mv.toMap();
                wm[QStringLiteral("items")] = items;
                mv = wm;
                break;
            }
        return patchTileState(out, m_tileZone, m_tileHasPrev);
    }
    QVariantList out = menus;
    for (const QVariant& m : genericMenus(m_appId, m_appName, m_origin,
                                          m_windowFullScreen,
                                          m_windowMinimized))
        if (m.toMap().value(QStringLiteral("title")).toString()
            == QLatin1String("Window"))
            out << m;
    return out;
}

void FocusedApp::onDbusLayoutUpdated(uint /*revision*/,
                                    int /*parent*/) {
    const QString service = message().service();
    const QString path = message().path();
    for (auto it = m_registeredMenus.constBegin();
         it != m_registeredMenus.constEnd(); ++it)
        if (it->service == service && it->path == path)
            fetchDbusMenu(it.key(), service, path);
}

bool FocusedApp::applyDbusMenuForFocused() {
    if (m_windowPid <= 0 || m_source == QLatin1String("glass"))
        return false;
    for (const RegisteredMenu& reg : m_registeredMenus) {
        if (reg.pid != m_windowPid || reg.menus.isEmpty())
            continue;
        m_dbusService = reg.service;
        m_dbusPath = reg.path;
        m_dbusPid = reg.pid;
        m_dbusMenus = reg.menus;
        m_dbusIds = reg.ids;
        m_source = QStringLiteral("dbusmenu");
        m_menus = withWindowMenu(reg.menus);
        return true;
    }
    return false;
}

void FocusedApp::unregisterAppMenu(uint windowId,
                                   const QString& senderService) {
    // Only the owner connection may unregister its menu; a
    // forged unregister must not strip the focused app's menus.
    const QString key = senderService + QLatin1Char('\n')
                        + QString::number(windowId);
    const auto it = m_registeredMenus.constFind(key);
    if (it == m_registeredMenus.constEnd()) return;
    const RegisteredMenu gone = it.value();
    m_registeredMenus.erase(it);
    // The app that owned the live dbusmenu went away: its menu
    // must not stay in the menu bar (or be dispatched to).
    if (gone.service == m_dbusService && gone.path == m_dbusPath) {
        m_dbusService.clear(); m_dbusPath.clear();
        m_dbusMenus.clear(); m_dbusIds.clear(); m_dbusPid = 0;
        if (m_source == QLatin1String("dbusmenu")) {
            m_source = QStringLiteral("profile");
            m_menus = genericMenus(m_appId, m_appName, m_origin);
            emit changed();
        }
    }
}

QString FocusedApp::menuPathForWindow(uint windowId) const {
    for (const RegisteredMenu& reg : m_registeredMenus)
        if (reg.windowId == windowId) return reg.path;
    return QString();
}

// com.canonical.dbusmenu GetLayout -> [{title, items:[{label,action,
// enabled,detail,dbusId}]}]. Layout node: (ia{sv}av).
// const&: demarshaling beginStructure/beginArray are the
// const overloads; a by-value (non-const) argument selects
// the write-mode ones and aborts in libdbus on a real reply.
static QVariantMap parseDbusNode(const QDBusArgument& arg, int depth) {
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

void FocusedApp::fetchDbusMenu(const QString& key, const QString& service,
                               const QString& path) {
    // Bare message (see invokeAction): no introspection round-trip.
    QDBusMessage msg = QDBusMessage::createMethodCall(
        service, path, QStringLiteral("com.canonical.dbusmenu"),
        QStringLiteral("GetLayout"));
    msg << 0 << -1 << QStringList{};
    auto* watcher = new QDBusPendingCallWatcher(
        QDBusConnection::sessionBus().asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, watcher, key, service, path] {
        watcher->deleteLater();
        // A slower fetch for an app that has since unregistered
        // (or been replaced by another registration) must not
        // overwrite the current menu.
        auto regIt = m_registeredMenus.find(key);
        if (regIt == m_registeredMenus.end()
            || regIt->service != service || regIt->path != path)
            return;
        if (watcher->isError()) return;
        const QVariantList rargs = watcher->reply().arguments();
        if (rargs.size() < 2) return;
        const QVariantMap root =
            parseDbusNode(rargs.at(1).value<QDBusArgument>(), 0);
        // Recursive conversion: submenus, shortcuts, checkmarks,
        // icons and hidden rows survive (dbusmenu depth 4). A
        // browser/editor exporting dbusmenu keeps Bookmarks/
        // History/Selection etc. exactly as it published them.
        QSet<int> layoutIds;
        std::function<QVariantList(const QVariantList&)> convert =
            [&convert, &layoutIds](const QVariantList& nodes) {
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
                layoutIds.insert(n["id"].toInt());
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
        regIt->menus = menus;
        regIt->ids = layoutIds;
        // Swap in live ONLY if the owner pid is the window the
        // compositor reports focused: any background app
        // registering its menu must not hijack the menu bar of
        // whatever app is actually focused.
        if (applyDbusMenuForFocused())
            emit changed();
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
    // The menu service is the caller's own unique connection
    // name from the bus, never a payload claim; pid/uid are
    // daemon peer credentials. The menu is shown only while
    // the compositor reports this pid focused.
    const QDBusMessage msg = QDBusContext::message();
    const QString service = msg.service();
    const QString path = menuObjectPath.path();
    setDelayedReply(true);
    m_owner->withAuthenticatedSender(service,
        [this, msg, service, path, windowId](int pid, const QString&) {
            if (pid > 0)
                m_owner->registerAppMenu(windowId, service, path, pid);
            QDBusConnection::sessionBus().send(msg.createReply());
        });
}
void AppMenuRegistrar::UnregisterWindow(uint windowId) {
    const QDBusMessage msg = QDBusContext::message();
    const QString service = msg.service();
    setDelayedReply(true);
    m_owner->withAuthenticatedSender(service,
        [this, msg, service, windowId](int pid, const QString&) {
            if (pid > 0)
                m_owner->unregisterAppMenu(windowId, service);
            QDBusConnection::sessionBus().send(msg.createReply());
        });
}
QDBusObjectPath AppMenuRegistrar::GetMenuForWindow(uint windowId) {
    const QString path = m_owner->menuPathForWindow(windowId);
    return QDBusObjectPath(path.isEmpty() ? QStringLiteral("/")
                                          : path);
}
