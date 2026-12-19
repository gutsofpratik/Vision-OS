#include "focusedapp.h"
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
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
static QString cleanLabel(QString s) { // dbusmenu mnemonics: _F -> F, __ -> _
    return s.replace(QStringLiteral("__"), QStringLiteral("\x01"))
            .remove(QLatin1Char('_')).replace(QLatin1Char('\x01'), QLatin1Char('_'));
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

QVariantList FocusedApp::genericMenus(const QString& appId, const QString& name) const {
    const bool glass = appId.startsWith(QStringLiteral("org.glassos."));
    QVariantList file, edit, view, window, help;
    if (appId == QStringLiteral("org.glassos.files")) {
        file = {item("New Folder", "app:new-folder"), item("Open…", "app:open"),
                sep(), item("Move to Trash", "app:trash"),
                sep(), item("Close Window", "app:close")};
        edit = {item("Undo", "app:undo"), item("Redo", "app:redo"), sep(),
                item("Cut", "app:cut"), item("Copy", "app:copy"),
                item("Paste", "app:paste"), sep(), item("Select All", "app:select-all")};
        view = {item("as Icons", "app:view-icons"), item("as List", "app:view-list"),
                item("as Columns", "app:view-columns"), item("as Gallery", "app:view-gallery"),
                sep(), item("Show Path Bar", "app:path-bar")};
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
    return {menu("File", file), menu("Edit", edit), menu("View", view),
            menu("Window", window), menu("Help", help)};
}

void FocusedApp::writeFirstRunProfile(const QString& appId, const QString& name,
                                      const QString& source) const {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
                        + QStringLiteral("/glassos/app-profiles");
    QDir().mkpath(dir);
    QFile f(dir + QLatin1Char('/') + appId + QStringLiteral(".json"));
    if (f.exists() || !f.open(QIODevice::WriteOnly)) return; // first run only
    const QJsonObject profile{
        {"appId", appId}, {"name", name}, {"menuSource", source},
        {"decoration", "glass"},          // KWin rule: buttons-left, glass frame
        {"trafficLights", true}, {"fullscreenDisc", true},
        {"customControls", QJsonArray{"back", "undo", "redo"}},
        {"created", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}};
    f.write(QJsonDocument(profile).toJson(QJsonDocument::Indented));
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
    m_appId = appId; m_appName = appName; m_title = title;
    m_canBack = canBack; m_canUndo = canUndo; m_canRedo = canRedo;
    m_source = QStringLiteral("glass");
    const QJsonDocument doc = QJsonDocument::fromJson(menusJson.toUtf8());
    m_menus = doc.isArray() ? doc.array().toVariantList()
                            : genericMenus(appId, appName);
    writeFirstRunProfile(appId, appName, m_source);
    emit changed();
}

void FocusedApp::ClearFocusedApp(const QString& appId) {
    if (m_appId != appId) return;
    m_appId = QStringLiteral("org.glassos.desktop");
    m_appName = QStringLiteral("Desktop"); m_title.clear();
    m_source = QStringLiteral("profile");
    m_menus = genericMenus(m_appId, m_appName);
    m_canBack = m_canUndo = m_canRedo = false;
    emit changed();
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
        m_title = caption; emit changed(); return;
    }
    m_appId = cls;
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
        QDBusInterface menu(m_dbusService, m_dbusPath,
                            QStringLiteral("com.canonical.dbusmenu"),
                            QDBusConnection::sessionBus());
        menu.asyncCall(QStringLiteral("Event"), dbusMenuId,
                       QStringLiteral("clicked"), QVariant::fromValue(0),
                       uint(QDateTime::currentSecsSinceEpoch()));
        return true;
    }
    if (!actionId.startsWith(QStringLiteral("app:"))) return false;
    QDBusMessage signal = QDBusMessage::createSignal(
        QStringLiteral("/org/glassos/ShellMenu"),
        QStringLiteral("org.glassos.ShellMenu"),
        QStringLiteral("ActionInvoked"));
    signal << m_appId << actionId.mid(4);
    QDBusConnection::sessionBus().send(signal);
    emit ActionInvoked(m_appId, actionId.mid(4));
    return true;
}

void FocusedApp::registerAppMenu(uint /*windowId*/, const QString& service,
                                 const QString& path) {
    m_dbusService = service; m_dbusPath = path;
    fetchDbusMenu(service, path);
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
    QDBusInterface iface(service, path, QStringLiteral("com.canonical.dbusmenu"),
                        QDBusConnection::sessionBus());
    QDBusPendingCall call = iface.asyncCall(QStringLiteral("GetLayout"), 0, -1,
                                           QStringList{});
    auto* watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, watcher] {
        watcher->deleteLater();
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
        // If this app is the focused one, swap menus in live.
        if (m_source != QStringLiteral("glass")) {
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
    m_lastPath = menuObjectPath;
    const QDBusMessage msg = QDBusContext::message();
    m_owner->registerAppMenu(windowId, msg.service(), menuObjectPath.path());
}
void AppMenuRegistrar::UnregisterWindow(uint) {}
QDBusObjectPath AppMenuRegistrar::GetMenuForWindow(uint) { return m_lastPath; }
