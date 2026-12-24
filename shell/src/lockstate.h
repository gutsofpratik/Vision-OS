#pragma once
// Fail-closed lock state, shared by glass-shell, glass-lockguard
// and the session supervisor script. Pure policy + marker IO in
// one header (surfaces.h pattern) so the consumer harness can pin
// it without a compositor.
//
// Why a marker file: the lock surface lives in the shell
// process, so a shell crash used to take the lock with it -- the
// supervisor restarted the shell UNLOCKED after a 1-4 s sleep,
// desktop and app windows exposed the whole time (fail-open).
// Now locking first persists "this session is locked" in
// $XDG_RUNTIME_DIR (per-session tmpfs, cleared at logout):
//   * a restarted shell reads the marker (or logind LockedHint)
//     and starts locked, before its first frame;
//   * glass-lockguard (separate process) covers every output
//     with an opaque surface while the marker exists and the
//     shell has not yet re-mapped its lock surfaces, so the
//     crash/restart window shows black, never the desktop;
//   * only PAM success in the shell clears the marker. A crash
//     during the unlock fade after PAM success therefore
//     restarts unlocked -- correct, the user authenticated.
// Marker body, one key=value per line:
//   state=locked|locked-ready   (ready: lock surfaces mapped)
//   pid=<shell pid that wrote it>
//   session=<XDG_SESSION_ID>    (stale markers from another
//                                session of the same user, whose
//                                runtime dir outlived it, are
//                                ignored when ids are known)
//   outputs=<name,...>          (outputs whose lock surface
//                                had presented when ready was
//                                written; the guard re-checks
//                                its own output list against
//                                this, so a hotplug the shell
//                                never handled -- hung-but-alive
//                                -- still gets covered)
#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QString>
#include <QStringList>
#include <QVector>
#ifdef __linux__
#include <csignal>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace GlassLock {

struct Marker {
    bool present = false; // file exists and parses as ours
    bool ready = false;   // lock surfaces mapped by pid
    qint64 pid = 0;
    QString session;
    QStringList outputs; // proven-presented outputs at ready
};

inline QString runtimeDir() {
    // Read the environment on every call (no cache): the harness
    // points XDG_RUNTIME_DIR at a throwaway dir per case, and a
    // session's runtime dir never moves in production anyway.
    return QString::fromLocal8Bit(qgetenv("XDG_RUNTIME_DIR"));
}
inline QString markerPath() {
    const QString dir = runtimeDir();
    return dir.isEmpty() ? QString()
                         : dir + QStringLiteral("/glass-lock-state");
}
inline QString shellPidPath() {
    const QString dir = runtimeDir();
    return dir.isEmpty() ? QString()
                         : dir + QStringLiteral("/glass-shell.pid");
}
// Intentional session end (logout fallback): the supervisor
// restarts the shell on ANY exit -- crash, hang-kill, even a
// clean rc=0 (Qt quitOnLastWindowClosed / QML Qt.quit used to
// end the KWin session = black screen, no restart, Pratik VM
// Dec 20) -- EXCEPT when this marker exists, written only by
// the logout fallback right before it quits on purpose.
// Supervisor removes it before every shell launch, so only a
// marker from the current run counts.
inline QString sessionEndPath() {
    const QString dir = runtimeDir();
    return dir.isEmpty() ? QString()
                         : dir + QStringLiteral("/glass-session-end");
}
inline void removeNonRegularMarkerEntry(const QString& path);
inline bool markSessionEnd() {
    const QString path = sessionEndPath();
    if (path.isEmpty()) return false;
    removeNonRegularMarkerEntry(path);
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    const QByteArray body = "logout\n";
    return f.write(body) == body.size() && f.commit();
}
// Crash-loop marker: written by the supervisor when the shell
// crashes 8 times rapidly (desktop/black flashing loop). The
// guard covers every output and paints this message instead
// of flashing; the supervisor retries slowly and clears the
// marker once a shell ticks stably for 60 s. Body is the
// plain message itself, nothing else to parse or trust.
inline QString crashLoopPath() {
    const QString dir = runtimeDir();
    return dir.isEmpty() ? QString()
                         : dir + QStringLiteral("/glass-crash-loop");
}
// Security batch471: every marker file lives in the per-user
// runtime dir, so any same-uid process can plant a FIFO (or a
// link to a device) at its path. A plain QFile::open blocks
// forever on a FIFO: the guard's 200 ms poll, the shell's 1 s
// re-assert and lockRecoveryNeeded at startup all hang, the
// cover never maps -- fail-open. Judge the opened fd instead:
// O_NONBLOCK open, fstat must say regular file, bounded read.
// `exists` is lstat-based, so a dangling link or FIFO still
// counts as a marker being there (fail closed, below).
struct BoundedMarkerRead {
    bool exists = false; // lstat saw an entry at the path
    bool ok = false;     // regular file, body read (bounded)
    QByteArray body;
};
inline BoundedMarkerRead readBoundedMarkerFile(const QString& path,
                                               qint64 cap) {
    BoundedMarkerRead out;
    if (path.isEmpty()) return out;
#ifdef __linux__
    struct stat lst {};
    if (::lstat(path.toLocal8Bit().constData(), &lst) != 0)
        return out;
    out.exists = true;
    const int fd = ::open(path.toLocal8Bit().constData(),
                          O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return out;
    struct stat st {};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        ::close(fd);
        return out;
    }
    while (out.body.size() < cap) {
        char buf[1024];
        const qint64 want = qMin<qint64>(sizeof(buf),
                                         cap - out.body.size());
        const ssize_t n = ::read(fd, buf, size_t(want));
        if (n < 0) { ::close(fd); return out; }
        if (n == 0) break;
        out.body.append(buf, int(n));
    }
    ::close(fd);
    out.ok = true;
    return out;
#else
    QFileInfo fi(path);
    out.exists = fi.exists() || fi.isSymLink();
    if (!fi.isFile()) return out;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return out;
    out.body = f.read(cap);
    out.ok = true;
    return out;
#endif
}
// A planted link/FIFO at a marker path must never be written
// through: QSaveFile's fallback writes through a dangling
// link, truncating its target. Remove any non-regular entry
// first (the entry itself, never its target); the atomic
// rename then lands a fresh regular marker.
inline void removeNonRegularMarkerEntry(const QString& path) {
#ifdef __linux__
    struct stat lst {};
    if (::lstat(path.toLocal8Bit().constData(), &lst) == 0
            && !S_ISREG(lst.st_mode))
        ::unlink(path.toLocal8Bit().constData());
#else
    const QFileInfo fi(path);
    if (fi.isSymLink()) QFile::remove(path);
#endif
}
// Security batch31 P2: the marker lives in the per-user
// runtime dir, so ANY same-uid process can write it (or plant
// it as a symlink to a readable file) -- painting its raw
// bytes on the exclusive-keyboard guard cover would let a
// same-uid process put arbitrary phishing text, or the head
// of a private file, on the trusted cover. Accept ONLY the
// supervisor's exact template and return a canonical message
// rebuilt from the parsed count/reason/locked fields; raw
// marker bytes are never displayed. A spoofed valid template
// can still force the generic cover (same-uid DoS, the same
// accepted residual as the lock marker itself), but it
// cannot choose the words.
inline QString parseCrashLoop(const QByteArray& body) {
    const QString text =
        QString::fromUtf8(body.left(512)).trimmed();
    const QString prefix = QStringLiteral(
        "Vision shell keeps crashing (");
    // Pause wording: "5 minutes" at the 300 s default, or
    // "<N> seconds" when GLASS_SHELL_BREAKER_SECS overrides
    // (clamped 2..900 by the supervisor).
    const QString middleHead = QStringLiteral(
        " Restarting is paused for ");
    const QString middleTail = QStringLiteral(
        " so the screen stops flashing; it will retry "
        "on its own.");
    const QString lockedNote = QStringLiteral(
        " Your session stays locked meanwhile.");
    const QString suffix = QStringLiteral(
        " If this keeps happening, restart the computer.");
    if (!text.startsWith(prefix) || !text.endsWith(suffix))
        return QString();
    QString rest = text.mid(prefix.size(),
                            text.size() - prefix.size()
                                - suffix.size());
    bool locked = false;
    if (rest.endsWith(lockedNote)) {
        locked = true;
        rest.chop(lockedNote.size());
    }
    if (!rest.endsWith(middleTail)) return QString();
    rest.chop(middleTail.size());
    const int pauseAt = rest.lastIndexOf(middleHead);
    if (pauseAt <= 0) return QString();
    const QString pause = rest.mid(pauseAt + middleHead.size());
    rest.chop(rest.size() - pauseAt);
    QString canonicalPause;
    if (pause == QStringLiteral("5 minutes")) {
        canonicalPause = pause;
    } else if (pause.endsWith(QStringLiteral(" seconds"))) {
        bool pauseOk = false;
        const QString numText = pause.left(pause.size() - 8);
        const int num = numText.toInt(&pauseOk);
        if (!pauseOk || num < 2 || num > 900 || num == 300
            || QString::number(num) != numText)
            return QString();
        canonicalPause = QString::number(num)
            + QStringLiteral(" seconds");
    } else {
        return QString();
    }
    // rest is now "<count> times, last: <reason>)."
    const QString timesMark = QStringLiteral(" times, last: ");
    const int at = rest.indexOf(timesMark);
    if (at <= 0 || !rest.endsWith(QStringLiteral(").")))
        return QString();
    const QString countText = rest.left(at);
    const QString reason = rest.mid(
        at + timesMark.size(),
        rest.size() - at - timesMark.size() - 2);
    bool ok = false;
    const int count = countText.toInt(&ok);
    // The supervisor trips the breaker at 8; a smaller count
    // is not a message it ever writes.
    if (!ok || count < 8 || count > 999999
        || QString::number(count) != countText)
        return QString();
    QString canonicalReason;
    if (reason == QStringLiteral("hang (watchdog kill)")) {
        canonicalReason = reason;
    } else if (reason.startsWith(QStringLiteral("rc="))
               || reason.startsWith(QStringLiteral("signal "))) {
        const bool isRc =
            reason.startsWith(QStringLiteral("rc="));
        const QString numText =
            reason.mid(isRc ? 3 : 7);
        const int num = numText.toInt(&ok);
        if (!ok || num < 1 || num > 128
            || QString::number(num) != numText)
            return QString();
        canonicalReason = (isRc ? QStringLiteral("rc=")
                                : QStringLiteral("signal "))
            + QString::number(num);
    } else {
        return QString();
    }
    return prefix + QString::number(count) + timesMark
        + canonicalReason + QStringLiteral(").") + middleHead
        + canonicalPause + middleTail
        + (locked ? lockedNote : QString()) + suffix;
}
inline QString readCrashLoop() {
    const BoundedMarkerRead r =
        readBoundedMarkerFile(crashLoopPath(), 512);
    return r.ok ? parseCrashLoop(r.body) : QString();
}

inline QString currentSession() {
    return QString::fromLocal8Bit(qgetenv("XDG_SESSION_ID"));
}

inline Marker parseMarker(const QByteArray& body) {
    Marker m;
    for (const QByteArray& line : body.split('\n')) {
        const int eq = line.indexOf('=');
        if (eq <= 0) continue;
        const QByteArray key = line.left(eq).trimmed();
        const QByteArray val = line.mid(eq + 1).trimmed();
        if (key == "state") {
            if (val == "locked" || val == "locked-ready") {
                m.present = true;
                m.ready = val == "locked-ready";
            }
        } else if (key == "pid") {
            m.pid = val.toLongLong();
        } else if (key == "session") {
            m.session = QString::fromUtf8(val);
        } else if (key == "outputs") {
            m.outputs = QString::fromUtf8(val).split(
                QLatin1Char(','), Qt::SkipEmptyParts);
        }
    }
    return m;
}

inline Marker readMarker() {
    const BoundedMarkerRead r =
        readBoundedMarkerFile(markerPath(), 4096);
    if (!r.exists) return {};
    // Security batch471: an entry exists but is not a readable
    // regular marker (FIFO, dangling/device link, garbage) --
    // that is tampering or corruption of the lock record, so
    // fail closed: locked, not ready, no invented pid/session.
    // The shell's re-assert self-heals it (clear when unlocked,
    // rewrite when locked); a valid marker is unaffected.
    if (!r.ok) {
        Marker m;
        m.present = true;
        return m;
    }
    Marker m = parseMarker(r.body);
    if (!m.present) {
        // No valid state line: keep nothing it claimed.
        Marker closed;
        closed.present = true;
        return closed;
    }
    return m;
}

// A marker from another logind session must not lock this one
// (runtime dir is per-user, not per-session). Unknown on either
// side = honour it: fail closed beats a guessed unlock.
inline bool markerApplies(const Marker& m, const QString& session) {
    return m.present
        && (m.session.isEmpty() || session.isEmpty()
            || m.session == session);
}

inline bool writeMarker(bool ready, qint64 pid,
                        const QString& session,
                        const QStringList& outputs = {}) {
    const QString path = markerPath();
    if (path.isEmpty()) return false;
    removeNonRegularMarkerEntry(path);
    QSaveFile f(path); // atomic replace: guard never reads a torn state
    if (!f.open(QIODevice::WriteOnly)) return false;
    // Connector names carry no comma/newline; strip both so a
    // crafted name can never forge extra marker keys.
    QStringList clean;
    for (QString name : outputs) {
        name.remove(QLatin1Char(',')).remove(QLatin1Char('\n'));
        if (!name.isEmpty()) clean << name;
    }
    const QByteArray body = QByteArray("state=")
        + (ready ? "locked-ready" : "locked")
        + "\npid=" + QByteArray::number(pid)
        + "\nsession=" + session.toUtf8()
        + "\noutputs=" + clean.join(QLatin1Char(',')).toUtf8()
        + "\n";
    return f.write(body) == body.size() && f.commit();
}

inline bool clearMarker() {
    const QString path = markerPath();
    return path.isEmpty() || QFile::remove(path)
        || !QFile::exists(path);
}

// Shell startup decision: restart INTO the lock when the marker
// or logind says the session was locked. Deliberately not gated
// on PAM availability: a build without PAM cannot unlock, but
// starting unlocked would expose the session the marker says is
// locked -- fail closed, recovery is a fresh login.
inline bool startLocked(bool marker, bool logindLockedHint) {
    return marker || logindLockedHint;
}

// Guard cover decision: cover every output while locked and the
// shell's own lock surfaces are not confirmed mapped by the
// CURRENT shell process. ready+same pid+alive is the only
// uncovered locked state; a dead shell, a restarted shell that
// has not re-mapped yet, or a stale ready from a previous pid
// all stay covered.
inline bool coverNeeded(const Marker& m, const QString& session,
                        qint64 shellPid, bool shellAlive) {
    if (!markerApplies(m, session)) return false;
    return !(m.ready && shellAlive && m.pid != 0
             && m.pid == shellPid);
}
// Guard-side output check (security batch30 P2): ready was
// proven for m.outputs only. Downgrading on hotplug used to
// depend on the shell handling screenAdded; a hung-but-alive
// shell never downgrades, so a newly plugged output stayed
// uncovered with no lock surface. The guard compares its OWN
// current outputs against the proven set: any current output
// outside it (incl. a legacy ready marker with no outputs
// line) keeps the cover mapped until the shell re-proves.
// Removed outputs simply leave the current set -- the rest
// stay proven, no wedge. No auth/input path is added.
inline bool coverNeeded(const Marker& m, const QString& session,
                        qint64 shellPid, bool shellAlive,
                        const QStringList& currentOutputs) {
    if (coverNeeded(m, session, shellPid, shellAlive))
        return true;
    if (!markerApplies(m, session)) return false;
    // Security batch32 P2: proof is keyed by output NAME, so
    // an empty or duplicated current name cannot prove that
    // every physical output presented (one presented "DP-1"
    // would vouch for a second, unpresented "DP-1"). Fail
    // closed; connector names are unique on real KWin.
    for (int i = 0; i < currentOutputs.size(); ++i) {
        const QString& name = currentOutputs.at(i);
        if (name.isEmpty() || !m.outputs.contains(name)
            || currentOutputs.indexOf(name) != i)
            return true;
    }
    return false;
}

// Lock-ready proof (security P2-2): the marker may upgrade to
// locked-ready -- letting the guard unmap -- only when EVERY
// current output's lock surface has actually presented a frame
// (QQuickWindow::frameSwapped on that output, reported per
// output by LockScreen.qml). The old proof was one Qt.callLater
// after the locked flip: a frame was assumed mapped, so a
// surface that failed to map (output race, layer-shell refusal)
// left that output uncovered once the guard unmapped. Empty
// output list is NOT proof (nothing presented anywhere; an
// output appearing later must present first), and proof for an
// output that is no longer present counts for nothing.
inline bool lockReadyProven(const QStringList& allOutputs,
                           const QStringList& presentedOutputs) {
    if (allOutputs.isEmpty()) return false;
    for (int i = 0; i < allOutputs.size(); ++i) {
        const QString& name = allOutputs.at(i);
        // Empty/duplicate names cannot carry per-output
        // proof (batch32 P2, mirrors coverNeeded above).
        if (name.isEmpty() || allOutputs.indexOf(name) != i
            || !presentedOutputs.contains(name))
            return false;
    }
    return true;
}

// Marker re-assertion (backend batch34, same-uid cover-DoS
// residual narrowed): the marker lives in the per-user runtime
// dir, so any same-uid process can drop a valid-template
// "locked" marker while the session is unlocked and the guard
// covers every output with exclusive keyboard -- permanently,
// because nothing re-checked it. The shell is authoritative
// for its own lock state, so it re-asserts once a second:
// unlocked, a marker claiming THIS session (or this pid) is
// stale/spoofed and is cleared; a marker for another session
// is never touched (that session may really be locked).
// Locked, a missing or foreign-pid marker is rewritten
// not-ready and presented proof re-upgrades it, so deleting
// or replacing the marker cannot strand a crash restart
// unlocked. A same-uid process rewriting in a loop can still
// fight the re-assertion (accepted residual; only a
// privileged marker writer closes that), but a one-shot
// spoof now self-heals within a second instead of covering
// the desktop until logout.
inline bool staleUnlockedMarker(const Marker& m,
                                const QString& session,
                                qint64 ownPid) {
    if (!m.present) return false;
    if (ownPid != 0 && m.pid == ownPid) return true;
    // Security batch35: an EMPTY marker session applies to
    // every session (markerApplies), so a spoof that simply
    // omits the session line covered this unlocked desktop
    // forever -- the batch34 check only cleared an exact
    // session match. When our session is known, an
    // empty-session marker is ours to clear (a genuinely
    // locked owner re-asserts within a second); a marker
    // naming a DIFFERENT session is still never touched.
    // Our session unknown: cannot tell, fail closed as before.
    return !session.isEmpty()
        && (m.session.isEmpty() || m.session == session);
}
inline bool lockMarkerNeedsRewrite(const Marker& m,
                                   const QString& session,
                                   qint64 ownPid) {
    if (!m.present) return true;
    if (m.pid != ownPid) return true;
    // Exact session when known, empty included (batch35):
    // normalise an empty-session marker to this session so
    // it cannot apply to (or be cleared by) another session.
    return !session.isEmpty() && m.session != session;
}

// Multi-output coverage: outputs that still need a lock/cover
// surface. Hotplug while locked lands here -- the new output is
// in `all` but not in `covered`, so it gets a surface before
// anything else can paint on it. Unlocked needs nothing.
inline QStringList uncoveredOutputs(const QStringList& all,
                                    const QStringList& covered,
                                    bool locked) {
    QStringList out;
    if (!locked) return out;
    for (const QString& name : all)
        if (!covered.contains(name)) out.append(name);
    return out;
}

// Logout session-id resolution (pure, harness-pinned).
// Root cause of "logout par lockscreen aa hi nahi rahi"
// (Pratik, Dec 20 2026): the menu ran a detached
// `loginctl terminate-session self`, but "self" is a special
// id ONLY for show-session/session-status -- terminate-session
// takes a real session id (or an empty string), so logind
// rejected it ("No session 'self' known"), the detached
// failure was invisible, and logout silently did nothing:
// no greeter, no lock screen, desktop stayed. "auto" is the
// D-Bus object-path alias, likewise not a session id. Never
// hand either to TerminateSession.
inline bool validLogoutSessionId(const QString& id) {
    const QString t = id.trimmed();
    return !t.isEmpty() && t != QStringLiteral("self")
        && t != QStringLiteral("auto");
}
// $XDG_SESSION_ID (set by SDDM/logind for the session leader
// and inherited by the shell) wins; the logind D-Bus lookup
// (GetSessionByPID / session/auto Id) is the fallback when
// the environment was scrubbed. Empty = no id known, caller
// must use its session-ending fallback, never guess.
inline QString pickLogoutSessionId(const QString& envId,
                                   const QString& dbusId) {
    if (validLogoutSessionId(envId)) return envId.trimmed();
    if (validLogoutSessionId(dbusId)) return dbusId.trimmed();
    return QString();
}
// `passwd -S <user>` status field: NP = no password (the
// live session's passwordless account), P = password set,
// L = locked. Only NP may submit an empty lock password to
// PAM (Arch system-auth pam_unix nullok then unlocks); for
// a passworded account an empty Enter must not spend a
// PAM/faillock attempt.
inline bool passwdStatusPasswordless(const QString& out) {
    const QStringList fields = out.trimmed().split(
        QLatin1Char(' '), Qt::SkipEmptyParts);
    return fields.size() >= 2
        && fields.at(1) == QStringLiteral("NP");
}

#ifdef __linux__
// True when pid is a live glass-shell (not the guard, not a
// recycled pid now running something else). cmdline check is
// what makes pid reuse safe enough for the cover decision.
inline bool shellProcessAlive(qint64 pid) {
    if (pid <= 1 || ::kill(pid_t(pid), 0) != 0) return false;
    QFile f(QStringLiteral("/proc/%1/cmdline").arg(pid));
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray cmd = f.read(4096);
    return cmd.contains("glass-shell")
        && !cmd.contains("glass-lockguard");
}
inline qint64 readShellPid() {
    const BoundedMarkerRead r =
        readBoundedMarkerFile(shellPidPath(), 64);
    return r.ok ? r.body.trimmed().toLongLong() : 0;
}
#endif

} // namespace GlassLock
