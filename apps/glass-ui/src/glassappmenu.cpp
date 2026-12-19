#include "glassappmenu.h"
#include <QDBusConnection>
#include <QDBusInterface>
#include <QGuiApplication>
namespace {
// D-Bus names as statics: publishFocused runs per canUndo flip
// while typing and re-allocated these literals every call.
const QString kService = QStringLiteral("org.glassos.ShellMenu");
const QString kPath = QStringLiteral("/org/glassos/ShellMenu");
const QString kActionInvoked = QStringLiteral("ActionInvoked");
const QString kSetFocused = QStringLiteral("SetFocusedApp");
const QString kClearFocused = QStringLiteral("ClearFocusedApp");
}

GlassAppMenu::GlassAppMenu(QObject* parent) : QObject(parent) {
    // No D-Bus hookup here: the singleton is created when QML first
    // references it, but shell actions can only arrive after this
    // app publishes itself -- connect lazily in publishFocused so
    // a never-publishing process pays no session-bus match rule.
}
GlassAppMenu::~GlassAppMenu() = default;

QDBusInterface* GlassAppMenu::shell() {
    if (!m_shell)
        m_shell = std::make_unique<QDBusInterface>(
            kService, kPath, kService,
            QDBusConnection::sessionBus());
    return m_shell.get();
}

void GlassAppMenu::publishFocused(const QString& appId, const QString& appName,
                                  const QString& title, const QString& menusJson,
                                  bool canBack, bool canUndo, bool canRedo) {
    // Identity compares once, reused below: the identical-payload
    // check and identityChanged each re-compared both strings on
    // every canUndo flip while typing.
    const bool sameId = appId == m_appId;
    const bool sameName = appName == m_appName;
    if (m_published && sameId && sameName
            && title == m_lastTitle && menusJson == m_lastMenus
            && canBack == m_lastBack && canUndo == m_lastUndo
            && canRedo == m_lastRedo)
        return; // identical payload: no D-Bus, no signal storm
    if (!m_connected) {
        m_connected = true;
        QDBusConnection::sessionBus().connect(
            kService, kPath, kService, kActionInvoked, this,
            SLOT(onShellAction(QString,QString)));
    }
    const bool identityChanged = !sameId || !sameName;
    if (!sameId) m_appId = appId;
    if (!sameName) m_appName = appName;
    if (title != m_lastTitle) m_lastTitle = title;
    if (menusJson != m_lastMenus) m_lastMenus = menusJson;
    m_lastBack = canBack; m_lastUndo = canUndo; m_lastRedo = canRedo;
    m_published = true;
    if (identityChanged) emit changed();
    QDBusInterface* s = shell();
    if (s->isValid())
        s->asyncCall(kSetFocused, appId, appName,
                     title, menusJson, canBack, canUndo, canRedo);
}

void GlassAppMenu::resignFocused(const QString& appId) {
    if (!m_published || appId != m_appId)
        return; // never published / already resigned / a newer
                // window published since: no D-Bus interface
                // construction, no duplicate Clear, and a stale
                // resign cannot clear the current app's menus
    m_published = false;
    // Clear identity: onShellAction matched the resigned appId
    // forever, and appId/appName properties stayed stale.
    m_appId.clear(); m_appName.clear();
    emit changed();
    QDBusInterface* s = shell();
    if (s->isValid())
        s->asyncCall(kClearFocused, appId);
}
