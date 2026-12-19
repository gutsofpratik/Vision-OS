#include "focusedapp.h"
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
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

FocusedApp::FocusedApp(QObject* parent) : QObject(parent) {
    m_menus = genericMenus(m_appId, m_appName);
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

void FocusedApp::setAppId(const QString& appId) {
    m_appId = appId;
    m_isGlass = appId.startsWith(QStringLiteral("org.glassos."));
}

QVariantList FocusedApp::genericMenus(const QString& appId, const QString& name) {
    // Rebuilt on every focus/caption change before; the result
    // only depends on (appId, name), so cache it. QVariantList
    // copies are refcounted, handing the cached list out is cheap.
    const QString cacheKey = appId + QLatin1Char('\x01') + name;
    const auto cached = m_genericCache.constFind(cacheKey);
    if (cached != m_genericCache.constEnd()) return cached.value();
    const bool glass = appId.startsWith(QStringLiteral("org.glassos."));
    QVariantList file, edit, view, go, window, help;
    if (appId == QStringLiteral("org.glassos.files")) {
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
        // Foreign app (Linux/Wine/Waydroid/Darling host window): the shell
        // cannot inject commands into it on Wayland. Real shell actions
        // only; in-app commands stay in the app, honestly disabled here.
        file = {item("Open Files", "files"), item("Open Terminal", "terminal"),
                sep(), item("Close Window", "app:close", glass,
                            glass ? QString() : QStringLiteral("In the app"))};
        edit = {item("Undo", "app:undo", glass, glass ? QString() : QStringLiteral("In the app")),
                item("Copy", "app:copy", glass, glass ? QString() : QStringLiteral("In the app")),
                item("Paste", "app:paste", glass, glass ? QString() : QStringLiteral("In the app")),
                sep(), item("Search…", "search")};
        view = {item("Search", "search"), item("Control Centre", "controls"),
                item("Widgets", "widgets"), sep(),
                item("Light Appearance", "appearance")};
    }
    if (window.isEmpty())
        window = {item("Minimise", "app:minimise", glass,
                       glass ? QString() : QStringLiteral("Traffic lights")),
                  item("Zoom", "app:zoom", glass,
                       glass ? QString() : QStringLiteral("Traffic lights")),
                  item("Full Screen", "app:fullscreen", glass,
                       glass ? QString() : QStringLiteral("Traffic lights")),
                  sep(), item("Close Shell Panels", "close-panels")};
    help = {item("About " + name, "app:about", glass,
                 glass ? QString() : QStringLiteral("In the app")),
            item("Search Actions…", "search")};
    QVariantList menus = {menu("File", file), menu("Edit", edit),
                          menu("View", view)};
    if (!go.isEmpty()) menus << menu("Go", go);
    menus << menu("Window", window) << menu("Help", help);
    if (m_genericCache.size() >= 64) m_genericCache.clear();
    m_genericCache.insert(cacheKey, menus);
    return menus;
}

void FocusedApp::writeFirstRunProfile(const QString& appId, const QString& name,
                                      const QString& source) {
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
    if (f.exists()) { m_profileKnown.insert(appId); return; }
    if (!f.open(QIODevice::WriteOnly)) return; // retry next publish
    const QJsonObject profile{
        {"appId", appId}, {"name", name}, {"menuSource", source},
        {"decoration", "glass"},          // KWin rule: buttons-left, glass frame
        // 3 traffic discs only (Dec 19 verdict; the 4th blue
        // fullscreen disc was reverted) and no menu-bar
        // undo/redo controls -- back only.
        {"trafficLights", true}, {"fullscreenDisc", false},
        {"customControls", QJsonArray{"back"}},
        {"created", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}};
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
    // Identical republish (activation + title/undo coalescing in
    // glass-ui can still double-send): no parse, no profile stat,
    // no changed() storm through every menu-bar binding.
    if (m_haveMenusJson && m_appId == appId && m_appName == appName
        && m_title == title && m_lastMenusJson == menusJson
        && m_canBack == canBack && m_canUndo == canUndo
        && m_canRedo == canRedo
        && m_source == QLatin1String("glass"))
        return;
    const bool sameMenus = m_haveMenusJson && m_appId == appId
        && m_lastMenusJson == menusJson;
    setAppId(appId); m_appName = appName; m_title = title;
    m_canBack = canBack; m_canUndo = canUndo; m_canRedo = canRedo;
    m_source = QStringLiteral("glass");
    if (!sameMenus) {
        // Title/canUndo-only flips keep the parsed menus: parsing
        // the same JSON on the typing path bought nothing.
        const QJsonDocument doc = QJsonDocument::fromJson(menusJson.toUtf8());
        m_menus = doc.isArray() ? doc.array().toVariantList()
                                : genericMenus(appId, appName);
        m_lastMenusJson = menusJson;
        m_haveMenusJson = true;
        writeFirstRunProfile(appId, appName, m_source);
    }
    emit changed();
}

void FocusedApp::ClearFocusedApp(const QString& appId) {
    if (m_appId != appId) return;
    if (m_appId == QLatin1String("org.glassos.desktop")
        && m_source == QLatin1String("profile")
        && !m_canBack && !m_canUndo && !m_canRedo)
        return; // already the desktop state; no binding storm
    setAppId(QStringLiteral("org.glassos.desktop"));
    m_haveMenusJson = false; m_lastMenusJson.clear();
    m_appName = QStringLiteral("Desktop"); m_title.clear();
    m_source = QStringLiteral("profile");
    m_menus = genericMenus(m_appId, m_appName);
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
                                  const QString& resourceName, int /*pid*/) {
    QString cls = resourceClass.isEmpty() ? resourceName : resourceClass;
    if (cls.isEmpty()) cls = QStringLiteral("unknown");
    // Glass app already self-reported richer menus: keep them, just
    // refresh the title. Otherwise build the first-run profile menus.
    if (isGlass() && cls.contains(m_appId.section(QLatin1Char('.'), -1),
                                   Qt::CaseInsensitive)) {
        if (m_title != caption) { m_title = caption; emit changed(); }
        return;
    }
    // Same foreign window, new caption (browser tab titles flip
    // constantly): menus/name/source cannot change, so skip the
    // generic-menu rebuild and the profile stat.
    if (cls == m_appId && m_source != QLatin1String("glass")) {
        if (m_title != caption || m_canBack || m_canUndo || m_canRedo) {
            m_title = caption;
            m_canBack = m_canUndo = m_canRedo = false;
            emit changed();
        }
        return;
    }
    setAppId(cls);
    m_haveMenusJson = false; m_lastMenusJson.clear();
    m_appName = cls.section(QLatin1Char('.'), -1);
    if (!m_appName.isEmpty()) m_appName[0] = m_appName[0].toUpper();
    m_title = caption;
    m_canBack = m_canUndo = m_canRedo = false;
    if (!m_dbusMenus.isEmpty()
        && m_dbusService.contains(cls.section(QLatin1Char('.'), -1),
                                  Qt::CaseInsensitive)) {
        m_source = QStringLiteral("dbusmenu"); m_menus = m_dbusMenus;
    } else {
        m_source = QStringLiteral("profile");
        m_menus = genericMenus(cls, m_appName);
    }
    writeFirstRunProfile(cls, m_appName, m_source);
    emit changed();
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
            m_menus = genericMenus(m_appId, m_appName);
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
        if (depth < 2) children << parseDbusNode(child, depth + 1);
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
        QVariantList menus;
        for (const QVariant& mv : root["children"].toList()) {
            const QVariantMap m = mv.toMap();
            const QString title = cleanLabel(
                m["props"].toMap().value(QStringLiteral("label")).toString());
            QVariantList items;
            for (const QVariant& iv : m["children"].toList()) {
                const QVariantMap n = iv.toMap();
                const QVariantMap p = n["props"].toMap();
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
                items << it;
            }
            if (!title.isEmpty() && !items.isEmpty()) menus << menu(title, items);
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
    // Screenshot QA only (GLASS_QA_FOCUSED=files|settings|terminal|foreign):
    // same code paths as live focus, labelled fixture data.
    if (which == QStringLiteral("files"))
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
    else if (which == QStringLiteral("foreign"))
        SetFocusedWindow(QStringLiteral("GitHub — Mozilla Firefox"),
                         QStringLiteral("org.mozilla.firefox"),
                         QStringLiteral("firefox"), 0);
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
