#include "glassappmenu.h"
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QFileInfo>
#include <QTimer>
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
// Same trusted-shell rule in both directions (MenuAction
// caller check + publish-side owner check): same uid, and
// the exe is the INSTALLED glass-shell -- basename alone
// let any same-uid ~/glass-shell copy pass. /usr or /opt.
bool trustedShellPid(int pid) {
    if (pid <= 0)
        return false;
    const QString exe = QFileInfo(
        QStringLiteral("/proc/%1/exe").arg(pid)).symLinkTarget();
    return QFileInfo(QStringLiteral("/proc/%1").arg(pid)).ownerId()
               == uint(::getuid())
        && QFileInfo(exe).fileName() == QLatin1String("glass-shell")
        && (exe.startsWith(QStringLiteral("/usr/"))
            || exe.startsWith(QStringLiteral("/opt/")));
}
// Bounded hold/retry while the shell name is absent or
// squatted: 20 attempts x 500 ms, then stop until the next
// publish or an owner change re-arms verification.
constexpr int kMaxVerifyAttempts = 20;
constexpr int kVerifyRetryMs = 500;
// Publisher-side payload bounds, mirroring the shell caps
// (focusedapp.cpp: appId 96, appName 128, title 512,
// menusJson 262144 dropped whole). Bounding here means an
// oversized menus tree degrades to the shell generic menus
// instead of the whole publish being silently dropped
// shell-side while m_published latches and identical
// republishes no-op; name/title are menu-bar display text,
// so bidi/control spoofing is stripped before store/send.
// Scan is bounded: only cap*4 chars are ever walked.
QString cleanDisplay(const QString& in, int cap) {
    const QString head = in.left(cap * 4);
    QString out;
    out.reserve(qMin(head.size(), cap));
    for (const QChar c : head) {
        const ushort u = c.unicode();
        if (u < 0x20 || (u >= 0x7f && u <= 0x9f)
                || (u >= 0x202a && u <= 0x202e)
                || (u >= 0x2066 && u <= 0x2069)
                || u == 0x200e || u == 0x200f || u == 0xfeff)
            continue;
        out.append(c);
        if (out.size() >= cap)
            break;
    }
    return out;
}
constexpr int kMaxMenusJson = 262144;
} // namespace

void GlassAppMenu::flushPendingToVerifiedShell() {
    if (!m_hasPending || m_verifiedShell.isEmpty())
        return;
    // Bare message to the verified UNIQUE name (no
    // QDBusInterface introspection round trip on the typing
    // path, and the recipient cannot change under us the
    // way the well-known name's owner could).
    QDBusMessage msg = QDBusMessage::createMethodCall(
        m_verifiedShell, kPath, kService, m_pendingMethod);
    msg.setArguments(m_pendingArgs);
    QDBusConnection::sessionBus().asyncCall(msg);
    m_hasPending = false;
    m_pendingMethod.clear();
    m_pendingArgs.clear();
}

void GlassAppMenu::scheduleVerifyRetry() {
    if (!m_hasPending || m_verifyAttempts >= kMaxVerifyAttempts)
        return; // held until next publish / owner change
    if (!m_retryTimer) {
        m_retryTimer = new QTimer(this);
        m_retryTimer->setSingleShot(true);
        connect(m_retryTimer, &QTimer::timeout, this,
                &GlassAppMenu::verifyAndFlush);
    }
    m_retryTimer->start(kVerifyRetryMs);
}

void GlassAppMenu::verifyAndFlush() {
    if (!m_hasPending || m_verifyInFlight)
        return;
    if (!m_verifiedShell.isEmpty()
            && trustedShellPid(m_verifiedShellPid)) {
        flushPendingToVerifiedShell();
        return;
    }
    m_verifiedShell.clear();
    m_verifiedShellPid = 0;
    m_verifyInFlight = true;
    ++m_verifyAttempts;
    const int generation = m_verifyGeneration;
    QDBusMessage query = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.DBus"),
        QStringLiteral("/org/freedesktop/DBus"),
        QStringLiteral("org.freedesktop.DBus"),
        QStringLiteral("GetNameOwner"));
    query << kService;
    auto* watcher = new QDBusPendingCallWatcher(
        QDBusConnection::sessionBus().asyncCall(query, 2000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, watcher, generation] {
        watcher->deleteLater();
        if (generation != m_verifyGeneration) {
            // Owner changed mid-verify: this result names the
            // OLD owner (dead or squatter). Never flush to it;
            // re-verify the current owner, payload still held.
            m_verifyInFlight = false;
            verifyAndFlush();
            return;
        }
        const QString unique =
            !watcher->isError()
                    && !watcher->reply().arguments().isEmpty()
                ? watcher->reply().arguments().at(0).toString()
                : QString();
        if (unique.isEmpty()) {
            m_verifyInFlight = false;
            scheduleVerifyRetry(); // shell not up yet: hold
            return;
        }
        QDBusMessage pidQuery = QDBusMessage::createMethodCall(
            QStringLiteral("org.freedesktop.DBus"),
            QStringLiteral("/org/freedesktop/DBus"),
            QStringLiteral("org.freedesktop.DBus"),
            QStringLiteral("GetConnectionUnixProcessID"));
        pidQuery << unique;
        auto* pidWatcher = new QDBusPendingCallWatcher(
            QDBusConnection::sessionBus().asyncCall(pidQuery, 2000),
            this);
        connect(pidWatcher, &QDBusPendingCallWatcher::finished,
                this, [this, pidWatcher, unique, generation] {
            pidWatcher->deleteLater();
            m_verifyInFlight = false;
            if (generation != m_verifyGeneration) {
                verifyAndFlush(); // owner changed mid-verify
                return;
            }
            const int pid =
                !pidWatcher->isError()
                        && !pidWatcher->reply().arguments().isEmpty()
                    ? int(pidWatcher->reply().arguments().at(0)
                              .toUInt())
                    : 0;
            if (!trustedShellPid(pid)) {
                // Squatter (or unverifiable owner): the held
                // payload is NEVER sent to it.
                scheduleVerifyRetry();
                return;
            }
            m_verifiedShell = unique;
            m_verifiedShellPid = pid;
            flushPendingToVerifiedShell();
        });
    });
}

void GlassAppMenu::onShellNameOwnerChanged(const QString& name,
                                           const QString&,
                                           const QString&) {
    if (name != kService)
        return;
    ++m_verifyGeneration; // invalidate in-flight verification
    m_verifiedShell.clear();
    m_verifiedShellPid = 0;
    if (!m_hasPending && m_published
            && m_lastMethod == kSetFocused) {
        // Shell restarted under a new owner: it never saw
        // our publish, so re-send the live payload (after
        // verifying the new owner is really the shell).
        m_pendingMethod = m_lastMethod;
        m_pendingArgs = m_lastArgs;
        m_hasPending = true;
    }
    if (m_hasPending) {
        m_verifyAttempts = 0;
        verifyAndFlush();
    }
}

void GlassAppMenu::sendToShell(const QString& method,
                               const QVariantList& args) {
    const bool wasPending = m_hasPending;
    m_lastMethod = method;
    m_lastArgs = args;
    m_pendingMethod = method;
    m_pendingArgs = args;
    m_hasPending = true;
    // Only a fresh held payload re-arms the bounded verify
    // budget: resetting on every canUndo flip while typing
    // made the 20-attempt bound unreachable and issued a
    // GetNameOwner query per keystroke while the shell was
    // absent/squatted. While a retry is scheduled (or the
    // budget is spent) the latest payload simply stays held;
    // the timer / next owner change drives verification.
    if (!wasPending)
        m_verifyAttempts = 0;
    if (!m_ownerWatch) {
        m_ownerWatch = QDBusConnection::sessionBus().connect(
            QStringLiteral("org.freedesktop.DBus"),
            QStringLiteral("/org/freedesktop/DBus"),
            QStringLiteral("org.freedesktop.DBus"),
            QStringLiteral("NameOwnerChanged"), this,
            SLOT(onShellNameOwnerChanged(QString,QString,QString)));
    }
    if (m_retryTimer && m_retryTimer->isActive())
        return;
    if (wasPending && m_verifyAttempts >= kMaxVerifyAttempts)
        return; // held until owner change re-arms
    verifyAndFlush();
}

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
    if (id.isEmpty() || id.size() > 96)
        return; // empty/oversized id: shell rejects >96 whole,
                // so never latch it as published identity
    const QString name = cleanDisplay(appName, 128);
    const QString cleanTitle = cleanDisplay(title, 512);
    const QString menus = menusJson.size() > kMaxMenusJson
        ? QString() : menusJson; // generic menus, publish lands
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
    const bool sameName = name == m_appName;
    if (m_published && sameId && sameName
            && cleanTitle == m_lastTitle && menus == m_lastMenus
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
    if (!sameName) m_appName = name;
    if (cleanTitle != m_lastTitle) m_lastTitle = cleanTitle;
    if (menus != m_lastMenus) m_lastMenus = menus;
    m_lastBack = canBack; m_lastUndo = canUndo; m_lastRedo = canRedo;
    m_published = true;
    if (identityChanged) emit changed();
    sendToShell(kSetFocused, {id, name, cleanTitle, menus,
                            canBack, canUndo, canRedo});
}

void GlassAppMenu::invokeTile(const QString& zone) {
    if (zone.isEmpty() || zone.size() > 32)
        return; // zone ids are short prototype names
    // Direct to the verified shell owner when known (a tile
    // click must not replace a held publish in sendToShell's
    // latest-wins slot); otherwise the verified-send path.
    if (!m_verifiedShell.isEmpty()
            && trustedShellPid(m_verifiedShellPid)) {
        QDBusMessage msg = QDBusMessage::createMethodCall(
            m_verifiedShell, kPath, kService,
            QStringLiteral("InvokeTileAction"));
        msg << zone;
        QDBusConnection::sessionBus().asyncCall(msg);
        return;
    }
    sendToShell(QStringLiteral("InvokeTileAction"), {zone});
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
    sendToShell(kClearFocused, {appId});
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
        // Re-validate on EVERY call, cache hit included (pid
        // reuse must not inherit trust): trustedShellPid is
        // the same uid + installed-exe rule the publish side
        // applies to the ShellMenu name owner.
        if (trustedShellPid(pid))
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
