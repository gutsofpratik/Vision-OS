#include "glassappmenu.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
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

namespace {
// Fire-and-forget method call as a bare message: QDBusInterface
// construction introspects the shell service (a blocking round
// trip on first publish, i.e. on the typing path) and the cached
// interface stayed invalid forever if the shell was not up yet,
// silently dropping every later publish. A message needs neither:
// absent shell = one dropped async call, next publish retries.
void callShell(const QString& method, const QVariantList& args) {
    QDBusMessage msg = QDBusMessage::createMethodCall(
        kService, kPath, kService, method);
    msg.setArguments(args);
    QDBusConnection::sessionBus().asyncCall(msg);
}
} // namespace

void GlassAppMenu::publishFocused(const QString& appId, const QString& appName,
                                  const QString& title, const QString& menusJson,
                                  bool canBack, bool canUndo, bool canRedo) {
    publishImpl(nullptr, appId, appName, title, menusJson,
                canBack, canUndo, canRedo);
}
void GlassAppMenu::publishFocusedFrom(QObject* publisher,
                                      const QString& appId,
                                      const QString& appName,
                                      const QString& title,
                                      const QString& menusJson,
                                      bool canBack, bool canUndo,
                                      bool canRedo) {
    publishImpl(publisher, appId, appName, title, menusJson,
                canBack, canUndo, canRedo);
}
void GlassAppMenu::publishImpl(QObject* publisher,
                               const QString& appId,
                               const QString& appName,
                               const QString& title,
                               const QString& menusJson,
                               bool canBack, bool canUndo, bool canRedo) {
    const QString id = appId.trimmed();
    if (id.isEmpty())
        return; // empty id can never be resigned or routed to
    // Publisher identity updates even on an identical payload:
    // the identical-check below must not leave the OLD window
    // as the resign owner after a same-app window switch. A
    // legacy token-less publish must not steal the token
    // either (the owning window could then never resign).
    if (publisher)
        m_publisher = publisher;
    // Identity compares once, reused below: the identical-payload
    // check and identityChanged each re-compared both strings on
    // every canUndo flip while typing.
    const bool sameId = id == m_appId;
    const bool sameName = appName == m_appName;
    if (m_published && sameId && sameName
            && title == m_lastTitle && menusJson == m_lastMenus
            && canBack == m_lastBack && canUndo == m_lastUndo
            && canRedo == m_lastRedo)
        return; // identical payload: no D-Bus, no signal storm
    if (!m_connected) {
        // Only latch on success: no session bus yet used to mark
        // connected forever and actions never arrived.
        m_connected = QDBusConnection::sessionBus().connect(
            kService, kPath, kService, kActionInvoked, this,
            SLOT(onShellAction(QString,QString)));
    }
    const bool identityChanged = !sameId || !sameName;
    if (!sameId) m_appId = id;
    if (!sameName) m_appName = appName;
    if (title != m_lastTitle) m_lastTitle = title;
    if (menusJson != m_lastMenus) m_lastMenus = menusJson;
    m_lastBack = canBack; m_lastUndo = canUndo; m_lastRedo = canRedo;
    m_published = true;
    if (identityChanged) emit changed();
    callShell(kSetFocused, {id, appName, title, menusJson,
                            canBack, canUndo, canRedo});
}

void GlassAppMenu::resignFocusedFrom(QObject* publisher) {
    if (!publisher || publisher != m_publisher)
        return; // a newer window owns the publish now
    resignFocused(m_appId);
}
void GlassAppMenu::resignFocused(const QString& appId) {
    if (!m_published || appId != m_appId)
        return; // never published / already resigned / a newer
                // window published since: no D-Bus interface
                // construction, no duplicate Clear, and a stale
                // resign cannot clear the current app's menus
    m_published = false;
    m_publisher.clear();
    // Clear identity: onShellAction matched the resigned appId
    // forever, and appId/appName properties stayed stale.
    m_appId.clear(); m_appName.clear();
    emit changed();
    callShell(kClearFocused, {appId});
}
