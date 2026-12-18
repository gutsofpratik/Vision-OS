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
    m_appId = appId; m_appName = appName; m_title = title;
    m_canBack = canBack; m_canUndo = canUndo; m_source = QStringLiteral("glass");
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
