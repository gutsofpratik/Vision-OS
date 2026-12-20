#include "glassappmenu.h"
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QFileInfo>
#include <unistd.h>
namespace {
// D-Bus names as statics: publishFocused runs per canUndo flip
// while typing and re-allocated these literals every call.
const QString kService = QStringLiteral("org.glassos.ShellMenu");
const QString kPath = QStringLiteral("/org/glassos/ShellMenu");
const QString kSetFocused = QStringLiteral("SetFocusedApp");
const QString kClearFocused = QStringLiteral("ClearFocusedApp");
}

GlassAppMenu::GlassAppMenu(QObject* parent) : QObject(parent) {
    // No D-Bus hookup here: the singleton is created when QML first
    // references it, but shell actions can only arrive after this
    // app publishes itself -- register lazily in publishFocused so
    // a never-publishing process exports nothing on the bus.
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
    if (!m_registered) {
        // Only latch on success: no session bus yet used to mark
        // registered forever and actions never arrived.
        QDBusConnection bus = QDBusConnection::sessionBus();
        // Directed click dispatch target (see MenuAction): the
        // shell calls this exact connection, which it verified
        // as the focused publisher, and MenuAction in turn
        // verifies the caller is the installed glass-shell.
        // There is deliberately NO broadcast ActionInvoked
        // listener: whoever squats the org.glassos.ShellMenu
        // well-known name before the shell starts could
        // otherwise broadcast close/undo/any verb to every
        // Glass app with no sender credential check at all,
        // bypassing the directed-path hardening entirely.
        m_registered = bus.registerObject(
            QStringLiteral("/org/glassos/AppMenu"), this,
            QDBusConnection::ExportAllSlots);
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

void GlassAppMenu::MenuAction(const QString& appId,
                              const QString& actionId) {
    if (!calledFromDBus()) { onShellAction(appId, actionId); return; }
    // Only the shell may dispatch menu clicks: same-user peer
    // credentials from the bus daemon, and the sender process
    // must be the glass-shell binary. Async credential query:
    // a synchronous one inside a D-Bus slot deadlocks Qt.
    const QDBusMessage msg = message();
    const QString sender = msg.service();
    setDelayedReply(true);
    auto deliver = [this, msg, appId, actionId](int pid) {
        // Re-validate on EVERY call, cache hit included: uid
        // from /proc owner (pid reuse must not inherit trust)
        // and the exe must be the INSTALLED glass-shell --
        // basename alone let any same-uid ~/glass-shell copy
        // dispatch menu verbs. Same trusted-path rule the
        // shell side applies to KWin (isKwinExe): /usr or /opt.
        const QString exe = pid > 0 ? QFileInfo(
            QStringLiteral("/proc/%1/exe").arg(pid)).symLinkTarget()
            : QString();
        const bool trustedShell =
            pid > 0
            && QFileInfo(QStringLiteral("/proc/%1").arg(pid)).ownerId()
                   == uint(::getuid())
            && QFileInfo(exe).fileName() == QLatin1String("glass-shell")
            && (exe.startsWith(QStringLiteral("/usr/"))
                || exe.startsWith(QStringLiteral("/opt/")));
        if (trustedShell)
            onShellAction(appId, actionId);
        QDBusConnection::sessionBus().send(msg.createReply());
    };
    const int cached = m_shellPids.value(sender, 0);
    if (cached > 0) { deliver(cached); return; }
    QDBusMessage query = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.DBus"),
        QStringLiteral("/org/freedesktop/DBus"),
        QStringLiteral("org.freedesktop.DBus"),
        QStringLiteral("GetConnectionUnixProcessID"));
    query << sender;
    auto* watcher = new QDBusPendingCallWatcher(
        QDBusConnection::sessionBus().asyncCall(query, 2000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, watcher, sender, deliver] {
        watcher->deleteLater();
        int pid = 0;
        if (!watcher->isError()
            && !watcher->reply().arguments().isEmpty()) {
            const int candidate =
                int(watcher->reply().arguments().at(0).toUInt());
            if (candidate > 0
                && QFileInfo(QStringLiteral("/proc/%1").arg(candidate))
                           .ownerId()
                       == uint(::getuid()))
                pid = candidate;
        }
        if (pid > 0) {
            if (m_shellPids.size() >= 64) m_shellPids.clear();
            m_shellPids.insert(sender, pid);
        }
        deliver(pid);
    });
}
