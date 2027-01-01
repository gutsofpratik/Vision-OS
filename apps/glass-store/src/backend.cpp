#include "backend.h"
#include "permedit.h"
#include "fulldiskprivacy.h"
#include "compatroute.h"
#include "waydroidstate.h"
#include "installgate.h"
#include "trustedexe.h"
#include "storeqa.h"
#include <QSysInfo>
#include <QFutureWatcher>
#include <QtConcurrentRun>
#include <QDir>
#include <QFile>
#include <QDirIterator>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <QSettings>
#include <QUrl>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInformation>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include "storecatalog.h"
#include <QSet>

static bool safeId(const QString& v) {
    static const QRegularExpression safe(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._+@-]*$"));
    return safe.match(v).hasMatch();
}
// pkexec/pacman/flatpak (and every tool handed to pkexec) resolve
// only in trusted system dirs — never PATH (see trustedexe.h).
using StoreTrusted::applyCallerEnv;
using StoreTrusted::isTrustedExePath;
using StoreTrusted::pinAurHelperHome;
using StoreTrusted::sanitizedPkexecEnv;
using StoreTrusted::sanitizedToolEnv;
using StoreTrusted::stripAurConfigRedirect;
using StoreTrusted::stripAurCacheRedirect;
using StoreTrusted::stripFlatpakRedirect;
using StoreTrusted::trustedExe;
static QString pkexecPath() { return trustedExe(QStringLiteral("pkexec")); }
static QString humanSize(qint64 n) {
    if (n < 1024) return QStringLiteral("%1 B").arg(n);
    if (n < 1024 * 1024) return QStringLiteral("%1 KB").arg(n / 1024);
    if (n < 1024LL * 1024 * 1024) return QStringLiteral("%1 MB").arg(n / (1024 * 1024));
    return QStringLiteral("%1 GB").arg(QString::number(n / 1073741824.0, 'f', 1));
}
static QSettings storeSettings() {
    return QSettings(QStringLiteral("GlassOS"), QStringLiteral("glass-store"));
}
// Settings > Apps download-policy prefs live in the shared store
// (customize/<row-key> in QSettings("GlassOS","glass-ui")); the
// Settings-local fallback mirrors SettingsBackend::sharedGet's
// migration for choices saved before the shared store existed.
static bool sharedPrefBool(const QString& rowKey, bool fallback) {
    const QVariant v = QSettings(QStringLiteral("GlassOS"),
                                 QStringLiteral("glass-ui"))
        .value(QStringLiteral("customize/") + rowKey);
    if (v.isValid()) return v.toBool();
    return QSettings(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-settings"))
        .value(QStringLiteral("glass-settings-team1/") + rowKey,
               fallback).toBool();
}
// Security batch955: Settings Privacy > App Management master
// switch. App Management has no portal table, so Settings
// enforces OFF against nothing (saved choice only); native
// Store never read the switch, so install/remove/update,
// local-file routing, source add/remove, permission edits,
// queued retries and the weekly offload-unused uninstall
// timer all still ran. Mirror Settings' privacyMasterOn()
// exactly via sharedPrefBool (shared store first, legacy
// Settings-local copy second, default on). Browse/search/
// launch/update-check and System Update are not app
// management and stay available (updates never stopped).
static bool appManagementMasterOn() {
    return sharedPrefBool(
        QStringLiteral(
            "privacy-cap-allow-apps-to-request-app-app-management"),
        true);
}
static const QString kAppManagementOffNote = QStringLiteral(
    "App Management is off in Settings, so Store can't install, "
    "remove or update apps. Turn it on in Settings, under "
    "Privacy, then try again. Nothing was changed.");
// Short synchronous capture for nmcli/systemctl probes (install
// clicks and startup reconcile only; never the streamed job proc).
static bool runCaptureSync(const QString& exe, const QStringList& args,
                           QString& out, QString& err, int timeoutMs = 4000) {
    QProcess proc;
    proc.setProcessEnvironment(sanitizedToolEnv());
    proc.start(exe, args);
    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill(); proc.waitForFinished(1000);
        err = QStringLiteral("%1 timed out").arg(exe);
        return false;
    }
    out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
    return proc.exitStatus() == QProcess::NormalExit
        && proc.exitCode() == 0;
}
// Flatpak jobs get the sanitized env minus installation
// redirects (batch86, see trustedexe.h stripFlatpakRedirect).
static QProcessEnvironment sanitizedFlatpakEnv() {
    QProcessEnvironment e = sanitizedToolEnv();
    stripFlatpakRedirect(e);
    return e;
}
// Routed AppImage/ELF binaries launch detached with the same
// sanitized env as every other Store process (batch 11): the
// static QProcess::startDetached(path) inherited the full
// session env, so LD_PRELOAD hooks and a shadow-first PATH
// reached a foreign binary the user just routed.
static bool startDetachedSanitized(const QString& path) {
    QProcess proc;
    proc.setProgram(path);
    proc.setProcessEnvironment(sanitizedToolEnv());
    return proc.startDetached();
}
// nmcli terse mode escapes ':' and '\\' inside fields.
static QString nmcliUnescape(const QString& v) {
    QString out;
    for (int i = 0; i < v.size(); ++i) {
        if (v[i] == QLatin1Char('\\') && i + 1 < v.size()) ++i;
        out += v[i];
    }
    return out;
}
// Source-labelled row helpers: update lists mix Arch / AUR / Flatpak
// rows, and every recheck must replace exactly its own source's rows.
// Appending a stage's rows without first removing that source's old
// rows duplicated AUR updates on every system recheck (badge grew
// forever); these helpers make replace-by-source the easy path.
static QString rowSource(const QVariant& v) {
    // Empty means the install source is genuinely unknown
    // (local metadata only). Never relabel it Flatpak.
    return v.toMap().value(QStringLiteral("source")).toString();
}
static QVariantList onlySource(const QVariantList& rows, const QString& source) {
    QVariantList out; QStringList seen;
    for (const QVariant& v : rows) {
        if (rowSource(v) != source) continue;
        const QString id = v.toMap().value(QStringLiteral("appId")).toString();
        if (!id.isEmpty() && seen.contains(id)) continue; // heal old dupes
        seen.append(id); out.append(v);
    }
    return out;
}
static QVariantList withoutSource(const QVariantList& rows, const QString& source) {
    QVariantList out;
    for (const QVariant& v : rows)
        if (rowSource(v) != source) out.append(v);
    return out;
}
static int countSource(const QVariantList& rows, const QString& source) {
    int n = 0;
    for (const QVariant& v : rows) if (rowSource(v) == source) ++n;
    return n;
}
// Merge live stage rows into existing rows, deduped by
// source+appId (catalogue Arch row and pacman search row for
// the same package are one app, not two). Existing rows win:
// catalogue rows carry the richer AppStream metadata.
static QVariantList mergeRows(const QVariantList& base,
                              const QVariantList& incoming) {
    QVariantList out = base;
    QSet<QString> seen;
    auto key = [](const QVariantMap& m) {
        return m.value(QStringLiteral("source")).toString().toLower()
            + QLatin1Char('|')
            + m.value(QStringLiteral("appId")).toString().toLower();
    };
    for (const QVariant& v : out) seen.insert(key(v.toMap()));
    for (const QVariant& v : incoming) {
        const QString k = key(v.toMap());
        if (seen.contains(k)) continue;
        seen.insert(k);
        out.append(v);
    }
    return out;
}
// Boot identity, so a restart-required latch set after a kernel
// update survives closing Store but clears itself once the machine
// has actually rebooted. Empty when /proc is unavailable.
static QString currentBootId() {
    QFile f(QStringLiteral("/proc/sys/kernel/random/boot_id"));
    if (!f.open(QIODevice::ReadOnly)) return QString();
    return QString::fromUtf8(f.readAll()).trimmed();
}
// Shared restart latch (Settings writes it too, backend38):
// 1 = active this boot, 0 = absent, -1 = stale boot (cleared).
// sync() first: the other app may have latched while this
// process runs, and QSettings caches the file (batch39 --
// Store previously read the latch only at startup, so a
// Settings kernel update during a running Store still read
// "No restart needed" here).
static int restartLatchState() {
    QSettings st = storeSettings();
    st.sync();
    const QString latchBoot =
        st.value(QStringLiteral("restart/bootId")).toString();
    if (latchBoot.isEmpty()) return 0;
    const QString boot = currentBootId();
    if (boot.isEmpty() || boot == latchBoot) return 1;
    st.remove(QStringLiteral("restart/bootId")); // rebooted
    st.sync();
    return -1;
}
static void latchRestart() {
    QSettings st = storeSettings();
    st.sync();
    const QString boot = currentBootId();
    // Unreadable boot id must not erase a valid latch.
    if (boot.isEmpty()
            && !st.value(QStringLiteral("restart/bootId"))
                    .toString().isEmpty())
        return;
    st.setValue(QStringLiteral("restart/bootId"), boot);
    st.sync();
}
static QString prettyTime(const QString& iso) {
    const QDateTime dt = QDateTime::fromString(iso, Qt::ISODate);
    return dt.isValid() ? dt.toLocalTime().toString(QStringLiteral("d MMM, HH:mm"))
                        : iso;
}
// Heuristic only, and labelled as one in the UI: does this verbatim
// pacman/Flatpak output look like a network failure (worth queueing
// for retry) rather than a real refusal (bad package, conflict...)?
static bool looksLikeNetworkError(const QString& out) {
    static const QStringList markers = {
        QStringLiteral("could not resolve"), QStringLiteral("temporary failure"),
        QStringLiteral("name or service not known"), QStringLiteral("network is unreachable"),
        QStringLiteral("connection timed out"), QStringLiteral("connection refused"),
        QStringLiteral("failed to connect"), QStringLiteral("couldn't connect"),
        QStringLiteral("failed retrieving file"), QStringLiteral("failed to download"),
        QStringLiteral("error downloading"), QStringLiteral("curl error"),
        QStringLiteral("no route to host"), QStringLiteral("network error"),
        QStringLiteral("operation timed out"), QStringLiteral("ssl connect error"),
        QStringLiteral("unable to connect"), QStringLiteral("host not found")};
    const QString low = out.toLower();
    for (const QString& m : markers)
        if (low.contains(m)) return true;
    return false;
}
// pacman apply-outcome parsing (security batch36): anchor to
// pacman's own line shapes, never a bare substring -- a hook or
// scriptlet description mentioning the phrase must not flip the
// verdict (suppress the restart latch / invent a holdback). The
// apply runs pacman with LC_ALL=C (below) so these English lines
// are what pacman actually prints under any session locale;
// without that, a non-English LANG silently broke batch35's
// honesty parsing and nothing-to-do read as "updated" again.
static bool hasExactLine(const QString& out, const QString& want) {
    for (const QString& line : out.split(QLatin1Char('\n')))
        if (line.trimmed() == want) return true;
    return false;
}
static int pacmanIgnoredCount(const QString& out) {
    int n = 0;
    for (const QString& line : out.split(QLatin1Char('\n'))) {
        const QString t = line.trimmed();
        if (t.startsWith(QStringLiteral("warning: "))
                && t.contains(QStringLiteral(
                       ": ignoring package upgrade (")))
            ++n;
    }
    return n;
}

// Packages pacman actually applied, from its own anchored
// transaction lines "(n/m) upgrading <name> ...". The restart
// verdict must come from this set, not a blanket claim (Settings
// advised a kernel restart for an htop-only update) nor the
// pre-apply pending list alone (Store: a stale/empty list hid a
// kernel that really applied, and a listed kernel that was held
// back latched a restart that nothing earned). Empty or
// incomplete = output shape unknown/truncated; callers fall
// back to the conservative verdict, never "no restart".
struct PacmanApplied {
    QStringList names;
    // True only when every (n/m) phase in the output runs
    // 1..m with no gaps and ends at n==m. A partial set (Store
    // caps parse output at 4M chars; any truncation shape) can
    // hide a kernel in the unseen tail, so "no core package
    // seen" must not read as "no restart needed" (batch37).
    bool complete = false;
};
static PacmanApplied pacmanAppliedNames(const QString& out) {
    static const QRegularExpression re(QStringLiteral(
        "^\\((\\d+)/(\\d+)\\) (?:installing|upgrading|"
        "reinstalling|downgrading|removing) (\\S+)"));
    PacmanApplied applied;
    int prevN = 0, prevM = 0;
    bool gap = false;
    for (const QString& line : out.split(QLatin1Char('\n'))) {
        const auto m = re.match(line.trimmed());
        if (!m.hasMatch()) continue;
        const int n = m.captured(1).toInt();
        const int total = m.captured(2).toInt();
        // A new phase restarts at 1 only after the previous
        // phase reached its total; within a phase n steps by 1
        // under a constant total. Anything else = missing lines.
        if (n == 1) {
            if (prevM && prevN != prevM) gap = true;
        } else if (n != prevN + 1 || total != prevM) {
            gap = true;
        }
        if (n < 1 || total < n) gap = true;
        prevN = n; prevM = total;
        applied.names.append(m.captured(3));
    }
    applied.complete = !applied.names.isEmpty() && !gap
        && prevN == prevM;
    return applied;
}

// Exact kernel/core names whose application earns a restart
// recommendation: a bare "linux" prefix also matched
// linux-firmware/-headers/-tools, crying wolf on updates that
// need no restart.
static bool isRestartPackage(const QString& n) {
    static const QRegularExpression kernel(QStringLiteral(
        "^linux(-lts|-zen|-hardened|-rt|-rt-lts|-xanmod.*|-cachyos.*)?$"));
    return (kernel.match(n).hasMatch()
            && !n.endsWith(QStringLiteral("-headers")))
        || n == QStringLiteral("systemd") || n == QStringLiteral("glibc")
        || n == QStringLiteral("nvidia") || n == QStringLiteral("nvidia-lts")
        || n == QStringLiteral("nvidia-open")
        || n == QStringLiteral("nvidia-open-lts")
        || n == QStringLiteral("broadcom-wl")
        || n == QStringLiteral("virtualbox-host-modules-arch");
}
static QVariantList parseRows(const QString& out, int cols) {
    QVariantList rows;
    for (const QString& line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        // `flatpak search` prints "No matches found" (exit 0) when
        // no remote/appstream answers -- that line parsed as an
        // app row with a Get pill and hid the real catalogue.
        if (line.trimmed() == QStringLiteral("No matches found")) continue;
        QStringList c = line.split(QLatin1Char('\t'));
        // flatpak prints prose ("No matches found") on stdout when a
        // search/category is empty; that line has no tabs and used to
        // become a fake app row named "No matches found" with a Get
        // button. Real rows are tab-separated with an application id.
        if (c.size() < 2 || c[1].trimmed().isEmpty()
                || !c[1].contains(QLatin1Char('.')))
            continue;
        while (c.size() < cols) c.append(QString());
        if (c[1].trimmed().isEmpty()) continue; // no app id, no row
        rows.append(QVariantMap{
            {QStringLiteral("name"), c[0].trimmed()},
            {QStringLiteral("appId"), c[1].trimmed()},
            {QStringLiteral("version"), c[2].trimmed()},
            {QStringLiteral("branch"), cols > 3 ? c[3].trimmed() : QString()},
            {QStringLiteral("remotes"), cols > 4 ? c[4].trimmed() : QString()},
            {QStringLiteral("description"), cols > 5 ? c[5].trimmed() : QString()},
            {QStringLiteral("lane"), QStringLiteral("Linux")},
            {QStringLiteral("source"), QStringLiteral("Flatpak")},
            {QStringLiteral("score"), -1}});
    }
    return rows;
}

// pacman -Ss output: "extra/firefox 162.0.1-2 [installed]" then an
// indented description line. Real sync-DB data only.
static QVariantList parseArchSearch(const QString& out, const QString& source) {
    QVariantList rows;
    QString repo, name, version; bool installed = false;
    auto flush = [&](const QString& desc) {
        if (name.isEmpty()) return;
        rows.append(QVariantMap{
            {QStringLiteral("name"), name},
            {QStringLiteral("appId"), name},
            {QStringLiteral("version"), version},
            {QStringLiteral("branch"), QString()},
            {QStringLiteral("remotes"), repo},
            {QStringLiteral("description"), desc},
            {QStringLiteral("lane"), QStringLiteral("Linux")},
            {QStringLiteral("source"), source},
            {QStringLiteral("installed"), installed},
            {QStringLiteral("score"), -1}});
        name.clear();
    };
    for (const QString& line : out.split(QLatin1Char('\n'))) {
        if (line.startsWith(QLatin1Char(' ')) || line.startsWith(QLatin1Char('\t'))) {
            flush(line.trimmed());
        } else if (line.contains(QLatin1Char('/'))) {
            flush(QString());
            const QStringList parts = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
            if (parts.size() >= 2) {
                const int slash = parts[0].indexOf(QLatin1Char('/'));
                repo = parts[0].left(slash); name = parts[0].mid(slash + 1);
                version = parts[1];
                installed = line.contains(QStringLiteral("[installed"));
            }
        }
    }
    flush(QString());
    // Full result set, no first-batch cap (Pratik Dec 26:
    // categories showed only the first batch). QML paginates
    // rendering; the count stays the real total.
    return rows;
}
// pacman -Qe: "name version" per line (explicitly installed).
static QVariantList parseArchInstalled(const QString& out) {
    QVariantList rows;
    for (const QString& line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QStringList c = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (c.size() < 2) continue;
        rows.append(QVariantMap{
            {QStringLiteral("name"), c[0]}, {QStringLiteral("appId"), c[0]},
            {QStringLiteral("version"), c[1]}, {QStringLiteral("branch"), QString()},
            {QStringLiteral("remotes"), QStringLiteral("Arch")},
            {QStringLiteral("description"), QString()},
            {QStringLiteral("lane"), QStringLiteral("Linux")},
            {QStringLiteral("source"), QStringLiteral("Arch")},
            {QStringLiteral("installed"), true}, {QStringLiteral("score"), -1}});
    }
    return rows;
}
// checkupdates shells out to fakeroot; without it the network
// check dies instantly and used to be misreported as a network
// failure (live session, Dec 19). Treat missing fakeroot as
// "no checkupdates" so the local-DB fallback is labelled honestly.
static QString usableCheckupdates() {
    const QString cu = trustedExe(QStringLiteral("checkupdates"));
    if (cu.isEmpty()
        || trustedExe(QStringLiteral("fakeroot")).isEmpty())
        return QString();
    return cu;
}
// pacman -Qu / checkupdates: "name oldver -> newver".
static QVariantList parseArchUpdates(const QString& out) {
    QVariantList rows;
    static const QRegularExpression re(QStringLiteral("^(\\S+)\\s+(\\S+)\\s+->\\s+(\\S+)"));
    for (const QString& line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const auto m = re.match(line.trimmed());
        if (!m.hasMatch()) continue;
        rows.append(QVariantMap{
            {QStringLiteral("name"), m.captured(1)},
            {QStringLiteral("appId"), m.captured(1)},
            {QStringLiteral("version"), m.captured(2) + QStringLiteral(" -> ") + m.captured(3)},
            {QStringLiteral("branch"), QString()},
            {QStringLiteral("remotes"), QStringLiteral("Arch")},
            {QStringLiteral("description"), QString()},
            {QStringLiteral("lane"), QStringLiteral("Linux")},
            {QStringLiteral("source"), QStringLiteral("Arch")},
            {QStringLiteral("score"), -1}});
    }
    return rows;
}

// ---- Flatpak permission keyfile -> human rows ----
// Input is the verbatim output of `flatpak info --show-permissions`,
// `flatpak override --user --show`, or the [Context]/bus-policy
// sections of `remote-info --show-metadata`. Unknown keys are shown
// as-is (labelled), never dropped or guessed at. level: "broad"
// (escapes most of the sandbox), "caution", "info".
static QVariantMap permRow(const QString& label, const QString& detail,
                           const QString& level, const QString& origin) {
    return QVariantMap{{QStringLiteral("label"), label},
                       {QStringLiteral("detail"), detail},
                       {QStringLiteral("level"), level},
                       {QStringLiteral("origin"), origin}};
}
static void parsePermissionKeyfile(const QString& text, const QString& origin,
                                   QVariantList& rows) {
    QString section;
    for (const QString& rawLine : text.split(QLatin1Char('\n'))) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) continue;
        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            section = line.mid(1, line.size() - 2);
            continue;
        }
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0) continue;
        const QString key = line.left(eq).trimmed();
        const QString value = line.mid(eq + 1).trimmed();
        auto entries = [&] {
            return value.split(QLatin1Char(';'), Qt::SkipEmptyParts);
        };
        if (section == QStringLiteral("Context") && key == QStringLiteral("shared")) {
            for (QString e : entries()) {
                const bool removed = e.startsWith(QLatin1Char('!'));
                if (removed) e = e.mid(1);
                if (e == QStringLiteral("network"))
                    rows.append(permRow(removed ? QStringLiteral("Network — removed by override")
                                                : QStringLiteral("Network access"),
                        QStringLiteral("Can reach the internet and local network."),
                        removed ? QStringLiteral("info") : QStringLiteral("caution"), origin));
                else if (e == QStringLiteral("ipc"))
                    rows.append(permRow(QStringLiteral("Shared IPC"),
                        QStringLiteral("Shares inter-process communication with the host (needed by X11 apps)."),
                        QStringLiteral("info"), origin));
                else
                    rows.append(permRow(QStringLiteral("Shared: %1").arg(e), QString(),
                                        QStringLiteral("info"), origin));
            }
        } else if (section == QStringLiteral("Context") && key == QStringLiteral("sockets")) {
            static const QHash<QString, QPair<QString, QString>> known = {
                {QStringLiteral("wayland"), {QStringLiteral("Wayland display"), QStringLiteral("info")}},
                {QStringLiteral("x11"), {QStringLiteral("X11 display"), QStringLiteral("caution")}},
                {QStringLiteral("fallback-x11"), {QStringLiteral("X11 fallback display"), QStringLiteral("info")}},
                {QStringLiteral("pulseaudio"), {QStringLiteral("Audio (PulseAudio/PipeWire)"), QStringLiteral("info")}},
                {QStringLiteral("session-bus"), {QStringLiteral("Session bus — full access"), QStringLiteral("broad")}},
                {QStringLiteral("system-bus"), {QStringLiteral("System bus — full access"), QStringLiteral("broad")}},
                {QStringLiteral("ssh-auth"), {QStringLiteral("SSH agent"), QStringLiteral("caution")}},
                {QStringLiteral("gpg-agent"), {QStringLiteral("GPG agent"), QStringLiteral("caution")}},
                {QStringLiteral("cups"), {QStringLiteral("Printing (CUPS)"), QStringLiteral("info")}},
                {QStringLiteral("pcsc"), {QStringLiteral("Smart cards (PC/SC)"), QStringLiteral("caution")}},
                {QStringLiteral("inherit-wayland-socket"), {QStringLiteral("Inherited Wayland socket"), QStringLiteral("info")}}};
            for (QString e : entries()) {
                const bool removed = e.startsWith(QLatin1Char('!'));
                if (removed) e = e.mid(1);
                const auto it = known.constFind(e);
                rows.append(permRow(
                    (it != known.constEnd() ? it->first
                                           : QStringLiteral("Socket: %1").arg(e))
                        + (removed ? QStringLiteral(" — removed by override") : QString()),
                    e == QStringLiteral("x11")
                        ? QStringLiteral("X11 lets apps see other windows' input; Wayland does not.")
                        : (e == QStringLiteral("ssh-auth")
                               ? QStringLiteral("Can ask your SSH agent to sign — treat like key access.")
                               : QString()),
                    removed ? QStringLiteral("info")
                            : (it != known.constEnd() ? it->second : QStringLiteral("info")),
                    origin));
            }
        } else if (section == QStringLiteral("Context") && key == QStringLiteral("devices")) {
            for (QString e : entries()) {
                const bool removed = e.startsWith(QLatin1Char('!'));
                if (removed) e = e.mid(1);
                if (e == QStringLiteral("dri"))
                    rows.append(permRow(QStringLiteral("GPU (DRI)"),
                        QStringLiteral("Direct rendering / hardware acceleration."),
                        QStringLiteral("info"), origin));
                else if (e == QStringLiteral("all"))
                    rows.append(permRow(QStringLiteral("All devices"),
                        QStringLiteral("Every device node — most of the sandbox's device isolation is gone."),
                        removed ? QStringLiteral("info") : QStringLiteral("broad"), origin));
                else if (e == QStringLiteral("input"))
                    rows.append(permRow(QStringLiteral("Input devices"),
                        QStringLiteral("Raw input device access."),
                        QStringLiteral("caution"), origin));
                else
                    rows.append(permRow(QStringLiteral("Device: %1").arg(e), QString(),
                                        QStringLiteral("info"), origin));
            }
        } else if (section == QStringLiteral("Context") && key == QStringLiteral("filesystems")) {
            for (QString e : entries()) {
                const bool removed = e.startsWith(QLatin1Char('!'));
                if (removed) e = e.mid(1);
                QString mode = QStringLiteral("read/write");
                QString path = e;
                if (e.endsWith(QStringLiteral(":ro"))) { mode = QStringLiteral("read-only"); path = e.left(e.size() - 3); }
                else if (e.endsWith(QStringLiteral(":create"))) { mode = QStringLiteral("read/write, created if missing"); path = e.left(e.size() - 7); }
                else if (e.endsWith(QStringLiteral(":rw"))) { path = e.left(e.size() - 3); }
                QString label, level = QStringLiteral("caution");
                if (path == QStringLiteral("host")) {
                    label = QStringLiteral("Whole host filesystem");
                    level = QStringLiteral("broad");
                } else if (path == QStringLiteral("home")) {
                    label = QStringLiteral("Your home folder");
                    level = QStringLiteral("broad");
                } else if (path.startsWith(QStringLiteral("xdg-"))) {
                    label = QStringLiteral("Folder: %1").arg(path.mid(4));
                    level = mode == QStringLiteral("read-only")
                        ? QStringLiteral("info") : QStringLiteral("caution");
                } else {
                    label = QStringLiteral("Folder: %1").arg(path);
                }
                rows.append(permRow(label + (removed ? QStringLiteral(" — removed by override") : QString()),
                    removed ? QString() : mode,
                    removed ? QStringLiteral("info") : level, origin));
            }
        } else if (section == QStringLiteral("Context") && key == QStringLiteral("persistent")) {
            for (const QString& e : entries())
                rows.append(permRow(QStringLiteral("Persistent folder: %1").arg(e),
                    QStringLiteral("Kept inside the app's own data."), QStringLiteral("info"), origin));
        } else if (section == QStringLiteral("Context") && key == QStringLiteral("features")) {
            for (const QString& e : entries())
                rows.append(permRow(QStringLiteral("Feature: %1").arg(e),
                    e == QStringLiteral("devel")
                        ? QStringLiteral("Development features (ptrace etc.) — broadens the sandbox.")
                        : QString(),
                    e == QStringLiteral("devel") ? QStringLiteral("caution")
                                                 : QStringLiteral("info"), origin));
        } else if (section == QStringLiteral("Session Bus Policy")
                   || section == QStringLiteral("System Bus Policy")) {
            const bool system = section.startsWith(QStringLiteral("System"));
            if (value == QStringLiteral("none")) continue;
            const bool own = value == QStringLiteral("own");
            rows.append(permRow(
                QStringLiteral("%1 bus: %2 %3").arg(system ? QStringLiteral("System")
                                                           : QStringLiteral("Session"),
                                                    own ? QStringLiteral("owns") : QStringLiteral("talks to"),
                                                    key),
                own ? QStringLiteral("Can own this D-Bus name.") : QString(),
                (system || own || key == QStringLiteral("*"))
                    ? QStringLiteral("caution") : QStringLiteral("info"), origin));
        } else if (section == QStringLiteral("Environment")) {
            // Names only: values are the app's business and can carry
            // paths/tokens the user set; the raw block below is still
            // the verbatim flatpak output for anyone who wants it.
            rows.append(permRow(QStringLiteral("Environment: %1").arg(key),
                QStringLiteral("Set for the app (value in raw output below)."),
                QStringLiteral("info"), origin));
        } else if (section.startsWith(QStringLiteral("Extension"))
                   || section == QStringLiteral("Application")
                   || section == QStringLiteral("Runtime")) {
            continue; // identity/runtime metadata, not a permission
        } else {
            rows.append(permRow(QStringLiteral("%1: %2").arg(section, key), value,
                                QStringLiteral("info"), origin));
        }
    }
}

StoreBackend::StoreBackend(QObject* parent) : QObject(parent),
    m_exe(trustedExe(QStringLiteral("flatpak"))),
    m_pacman(trustedExe(QStringLiteral("pacman"))),
    // AUR helper: trusted dirs only, never PATH — a ~/.local/bin
    // yay/paru shadow could fake the sudo prompt a real helper
    // raises on install (security batch 9). No trusted helper
    // means AUR is unavailable, never a PATH fallback. m_aur
    // keeps the bare name for display; launches re-resolve via
    // trustedExe(m_aur).
    m_aur(!trustedExe(QStringLiteral("yay")).isEmpty()
              ? QStringLiteral("yay")
              : (!trustedExe(QStringLiteral("paru")).isEmpty()
                     ? QStringLiteral("paru") : QString())),
    m_status(m_pacman.isEmpty() && m_exe.isEmpty()
        ? QStringLiteral("Neither pacman nor flatpak is installed here; search and installs are unavailable, nothing invented.")
        : QStringLiteral("Real apps from the Arch repositories%1 and your Flatpak remotes — dry-run first, then install for real.")
              .arg(m_aur.isEmpty() ? QString() : QStringLiteral(" (+ AUR via %1, labelled)").arg(m_aur))) {
    m_proc.setProcessChannelMode(QProcess::MergedChannels);
    m_jobTimer.setSingleShot(true);
    connect(&m_jobTimer, &QTimer::timeout, this, [this] {
        if (!m_busy) return;
        m_jobTimedOut = true;
        m_status = QStringLiteral("%1 timed out (the app source "
            "did not answer) -- stopping it.").arg(m_job);
        emit changed();
        m_proc.kill();
    });
    connect(&m_proc, &QProcess::readyRead, this, [this] {
        // Stream progress live: flatpak prints "Installing… 42%" style
        // lines (carriage-return separated); keep the tail verbatim.
        QString chunk = QString::fromUtf8(m_proc.readAll());
        chunk.replace(QLatin1Char('\r'), QLatin1Char('\n'));
        m_output += chunk;
        if (m_output.size() > 20000) m_output = m_output.right(20000);
        if (m_parseOutput.size() < 4000000) m_parseOutput += chunk;
        else if (!chunk.isEmpty()) m_parseTruncated = true;
        static const QRegularExpression pct(QStringLiteral("(\\d{1,3})\\s*%"));
        auto it = pct.globalMatch(chunk);
        while (it.hasNext()) m_progress = qBound(0, it.next().captured(1).toInt(), 100);
        emit changed();
    });
    connect(&m_proc, &QProcess::finished, this, [this](int code, QProcess::ExitStatus es) {
        m_busy = false;
        m_jobTimer.stop();
        // Refresh the shared restart latch on EVERY exit
        // (batch45): batch42/44 hoisted it into the failure
        // and FailedToStart exits, but a successful terminal
        // exit (search/installed/history/dry-run/detail/...)
        // overwrote m_status with m_restartRequired still
        // stale-false when Settings latched a kernel restart
        // during the job -- banner and note stayed hidden
        // until some later job. At the head, chain-stage
        // early returns surface the banner too; the success
        // tail below adds the status note. Never cleared here.
        if (restartLatchState() == 1) m_restartRequired = true;
        const bool timedOut = m_jobTimedOut; m_jobTimedOut = false;
        const QString timeoutNote = timedOut
            ? QStringLiteral(" It timed out -- the app source did "
                             "not answer.") : QString();
        // A check requested while busy must drain exactly once even
        // when this job ends through an early-return failure branch
        // below (AUR/snapshot/search failures used to leak the
        // pending flag, which then fired a surprise recheck after
        // some later, unrelated job). The drain polls while a
        // chained stage is running instead of re-arming and hoping
        // that stage's finish reschedules it.
        schedulePendingChecks();
        const QString out = m_parseOutput;
        // checkupdates exits 2 when no updates exist — that is success.
        // pacman/AUR/search exit 1 means "nothing found" ONLY when
        // the tool printed nothing (security batch27): pacman also
        // exits 1 on real errors (missing/corrupt sync DB) with the
        // reason in the merged output, and reading that as
        // no-updates/no-results hides security updates behind an
        // "up to date" claim. Error text takes the failure path.
        const bool fromCheckupdates = m_jobExe.endsWith(QStringLiteral("checkupdates"));
        const bool silent = out.trimmed().isEmpty();
        const bool noUpdates = ((m_job == QStringLiteral("arch update check")
                                 || m_job == QStringLiteral("system update check"))
                                && (fromCheckupdates ? code == 2
                                                     : code == 1 && silent))
            || (m_job == QStringLiteral("aur update check")
                && code == 1 && silent)
            || ((m_job.startsWith(QStringLiteral("arch search"))
                 || m_job.startsWith(QStringLiteral("arch category"))
                 || m_job.startsWith(QStringLiteral("aur search")))
                && code == 1 && silent)
            // flatpak search exits 1 on "No matches found" and
            // when no remote is configured. That is an empty
            // result, not a failure -- Discover's auto-seed
            // category search showed "Search failed (exit 1)"
            // on open in Pratik's VM (Dec 20). Other exit-1
            // flatpak errors still take the failure path.
            || ((m_job.startsWith(QStringLiteral("search"))
                 || m_job.startsWith(QStringLiteral("category")))
                && code == 1
                && (out.contains(QStringLiteral("No matches"))
                    || out.contains(QStringLiteral("No remote"))));
        if ((es != QProcess::NormalExit || code != 0) && !noUpdates) {
            // Refresh the shared restart latch FIRST (batch42):
            // Settings may have latched a kernel restart while
            // this job ran, and every check-failure branch below
            // early-returns -- the generic-failure refresh at
            // the bottom never ran for them, noteReboot never
            // sets m_restartRequired, so the restart banner/note
            // stayed hidden until some later job. Hoisted here,
            // all failure exits surface it.
            if (restartLatchState() == 1) m_restartRequired = true;
            const QString latchNote = m_restartRequired
                ? QStringLiteral(" Restart recommended when convenient "
                                 "(kernel/core libraries were updated) "
                                 "— never forced.")
                : QString();
            if (m_job == QStringLiteral("aur update check")) {
                // A failed AUR stage is a PARTIAL check: AUR rows
                // are dropped (unknown), never restored stale --
                // there is no offline cache to fall back on, and
                // an old list must not read as current.
                m_systemUpdates = withoutSource(m_systemUpdates, QStringLiteral("AUR"));
                m_updates = withoutSource(m_updates, QStringLiteral("AUR"));
                m_previousAurRows.clear();
                noteReboot(m_systemUpdates);
                m_systemPartial = true;
                m_systemCheckNote = QStringLiteral(
                    "The AUR update check failed (exit %1), so AUR "
                    "updates are unknown.").arg(code);
                finishSystemCheck(false); emit changed(); return;
            }
            if (m_job == QStringLiteral("snapshot status")) {
                m_snapshotStatus = QStringLiteral("snapper present but listing failed (exit %1) — snapshot safety unproven.").arg(code);
                m_output.clear(); m_status = systemStatusLine();
                m_progress = -1; emit changed(); return;
            }
            if (m_job == QStringLiteral("arch repos")) {
                m_archRepos.clear(); m_output.clear();
                m_status = QStringLiteral("%1 Flatpak source(s); Arch repo list unavailable (pacman-conf exit %2).")
                               .arg(m_remotes.size()).arg(code);
                m_progress = -1; emit changed(); return;
            }
            const bool netErr = looksLikeNetworkError(out)
                || (m_connectivityKnown && !m_online);
            // checkupdates syncs a temp DB over the network; when that
            // fails, fall back to the local sync DB and say it may be
            // stale — never report "up to date" on a failed check.
            if ((m_job == QStringLiteral("arch update check")
                 || m_job == QStringLiteral("system update check"))
                && fromCheckupdates && !m_triedLocalUpdateCheck
                && !m_pacman.isEmpty()) {
                m_triedLocalUpdateCheck = true;
                m_updateCheckError = out.trimmed().split(QLatin1Char('\n'),
                    Qt::SkipEmptyParts).value(0).left(160);
                run({QStringLiteral("-Qu")}, m_job, m_pacman);
                return;
            }
            // Flatpak stage failing (typically offline) must not hide
            // the Arch results already on screen — label them partial.
            if ((m_job.startsWith(QStringLiteral("search"))
                 || m_job.startsWith(QStringLiteral("category")))
                && m_appendStage && !m_results.isEmpty()) {
                m_appendStage = false;
                m_status = QStringLiteral("%1 Arch result(s) from the local database; "
                    "the Flatpak remote search failed%2 (exit %3) — exact output in the "
                    "expanded row. Flatpak results may be missing.")
                    .arg(m_results.size())
                    .arg(netErr ? QStringLiteral(", looks like a network problem") : QString())
                    .arg(code);
                m_status += timeoutNote;
                finishResults(); // catalogue/Arch rows stay, labelled partial
                m_progress = -1; emit changed(); return;
            }
            if (m_job == QStringLiteral("update check") && m_appendStage) {
                m_appendStage = false;
                m_updatesPartial = true;
                // No offline cache: Flatpak rows from an earlier
                // check are NOT restored. The Arch rows just
                // checked stay; Flatpak is labelled unknown.
                m_updates = withoutSource(m_updates, QStringLiteral("Flatpak"));
                m_status = QStringLiteral("%1 Arch update(s) found; the Flatpak update "
                    "check failed%2 (exit %3) — Flatpak updates are unknown, not "
                    "\"up to date\". Exact output below.")
                    .arg(countSource(m_updates, QStringLiteral("Arch")))
                    .arg(netErr ? QStringLiteral(", looks like a network problem") : QString())
                    .arg(code);
                m_status += latchNote;
                m_progress = -1; emit changed(); return;
            }
            // Search failed: clear (plain search) or keep the
            // category catalogue rows -- never restore an old
            // search as if it were this one.
            if (m_job.startsWith(QStringLiteral("search"))
                || m_job.startsWith(QStringLiteral("category"))
                || m_job.startsWith(QStringLiteral("aur search"))) {
                // No cached search is restored (Pratik Dec 26).
                // A category page keeps its full catalogue rows
                // (live on-device data, not a cache); a plain
                // search clears rather than showing stale rows.
                m_loadingResults = false;
                if (!m_mergeResults) m_results.clear();
                m_status = QStringLiteral("Search failed%1 (exit %2)%3. Exact output below.")
                    .arg(netErr ? QStringLiteral(", looks like a network problem") : QString())
                    .arg(code)
                    .arg(m_mergeResults && !m_results.isEmpty()
                        ? QStringLiteral(" — showing catalogue matches; live results may be missing")
                        : QString());
                m_status += timeoutNote;
                m_progress = -1; emit changed(); return;
            }
            // Update checks that fail outright: clear the list
            // and label it unknown, never "up to date".
            if (m_job == QStringLiteral("arch update check") && !m_exe.isEmpty()) {
                // Arch check failed; still ask Flatpak, but start from
                // an empty list so stale Arch rows are never passed
                // off as checked, and label the result partial.
                m_archUpdateCheckFailed = true;
                m_updates.clear(); m_appendStage = true; m_chainQuery = QString();
                run({QStringLiteral("remote-ls"), QStringLiteral("--user"),
                     QStringLiteral("--updates"),
                     QStringLiteral("--columns=name,application,version")},
                    QStringLiteral("update check"));
                return;
            }
            if (m_job == QStringLiteral("update check")
                || m_job == QStringLiteral("arch update check")) {
                m_updatesPartial = true;
                // Clear, never restore an old list: an empty
                // list under an "unknown" status is honest, a
                // stale list with a live badge is not.
                m_updates.clear();
                m_status = QStringLiteral("Update check failed%1 (exit %2) — whether "
                    "updates exist is unknown, not \"up to date\". Exact output below.")
                    .arg(netErr ? QStringLiteral(", looks like a network problem") : QString())
                    .arg(code);
                m_status += latchNote;
                m_progress = -1; emit changed(); return;
            }
            if (m_job == QStringLiteral("system update check")) {
                m_systemPartial = true;
                m_systemUpdates.clear();
                noteReboot(m_systemUpdates);
                // Keep Updates' Flatpak portion; Arch/AUR are
                // unknown until a check succeeds.
                m_updates = onlySource(m_updates, QStringLiteral("Flatpak"));
                m_status = QStringLiteral("System update check failed%1 (exit %2) — "
                    "whether updates exist is unknown, not \"up to date\". "
                    "Exact output below.")
                    .arg(netErr ? QStringLiteral(", looks like a network problem") : QString())
                    .arg(code);
                m_status += latchNote;
                m_progress = -1; emit changed(); return;
            }
            // An Arch stage failing must not hide Flatpak results.
            if (m_job.startsWith(QStringLiteral("arch ")) && !m_exe.isEmpty()
                && !m_chainQuery.isNull()) {
                m_stageErrorNote = QStringLiteral(
                    " Arch stage failed (exit %1): %2")
                    .arg(code)
                    .arg(out.trimmed().split(QLatin1Char('\n'),
                         Qt::SkipEmptyParts).value(0).left(200));
                const QString q = m_chainQuery; m_chainQuery = QString();
                // Plain search: start the Flatpak stage from
                // empty so stale rows never pass as fresh.
                // Category browse keeps its catalogue seed and
                // merges the Flatpak stage into it.
                if (!m_mergeResults
                        && (m_job.contains(QStringLiteral("search"))
                            || m_job.contains(QStringLiteral("category"))))
                    m_results.clear();
                else if (m_job.contains(QStringLiteral("installed")))
                    m_installed.clear();
                m_appendStage = true;
                if (m_job.contains(QStringLiteral("search")) || m_job.contains(QStringLiteral("category")))
                    run(QStringList{QStringLiteral("search"),
                         QStringLiteral("--columns=name,application,version,branch,remotes,description")}
                        + q.split(QLatin1Char(' '), Qt::SkipEmptyParts),
                        QStringLiteral("search for %1").arg(q));
                else if (m_job.contains(QStringLiteral("installed")))
                    run({QStringLiteral("list"), QStringLiteral("--user"), QStringLiteral("--app"),
                         QStringLiteral("--columns=name,application,version")},
                        QStringLiteral("installed list"));
                else
                    run({QStringLiteral("remote-ls"), QStringLiteral("--user"), QStringLiteral("--updates"),
                         QStringLiteral("--columns=name,application,version")},
                        QStringLiteral("update check"));
                return;
            }
            // Install/update failures: a network-looking failure (or
            // being offline) queues for retry instead of pretending
            // or vanishing; a real refusal is reported and not queued.
            // Cancelling never queues and never drops a queued item.
            const bool installLike = m_job.contains(QStringLiteral("install of"))
                || m_job.contains(QStringLiteral("update of"))
                || m_job.startsWith(QStringLiteral("Flatpak update"))
                || m_job.startsWith(QStringLiteral("Arch install"))
                || m_job.startsWith(QStringLiteral("system update apply"));
            QString queueNote;
            if (!m_activeQueueId.isEmpty()) {
                for (QVariant& v : m_queue) {
                    QVariantMap item = v.toMap();
                    if (item.value(QStringLiteral("id")).toString() != m_activeQueueId)
                        continue;
                    if (m_cancelledJob) {
                        // Manual retry only: leaving state "queued" let
                        // the 5s queue timer restart a job the user had
                        // just cancelled, over and over.
                        item[QStringLiteral("state")] = QStringLiteral("failed");
                        item[QStringLiteral("nextRetryAt")] = 0;
                        item[QStringLiteral("lastError")] =
                            QStringLiteral("Cancelled by you — retry manually when ready.");
                        queueNote = QStringLiteral(" Still in the queue — retry it manually when ready.");
                    } else {
                        const int attempts = item.value(QStringLiteral("attempts")).toInt() + 1;
                        item[QStringLiteral("attempts")] = attempts;
                        item[QStringLiteral("lastError")] = out.trimmed().right(500);
                        if (!netErr) {
                            // A real refusal (bad package, conflict)
                            // will not fix itself: park for manual
                            // retry. A network failure NEVER gives
                            // up (Pratik Dec 20) -- it retries with
                            // capped backoff until it lands or the
                            // user removes it.
                            item[QStringLiteral("state")] = QStringLiteral("failed");
                            item[QStringLiteral("nextRetryAt")] = 0;
                            queueNote = QStringLiteral(" Not auto-retried: this does not look like a network problem. See Updates to retry or remove it.");
                        } else {
                            item[QStringLiteral("state")] = QStringLiteral("queued");
                            item[QStringLiteral("nextRetryAt")] =
                                QDateTime::currentSecsSinceEpoch()
                                + qMin(30LL * attempts, 1800LL);
                            queueNote = QStringLiteral(" Queued again for when the connection returns (attempt %1).").arg(attempts);
                        }
                    }
                    v = item;
                }
                m_activeQueueId.clear();
                saveQueue();
            } else if (installLike && netErr && !m_cancelledJob
                       && !m_pendingJobKind.isEmpty()) {
                enqueue(m_pendingJobKind, m_pendingJobSource, m_pendingJobRemote,
                        m_pendingJobAppId, m_job, out.trimmed().right(500), true);
                queueNote = QStringLiteral(" Queued — it will retry when the connection "
                                           "returns. Nothing is installed yet.");
            }
            m_cancelledJob = false;
            m_pendingJobKind.clear();
            // A failed system update can still have applied
            // packages before the failure (kernel installed,
            // later scriptlet/hook failed, or the job timed
            // out mid-transaction): latch the restart
            // recommendation from what actually applied, or
            // the banner never appears for a kernel that is
            // already installed (batch38). Nothing applied
            // earns no latch; a complete non-core set neither.
            QString restartNote;
            if (m_job.startsWith(
                    QStringLiteral("system update apply"))) {
                const PacmanApplied applied =
                    pacmanAppliedNames(out);
                bool appliedRestart = false;
                for (const QString& n : applied.names)
                    if (isRestartPackage(n)) appliedRestart = true;
                if (appliedRestart || m_parseTruncated
                        || (!applied.names.isEmpty()
                            && !applied.complete)) {
                    m_restartRequired = true;
                    latchRestart();
                    restartNote = QStringLiteral(
                        " Some packages were already applied "
                        "before it failed — a restart is "
                        "recommended when convenient (kernel/core "
                        "libraries changed) — never forced.");
                }
            }
            if (restartNote.isEmpty()) restartNote = latchNote;
            const QString firstErr = out.trimmed().split(
                QLatin1Char('\n'), Qt::SkipEmptyParts).value(0).left(200);
            m_status = QStringLiteral("%1 failed%2 (exit %3)%4 — exact output below.%5%6%7")
                           .arg(m_job)
                           .arg(netErr ? QStringLiteral(", looks like a network problem") : QString())
                           .arg(code)
                           .arg(firstErr.isEmpty() ? QString()
                                : QStringLiteral(": ") + firstErr)
                           .arg(queueNote).arg(restartNote)
                           .arg(timeoutNote);
            m_progress = -1; emit changed(); return;
        }
        // A queued action that just succeeded leaves the queue; the
        // note is appended to whatever status the branch below sets.
        QString completedQueueLabel;
        if (!m_activeQueueId.isEmpty()) {
            for (int i = 0; i < m_queue.size(); ++i) {
                if (m_queue[i].toMap().value(QStringLiteral("id")).toString()
                    == m_activeQueueId) {
                    completedQueueLabel =
                        m_queue[i].toMap().value(QStringLiteral("label")).toString();
                    m_queue.removeAt(i);
                    break;
                }
            }
            m_activeQueueId.clear();
            saveQueue();
        }
        m_cancelledJob = false;
        const QString doneKind = m_pendingJobKind;
        const QString doneSource = m_pendingJobSource;
        const QString doneAppId = m_pendingJobAppId;
        m_pendingJobKind.clear();
        auto chainFlatpak = [&](const QStringList& args, const QString& what) {
            m_chainQuery = QString(); m_appendStage = true;
            // Mark the gap between stages busy-for-catalog: a
            // Discover seed landing here used to start its search
            // and the chained stage was then dropped as "busy".
            m_chainPending = true;
            QTimer::singleShot(0, this, [this, args, what] {
                m_chainPending = false; run(args, what);
                schedulePendingChecks();
            });
        };
        if (m_job == QStringLiteral("arch installed")) {
            m_installed = enrichRows(parseArchInstalled(out)); m_output.clear();
            if (!m_exe.isEmpty()) {
                chainFlatpak({QStringLiteral("list"), QStringLiteral("--user"), QStringLiteral("--app"),
                              QStringLiteral("--columns=name,application,version")},
                             QStringLiteral("installed list"));
                emit changed(); return;
            }
            m_status = QStringLiteral("%1 installed Arch package(s).").arg(m_installed.size());
            m_results = markInstalled(m_results);
        } else if (m_job == QStringLiteral("installed list")) {
            const QVariantList rows = enrichRows(parseRows(out, 3));
            if (m_appendStage) m_installed += rows; else m_installed = rows;
            m_appendStage = false;
            m_status = QStringLiteral("%1 installed app(s) — Arch + Flatpak.").arg(m_installed.size());
            if (!m_stageErrorNote.isEmpty()) {
                m_status += m_stageErrorNote
                    + QStringLiteral(" Arch installed list may be missing.");
                m_stageErrorNote.clear();
            }
            m_results = markInstalled(m_results);
            m_output.clear();
        } else if (m_job.startsWith(QStringLiteral("arch search"))
                   || m_job.startsWith(QStringLiteral("arch category"))
                   || m_job.startsWith(QStringLiteral("aur search"))) {
            {
                const QVariantList stageRows = enrichRows(parseArchSearch(
                    out, m_job.startsWith(QStringLiteral("aur"))
                        ? QStringLiteral("AUR") : QStringLiteral("Arch")));
                if (!m_mergeResults) m_results = stageRows;
                else if (m_job.startsWith(QStringLiteral("arch search")))
                    m_results = mergeRows(stageRows, m_results);
                else m_results = mergeRows(m_results, stageRows);
            }
            m_output.clear();
            if (!m_exe.isEmpty() && !m_job.startsWith(QStringLiteral("aur"))) {
                chainFlatpak(QStringList{QStringLiteral("search"),
                              QStringLiteral("--columns=name,application,version,branch,remotes,description")}
                             + m_chainQuery.split(QLatin1Char(' '), Qt::SkipEmptyParts),
                             QStringLiteral("search for %1").arg(m_chainQuery));
                emit changed(); return;
            }
            m_status = m_results.isEmpty()
                ? QStringLiteral("No matches. Try a shorter search.")
                : QStringLiteral("%1 real result(s) — review before installing.").arg(m_results.size());
            finishResults();
        } else if (m_job.startsWith(QStringLiteral("search")) || m_job.startsWith(QStringLiteral("category"))) {
            const QVariantList rows = enrichRows(parseRows(out, 6));
            if (m_appendStage) m_results = mergeRows(m_results, rows);
            else m_results = rows;
            m_appendStage = false;
            m_status = out.contains(QStringLiteral("No remote"))
                ? QStringLiteral("No Flatpak remote is configured yet — showing Arch results only.")
                : m_results.isEmpty()
                ? QStringLiteral("No matches in Arch repositories or your remotes. Try a shorter search.")
                : QStringLiteral("%1 real result(s) — Arch + Flatpak, dry-run before believing any size.").arg(m_results.size());
            if (!m_stageErrorNote.isEmpty()) {
                m_status += m_stageErrorNote
                    + QStringLiteral(" Arch results may be missing.");
                m_stageErrorNote.clear();
            }
            m_output.clear();
            finishResults();
        } else if (m_job == QStringLiteral("arch update check")) {
            const QVariantList archRows = noUpdates ? QVariantList()
                : enrichRows(parseArchUpdates(out));
            // This stage rechecks Arch only: keep the last known AUR
            // rows instead of wiping them (they vanished from
            // Updates until the next system check, then duplicated).
            const QVariantList aurRows = onlySource(m_updates, QStringLiteral("AUR"));
            m_updates = archRows + aurRows;
            m_systemUpdates = archRows + aurRows;
            noteReboot(m_systemUpdates);
            m_output.clear();
            if (!m_exe.isEmpty()) {
                chainFlatpak({QStringLiteral("remote-ls"), QStringLiteral("--user"), QStringLiteral("--updates"),
                              QStringLiteral("--columns=name,application,version")},
                             QStringLiteral("update check"));
                emit changed(); return;
            }
            m_status = archRows.isEmpty() ? QStringLiteral("No Arch app updates available.")
                : QStringLiteral("%1 Arch update(s) available.").arg(archRows.size());
            if (!aurRows.isEmpty())
                m_status += QStringLiteral(" Plus %1 AUR update(s) from the last "
                    "system check.").arg(aurRows.size());
            if (m_triedLocalUpdateCheck)
                m_status += QStringLiteral(" Checked against the local database only "
                    "(the network check failed%1), so this may be stale.")
                    .arg(m_updateCheckError.isEmpty() ? QString()
                         : QStringLiteral(": ") + m_updateCheckError);
            if (!m_triedLocalUpdateCheck)
                m_updatesCheckedAt =
                    QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
            m_updatesPartial = m_triedLocalUpdateCheck || !aurRows.isEmpty();
            m_systemPartial = m_triedLocalUpdateCheck || !m_aur.isEmpty();
        } else if (m_job == QStringLiteral("update check")) {
            const QVariantList rows = enrichRows(parseRows(out, 3));
            if (m_appendStage) m_updates += rows; else m_updates = rows;
            m_appendStage = false;
            if (m_archUpdateCheckFailed) {
                m_archUpdateCheckFailed = false;
                m_updatesPartial = true;
                m_status = QStringLiteral("%1 Flatpak update(s) found; the Arch update "
                    "check failed, so Arch updates are unknown — not \"up to date\".")
                    .arg(rows.size());
            } else {
                m_status = m_updates.isEmpty() ? QStringLiteral("No app updates available.")
                    : QStringLiteral("%1 app update(s) available — Arch + Flatpak%2.")
                          .arg(m_updates.size())
                          .arg(countSource(m_updates, QStringLiteral("AUR"))
                              ? QStringLiteral(" + AUR from the last system check")
                              : QString());
                if (m_triedLocalUpdateCheck)
                    m_status += QStringLiteral(" Arch was checked against the local "
                        "database only (the network check failed%1), so that part may be stale.")
                    .arg(m_updateCheckError.isEmpty() ? QString()
                         : QStringLiteral(": ") + m_updateCheckError);
                if (!m_triedLocalUpdateCheck)
                    m_updatesCheckedAt =
                        QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
                m_updatesPartial = m_triedLocalUpdateCheck
                    || countSource(m_updates, QStringLiteral("AUR")) > 0;
                m_systemPartial = m_triedLocalUpdateCheck || !m_aur.isEmpty();
            }
            m_output.clear();
        } else if (m_job == QStringLiteral("system update check")) {
            m_systemUpdates = noUpdates ? QVariantList() : enrichRows(parseArchUpdates(out));
            // AUR rows are rechecked by the stage below; old
            // ones are not carried into the fresh list (no
            // stale rows under a fresh check).
            m_previousAurRows.clear();
            noteReboot(m_systemUpdates);
            // Keep Store > Updates in sync: fresh Arch + last known
            // AUR + untouched Flatpak rows.
            m_updates = m_systemUpdates
                        + onlySource(m_updates, QStringLiteral("Flatpak"));
            m_output.clear();
            if (!m_aur.isEmpty()) {
                QTimer::singleShot(0, this, [this] {
                    run({QStringLiteral("-Qua")}, QStringLiteral("aur update check"),
                        trustedExe(m_aur));
                });
                emit changed(); return;
            }
            m_previousAurRows.clear();
            m_systemPartial = m_triedLocalUpdateCheck;
            finishSystemCheck(!m_triedLocalUpdateCheck);
        } else if (m_job == QStringLiteral("aur update check")) {
            QVariantList rows;
            if (!noUpdates) {
                rows = parseArchUpdates(out);
                for (QVariant& v : rows) {
                    QVariantMap m = v.toMap();
                    m[QStringLiteral("source")] = QStringLiteral("AUR");
                    m[QStringLiteral("remotes")] = QStringLiteral("AUR");
                    v = m;
                }
                rows = onlySource(enrichRows(rows), QStringLiteral("AUR"));
            }
            // Replace the AUR portion in both lists — appending was
            // the duplication loop. Recompute the restart flag on
            // the full list too (an AUR kernel/driver counts).
            m_systemUpdates = withoutSource(m_systemUpdates, QStringLiteral("AUR")) + rows;
            m_updates = withoutSource(m_updates, QStringLiteral("AUR")) + rows;
            m_previousAurRows.clear();
            noteReboot(m_systemUpdates);
            m_output.clear();
            m_systemPartial = m_triedLocalUpdateCheck;
            finishSystemCheck(!m_triedLocalUpdateCheck);
        } else if (m_job == QStringLiteral("snapshot status")) {
            int n = 0;
            for (const QString& line : out.split(QLatin1Char('\n')))
                if (!line.trimmed().isEmpty() && line.trimmed().at(0).isDigit()) ++n;
            m_snapshotStatus = QStringLiteral("snapper root config: %1 snapshot(s) — a fresh one is taken before updating.").arg(n);
            m_output.clear();
            m_status = systemStatusLine();
        } else if (m_job == QStringLiteral("arch repos")) {
            m_archRepos.clear();
            for (const QString& line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
                m_archRepos.append(line.trimmed());
            m_output.clear();
            m_status = QStringLiteral("%1 Flatpak source(s), %2 Arch repositor%3.")
                           .arg(m_remotes.size()).arg(m_archRepos.size())
                           .arg(m_archRepos.size() == 1 ? QStringLiteral("y") : QStringLiteral("ies"));
        } else if (m_job == QStringLiteral("sources list")) {
            m_remotes.clear();
            for (const QString& line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                const QStringList c = line.split(QLatin1Char('\t'));
                if (c.size() >= 2)
                    m_remotes.append(QVariantMap{
                        {QStringLiteral("name"), c[0].trimmed()},
                        {QStringLiteral("url"), c[1].trimmed()}});
            }
            m_status = QStringLiteral("%1 source(s) configured.").arg(m_remotes.size());
            m_output.clear();
            const QString pc = trustedExe(QStringLiteral("pacman-conf"));
            if (!pc.isEmpty()) {
                QTimer::singleShot(0, this, [this, pc] {
                    run({QStringLiteral("--repo-list")}, QStringLiteral("arch repos"), pc);
                });
                emit changed(); return;
            }
        } else if (m_job.startsWith(QStringLiteral("system update apply"))) {
            // Latch the restart recommendation BEFORE the recheck:
            // the recheck recomputes the pending-list flag from the
            // (now empty) update list and used to erase it, so the
            // banner vanished exactly when it became true. The
            // latch persists across Store restarts until the boot
            // id changes (see initPersistedState).
            // pacman exits 0 with nothing applied (already
            // updated elsewhere) and with IgnorePkg holdbacks;
            // the snapshot step can also have failed while the
            // update continued (never blocked). The status must
            // say which shape actually happened, and a
            // nothing-to-do run must not latch a restart.
            if (restartLatchState() == 1) m_restartRequired = true;
            const bool nothingToDo = hasExactLine(
                out, QStringLiteral("there is nothing to do"));
            const bool snapshotFailed = hasExactLine(
                out, QStringLiteral("snapshot failed, updating anyway"));
            const int ignored = pacmanIgnoredCount(out);
            // Latch from what actually applied: the pending list
            // can be stale/empty (kernel applied unseen -> no
            // latch, "no restart needed" was false) or list a
            // kernel that never applied. Only when the applied
            // set is unparseable does the pending list decide.
            const PacmanApplied applied = pacmanAppliedNames(out);
            bool appliedRestart = false;
            for (const QString& n : applied.names)
                if (isRestartPackage(n)) appliedRestart = true;
            // Incomplete/truncated applied set: a kernel may sit
            // in the unseen tail (parse output is capped), so
            // latch conservatively instead of claiming no
            // restart. A complete non-core set still does not
            // latch (batch36); the pending list alone never does.
            if (!nothingToDo && (appliedRestart
                    || !applied.complete || m_parseTruncated)) {
                m_restartRequired = true;
                latchRestart();
            }
            if (nothingToDo && ignored) {
                // Everything pending is IgnorePkg-held: pacman did
                // nothing, but the system is NOT up to date.
                m_status = QStringLiteral("Nothing was updated — %1 package(s) were ignored per the pacman configuration and remain outdated.").arg(ignored);
            } else if (nothingToDo) {
                m_status = QStringLiteral("Already up to date — pacman found nothing to do, nothing was updated.");
            }
            if (nothingToDo && m_restartRequired)
                m_status += QStringLiteral(" Restart to use the new kernel/core packages from an earlier update.");
            if (!nothingToDo) {
                m_status = m_restartRequired
                    ? QStringLiteral("System update finished. A restart is recommended when convenient (kernel/core libraries changed) — never forced.")
                    : QStringLiteral("System update finished. No restart needed.");
                if (ignored)
                    m_status += QStringLiteral(" %1 package(s) were ignored per the pacman configuration and remain outdated.").arg(ignored);
            }
            if (snapshotFailed)
                m_status += QStringLiteral(" No snapshot was taken (snapshot creation failed; the update continued).");
            // The Arch rows just applied must not resurrect if
            // the recheck below fails. AUR rows stay:
            // pacman -Syu does not apply them. Nothing-to-do
            // applied nothing, so its rows (e.g. IgnorePkg-held)
            // must survive a failed recheck, not be pruned.
            if (!nothingToDo) pruneUpdateRows(QStringLiteral("Arch"));
            m_forceSystemCheck = true; // never coalesce this recheck away
            QTimer::singleShot(0, this, [this] { checkSystemUpdates(); });
        } else if (m_job.startsWith(QStringLiteral("dry run"))) {
            m_status = QStringLiteral("%1 finished — nothing was installed.").arg(m_job);
        } else {
            m_status = QStringLiteral("%1 finished.").arg(m_job);
            if (m_job.startsWith(QStringLiteral("add source")) ||
                m_job.startsWith(QStringLiteral("remove source"))) {
                // The remote set changed: Flatpak rows on screen
                // may name apps from a remote that no longer
                // exists (or miss a new one). Drop, then recheck.
                m_results = withoutSource(m_results, QStringLiteral("Flatpak"));
                pruneUpdateRows(QStringLiteral("Flatpak"));
                m_pendingUpdateCheck = true;
                QTimer::singleShot(0, this, [this] { refreshRemotes(); });
            } else if (m_job.contains(QStringLiteral("install of")) ||
                m_job.startsWith(QStringLiteral("uninstall")) ||
                m_job.contains(QStringLiteral("remove of")) ||
                m_job.contains(QStringLiteral("update of")) ||
                m_job.startsWith(QStringLiteral("Flatpak update"))) {
                // A successful mutation supersedes the update lists:
                // prune the affected rows from screen at once,
                // then recheck once the installed
                // refresh chain finishes (pending-check drain).
                if (doneKind == QStringLiteral("update-all"))
                    pruneUpdateRows(QStringLiteral("Flatpak"));
                else if ((doneKind == QStringLiteral("update-one")
                          || doneKind == QStringLiteral("uninstall"))
                         && !doneAppId.isEmpty())
                    pruneUpdateRows(QStringLiteral("Flatpak"), doneAppId);
                else if ((doneKind == QStringLiteral("install")
                          || doneKind == QStringLiteral("remove"))
                         && doneSource == QStringLiteral("Arch")
                         && !doneAppId.isEmpty())
                    pruneUpdateRows(QStringLiteral("Arch"), doneAppId);
                if (doneSource == QStringLiteral("Arch")
                    && doneKind != QStringLiteral("install"))
                    m_pendingSystemCheck = true;
                if (doneKind == QStringLiteral("update-all")
                    || doneKind == QStringLiteral("update-one")
                    || doneKind == QStringLiteral("uninstall")
                    || doneSource == QStringLiteral("Arch"))
                    m_pendingUpdateCheck = true;
                QTimer::singleShot(0, this, [this] { refresh(); });
            }
        }
        // Terminal success status carries the latch note like
        // the generic failure status does (batch45), unless it
        // already does: systemStatusLine's tail (snapshot /
        // system+ AUR check) and the system-update-apply
        // verdicts phrase the restart themselves.
        if (m_restartRequired
                && !m_job.startsWith(
                    QStringLiteral("system update apply"))
                && !m_status.contains(QStringLiteral(
                    "Restart recommended when convenient")))
            m_status += QStringLiteral(
                " Restart recommended when convenient "
                "(kernel/core libraries were updated) "
                "— never forced.");
        if (!completedQueueLabel.isEmpty())
            m_status += QStringLiteral(" Queued action completed: %1.")
                            .arg(completedQueueLabel);
        m_progress = -1;
        emit changed();
        schedulePendingChecks();
    });
    connect(&m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;
        // FailedToStart emits NO finished() (verified against Qt):
        // without this, a vanished helper leaked the active queue
        // item (retried by the 5s timer forever), the pending-check
        // flags, and any chained stage (an AUR helper that fails
        // to start left the system check forever unfinished).
        m_busy = false; m_progress = -1;
        // finished() never fires on FailedToStart, so the
        // read-only watchdog armed in run() is still ticking:
        // left armed it fires during the NEXT job and kills it
        // -- including an install/transaction the watchdog must
        // never time out (batch41).
        m_jobTimer.stop();
        // Same latch refresh as the finished-failure exits
        // (batch42 hoist, batch44 parity): Settings may have
        // latched a kernel restart while this job was starting,
        // and FailedToStart never reaches finished() -- without
        // this the restart banner/note stayed hidden until a
        // later job. Before the branches below so the AUR /
        // snapshot status lines (systemStatusLine tail) and the
        // generic status all surface it.
        if (restartLatchState() == 1) m_restartRequired = true;
        const QString latchNote = m_restartRequired
            ? QStringLiteral(" Restart recommended when convenient "
                             "(kernel/core libraries were updated) "
                             "— never forced.")
            : QString();
        const QString why = QStringLiteral("could not start %1: %2")
                                .arg(m_jobExe, m_proc.errorString());
        if (!m_activeQueueId.isEmpty())
            failActiveQueueItem(why); // manual retry, no timer loop
        m_pendingJobKind.clear(); m_cancelledJob = false;
        m_loadingResults = false;
        if (m_job == QStringLiteral("aur update check")) {
            m_systemUpdates = withoutSource(m_systemUpdates, QStringLiteral("AUR"));
            m_updates = withoutSource(m_updates, QStringLiteral("AUR"));
            m_previousAurRows.clear();
            noteReboot(m_systemUpdates);
            m_systemPartial = true;
            m_systemCheckNote = QStringLiteral(
                "The AUR update check could not start, so AUR "
                "updates are unknown.");
            finishSystemCheck(false);
        } else if (m_job == QStringLiteral("snapshot status")) {
            m_snapshotStatus = QStringLiteral(
                "snapper could not start — snapshot safety unproven.");
            m_status = systemStatusLine();
        } else {
            if (m_job == QStringLiteral("arch update check")
                || m_job == QStringLiteral("update check"))
                m_updatesPartial = true;
            if (m_job == QStringLiteral("system update check"))
                m_systemPartial = true;
            m_status = why + QStringLiteral(" — %1 did not run; "
                "nothing is reported as checked or installed.").arg(m_job)
                + latchNote;
        }
        emit changed();
        schedulePendingChecks();
    });
    m_permProc.setProcessChannelMode(QProcess::MergedChannels);
    m_permTimer.setSingleShot(true);
    connect(&m_permTimer, &QTimer::timeout, this, [this] {
        // Read steps only: the timer is armed in
        // runNextPermissionStep() and stopped on
        // finished/FailedToStart, so it cannot fire during
        // the mutating override edit (m_permEditProc), which
        // must never be watchdog-killed mid-write.
        if (m_permProc.state() == QProcess::NotRunning) return;
        m_permTimedOut = true;
        m_permProc.kill();
    });
    connect(&m_permProc, &QProcess::finished, this,
            [this](int code, QProcess::ExitStatus es) {
        m_permTimer.stop();
        // Latch refresh (batch44 sibling parity): a restart
        // latched by Settings during this read must surface in
        // the banner on this exit, not a later job. Summary
        // below stays permissions-only; the flag + changed()
        // carry the banner.
        if (restartLatchState() == 1) m_restartRequired = true;
        const bool timedOut = m_permTimedOut; m_permTimedOut = false;
        const QString out = QString::fromUtf8(m_permProc.readAll());
        const QString label = m_permStepLabels.isEmpty()
            ? QString() : m_permStepLabels.takeFirst();
        const bool ok = es == QProcess::NormalExit && code == 0;
        m_permRaw += QStringLiteral("$ flatpak %1\n%2\n").arg(label, out.trimmed());
        if (timedOut) {
            // Abort the remaining steps: each would arm its
            // own 60s watchdog against the same hung flatpak,
            // re-wedging the sheet step by step. What was
            // already read stays, labelled partial below.
            m_permSteps.clear();
            m_permRaw += QStringLiteral(
                "(timed out after 60 seconds -- flatpak did not "
                "answer; remaining permission steps skipped)\n");
        }
        if (label.contains(QStringLiteral("--show-permissions"))
            || label.contains(QStringLiteral("--show-metadata"))) {
            m_permMainOk = ok;
            if (ok && label.contains(QStringLiteral("--show-permissions")))
                m_permEffective = out;
            if (ok) parsePermissionKeyfile(out,
                label.contains(QStringLiteral("--show-metadata"))
                    ? QStringLiteral("Remote metadata")
                    : QStringLiteral("Package"), m_permRows);
            else
                m_permRows.append(permRow(
                    QStringLiteral("Permissions unavailable"),
                    timedOut
                        ? QStringLiteral("flatpak timed out after 60 "
                                         "seconds — exact output below. "
                                         "Nothing is guessed.")
                        : QStringLiteral("flatpak exited %1 — exact output below. "
                                         "Nothing is guessed.").arg(code),
                    QStringLiteral("caution"), QStringLiteral("Store")));
        } else if (ok && !out.trimmed().isEmpty()) {
            parsePermissionKeyfile(out,
                label.contains(QStringLiteral("global"))
                    ? QStringLiteral("Your global override")
                    : QStringLiteral("Your override"), m_permRows);
        }
        if (!m_permSteps.isEmpty()) { runNextPermissionStep(); return; }
        m_permBusy = false;
        int broad = 0, caution = 0;
        for (const QVariant& v : m_permRows) {
            const QString lvl = v.toMap().value(QStringLiteral("level")).toString();
            if (lvl == QStringLiteral("broad")) ++broad;
            else if (lvl == QStringLiteral("caution")) ++caution;
        }
        QVariantList toggleRows;
        if (m_permEditable && m_permMainOk)
            for (const StorePermEdit::Toggle& t : StorePermEdit::toggles())
                toggleRows << QVariantMap{
                    {QStringLiteral("key"), t.key},
                    {QStringLiteral("label"), t.label},
                    {QStringLiteral("detail"), t.detail},
                    {QStringLiteral("level"), t.level},
                    {QStringLiteral("on"),
                     StorePermEdit::effectiveState(m_permEffective, t.key)}};
        m_permissions = QVariantMap{
            {QStringLiteral("ok"), m_permMainOk},
            {QStringLiteral("title"), m_permTitle},
            {QStringLiteral("note"), m_permNote},
            {QStringLiteral("rows"), m_permRows},
            {QStringLiteral("raw"), m_permRaw.trimmed()},
            {QStringLiteral("editable"), !toggleRows.isEmpty()},
            {QStringLiteral("toggles"), toggleRows},
            {QStringLiteral("summary"), timedOut
                ? (m_permMainOk
                       ? QStringLiteral("Reading permissions timed out "
                                        "after 60 seconds — showing what "
                                        "was read before flatpak stopped "
                                        "answering; overrides may be "
                                        "incomplete.")
                       : QStringLiteral("Reading permissions timed out "
                                        "after 60 seconds — flatpak did "
                                        "not answer. Nothing is guessed."))
                : m_permMainOk
                ? QStringLiteral("%1 permission(s)%2%3 — %4")
                      .arg(m_permRows.size())
                      .arg(broad ? QStringLiteral(", %1 broad").arg(broad) : QString())
                      .arg(caution ? QStringLiteral(", %1 worth a look").arg(caution) : QString())
                      .arg(m_permEditable
                               ? QStringLiteral("toggle below to change "
                                                "your overrides; restart "
                                                "the app to apply")
                               : QStringLiteral("read-only here; change "
                                                "them with flatpak "
                                                "override or Flatseal"))
                : QStringLiteral("Could not read permissions — see the exact output below.")}};
        emit changed();
    });
    connect(&m_permProc, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;
        // FailedToStart emits no finished(): stop the read
        // watchdog or it leaks into the next sheet and kills
        // a healthy step (batch41 leak, permissions edition).
        m_permTimer.stop(); m_permTimedOut = false;
        // Latch refresh (batch44): same omission as the main
        // job's FailedToStart -- banner surfaces on this exit.
        if (restartLatchState() == 1) m_restartRequired = true;
        m_permBusy = false; m_permSteps.clear(); m_permStepLabels.clear();
        m_permissions = QVariantMap{
            {QStringLiteral("ok"), false}, {QStringLiteral("title"), m_permTitle},
            {QStringLiteral("note"), m_permNote}, {QStringLiteral("rows"), QVariantList()},
            {QStringLiteral("raw"), m_permProc.errorString()},
            {QStringLiteral("summary"),
             QStringLiteral("Could not start flatpak — nothing is guessed.")}};
        emit changed();
    });
    m_permEditProc.setProcessChannelMode(QProcess::MergedChannels);
    connect(&m_permEditProc, &QProcess::finished, this,
            [this](int code, QProcess::ExitStatus es) {
        const QString out = QString::fromUtf8(m_permEditProc.readAll()).trimmed();
        m_permBusy = false;
        // Latch refresh (batch44 sibling parity): the failure
        // status below overwrites m_status, so it carries the
        // restart note like the generic job failure does.
        if (restartLatchState() == 1) m_restartRequired = true;
        const QString latchNote = m_restartRequired
            ? QStringLiteral(" Restart recommended when convenient "
                             "(kernel/core libraries were updated) "
                             "— never forced.")
            : QString();
        if (es == QProcess::NormalExit && code == 0) {
            m_status = QStringLiteral("Permissions updated for %1 — restart "
                                      "the app to apply.").arg(m_permAppId)
                + latchNote; // batch45: success exit, same as failure
            // Reload so every toggle shows the effective state the
            // override really produced, never the tapped guess.
            showPermissions(QStringLiteral("Flatpak"), QString(),
                            m_permAppId, true);
        } else {
            m_status = QStringLiteral("Could not change permissions for %1 "
                                      "(flatpak exited %2)%3. Nothing was "
                                      "changed by guessing.")
                           .arg(m_permAppId).arg(code)
                           .arg(out.isEmpty() ? QString()
                                              : QStringLiteral(": ") + out.left(300))
                + latchNote;
            emit changed();
        }
    });
    connect(&m_permEditProc, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;
        m_permBusy = false;
        // Latch refresh + note (batch44): this status overwrite
        // must not hide a restart latched during the attempt.
        if (restartLatchState() == 1) m_restartRequired = true;
        const QString latchNote = m_restartRequired
            ? QStringLiteral(" Restart recommended when convenient "
                             "(kernel/core libraries were updated) "
                             "— never forced.")
            : QString();
        m_status = QStringLiteral("Could not start flatpak to change "
                                  "permissions: ")
            + m_permEditProc.errorString() + latchNote;
        emit changed();
    });
    initPersistedState();
    loadQueue();
    initConnectivity();
    // Enforce Settings > Apps download policy from the start:
    // probe the metered state and reconcile the weekly offload
    // timer with its pref (a pref flipped while Store was closed
    // takes effect now, not whenever Settings next opens).
    refreshDownloadPolicy(true, true);
    // Progress signals must not re-sort the catalogue or rebuild delegates.
    // QList is implicitly shared. A mutation detaches from these snapshots.
    connect(this, &StoreBackend::changed, this, [this] {
        if (!m_lastResults.isSharedWith(m_results)) {
            m_lastResults = m_results;
            emit resultsChanged();
        }
        const bool installedChanged = !m_lastInstalled.isSharedWith(m_installed);
        if (installedChanged || !m_lastUpdates.isSharedWith(m_updates)
                || !m_lastSystemUpdates.isSharedWith(m_systemUpdates)) {
            m_lastInstalled = m_installed;
            m_lastUpdates = m_updates;
            m_lastSystemUpdates = m_systemUpdates;
            if (installedChanged) publishDiscover();
            emit libraryChanged();
        }
    });
    loadPage(0);
    // Live pref changes: Settings writes the shared store file;
    // watch it (and its directory, in case the file is replaced)
    // so toggling either row while Store is open applies at once.
    const QString configDir =
        QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        + QStringLiteral("/GlassOS");
    QDir().mkpath(configDir); // so the directory watch can attach
    auto watchPrefs = [this, configDir] {
        for (const QString& path :
             {configDir, configDir + QStringLiteral("/glass-ui.conf"),
              configDir + QStringLiteral("/glass-settings.conf")})
            if (!m_prefWatcher.files().contains(path)
                && !m_prefWatcher.directories().contains(path))
                m_prefWatcher.addPath(path);
    };
    watchPrefs();
    auto* prefDebounce = new QTimer(this);
    prefDebounce->setSingleShot(true);
    prefDebounce->setInterval(300);
    connect(prefDebounce, &QTimer::timeout, this,
            [this, watchPrefs] {
        watchPrefs(); // a replaced file drops out of the watcher
        refreshDownloadPolicy(true, false);
        processQueue(); // drains if now allowed; gate notifies if not
    });
    connect(&m_prefWatcher, &QFileSystemWatcher::fileChanged,
            prefDebounce, qOverload<>(&QTimer::start));
    connect(&m_prefWatcher, &QFileSystemWatcher::directoryChanged,
            prefDebounce, qOverload<>(&QTimer::start));
    // Queued Flatpak work retries on its own once we're online and
    // idle; the timer also covers "queued while another job ran"
    // and a metered connection becoming unmetered (probe only
    // while work is actually waiting or paused).
    auto* queueTimer = new QTimer(this);
    queueTimer->setInterval(5000);
    connect(queueTimer, &QTimer::timeout, this, [this] {
        if (!m_queue.isEmpty() || downloadsPausedForMetered())
            refreshDownloadPolicy(false, false);
        processQueue();
    });
    queueTimer->start();
    if (!m_queue.isEmpty() && m_connectivityKnown && !m_online)
        m_status = QStringLiteral("%1 queued action(s) waiting for a connection — nothing is installed yet.")
                       .arg(m_queue.size());
    else if (!m_queue.isEmpty() && downloadsPausedForMetered())
        m_status = QStringLiteral("%1 queued action(s) paused — this connection is metered and Settings disallows metered downloads. Nothing is installed yet.")
                       .arg(m_queue.size());
}

QVariantList StoreBackend::categories() const {
    // Category browsing = the full on-device AppStream
    // catalogue for the category, merged with a live labelled
    // Arch + Flatpak search (query) for anything the catalogue
    // misses. appstream = freedesktop categories defining the
    // page; live rows whose metadata places them elsewhere are
    // dropped, rows without metadata stay.
    struct Cat { const char* name; const char* query; QStringList appstream; };
    const QList<Cat> cats = {
        {"Create", "photo", {QStringLiteral("Graphics"), QStringLiteral("AudioVideo")}},
        {"Work", "office", {QStringLiteral("Office")}},
        {"Develop", "editor", {QStringLiteral("Development")}},
        {"Play", "game", {QStringLiteral("Game")}},
        {"Chat", "messenger", {QStringLiteral("Network")}},
        {"Media", "music", {QStringLiteral("AudioVideo"), QStringLiteral("Audio"), QStringLiteral("Video")}},
        {"Learn", "dictionary", {QStringLiteral("Education"), QStringLiteral("Science")}},
        {"Utilities", "utility", {QStringLiteral("Utility"), QStringLiteral("System")}}};
    QVariantList out;
    for (const Cat& c : cats)
        out.append(QVariantMap{{QStringLiteral("name"), QString::fromLatin1(c.name)},
                               {QStringLiteral("query"), QString::fromLatin1(c.query)},
                               {QStringLiteral("appstream"), c.appstream}});
    return out;
}

QVariantList StoreBackend::lanes() const {
    auto lane = [](const QString& name, const QString& tool, const QString& exe,
                   const QString& note) {
        // Availability must match what will actually run:
        // trusted dirs only for every lane tool, compat lanes
        // (wine/waydroid/darling) included (batch 11) — all
        // ship in /usr/bin on Arch, a ~/.local/bin shadow must
        // not report the lane available or stand in for it.
        const QString found = trustedExe(exe);
        if (!found.isEmpty() && exe == QLatin1String("waydroid")
                && !WaydroidState::initialized()) {
            return QVariantMap{{QStringLiteral("name"), name},
                               {QStringLiteral("tool"), tool},
                               {QStringLiteral("available"), false},
                               {QStringLiteral("note"), QStringLiteral("Set up Waydroid with system and vendor images on a Binder-capable host.")}};
        }
        return QVariantMap{{QStringLiteral("name"), name},
                           {QStringLiteral("tool"), tool},
                           {QStringLiteral("available"), !found.isEmpty()},
                           {QStringLiteral("note"), found.isEmpty()
                               ? QStringLiteral("not installed in this build — ") + note : note}};
    };
    return {
        lane(QStringLiteral("Linux"), QStringLiteral("Arch (pacman) / Flatpak / AppImage"),
             trustedExe(QStringLiteral("pacman")).isEmpty()
                 ? QStringLiteral("flatpak") : QStringLiteral("pacman"),
             QStringLiteral("Arch core/extra system packages + per-user Flatpak")),
        lane(QStringLiteral("Windows"), QStringLiteral("Wine / Proton + DXVK"), QStringLiteral("wine"),
             QStringLiteral("per-app prefix; kernel anti-cheat refused")),
        lane(QStringLiteral("Android"), QStringLiteral("Waydroid"), QStringLiteral("waydroid"),
             QStringLiteral("Android in LXC; banking/Play Integrity and some ARM-native apps refused")),
        lane(QStringLiteral("macOS"), QStringLiteral("Darling (experimental)"), QStringLiteral("darling"),
             QStringLiteral("experimental, CLI tools mainly; GUI/Metal not promised"))};
}

bool StoreBackend::masterOn() const { return appManagementMasterOn(); }
bool StoreBackend::refuseIfMasterOff() {
    if (appManagementMasterOn()) return false;
    m_status = kAppManagementOffNote;
    emit changed();
    return true;
}
void StoreBackend::run(const QStringList& args, const QString& what,
                       const QString& exe, const QStringList& env) {
    const QString program = exe.isEmpty() ? m_exe : exe;
    if (program.isEmpty()) {
        m_status = QStringLiteral("required tool is not installed; %1 unavailable, nothing invented.").arg(what);
        // Park a queued item as failed (manual retry): just
        // clearing the active id left it "queued", so the 5s
        // timer retried an unstartable job forever.
        if (!m_activeQueueId.isEmpty()) failActiveQueueItem(m_status);
        m_pendingJobKind.clear();
        emit changed(); return;
    }
    if (m_busy) { m_pendingJobKind.clear(); m_activeQueueId.clear();
        m_status = QStringLiteral("busy: %1 still running").arg(m_job); emit changed(); return; }
    // Privileged gate (security batch 6): a pkexec invocation is
    // only ever the trusted pkexec running a trusted absolute tool
    // (pacman/sh) — a PATH shadow of either must never reach an
    // admin prompt or run as root. Refuse, never fall back.
    const bool privileged =
        QFileInfo(program).fileName() == QStringLiteral("pkexec");
    if (privileged && (!isTrustedExePath(program) || args.isEmpty()
                       || !isTrustedExePath(args.first()))) {
        m_status = QStringLiteral("pkexec or the administrator tool it would run was not found in a trusted system directory, so %1 was not attempted.").arg(what);
        if (!m_activeQueueId.isEmpty()) failActiveQueueItem(m_status);
        m_pendingJobKind.clear();
        emit changed(); return;
    }
    m_job = what; m_jobExe = program; m_busy = true; m_progress = -1;
    ++m_jobSeq;
    m_output.clear(); m_parseOutput.clear(); m_parseTruncated = false;
    m_status = QStringLiteral("running %1…").arg(what);
    QProcessEnvironment e;
    if (privileged) {
        // Sanitized: fixed trusted PATH, polkit-agent session keys
        // only — no LD_*/interpreter hooks reach the root tool.
        // Caller env additions are not honoured for pkexec.
        e = sanitizedPkexecEnv();
    } else {
        // Trusted dirs first in PATH, loader/interpreter hooks
        // stripped — same sanitized env as every side process.
        e = sanitizedToolEnv();
        // Caller additions are hook/PATH-filtered (batch 11):
        // WINEPREFIX passes, LD_*/BASH_ENV/GIT_SSH_COMMAND/
        // SUDO_ASKPASS etc. can never be re-added here.
        applyCallerEnv(e, env);
        // AUR helper only (batch83): a session XDG_CONFIG_HOME
        // redirect would steer yay/paru + makepkg + git config
        // (binaries, prompts) past the env scrubs. Stripped
        // after caller additions so it cannot be re-added;
        // flatpak/routed apps keep their config home.
        const QString exeName = QFileInfo(program).fileName();
        if (exeName == QStringLiteral("yay")
            || exeName == QStringLiteral("paru"))
            stripAurConfigRedirect(e);
        // AUR helper only (batch84): a session XDG_CACHE_HOME
        // or AURDEST redirect would point yay/paru build+clone
        // cache at planted trees (git exec via devel -Qua,
        // planted PKGBUILD reuse on install). Stripped after
        // caller additions so it cannot be re-added;
        // flatpak/routed apps keep their cache home.
            stripAurCacheRedirect(e);
        // AUR helper only (batch85): pin HOME to the passwd
        // home after caller env so a planted session HOME
        // cannot steer yay/paru/git/makepkg config+cache.
            pinAurHelperHome(e);
        // Flatpak only (batch86): strip installation redirects
        // after caller env so they cannot be re-added.
        if (QFileInfo(program).fileName()
            == QStringLiteral("flatpak"))
            stripFlatpakRedirect(e);
    }
    m_proc.setProcessEnvironment(e);
    // Watchdog for read-only jobs only: search/category/detail and
    // update checks must never spin forever on a dead network.
    // Installs and pacman transactions are never timed out.
    // Dry runs are read-only too (flatpak --dry-run / pacman -Sp
    // still hit the network) and the local reads below wedge
    // Store busy just as hard when their tool hangs (batch41).
    const bool readOnly = what.startsWith(QStringLiteral("search"))
        || what.startsWith(QStringLiteral("category"))
        || what.startsWith(QStringLiteral("arch search"))
        || what.startsWith(QStringLiteral("arch category"))
        || what.startsWith(QStringLiteral("aur search"))
        || what.startsWith(QStringLiteral("dry run"))
        || what.contains(QStringLiteral("detail for"))
        || what == QStringLiteral("update check")
        || what == QStringLiteral("arch update check")
        || what == QStringLiteral("system update check")
        || what == QStringLiteral("aur update check")
        || what == QStringLiteral("arch installed")
        || what == QStringLiteral("installed list")
        || what == QStringLiteral("sources list")
        || what == QStringLiteral("arch repos")
        || what == QStringLiteral("install history")
        || what == QStringLiteral("snapshot status");
    m_jobTimedOut = false;
    // Live catalogue fetches get 30s, not 60: a blackholed
    // remote must surface as an error with the catalogue rows
    // still on screen, not a minute of spinner (Dec 26).
    const bool catalogueFetch = what.startsWith(QStringLiteral("search"))
        || what.startsWith(QStringLiteral("category"))
        || what.startsWith(QStringLiteral("arch search"))
        || what.startsWith(QStringLiteral("arch category"))
        || what.startsWith(QStringLiteral("aur search"));
    if (readOnly) m_jobTimer.start(catalogueFetch ? 30000 : 60000);
    else m_jobTimer.stop();
    emit changed();
    m_proc.start(program, args);
}
void StoreBackend::cancel() {
    if (!m_busy) return;
    if (m_job.startsWith(QStringLiteral("Arch ")) || m_job.startsWith(QStringLiteral("system update apply"))) {
        m_status = QStringLiteral("not cancelling %1 — interrupting pacman mid-transaction can corrupt the package database.").arg(m_job);
        emit changed(); return;
    }
    m_cancelledJob = true;
    m_proc.terminate();
    // Bind the delayed kill to this job instance: name alone
    // let a same-name job started inside the grace window
    // inherit the kill (batch41).
    const quint64 seq = m_jobSeq;
    QTimer::singleShot(3000, this, [this, seq] {
        if (m_busy && m_jobSeq == seq) m_proc.kill();
    });
    m_status = QStringLiteral("cancelling %1…").arg(m_job);
    emit changed();
}
void StoreBackend::openUpdates() {
    if (!m_appStream.loaded()) prepareSources();
    refreshFamilyShared();
    refresh();
    // Keep the installed library usable offline. A cached empty package
    // database cannot establish that the system is current.
    if (knownOffline()) return;
    checkUpdates();
    checkSystemUpdates();
}

void StoreBackend::refreshFamilyShared() {
    // Settings > Family purchase/subscription sharing writes
    // purchases.json / subscriptions.json under
    // /var/lib/vision/family/<user>/ (world-readable, daily
    // timer). Other accounts' entries only; malformed files
    // are skipped, never guessed at.
    QString varRoot = storeQaEnv("GLASS_STORE_VAR_ROOT");
    if (varRoot.isEmpty()) varRoot = QStringLiteral("/var");
    const QString base = varRoot
        + QStringLiteral("/lib/vision/family");
    const QString me = qEnvironmentVariable("USER");
    QVariantList out;
    for (const QString& user :
         QDir(base).entryList(QDir::Dirs | QDir::NoDotAndDotDot,
                              QDir::Name)) {
        if (user == me) continue;
        for (const QString& file :
             {QStringLiteral("purchases.json"),
              QStringLiteral("subscriptions.json")}) {
            QFile f(base + QLatin1Char('/') + user
                    + QLatin1Char('/') + file);
            if (!f.open(QIODevice::ReadOnly)) continue;
            const QJsonDocument doc =
                QJsonDocument::fromJson(f.readAll());
            if (!doc.isObject()) continue;
            const QJsonObject root = doc.object();
            const QString updated = root.value(
                QStringLiteral("updated")).toString();
            const bool apps = file.startsWith(
                QStringLiteral("purchases"));
            const QJsonArray rows = root.value(
                apps ? QStringLiteral("apps")
                     : QStringLiteral("remotes")).toArray();
            for (const QJsonValue& v : rows) {
                const QJsonObject row = v.toObject();
                QVariantMap entry;
                entry[QStringLiteral("user")] = user;
                entry[QStringLiteral("kind")] = apps
                    ? QStringLiteral("app")
                    : QStringLiteral("remote");
                entry[QStringLiteral("name")] = row.value(
                    QStringLiteral("name")).toString();
                entry[QStringLiteral("appId")] = row.value(
                    QStringLiteral("appId")).toString();
                entry[QStringLiteral("url")] = row.value(
                    QStringLiteral("url")).toString();
                entry[QStringLiteral("version")] = row.value(
                    QStringLiteral("version")).toString();
                entry[QStringLiteral("updated")] = updated;
                if (!entry.value(QStringLiteral("name"))
                         .toString().isEmpty())
                    out.append(entry);
            }
        }
    }
    m_familyShared = out;
}
void StoreBackend::readAutoUpdateStatus() {
    // glass-auto-update writes state/time/detail to
    // /var/lib/glassos/auto-update-status on every run.
    QString path = storeQaEnv("GLASS_AUTO_UPDATE_STATUS");
    if (path.isEmpty())
        path = QStringLiteral("/var/lib/glassos/auto-update-status");
    QFile f(path);
    QString state, when, detail;
    if (f.open(QIODevice::ReadOnly)) {
        const QString text = QString::fromUtf8(f.read(8192));
        for (const QString& line : text.split(QLatin1Char('\n'))) {
            if (line.startsWith(QStringLiteral("state=")))
                state = line.mid(6).trimmed();
            else if (line.startsWith(QStringLiteral("time=")))
                when = line.mid(5).trimmed();
            else if (line.startsWith(QStringLiteral("detail=")))
                detail = line.mid(7).trimmed();
        }
    }
    auto clean = [](QString s) {
        for (QChar& c : s)
            if (c.unicode() < 0x20 || c.unicode() == 0x7f)
                c = QLatin1Char(' ');
        return s.left(200).trimmed();
    };
    state = clean(state); when = clean(when); detail = clean(detail);
    m_autoUpdateFailed = state == QStringLiteral("failed");
    if (state.isEmpty())
        m_autoUpdateStatus =
            QStringLiteral("No automatic update run recorded yet.");
    else if (m_autoUpdateFailed)
        m_autoUpdateStatus = QStringLiteral(
            "Automatic update failed%1: %2. Use Retry to run it now.")
            .arg(when.isEmpty() ? QString()
                                : QStringLiteral(" at %1").arg(when),
                 detail.isEmpty()
                     ? QStringLiteral("no detail recorded") : detail);
    else if (state == QStringLiteral("success"))
        m_autoUpdateStatus = QStringLiteral(
            "Last automatic update %1%2.")
            .arg(detail.isEmpty() ? QStringLiteral("finished")
                                  : detail,
                 when.isEmpty() ? QString()
                                : QStringLiteral(" at %1").arg(when));
    else
        m_autoUpdateStatus = QStringLiteral("Automatic update %1%2%3.")
            .arg(state,
                 detail.isEmpty() ? QString()
                                  : QStringLiteral(": %1").arg(detail),
                 when.isEmpty() ? QString()
                                : QStringLiteral(" (%1)").arg(when));
}
void StoreBackend::retryAutoUpdate() {
    if (m_busy) {
        m_status = QStringLiteral(
            "Another Store job is running; retry the automatic "
            "update when it finishes.");
        emit changed(); return;
    }
    const QString pk = pkexecPath();
    const QString systemctl = trustedExe(QStringLiteral("systemctl"));
    if (pk.isEmpty() || systemctl.isEmpty()) {
        m_status = QStringLiteral(
            "pkexec/systemctl not found in a trusted system "
            "directory; automatic update retry not attempted, "
            "nothing faked.");
        emit changed(); return;
    }
    // --no-block queues the oneshot install; its outcome lands
    // in the status file this banner reads.
    run({systemctl, QStringLiteral("start"),
         QStringLiteral("--no-block"),
         QStringLiteral("glass-update-install.service")},
        QStringLiteral("automatic update retry"), pk);
}
void StoreBackend::refresh() {
    readAutoUpdateStatus();
    if (m_pacman.isEmpty() && m_exe.isEmpty()) {
        m_status = QStringLiteral("Neither pacman nor flatpak is installed here; "
            "the installed list is unavailable, nothing invented.");
        emit changed(); return;
    }
    if (m_busy || m_chainPending) {
        // Background refresh must not evict a queued user
        // search/category from the single pending slot: that
        // fetch was lost and its page kept stale rows.
        if (m_pendingCatalogKind != QStringLiteral("search")
                && m_pendingCatalogKind != QStringLiteral("category")) {
            m_pendingCatalogKind = QStringLiteral("refresh");
            m_pendingCatalogArg.clear();
        }
        schedulePendingChecks(); return;
    }
    m_appendStage = false; m_chainQuery = QStringLiteral("");
    if (!m_pacman.isEmpty()) {
        run({QStringLiteral("-Qe")}, QStringLiteral("arch installed"), m_pacman);
        return;
    }
    run({QStringLiteral("list"), QStringLiteral("--user"), QStringLiteral("--app"),
         QStringLiteral("--columns=name,application,version")}, QStringLiteral("installed list"));
}
void StoreBackend::search(const QString& query) {
    const QString q = query.trimmed();
    if (q.isEmpty()) { m_status = QStringLiteral("type a search first"); emit changed(); return; }
    // Every token reaches pacman/yay/flatpak as an argument: a
    // later token like "--config=/tmp/x" would be parsed as an
    // option, not a search term. Refuse dash-led tokens anywhere.
    for (const QString& tok : q.split(QLatin1Char(' '), Qt::SkipEmptyParts))
        if (tok.startsWith(QLatin1Char('-'))) {
            m_status = QStringLiteral("search terms may not start with '-'");
            emit changed(); return;
        }
    if (!m_appStream.loaded() || (!m_indexRequested && !q.startsWith(QStringLiteral("aur:")))) {
        m_waitingKind = QStringLiteral("search");
        m_waitingText = q;
        m_results.clear();
        m_loadingResults = true;
        prepareSources(!q.startsWith(QStringLiteral("aur:")));
        emit changed();
        return;
    }
    if (m_pacman.isEmpty() && m_exe.isEmpty() && !q.startsWith(QStringLiteral("aur:"))) {
        m_loadingResults = false;
        m_status = QStringLiteral("Neither pacman nor flatpak is installed here; "
            "search is unavailable, nothing invented.");
        emit changed(); return;
    }
    if (m_busy || m_chainPending) {
        // Latest request wins; it runs when the current job ends
        // instead of being dropped as "busy" (zero-row Discover).
        m_pendingCatalogKind = QStringLiteral("search");
        m_pendingCatalogArg = q;
        m_loadingResults = true;
        m_results.clear(); // queued live fetch: never show last search
        m_status = QStringLiteral("Search for \u201c%1\u201d queued — runs when %2 finishes.")
                       .arg(q, m_job);
        schedulePendingChecks(); emit changed(); return;
    }
    QSettings st(QStringLiteral("GlassOS"), QStringLiteral("glass-store"));
    QStringList recent = st.value(QStringLiteral("recentSearches")).toStringList();
    recent.removeAll(q); recent.prepend(q);
    while (recent.size() > 8) recent.removeLast();
    st.setValue(QStringLiteral("recentSearches"), recent);
    m_appendStage = false;
    m_pendingCategoryCats.clear();
    m_mergeResults = false;
    m_loadingResults = true;
    m_results.clear();
    if (!q.startsWith(QStringLiteral("aur:")) && !m_packageIndex.isEmpty()) {
        m_results = markInstalled(StoreCatalog::search(m_packageIndex, q));
        m_mergeResults = !m_results.isEmpty();
        if (knownOffline() && m_mergeResults) {
            m_loadingResults = false;
            m_status = tr("Offline · showing matches from the Arch package index.");
            emit changed();
            return;
        }
    }
    emit changed();
    if (q.startsWith(QStringLiteral("aur:"))) {
        const QString term = q.mid(4).trimmed();
        if (m_aur.isEmpty() || term.isEmpty() || term.startsWith(QLatin1Char('-'))) {
            m_loadingResults = false;
            m_status = m_aur.isEmpty()
                ? QStringLiteral("AUR helper (yay/paru) is not installed; AUR search unavailable, nothing invented.")
                : QStringLiteral("type a term after aur:");
            emit changed(); return;
        }
        m_chainQuery = QString();
        run(QStringList{QStringLiteral("-Ss")} + term.split(QLatin1Char(' '), Qt::SkipEmptyParts),
            QStringLiteral("aur search for %1").arg(term),
            trustedExe(m_aur));
        return;
    }
    m_chainQuery = q;
    if (!m_pacman.isEmpty()) {
        run(QStringList{QStringLiteral("-Ss")} + q.split(QLatin1Char(' '), Qt::SkipEmptyParts),
            QStringLiteral("arch search for %1").arg(q), m_pacman);
        return;
    }
    run(QStringList{QStringLiteral("search"),
         QStringLiteral("--columns=name,application,version,branch,remotes,description")}
            + q.split(QLatin1Char(' '), Qt::SkipEmptyParts),
        QStringLiteral("search for %1").arg(q));
}
void StoreBackend::browseCategory(const QString& category) {
    for (const QVariant& v : categories()) {
        const QVariantMap c = v.toMap();
        if (c.value(QStringLiteral("name")).toString() == category) {
            if (!m_appStream.loaded()) {
                m_waitingKind = QStringLiteral("category");
                m_waitingText = category;
                m_results.clear();
                m_loadingResults = true;
                prepareSources();
                emit changed();
                return;
            }
            if (m_pacman.isEmpty() && m_exe.isEmpty()) {
                m_loadingResults = false;
                m_status = QStringLiteral("Neither pacman nor flatpak is installed "
                    "here; categories are unavailable, nothing invented.");
                emit changed(); return;
            }
            if (m_busy || m_chainPending) {
                m_pendingCatalogKind = QStringLiteral("category");
                m_pendingCatalogArg = category;
                m_loadingResults = true;
                // Seed this category's catalogue rows now, exactly
                // as the unqueued path does: leaving the previous
                // page's rows up showed the wrong apps/count for
                // this category until the queued fetch ran.
                m_pendingCategoryCats =
                    c.value(QStringLiteral("appstream")).toStringList();
                m_mergeResults = true;
                m_results = markInstalled(
                    catalogRows(m_pendingCategoryCats));
                m_status = QStringLiteral("%1 queued — loads when %2 finishes.")
                               .arg(category, m_job);
                schedulePendingChecks(); emit changed(); return;
            }
            const QString q = c.value(QStringLiteral("query")).toString();
            m_pendingCategoryCats =
                c.value(QStringLiteral("appstream")).toStringList();
            m_appendStage = false; m_chainQuery = q;
            // Full category load first: every catalogue app in
            // this category, immediately (on-device AppStream
            // data, not a downloaded cache). The live Arch +
            // Flatpak stages then merge in anything the
            // catalogue misses. This is the fix for Create
            // showing 1/few apps: the old page was only the
            // first batch of a narrow AND-search.
            m_mergeResults = true;
            m_loadingResults = true;
            m_results = markInstalled(
                catalogRows(m_pendingCategoryCats));
            m_status = QStringLiteral("%1 apps in %2 — checking Arch "
                                      "and Flatpak for more\u2026")
                           .arg(m_results.size()).arg(category);
            emit changed();
            if (!m_pacman.isEmpty()) {
                run(QStringList{QStringLiteral("-Ss")} + q.split(QLatin1Char(' '), Qt::SkipEmptyParts),
                    QStringLiteral("arch category %1").arg(category), m_pacman);
                return;
            }
            run(QStringList{QStringLiteral("search"),
                 QStringLiteral("--columns=name,application,version,branch,remotes,description")}
                    + q.split(QLatin1Char(' '), Qt::SkipEmptyParts),
                QStringLiteral("category %1").arg(category));
            return;
        }
    }
    m_status = QStringLiteral("unknown category: %1").arg(category); emit changed();
}
static bool checkIds(StoreBackend* self, const QString& remote, const QString& appId, QString& err) {
    Q_UNUSED(self)
    if (!safeId(remote) || !safeId(appId)) {
        err = QStringLiteral("refused: remote/app id contains characters outside [A-Za-z0-9._-]");
        return false;
    }
    return true;
}
void StoreBackend::detail(const QString& remote, const QString& appId) {
    if (remote.isEmpty()) {
        m_status = QStringLiteral("No Flatpak remote is known for %1 — not guessing one.").arg(appId);
        emit changed(); return;
    }
    QString err;
    if (!checkIds(this, remote, appId, err)) { m_status = err; emit changed(); return; }
    run({QStringLiteral("remote-info"), QStringLiteral("--user"), remote, appId},
        QStringLiteral("detail for %1").arg(appId));
}
void StoreBackend::dryRun(const QString& remote, const QString& appId) {
    if (remote.isEmpty()) {
        m_status = QStringLiteral("No Flatpak remote is known for %1 — not guessing one, nothing installed.").arg(appId);
        emit changed(); return;
    }
    QString err;
    if (!checkIds(this, remote, appId, err)) { m_status = err; emit changed(); return; }
    run({QStringLiteral("install"), QStringLiteral("--user"), QStringLiteral("--dry-run"),
         QStringLiteral("--noninteractive"), remote, appId},
        QStringLiteral("dry run of %1 from %2").arg(appId, remote));
}
bool StoreBackend::flatpakInstallGateAllows(const QString& what,
                                            bool mayPrompt) {
    // Fixed system paths, exactly where Settings writes the
    // rules; no env override (a leaked session env must not
    // point the gate at an empty file and ungate installs).
    auto readRule = [](const QString& path, bool& unreadable) {
        QFile f(path);
        if (!f.exists()) { unreadable = false; return QString(); }
        if (!f.open(QIODevice::ReadOnly)) {
            unreadable = true; return QString();
        }
        unreadable = false;
        return QString::fromUtf8(f.readAll());
    };
    bool askUnreadable = false, storeUnreadable = false;
    const QString askText = readRule(
        QStringLiteral("/etc/polkit-1/rules.d/"
                       "49-vision-ask-to-buy.rules"),
        askUnreadable);
    const QString storeText = readRule(
        QStringLiteral("/etc/polkit-1/rules.d/"
                       "47-vision-store.rules"),
        storeUnreadable);
    if (askUnreadable || storeUnreadable) {
        // Fail closed: a restriction file that exists but
        // cannot be read is not proof installs are allowed.
        m_status = QStringLiteral(
            "A Settings restriction rule exists but could not be "
            "read, so %1 was not attempted.").arg(what);
        emit changed(); return false;
    }
    switch (StoreInstallGate::decide(askText.toStdString(),
                                     storeText.toStdString())) {
    case StoreInstallGate::Decision::Allow:
        return true;
    case StoreInstallGate::Decision::DenyStoreContentNone:
        m_status = QStringLiteral(
            "Allowed store content is set to None in Settings "
            "(Screen Time > Content & Privacy Restrictions), "
            "so %1 was refused.").arg(what);
        emit changed(); return false;
    case StoreInstallGate::Decision::NeedAdminApproval:
        break;
    }
    if (!mayPrompt) {
        m_status = QStringLiteral(
            "Ask to buy is on in Settings, so %1 needs "
            "administrator approval; retry it manually to "
            "approve.").arg(what);
        emit changed(); return false;
    }
    const QString pk = pkexecPath();
    const QString trueExe = trustedExe(QStringLiteral("true"));
    if (pk.isEmpty() || trueExe.isEmpty()) {
        m_status = QStringLiteral(
            "Ask to buy is on in Settings, but pkexec was not "
            "found in a trusted system directory, so %1 was "
            "not attempted.").arg(what);
        emit changed(); return false;
    }
    m_status = QStringLiteral(
        "Ask to buy is on: administrator approval is needed "
        "for %1…").arg(what);
    emit changed();
    // Approval only: pkexec true runs nothing as root beyond
    // the no-op; the install itself stays the --user lane.
    // Synchronous like the other short captures, with room to
    // type a password; a dismissed prompt refuses the install.
    QProcess proc;
    proc.setProcessEnvironment(sanitizedPkexecEnv());
    proc.start(pk, {trueExe});
    if (!proc.waitForFinished(120000)) {
        proc.kill(); proc.waitForFinished(1000);
        m_status = QStringLiteral(
            "Administrator approval for %1 timed out; nothing "
            "was installed.").arg(what);
        emit changed(); return false;
    }
    if (proc.exitStatus() != QProcess::NormalExit
        || proc.exitCode() != 0) {
        m_status = QStringLiteral(
            "Administrator approval for %1 was not given; "
            "nothing was installed.").arg(what);
        emit changed(); return false;
    }
    return true;
}
void StoreBackend::install(const QString& remote, const QString& appId) {
    if (refuseIfMasterOff()) return;
    if (remote.isEmpty()) {
        m_status = QStringLiteral("No Flatpak remote is known for %1 — not guessing one, nothing installed.").arg(appId);
        emit changed(); return;
    }
    QString err;
    if (!checkIds(this, remote, appId, err)) { m_status = err; emit changed(); return; }
    if (!flatpakInstallGateAllows(
            QStringLiteral("install of %1").arg(appId), true))
        return;
    m_pendingJobKind = QStringLiteral("install");
    m_pendingJobSource = QStringLiteral("Flatpak");
    m_pendingJobRemote = remote; m_pendingJobAppId = appId;
    run({QStringLiteral("install"), QStringLiteral("--user"),
         QStringLiteral("--noninteractive"), remote, appId},
        QStringLiteral("install of %1 from %2").arg(appId, remote));
}
QVariant StoreBackend::leftoverScan(const QString& appId) const {
    // What uninstall --delete-data would remove: ~/.var/app/<id> tree.
    if (!safeId(appId))
        return QVariant(QVariantMap{{QStringLiteral("ok"), false},
            {QStringLiteral("text"), QStringLiteral("refused: unsafe app id")}});
    const QString dir = QDir::homePath() + QStringLiteral("/.var/app/") + appId;
    qint64 bytes = 0; int files = 0;
    QDirIterator it(dir, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) { it.next(); bytes += it.fileInfo().size(); ++files; }
    return QVariant(QVariantMap{
        {QStringLiteral("ok"), true}, {QStringLiteral("path"), dir},
        {QStringLiteral("files"), files}, {QStringLiteral("size"), humanSize(bytes)},
        {QStringLiteral("text"), files
            ? QStringLiteral("Leftover data: %1 file(s), %2 in %3 — removed on uninstall.")
                  .arg(files).arg(humanSize(bytes), dir)
            : QStringLiteral("No leftover data found in %1.").arg(dir)}});
}
void StoreBackend::uninstall(const QString& appId) {
    if (refuseIfMasterOff()) return;
    if (!safeId(appId)) {
        m_status = QStringLiteral("refused: app id contains characters outside [A-Za-z0-9._-]");
        emit changed(); return;
    }
    m_pendingJobKind = QStringLiteral("uninstall");
    m_pendingJobSource = QStringLiteral("Flatpak");
    m_pendingJobRemote.clear(); m_pendingJobAppId = appId;
    run({QStringLiteral("uninstall"), QStringLiteral("--user"),
         QStringLiteral("--noninteractive"), QStringLiteral("--delete-data"), appId},
        QStringLiteral("uninstall of %1 (with leftover data removal)").arg(appId));
}
void StoreBackend::checkUpdates() {
    // Settings may have latched a kernel restart while Store
    // runs (batch40, same class as security39): refresh the
    // banner before any status this check overwrites.
    if (restartLatchState() == 1) m_restartRequired = true;
    if (m_busy) { m_pendingUpdateCheck = true; schedulePendingChecks(); return; }
    // One tap can call this twice in the same turn (sidebar sets
    // the page, whose change handler checks, then the click
    // handler checks again): the second call used to arm a full
    // duplicate recheck. Coalesce calls within 350ms of a start;
    // a deliberate later recheck is unaffected.
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (!m_forceUpdateCheck && m_lastUpdateCheckStart
        && now - m_lastUpdateCheckStart < 350) return;
    m_forceUpdateCheck = false;
    m_lastUpdateCheckStart = now;
    m_triedLocalUpdateCheck = false; m_archUpdateCheckFailed = false;
    m_updateCheckError.clear();
    // All app updates: Arch (checkupdates = read-only temp sync DB,
    // never a partial -Sy) then Flatpak, merged with source labels.
    m_appendStage = false; m_chainQuery = QStringLiteral("");
    const QString cu = usableCheckupdates();
    if (!cu.isEmpty()) {
        run({}, QStringLiteral("arch update check"), cu);
        return;
    }
    if (!m_pacman.isEmpty()) {
        run({QStringLiteral("-Qu")}, QStringLiteral("arch update check"), m_pacman);
        return;
    }
    run({QStringLiteral("remote-ls"), QStringLiteral("--user"), QStringLiteral("--updates"),
         QStringLiteral("--columns=name,application,version")}, QStringLiteral("update check"));
}
void StoreBackend::applyUpdates() {
    if (refuseIfMasterOff()) return;
    m_pendingJobKind = QStringLiteral("update-all");
    m_pendingJobSource = QStringLiteral("Flatpak");
    m_pendingJobRemote.clear(); m_pendingJobAppId.clear();
    run({QStringLiteral("update"), QStringLiteral("--user"),
         QStringLiteral("--noninteractive")}, QStringLiteral("Flatpak update"));
}

QVariant StoreBackend::analyseFile(const QString& rawPath) const {
    QString path = rawPath.trimmed();
    if (path.startsWith(QStringLiteral("~/"))) path = QDir::homePath() + path.mid(1);
    const QFileInfo fi(path);
    // Unified routing model (compatroute.h): score factors, severity
    // blockers, alternative lane and every gate reason come from one
    // pure table shared with the test harness; this wrapper only
    // gathers filesystem facts (magic head, DMG trailer, .app bundle
    // shape, lane-tool presence) the pure logic must not probe itself.
    CompatRoute::Input in;
    in.fileName = fi.fileName();
    in.exists = fi.exists();
    in.isDir = fi.isDir();
    in.appBundleValid = fi.isDir()
        && QFileInfo::exists(path + QStringLiteral("/Contents/Info.plist"));
    in.hostArch = QSysInfo::currentCpuArchitecture();
    if (fi.isFile()) {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) {
            // Security batch816: a .flatpakref's Name/Url must
            // be parsed from the file (compatroute.h), and a
            // long Title/GPGKey line can push them past the
            // 1024-byte magic head. Read a bounded full ref.
            const qint64 kFlatpakRefHeadBytes = 65536;
            in.head = f.read(fi.suffix().compare(
                                 QStringLiteral("flatpakref"),
                                 Qt::CaseInsensitive) == 0
                                 ? kFlatpakRefHeadBytes
                                 : 1024);
            if (f.size() > 512 && f.seek(f.size() - 512))
                in.trailer = f.read(512);
        }
    }
    CompatRoute::Verdict v = CompatRoute::analyse(in);
    // Presence is trusted-dirs only, matching the launch below:
    // a PATH shadow must not make a missing lane tool look
    // installed (batch 11).
    const bool toolPresent = v.tool.isEmpty()
        || !trustedExe(v.tool).isEmpty();
    in.toolPresent = toolPresent;
    if (v.lane == QLatin1String("Android")) {
        in.androidInitialized = WaydroidState::initialized();
    }
    CompatRoute::applyGates(v, in);
    QVariantList blockersList, factorsList;
    for (const CompatRoute::Blocker& b : v.blockers)
        blockersList.append(QVariantMap{{QStringLiteral("severity"), b.severity},
                                        {QStringLiteral("code"), b.code},
                                        {QStringLiteral("text"), b.text}});
    for (const CompatRoute::Factor& f : v.factors)
        factorsList.append(QVariantMap{{QStringLiteral("label"), f.label},
                                       {QStringLiteral("delta"), f.delta}});
    return QVariant(QVariantMap{
        {QStringLiteral("file"), fi.fileName()}, {QStringLiteral("path"), fi.absoluteFilePath()},
        {QStringLiteral("exists"), fi.exists()},
        {QStringLiteral("size"), fi.isFile() ? humanSize(fi.size()) : QStringLiteral("—")},
        {QStringLiteral("lane"), v.lane}, {QStringLiteral("format"), v.format},
        {QStringLiteral("score"), v.score}, {QStringLiteral("band"), v.band},
        {QStringLiteral("verdict"), v.verdict}, {QStringLiteral("route"), v.route},
        {QStringLiteral("blockers"), CompatRoute::blockersText(v)},
        {QStringLiteral("blockersList"), blockersList},
        {QStringLiteral("scoreFactors"), factorsList},
        {QStringLiteral("scoreWhy"), CompatRoute::factorsText(v)},
        {QStringLiteral("alternative"), v.alternative},
        {QStringLiteral("darlingClass"), v.darlingClass},
        {QStringLiteral("gateReasons"), v.gateReasons},
        {QStringLiteral("tool"), v.tool},
        {QStringLiteral("toolPresent"), toolPresent},
        {QStringLiteral("canRoute"), v.canRoute}});
}

void StoreBackend::routeFile(const QString& rawPath) {
    if (refuseIfMasterOff()) return;
    const QVariantMap v = analyseFile(rawPath).toMap();
    const QString path = v.value(QStringLiteral("path")).toString();
    const QString lane = v.value(QStringLiteral("lane")).toString();
    const int score = v.value(QStringLiteral("score")).toInt();
    if (!v.value(QStringLiteral("exists")).toBool()) {
        m_status = QStringLiteral("file not found: %1 — nothing routed.").arg(path);
        emit changed(); return;
    }
    // Single gate: the same reasons that disabled the button. Covers
    // score floor, verdict-only formats (deb/rpm, macOS GUI/container)
    // and missing lane tools — no second, divergent check here.
    if (!v.value(QStringLiteral("canRoute")).toBool()) {
        const QStringList gates = v.value(QStringLiteral("gateReasons")).toStringList();
        m_status = QStringLiteral("refused (%1/100): %2").arg(score)
                       .arg(gates.isEmpty() ? v.value(QStringLiteral("verdict")).toString()
                                            : gates.join(QLatin1Char(' ')));
        emit changed(); return;
    }
    const QString tool = v.value(QStringLiteral("tool")).toString();
    const QString ext = QFileInfo(path).suffix().toLower();
    if (QFileInfo(path).fileName().toLower().contains(QStringLiteral(".pkg.tar."))) {
        const QString pk = pkexecPath();
        if (pk.isEmpty() || m_pacman.isEmpty()) {
            m_status = QStringLiteral("pkexec/pacman not found in a trusted system directory; Arch package installs need admin authorisation, nothing faked.");
            emit changed(); return;
        }
        run({m_pacman,
             QStringLiteral("-U"), QStringLiteral("--noconfirm"), path},
            QStringLiteral("Arch package install of %1").arg(QFileInfo(path).fileName()), pk);
    } else if (lane == QStringLiteral("Linux") && (ext == QLatin1String("flatpakref") || ext == QLatin1String("flatpak"))) {
        // Explicit user action: no metered/offline pre-gate
        // (Pratik Dec 20: useless safety checks hata do). The
        // metered pause still applies to automatic queued
        // retries in processQueue(). The Ask to buy /
        // store-content gate (batch1095) is not a safety
        // check of that kind: it is the restriction itself.
        if (!flatpakInstallGateAllows(
                QStringLiteral("install of %1")
                    .arg(QFileInfo(path).fileName()), true))
            return;
        run({QStringLiteral("install"), QStringLiteral("--user"),
             QStringLiteral("--noninteractive"), path},
            QStringLiteral("install of %1").arg(QFileInfo(path).fileName()));
    } else if (lane == QStringLiteral("Linux") && ext == QLatin1String("appimage")) {
        QFile::setPermissions(path, QFile::permissions(path) | QFileDevice::ExeOwner);
        const bool ok = startDetachedSanitized(path);
        // startDetached only proves exec started; a FUSE/arch
        // failure exits async, so do not claim it is running.
        m_status = ok ? QStringLiteral("started AppImage %1 — if no window appears, FUSE or CPU architecture is the usual cause").arg(QFileInfo(path).fileName())
                      : QStringLiteral("could not launch AppImage %1 (FUSE missing?)").arg(path);
        emit changed();
    } else if (lane == QStringLiteral("Windows")) {
        // Per-app prefix under ~/.local/share/glass-compat/wine/<name>.
        // Sanitise the prefix name: completeBaseName("...exe") is
        // "..", which would make the prefix glass-compat/ itself.
        QString appName = QFileInfo(path).completeBaseName();
        appName.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9._-]+")),
                        QStringLiteral("-"));
        while (appName.startsWith(QLatin1Char('.'))) appName.remove(0, 1);
        if (appName.isEmpty()) appName = QStringLiteral("windows-app");
        const QString prefix = QDir::homePath() + QStringLiteral("/.local/share/glass-compat/wine/")
            + appName;
        if (!QDir().mkpath(prefix) || !QFileInfo(prefix).isWritable()
                || QFileInfo(prefix).isSymLink()) {
            m_status = tr("Cannot prepare the Wine prefix. Check folder permissions.");
            emit changed();
            return;
        }
        run(ext == QLatin1String("msi")
                ? QStringList{QStringLiteral("msiexec"), QStringLiteral("/i"), path}
                : QStringList{path},
            QStringLiteral("Windows install of %1 (prefix %2)").arg(QFileInfo(path).fileName(), prefix),
            trustedExe(QStringLiteral("wine")),
            {QStringLiteral("WINEPREFIX=") + prefix});
    } else if (lane == QStringLiteral("Android")) {
        run({QStringLiteral("app"), QStringLiteral("install"), path},
            QStringLiteral("Android install of %1").arg(QFileInfo(path).fileName()),
            trustedExe(QStringLiteral("waydroid")));
    } else if (lane == QStringLiteral("macOS")
               && v.value(QStringLiteral("darlingClass")).toString() == QStringLiteral("cli")) {
        // Darling CLI-only gate: only a bare Mach-O reaches here
        // (.app/.dmg/.pkg are verdict-only in compatroute.h). Run it
        // in the Darling shell and label it experimental in status;
        // a GUI-framework failure surfaces as tool output, not a
        // fake success.
        run({QStringLiteral("shell"), path},
            QStringLiteral("Darling experimental CLI run of %1").arg(QFileInfo(path).fileName()),
            trustedExe(QStringLiteral("darling")));
    } else if (lane == QStringLiteral("Linux")
               && v.value(QStringLiteral("format")).toString() == QStringLiteral("elf")) {
        QFile::setPermissions(path, QFile::permissions(path) | QFileDevice::ExeOwner);
        const bool ok = startDetachedSanitized(path);
        m_status = ok ? QStringLiteral("started %1 — if no window appears, missing libraries are the usual cause").arg(QFileInfo(path).fileName())
                      : QStringLiteral("could not launch %1").arg(path);
        emit changed();
    } else {
        m_status = QStringLiteral("no automatic route for %1 (%2/100) — %3")
                       .arg(lane).arg(score).arg(v.value(QStringLiteral("verdict")).toString());
        emit changed();
    }
}

QStringList StoreBackend::recentSearches() const {
    return QSettings(QStringLiteral("GlassOS"), QStringLiteral("glass-store"))
        .value(QStringLiteral("recentSearches")).toStringList();
}
void StoreBackend::clearRecentSearches() {
    QSettings(QStringLiteral("GlassOS"), QStringLiteral("glass-store"))
        .remove(QStringLiteral("recentSearches"));
    emit changed();
}
void StoreBackend::refreshRemotes() {
    if (m_busy || m_chainPending) {
        m_pendingCatalogKind = QStringLiteral("remotes");
        m_pendingCatalogArg.clear();
        schedulePendingChecks(); return;
    }
    run({QStringLiteral("remotes"), QStringLiteral("--user"),
         QStringLiteral("--columns=name,url")}, QStringLiteral("sources list"));
}
void StoreBackend::addRemote(const QString& name, const QString& url) {
    if (refuseIfMasterOff()) return;
    const QString n = name.trimmed(), u = url.trimmed();
    const QUrl parsed(u);
    const bool urlOk = parsed.scheme() == QStringLiteral("https")
        || (parsed.scheme() == QStringLiteral("http")
            && parsed.host() == QStringLiteral("localhost"));
    if (!safeId(n) || !urlOk || parsed.host().isEmpty()) {
        m_status = QStringLiteral("refused: source name must be [A-Za-z0-9._+@-] and URL https (http only for localhost).");
        emit changed(); return;
    }
    run({QStringLiteral("remote-add"), QStringLiteral("--user"),
         QStringLiteral("--if-not-exists"), n, u},
        QStringLiteral("add source %1").arg(n));
}
void StoreBackend::removeRemote(const QString& name) {
    if (refuseIfMasterOff()) return;
    if (!safeId(name)) {
        m_status = QStringLiteral("refused: unsafe source name"); emit changed(); return;
    }
    run({QStringLiteral("remote-delete"), QStringLiteral("--user"),
         QStringLiteral("--force"), name},
        QStringLiteral("remove source %1").arg(name));
}
void StoreBackend::launchApp(const QString& appId) {
    if (!safeId(appId) || m_exe.isEmpty()) {
        m_status = m_exe.isEmpty()
            ? QStringLiteral("flatpak is not installed; cannot launch.")
            : QStringLiteral("refused: unsafe app id");
        emit changed(); return;
    }
    QProcess proc;
    proc.setProgram(m_exe);
    proc.setArguments({QStringLiteral("run"), appId});
    proc.setProcessEnvironment(sanitizedFlatpakEnv());
    const bool ok = proc.startDetached();
    m_status = ok ? QStringLiteral("Launched %1.").arg(appId)
                  : QStringLiteral("Could not launch %1.").arg(appId);
    emit changed();
}
void StoreBackend::updateOne(const QString& appId) {
    if (refuseIfMasterOff()) return;
    if (!safeId(appId)) {
        m_status = QStringLiteral("refused: unsafe app id"); emit changed(); return;
    }
    m_pendingJobKind = QStringLiteral("update-one");
    m_pendingJobSource = QStringLiteral("Flatpak");
    m_pendingJobRemote.clear(); m_pendingJobAppId = appId;
    run({QStringLiteral("update"), QStringLiteral("--user"),
         QStringLiteral("--noninteractive"), appId},
        QStringLiteral("Flatpak update of %1").arg(appId));
}
void StoreBackend::showHistory() {
    run({QStringLiteral("history"), QStringLiteral("--user")},
        QStringLiteral("install history"));
}

// ---- Arch / AUR dispatch (source-labelled) ----
// Arch rows from search carry the real repo in `remote`;
// Discover rows from metainfo/app-info carry only the real
// package name (repo unknown). pacman resolves a bare name
// across configured repos — never invent a repo prefix.
static QString archTarget(const QString& remote, const QString& appId) {
    return remote.isEmpty() ? appId : remote + QLatin1Char('/') + appId;
}
static bool checkArchIds(const QString& remote, const QString& appId,
                         QString& err) {
    if (!safeId(appId) || (!remote.isEmpty() && !safeId(remote))) {
        err = QStringLiteral("refused: package/repo name contains characters outside [A-Za-z0-9._-]");
        return false;
    }
    return true;
}
void StoreBackend::detailApp(const QString& source, const QString& remote, const QString& appId) {
    if (source == QStringLiteral("Flatpak")) { detail(remote, appId); return; }
    QString err;
    if (!checkArchIds(remote, appId, err)) { m_status = err; emit changed(); return; }
    if (source == QStringLiteral("AUR")) {
        if (m_aur.isEmpty()) { m_status = QStringLiteral("AUR helper not installed."); emit changed(); return; }
        run({QStringLiteral("-Si"), appId}, QStringLiteral("AUR detail for %1").arg(appId),
            trustedExe(m_aur));
        return;
    }
    if (source != QStringLiteral("Arch")) {
        m_status = QStringLiteral("Install source for %1 is unknown (local metadata only) — no source is guessed.").arg(appId);
        emit changed(); return;
    }
    if (m_pacman.isEmpty()) {
        m_status = QStringLiteral("pacman is not installed here; Arch details are unavailable, nothing faked.");
        emit changed(); return;
    }
    run({QStringLiteral("-Si"), archTarget(remote, appId)},
        QStringLiteral("Arch detail for %1").arg(archTarget(remote, appId)), m_pacman);
}
void StoreBackend::dryRunApp(const QString& source, const QString& remote, const QString& appId) {
    if (source == QStringLiteral("Flatpak")) { dryRun(remote, appId); return; }
    QString err;
    if (!checkArchIds(remote, appId, err)) { m_status = err; emit changed(); return; }
    if (source == QStringLiteral("AUR")) { detailApp(source, remote, appId); return; }
    if (source != QStringLiteral("Arch")) {
        m_status = QStringLiteral("Install source for %1 is unknown (local metadata only) — no source is guessed, nothing installed.").arg(appId);
        emit changed(); return;
    }
    // -Sp resolves dependencies and prints name/version/download size
    // without installing anything (verified against real pacman).
    if (m_pacman.isEmpty()) {
        m_status = QStringLiteral("pacman is not installed here; Arch dry runs are unavailable, nothing faked.");
        emit changed(); return;
    }
    run({QStringLiteral("-Sp"), QStringLiteral("--print-format"),
         QStringLiteral("%n %v %s"), archTarget(remote, appId)},
        QStringLiteral("dry run of %1 (dependencies + download size, nothing installed)")
            .arg(archTarget(remote, appId)), m_pacman);
}
void StoreBackend::installApp(const QString& source, const QString& remote, const QString& appId) {
    if (refuseIfMasterOff()) return;
    if (source == QStringLiteral("Flatpak")) { install(remote, appId); return; }
    QString err;
    if (!checkArchIds(remote, appId, err)) { m_status = err; emit changed(); return; }
    if (source != QStringLiteral("Arch") && source != QStringLiteral("AUR")) {
        // Unknown source (local metadata only): refuse rather
        // than fall through to pacman with an invented repo.
        m_status = QStringLiteral("Install source for %1 is unknown (local metadata only) — not guessing one, nothing installed.").arg(appId);
        emit changed(); return;
    }
    if (source == QStringLiteral("AUR")) {
        // Backend-pending, labelled: an AUR build runs arbitrary PKGBUILD
        // code, and --noconfirm would skip the review entirely. Refuse
        // until a real PKGBUILD review sheet exists.
        m_status = QStringLiteral("AUR install of %1 is not wired yet: it needs a PKGBUILD review step first (backend-pending). Review it, then install from Terminal with %2 -S %1.")
                       .arg(appId, m_aur.isEmpty() ? QStringLiteral("yay") : m_aur);
        emit changed();
        return;
    }
    if (m_pacman.isEmpty()) {
        m_status = QStringLiteral("pacman is not installed here; Arch installs are unavailable, nothing faked.");
        emit changed(); return;
    }
    const QString pk = pkexecPath();
    if (pk.isEmpty()) {
        m_status = QStringLiteral("pkexec not found in a trusted system directory; Arch installs need admin authorisation, nothing faked.");
        emit changed(); return;
    }
    m_pendingJobKind = QStringLiteral("install");
    m_pendingJobSource = QStringLiteral("Arch");
    m_pendingJobRemote = remote; m_pendingJobAppId = appId;
    run({m_pacman, QStringLiteral("-S"), QStringLiteral("--needed"), QStringLiteral("--noconfirm"),
         archTarget(remote, appId)},
        QStringLiteral("Arch install of %1").arg(archTarget(remote, appId)), pk);
}
void StoreBackend::reinstallApp(const QString& source, const QString& remote, const QString& appId) {
    if (refuseIfMasterOff()) return;
    if (source == QStringLiteral("Flatpak")) {
        if (remote.isEmpty()) {
            m_status = QStringLiteral("No source is known for %1 — not guessing one.").arg(appId);
            emit changed(); return;
        }
        QString err;
        if (!checkIds(this, remote, appId, err)) { m_status = err; emit changed(); return; }
        if (!flatpakInstallGateAllows(
                QStringLiteral("install of %1").arg(appId), true))
            return;
        m_pendingJobKind = QStringLiteral("install");
        m_pendingJobSource = source; m_pendingJobRemote = remote;
        m_pendingJobAppId = appId;
        run({QStringLiteral("install"), QStringLiteral("--user"),
             QStringLiteral("--reinstall"), QStringLiteral("--noninteractive"),
             remote, appId},
            QStringLiteral("install of %1 from %2").arg(appId, remote));
        return;
    }
    if (source != QStringLiteral("Arch")) {
        m_status = QStringLiteral("Reinstall source for %1 is unknown — not guessing one.").arg(appId);
        emit changed(); return;
    }
    QString err;
    if (!checkArchIds(remote, appId, err)) { m_status = err; emit changed(); return; }
    if (m_pacman.isEmpty()) {
        m_status = QStringLiteral("pacman is not installed here; reinstall is unavailable, nothing faked.");
        emit changed(); return;
    }
    const QString pk = pkexecPath();
    if (pk.isEmpty()) {
        m_status = QStringLiteral("pkexec not found; reinstall needs admin authorisation, nothing faked.");
        emit changed(); return;
    }
    m_pendingJobKind = QStringLiteral("install");
    m_pendingJobSource = source; m_pendingJobRemote = remote;
    m_pendingJobAppId = appId;
    run({m_pacman, QStringLiteral("-S"), QStringLiteral("--noconfirm"),
         archTarget(remote, appId)},
        QStringLiteral("Arch install of %1").arg(archTarget(remote, appId)), pk);
}
void StoreBackend::removeApp(const QString& source, const QString& appId) {
    if (refuseIfMasterOff()) return;
    if (source == QStringLiteral("Flatpak")) { uninstall(appId); return; }
    if (source != QStringLiteral("Arch")) {
        m_status = QStringLiteral("Source for %1 is unknown — not guessing one, nothing removed.").arg(appId);
        emit changed(); return;
    }
    if (!safeId(appId)) { m_status = QStringLiteral("refused: unsafe package name"); emit changed(); return; }
    if (m_pacman.isEmpty()) {
        m_status = QStringLiteral("pacman is not installed here; Arch removal is unavailable, nothing faked.");
        emit changed(); return;
    }
    const QString pk = pkexecPath();
    if (pk.isEmpty()) {
        m_status = QStringLiteral("pkexec not found in a trusted system directory; Arch removal needs admin authorisation, nothing faked.");
        emit changed(); return;
    }
    // -R only (not -Rns): never cascade-remove dependencies silently.
    m_pendingJobKind = QStringLiteral("remove");
    m_pendingJobSource = source;
    m_pendingJobRemote.clear(); m_pendingJobAppId = appId;
    run({m_pacman, QStringLiteral("-R"), QStringLiteral("--noconfirm"), appId},
        QStringLiteral("Arch remove of %1").arg(appId), pk);
}
void StoreBackend::updateApp(const QString& source, const QString& appId) {
    if (refuseIfMasterOff()) return;
    if (source == QStringLiteral("Flatpak")) { updateOne(appId); return; }
    if (source != QStringLiteral("Arch")) {
        m_status = QStringLiteral("Source for %1 is unknown — not guessing one.").arg(appId);
        emit changed(); return;
    }
    if (!safeId(appId)) { m_status = QStringLiteral("refused: unsafe package name"); emit changed(); return; }
    const QString pk = pkexecPath();
    if (pk.isEmpty()) {
        m_status = QStringLiteral("pkexec not found in a trusted system directory; Arch updates need admin authorisation, nothing faked.");
        emit changed(); return;
    }
    // Never `pacman -S <one pkg>` against a newer sync DB: that is a
    // partial upgrade and can break the system. Arch updates apply as
    // one full -Syu from Updates (snapshot first).
    m_status = QStringLiteral("%1 updates with the full system update — see Updates (snapshot first, no forced reboot).").arg(appId);
    emit changed();
}

// ---- System Update (all Arch-related updates; snapshot-first) ----
QString StoreBackend::systemStatusLine() const {
    QString tail = m_triedLocalUpdateCheck
        ? QStringLiteral(" Checked against the local database only (the network "
                         "check failed%1), so this may be stale.")
              .arg(m_updateCheckError.isEmpty() ? QString()
                   : QStringLiteral(": ") + m_updateCheckError)
        : QString();
    if (!m_systemCheckNote.isEmpty())
        tail += QLatin1Char(' ') + m_systemCheckNote;
    // The post-update latch is part of every status line until the
    // machine reboots: a recheck/snapshot stage must not overwrite
    // "restart recommended" with a plain "up to date".
    if (m_restartRequired)
        tail += QStringLiteral(" Restart recommended when convenient "
            "(kernel/core libraries were updated) — never forced.");
    const int arch = countSource(m_systemUpdates, QStringLiteral("Arch"));
    const int aur = countSource(m_systemUpdates, QStringLiteral("AUR"));
    // AUR rows are listed for visibility but pacman -Syu does not
    // apply them (PKGBUILD review is not wired yet): say so, or
    // Update Now -> recheck -> same AUR rows reads as a loop.
    const QString aurNote = aur
        ? QStringLiteral(" %1 AUR update(s) listed are not applied by "
                         "Update Now — review and update them with %2 "
                         "in Terminal.").arg(aur).arg(m_aur.isEmpty()
                             ? QStringLiteral("your AUR helper") : m_aur)
        : QString();
    if (m_systemUpdates.isEmpty())
        return QStringLiteral("System is up to date (Arch repositories checked read-only).") + tail;
    if (arch == 0)
        return QStringLiteral("No Arch system updates.") + aurNote + tail;
    return QStringLiteral("%1 Arch system update(s) available — snapshot first, "
                          "then one full pacman -Syu. No forced reboot.").arg(arch)
           + aurNote + tail;
}
void StoreBackend::noteReboot(const QVariantList& rows) {
    // Pending-list flag only; the post-update latch
    // (m_restartRequired) is separate and never cleared here.
    m_rebootRecommended = false;
    for (const QVariant& v : rows)
        if (isRestartPackage(
                v.toMap().value(QStringLiteral("appId")).toString()))
            m_rebootRecommended = true;
}
void StoreBackend::finishSystemCheck(bool complete) {
    // In-memory only: nothing is persisted, so a reopened
    // Store rechecks live instead of restoring this list.
    if (complete)
        m_updatesCheckedAt =
            QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    // Snapshot health is part of the verdict, checked every time.
    const QString snapper = trustedExe(QStringLiteral("snapper"));
    if (!snapper.isEmpty() && snapshotAvailable()) {
        QTimer::singleShot(0, this, [this, snapper] {
            run({QStringLiteral("-c"), QStringLiteral("root"), QStringLiteral("list")},
                QStringLiteral("snapshot status"), snapper);
        });
        m_status = systemStatusLine();
        emit changed(); return;
    }
    m_snapshotStatus = !snapper.isEmpty()
        ? QStringLiteral("Snapper found, but /.snapshots is not mounted (live session?) — no rollback point can be created here.")
        : trustedExe(QStringLiteral("timeshift")).isEmpty()
        ? QStringLiteral("No snapshot tool found (snapper/timeshift) — updating has no rollback safety net.")
        : QStringLiteral("timeshift found; snapshot creation is not wired yet — no automatic rollback point.");
    m_status = systemStatusLine();
    emit changed();
}
void StoreBackend::checkSystemUpdates() {
    readAutoUpdateStatus();
    if (restartLatchState() == 1) m_restartRequired = true;
    if (m_busy) { m_pendingSystemCheck = true; schedulePendingChecks(); return; }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (!m_forceSystemCheck && m_lastSystemCheckStart
        && now - m_lastSystemCheckStart < 350)
        return; // same-tap double trigger, see checkUpdates()
    m_forceSystemCheck = false;
    m_lastSystemCheckStart = now;
    m_triedLocalUpdateCheck = false;
    m_updateCheckError.clear();
    m_systemPartial = false; m_systemCheckNote.clear();
    // Read-only: checkupdates syncs a TEMP database; pacman -Qu reads
    // the existing sync DB. Never a bare -Sy (partial-upgrade risk).
    if (m_pacman.isEmpty()) {
        m_status = QStringLiteral("pacman is not installed here; system updates unavailable, nothing invented.");
        emit changed(); return;
    }
    const QString cu = usableCheckupdates();
    if (!cu.isEmpty()) { run({}, QStringLiteral("system update check"), cu); return; }
    run({QStringLiteral("-Qu")}, QStringLiteral("system update check"), m_pacman);
}
void StoreBackend::applySystemUpdate(bool allowNoSnapshot) {
    // Same latch refresh as checkSystemUpdates (batch40): a
    // preflight refusal below must not be the first Store
    // surface after Settings latched a kernel restart.
    if (restartLatchState() == 1) m_restartRequired = true;
    if (!m_systemUpdates.isEmpty()
        && countSource(m_systemUpdates, QStringLiteral("Arch")) == 0) {
        // Only AUR updates are listed and pacman -Syu cannot apply
        // them: running it anyway looped Update Now -> recheck ->
        // same AUR rows forever. Refuse with the real route.
        m_status = QStringLiteral("Only AUR updates are listed, and Update Now "
            "does not apply AUR packages (PKGBUILD review is not wired yet). "
            "Review and update them with %1 in Terminal; nothing was run.")
            .arg(m_aur.isEmpty() ? QStringLiteral("your AUR helper") : m_aur);
        emit changed(); return;
    }
    if (m_pacman.isEmpty()) {
        m_status = QStringLiteral("pacman is not installed here; nothing to apply.");
        emit changed(); return;
    }
    const QString pk = pkexecPath();
    if (pk.isEmpty()) {
        m_status = QStringLiteral("pkexec not found in a trusted system directory; system updates need admin authorisation, nothing faked.");
        emit changed(); return;
    }
    m_pendingJobKind = QStringLiteral("system-update");
    m_pendingJobSource = QStringLiteral("Arch");
    m_pendingJobRemote.clear(); m_pendingJobAppId.clear();
    const QString snapper = trustedExe(QStringLiteral("snapper"));
    if (!snapper.isEmpty() && snapshotAvailable()) {
        // Fixed script, no user input interpolated: snapshot must
        // run first; failure does not block the update (never
        // blocked, Pratik Dec 20) and is surfaced in the
        // finished status, not hidden behind "snapshot first".
        const QString sh = trustedExe(QStringLiteral("sh"));
        if (sh.isEmpty()) {
            m_pendingJobKind.clear();
            m_status = QStringLiteral("sh not found in a trusted system directory; system update not attempted, nothing faked.");
            emit changed(); return;
        }
        // Absolute tools + fixed PATH inside the root shell: a
        // PATH-resolved snapper/pacman here would run a shadow as
        // root even with a trusted pkexec.
        run({sh, QStringLiteral("-c"),
             QStringLiteral("PATH=%1; export PATH; %2 -c root create --description 'Vision pre-update' || echo 'snapshot failed, updating anyway' >&2; LC_ALL=C %3 -Syu --noconfirm")
                 .arg(StoreTrusted::trustedPath(), snapper, m_pacman)},
            QStringLiteral("system update apply (snapshot first)"), pk);
        return;
    }
    Q_UNUSED(allowNoSnapshot) // updates are never blocked (Pratik Dec 20):
    // live session / no snapshot still updates directly. Still via
    // the trusted root shell so pacman runs LC_ALL=C and the
    // outcome parsing above sees pacman's English lines under
    // any session locale (batch36); tool path is a positional
    // parameter, nothing user-controlled is interpolated.
    const QString sh = trustedExe(QStringLiteral("sh"));
    if (sh.isEmpty()) {
        m_pendingJobKind.clear();
        m_status = QStringLiteral("sh not found in a trusted system directory; system update not attempted, nothing faked.");
        emit changed(); return;
    }
    run({sh, QStringLiteral("-c"),
         QStringLiteral("PATH=%1; export PATH; LC_ALL=C exec \"$1\" -Syu --noconfirm")
             .arg(StoreTrusted::trustedPath()),
         QStringLiteral("sh"), m_pacman},
        QStringLiteral("system update apply (no snapshot)"), pk);
}

QVariantList StoreBackend::enrichRows(const QVariantList& rows) {
    if (!m_appStream.loaded()) return rows;
    return m_appStream.enrichAll(rows);
}
void StoreBackend::finishResults() {
    m_loadingResults = false;
    if (!m_pendingCategoryCats.isEmpty()) {
        // Category page = that category. Live rows whose
        // metadata places them elsewhere are dropped (the old
        // partition kept them ranked last, inflating the
        // count with off-category apps); rows with no
        // metadata stay -- the live search matched them and
        // absence of metadata is not proof of wrong category.
        QVariantList kept;
        for (const QVariant& v : m_results) {
            const QVariantMap m = v.toMap();
            const bool hasCats =
                !m.value(QStringLiteral("categories")).toStringList().isEmpty();
            if (!hasCats
                    || AppStreamIndex::rowInCategories(m, m_pendingCategoryCats))
                kept.append(v);
        }
        m_results = kept;
    }
    m_pendingCategoryCats.clear();
    m_results = markInstalled(m_results);
    if (!m_results.isEmpty()) {
        int withMeta = 0;
        for (const QVariant& v : m_results)
            if (v.toMap().value(QStringLiteral("hasAppStream")).toBool())
                ++withMeta;
        m_status += QStringLiteral(" AppStream metadata for %1 of %2.")
                        .arg(withMeta).arg(m_results.size());
    }
    if (m_connectivityKnown && !m_online)
        m_status += QStringLiteral(" You appear to be offline, so remote "
                                   "results may be missing.");
    // Nothing is persisted: the next open fetches live again.
}
QVariantList StoreBackend::markInstalled(const QVariantList& rows) const {
    if (m_installed.isEmpty() || rows.isEmpty()) return rows;
    QSet<QString> ids, names;
    for (const QVariant& v : m_installed) {
        const QVariantMap m = v.toMap();
        const QString id = m.value(QStringLiteral("appId")).toString().toLower();
        const QString nm = m.value(QStringLiteral("name")).toString().toLower();
        if (!id.isEmpty()) ids.insert(id);
        // Arch installed rows: name == package name. Flatpak:
        // name is the display name. Both are exact-match keys;
        // a catalogue row for the same app carries one of them.
        if (!nm.isEmpty()) names.insert(nm);
    }
    QVariantList out;
    out.reserve(rows.size());
    for (const QVariant& v : rows) {
        QVariantMap m = v.toMap();
        if (!m.value(QStringLiteral("installed")).toBool()) {
            const QString id = m.value(QStringLiteral("appId")).toString().toLower();
            const QString asid = m.value(QStringLiteral("appstreamId")).toString().toLower();
            const QString nm = m.value(QStringLiteral("name")).toString().toLower();
            // appstreamId may carry a .desktop suffix the
            // installed Flatpak id lacks (and vice versa).
            QString asBase = asid;
            if (asBase.endsWith(QStringLiteral(".desktop")))
                asBase.chop(8);
            if (ids.contains(id) || ids.contains(asid)
                    || ids.contains(asBase) || names.contains(nm)
                    || names.contains(id))
                m[QStringLiteral("installed")] = true;
        }
        out.append(m);
    }
    return out;
}
bool StoreBackend::checkingUpdates() const {
    if (m_pendingUpdateCheck) return true;
    return (m_busy || m_chainPending)
        && (m_job == QStringLiteral("arch update check")
            || m_job == QStringLiteral("update check"));
}
bool StoreBackend::checkingSystem() const {
    if (m_pendingSystemCheck) return true;
    return (m_busy || m_chainPending)
        && (m_job == QStringLiteral("system update check")
            || m_job == QStringLiteral("aur update check"));
}
bool StoreBackend::cancellable() const {
    if (!m_busy) return false;
    // cancel() refuses Arch/system pacman transactions
    // mid-flight; routine reads (refresh/search/checks/detail)
    // finish on their own and must not show a corner cross.
    if (m_job.startsWith(QStringLiteral("Arch "))
            || m_job.startsWith(QStringLiteral("system update apply")))
        return false; // pacman transaction: cancel() refuses
    return m_job.contains(QStringLiteral("install of"))
        || m_job.contains(QStringLiteral("update of"))
        || m_job.contains(QStringLiteral("uninstall of"))
        || m_job.startsWith(QStringLiteral("Flatpak update"))
        || m_job.startsWith(QStringLiteral("AUR install"));
}
QString StoreBackend::busyLabel() const {
    if (!m_busy && !m_chainPending) return QString();
    if (checkingUpdates() || checkingSystem())
        return QStringLiteral("Checking for updates\u2026");
    if (m_job == QStringLiteral("arch installed")
            || m_job == QStringLiteral("installed list"))
        return QStringLiteral("Loading installed apps\u2026");
    if (m_job.startsWith(QStringLiteral("search"))
            || m_job.startsWith(QStringLiteral("category"))
            || m_job.contains(QStringLiteral("search"))
            || m_job.contains(QStringLiteral("category")))
        return QStringLiteral("Searching\u2026");
    if (m_job.contains(QStringLiteral("install")))
        return QStringLiteral("Installing\u2026");
    if (m_job.contains(QStringLiteral("update")))
        return QStringLiteral("Updating\u2026");
    if (m_job.contains(QStringLiteral("uninstall"))
            || m_job.contains(QStringLiteral("remove")))
        return QStringLiteral("Removing\u2026");
    return QStringLiteral("Working\u2026");
}
QVariantList StoreBackend::catalogRows(const QStringList& categories) {
    if (categories.isEmpty()) return mergeRows(m_serverRows, m_appStream.catalogRows(0));
    const auto local = m_appStream.catalogRows(0, categories);
    QVariantList matches;
    const auto &available = m_serverRows.isEmpty() ? m_discoverRows : m_serverRows;
    for (const auto& row : available)
        if (AppStreamIndex::rowInCategories(row.toMap(), categories))
            matches.append(row);
    return mergeRows(matches, local);
}

void StoreBackend::fetchCatalog() {
    if (m_fetchingCatalog || knownOffline() || downloadsPausedForMetered()) return;
    // Fixed origin, metadata only. No env override in production.
    QUrl url(QStringLiteral("https://gutsofpratik.github.io/Vision-OS/x86_64/store-v1.json"));
#ifdef VISION_CATALOG_LOCAL_TEST
    url = QUrl(QStringLiteral("http://127.0.0.1:18747/x86_64/store-v1.json"));
#endif
    QNetworkRequest request(url);
    request.setTransferTimeout(10000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    m_fetchingCatalog = true;
    auto* net = new QNetworkAccessManager(this);
    auto* reply = net->get(request);
    reply->setReadBufferSize(StoreCatalog::maxBytes + 1);
    connect(reply, &QIODevice::readyRead, reply, [reply] {
        if (reply->bytesAvailable() > StoreCatalog::maxBytes) reply->abort();
    });
    QTimer::singleShot(15000, reply, &QNetworkReply::abort);
    connect(reply, &QNetworkReply::finished, this, [this, net, reply] {
        net->deleteLater();
        if (reply->error() != QNetworkReply::NoError ||
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) {
            m_fetchingCatalog = false;
            return;
        }
        // The full index can contain tens of thousands of packages. Parse
        // and validate it off the GUI thread, then swap the immutable data.
        using Feed = std::pair<QVariantList, QJsonArray>;
        auto *watch = new QFutureWatcher<Feed>(this);
        connect(watch, &QFutureWatcher<Feed>::finished, this, [this, watch] {
            m_fetchingCatalog = false;
            auto feed = watch->result();
            watch->deleteLater();
            if (feed.first.isEmpty()) return;
            if (!feed.second.isEmpty()) m_packageIndex = std::move(feed.second);
            m_serverRows = std::move(feed.first);
            // Only future searches use this snapshot. Never interrupt a
            // live result, replace a pending choice or refresh the grid.
        });
        watch->setFuture(QtConcurrent::run([bytes = reply->readAll()] {
            Feed feed;
            feed.first = StoreCatalog::parse(bytes, &feed.second);
            return feed;
        }));
    });
}

void StoreBackend::publishDiscover() {
    m_visibleDiscover = markInstalled(m_discoverRows);
    emit discoverChanged();
}

bool StoreBackend::acceptPage(int page, const StoreCatalog::Page &data) {
    if (data.rows.isEmpty()) return false;
    if (page == 0) {
        if (!m_discoverRows.isEmpty() && data.revision == m_revision) return true;
        m_discoverRows = data.rows;
        m_revision = data.revision;
        m_discoverTotal = data.total;
    } else {
        if (data.revision != m_revision || data.total != m_discoverTotal
            || page * StoreCatalog::pageSize != m_discoverRows.size()) return false;
        auto merged = mergeRows(m_discoverRows, data.rows);
        if (merged.size() != m_discoverRows.size() + data.rows.size()) return false;
        m_discoverRows = std::move(merged);
    }
    // Include locally configured Flatpak and other AppStream sources
    // after the last Arch page, without scanning them during startup.
    if (page > 0 && !discoverMore()) {
        m_fallbackDiscover = true;
        prepareSources();
    }
    publishDiscover();
    return true;
}

void StoreBackend::loadPage(int page) {
    if (m_pageBusy) return;
    const QString path = QStringLiteral("store-paged-v1/%1.json").arg(page);
    QFile local(QStringLiteral("/usr/share/glass-store/") + path);
    const bool cached = local.open(QIODevice::ReadOnly) &&
        acceptPage(page, StoreCatalog::parsePage(local.read(StoreCatalog::maxPageBytes + 1), page));
    // Page zero checks for a new revision. Further pages can use the
    // installed snapshot only when they belong to that same revision.
    if (cached && page > 0) return;
    auto fallback = [this] {
        m_fallbackDiscover = true;
        prepareSources();
    };
    if (knownOffline() || downloadsPausedForMetered()) {
        if (!cached) fallback();
        return;
    }
    m_pageBusy = true;
    m_checkingFirstPage = page == 0;
    emit discoverChanged();
#ifdef VISION_CATALOG_LOCAL_TEST
    const QString base = QStringLiteral("http://127.0.0.1:18747/x86_64/");
#else
    const QString base = QStringLiteral("https://gutsofpratik.github.io/Vision-OS/x86_64/");
#endif
    auto *net = new QNetworkAccessManager(this);
    QNetworkRequest request{QUrl(base + path)};
    request.setTransferTimeout(6000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    auto *reply = net->get(request);
    reply->setReadBufferSize(StoreCatalog::maxPageBytes + 1);
    connect(reply, &QIODevice::readyRead, reply, [reply] {
        if (reply->bytesAvailable() > StoreCatalog::maxPageBytes) reply->abort();
    });
    QTimer::singleShot(8000, reply, &QNetworkReply::abort);
    connect(reply, &QNetworkReply::finished, this, [this, net, reply, page, cached, fallback] {
        net->deleteLater();
        const bool ok = reply->error() == QNetworkReply::NoError
            && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200
            && acceptPage(page, StoreCatalog::parsePage(reply->readAll(), page));
        m_pageBusy = false;
        m_checkingFirstPage = false;
        if (!ok && !cached) fallback();
        emit discoverChanged();
        if (m_wantNext && !m_fallbackDiscover) {
            m_wantNext = false;
            nextDiscoverPage();
        }
    });
}

void StoreBackend::nextDiscoverPage() {
    if (!discoverMore() || m_fallbackDiscover) return;
    if (m_pageBusy) {
        // Scrolling while checking page zero must not stall at the end
        // of the local preview. Coalesce repeated wheel events.
        if (m_discoverRows.size() == StoreCatalog::pageSize && m_checkingFirstPage)
            m_wantNext = true;
        return;
    }
    loadPage(m_discoverRows.size() / StoreCatalog::pageSize);
}

void StoreBackend::cancelPendingBrowse() {
    m_wantNext = false;
    if (m_pendingCatalogKind == QStringLiteral("category")
        || m_pendingCatalogKind == QStringLiteral("search")) {
        m_pendingCatalogKind.clear();
        m_pendingCatalogArg.clear();
    } else if (m_waitingKind.isEmpty()) return;
    m_waitingKind.clear();
    m_waitingText.clear();
    m_loadingResults = false;
    emit changed();
}

void StoreBackend::prepareSources(bool forSearch, bool force) {
    if (m_preparing) return;
    m_preparing = true;
    struct Sources {
        AppStreamIndex metadata;
        QVariantList rows;
        QJsonArray index;
    };
    const bool scan = force || !m_appStream.loaded();
    auto *watch = new QFutureWatcher<Sources>(this);
    connect(watch, &QFutureWatcher<Sources>::finished, this, [this, watch, forSearch, scan, force] {
        auto data = watch->result();
        watch->deleteLater();
        m_preparing = false;
        if (scan) {
            m_appStream = std::move(data.metadata);
            m_installed = m_appStream.enrichAll(m_installed);
            m_updates = m_appStream.enrichAll(m_updates);
            m_systemUpdates = m_appStream.enrichAll(m_systemUpdates);
            if (force) m_results = m_appStream.enrichAll(m_results);
            emit metadataReady();
        }
        if (forSearch) {
            m_indexRequested = true;
            if (!data.rows.isEmpty()) m_serverRows = std::move(data.rows);
            if (!data.index.isEmpty()) m_packageIndex = std::move(data.index);
            fetchCatalog();
        }
        if (m_fallbackDiscover) {
            m_fallbackDiscover = false;
            m_wantNext = false;
            m_discoverRows = mergeRows(m_discoverRows, catalogRows());
            m_discoverTotal = m_discoverRows.size();
            publishDiscover();
        }
        const auto kind = m_waitingKind, arg = m_waitingText;
        m_waitingKind.clear();
        m_waitingText.clear();
        if (kind == QStringLiteral("search")) search(arg);
        else if (kind == QStringLiteral("category")) browseCategory(arg);
        else emit changed();
    });
    watch->setFuture(QtConcurrent::run([scan, forSearch] {
        Sources data;
        if (scan) data.metadata.load();
        if (forSearch) {
            QFile snapshot(QStringLiteral("/usr/share/glass-store/store-v1.json"));
            if (snapshot.open(QIODevice::ReadOnly))
                data.rows = StoreCatalog::parse(snapshot.read(StoreCatalog::maxBytes + 1), &data.index);
        }
        return data;
    }));
}

void StoreBackend::refreshAppStream() {
    prepareSources(true, true);
}
QVariant StoreBackend::metadataFor(const QString& source,
                                   const QString& remote,
                                   const QString& appId) {
    if (!m_appStream.loaded()) {
        prepareSources();
        return QVariantMap();
    }
    return QVariant(m_appStream.enrich(QVariantMap{
        {QStringLiteral("name"), appId}, {QStringLiteral("appId"), appId},
        {QStringLiteral("source"), source},
        {QStringLiteral("remotes"), remote},
        {QStringLiteral("description"), QString()}}));
}

bool StoreBackend::snapshotAvailable() const {
    // Binary alone is not a rollback point: on the live ISO snapper
    // is installed and a root config ships, but /.snapshots is a
    // plain directory on overlayfs, so `snapper create` always
    // fails and Update Now looped on it. Require the config AND
    // @snapshots actually mounted (installed Btrfs layout).
    if (trustedExe(QStringLiteral("snapper")).isEmpty())
        return false;
    if (!QFile::exists(QStringLiteral("/etc/snapper/configs/root")))
        return false;
    QFile mounts(QStringLiteral("/proc/mounts"));
    if (!mounts.open(QIODevice::ReadOnly)) return false;
    for (const QByteArray& line : mounts.readAll().split('\n')) {
        const QList<QByteArray> f = line.split(' ');
        if (f.size() >= 2 && f[1] == "/.snapshots") return true;
    }
    return false;
}

// ---- Connectivity, offline queue, permissions ----
// Connectivity is reported only when a backend actually answers (or
// the GLASS_STORE_OFFLINE QA override is set, labelled as such);
// otherwise it stays "unknown" and downloads report their own errors.
void StoreBackend::initConnectivity() {
    const QString forced = storeQaEnv("GLASS_STORE_OFFLINE");
    if (!forced.isEmpty()) {
        m_offlineForced = true;
        setOnline(forced == QStringLiteral("0"), true);
        return;
    }
    if (!QNetworkInformation::loadDefaultBackend()) return; // unknown
    QNetworkInformation* info = QNetworkInformation::instance();
    if (!info) return;
    auto apply = [this, info] {
        switch (info->reachability()) {
        case QNetworkInformation::Reachability::Online:
            setOnline(true, true); break;
        case QNetworkInformation::Reachability::Disconnected:
        case QNetworkInformation::Reachability::Local:
            setOnline(false, true); break;
        case QNetworkInformation::Reachability::Site:
            // Site-only reachability cannot fetch packages.
            setOnline(false, true); break;
        case QNetworkInformation::Reachability::Unknown:
            break; // stay unknown, never guess
        }
    };
    connect(info, &QNetworkInformation::reachabilityChanged, this, apply);
    apply();
}
void StoreBackend::setOnline(bool online, bool known) {
    const bool wasOffline = knownOffline();
    m_online = online; m_connectivityKnown = known;
    if (wasOffline && known && online) {
        if (m_indexRequested) fetchCatalog();
        if (!m_pageBusy && m_discoverRows.size() <= StoreCatalog::pageSize) loadPage(0);
        m_status = m_queue.isEmpty()
            ? QStringLiteral("Back online.")
            : QStringLiteral("Back online — retrying %1 queued action(s). "
                             "Arch/system items still need your tap under Updates.")
                  .arg(m_queue.size());
        QTimer::singleShot(0, this, [this] { processQueue(); });
    } else if (known && !online && !wasOffline) {
        m_status = QStringLiteral("You appear to be offline — live search "
            "and update checks need a connection. Installs/updates still "
            "try; real network failures queue and retry automatically.");
    }
    emit changed();
}
QString StoreBackend::connectivityText() const {
    if (!m_connectivityKnown)
        return QStringLiteral("Connectivity unknown (no network backend answered) — "
                              "downloads will report their own errors.");
    const QString suffix = m_offlineForced
        ? QStringLiteral(" (GLASS_STORE_OFFLINE test override)") : QString();
    return (m_online
        ? QStringLiteral("Online — network reachable. A captive portal can still "
                         "block downloads; failures stay verbatim and queue for retry.")
        : QStringLiteral("Offline (reachability report) — live search "
                         "and update checks need a connection. Installs/"
                         "updates still try; real network failures queue "
                         "and retry automatically."))
        + suffix;
}
QString StoreBackend::updatesCheckedText() const {
    if (m_updatesCheckedAt.isEmpty())
        return QStringLiteral("Updates have not been checked successfully yet.");
    return QStringLiteral("Last checked %1.").arg(prettyTime(m_updatesCheckedAt))
        + (m_updatesPartial
               ? QStringLiteral(" The latest check was partial — see the status line.")
               : QString());
}


// ---- Settings download policy: metered gate + offload timer ----
// Prefs (shared customize/* store, see downloadpolicy.h):
//   apps-download-apps-over-metered-connections (default off)
//   apps-offload-unused-apps-automatically      (default off)
void StoreBackend::refreshDownloadPolicy(bool forceMetered,
                                         bool reconcileOffload) {
    const bool allow = sharedPrefBool(
        QStringLiteral("apps-download-apps-over-metered-connections"),
        false);
    const bool offload = sharedPrefBool(
        QStringLiteral("apps-offload-unused-apps-automatically"),
        false);
    const bool master = appManagementMasterOn();
    bool dirty = allow != m_allowMetered || offload != m_offloadPref
        || master != m_appMgmtMaster;
    const bool offloadChanged = offload != m_offloadPref
        || master != m_appMgmtMaster;
    m_appMgmtMaster = master;
    m_allowMetered = allow;
    m_offloadPref = offload;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (forceMetered || now - m_meteredCheckedAt > 10000) {
        m_meteredCheckedAt = now;
        const auto prevState = m_meteredState;
        const QString prevDetail = m_meteredDetail;
        const QString forced = storeQaEnv("GLASS_STORE_METERED");
        if (!forced.isEmpty()) {
            // QA override, same pattern as GLASS_STORE_OFFLINE.
            m_meteredForced = true;
            m_meteredState = forced == QStringLiteral("1")
                ? StoreDownloadPolicy::MeteredState::Metered
                : forced == QStringLiteral("0")
                    ? StoreDownloadPolicy::MeteredState::Unmetered
                    : StoreDownloadPolicy::MeteredState::Unknown;
            m_meteredDetail = QStringLiteral("GLASS_STORE_METERED test override");
        } else {
            m_meteredForced = false;
            const QString nmcli =
                trustedExe(QStringLiteral("nmcli"));
            if (nmcli.isEmpty()) {
                m_meteredState =
                    StoreDownloadPolicy::MeteredState::Unknown;
                m_meteredDetail = QStringLiteral(
                    "nmcli (NetworkManager) is not installed");
            } else {
                QString out, err;
                if (!runCaptureSync(nmcli,
                        {QStringLiteral("-t"), QStringLiteral("-f"),
                         QStringLiteral("DEVICE,STATE"),
                         QStringLiteral("device"),
                         QStringLiteral("status")}, out, err)) {
                    m_meteredState =
                        StoreDownloadPolicy::MeteredState::Unknown;
                    m_meteredDetail = QStringLiteral(
                        "nmcli device status failed: %1")
                        .arg(err.isEmpty() ? out : err);
                } else {
                    QStringList devices;
                    for (const QString& line :
                         out.split(QLatin1Char('\n'),
                                   Qt::SkipEmptyParts)) {
                        const int sep = line.lastIndexOf(QLatin1Char(':'));
                        if (sep <= 0) continue;
                        if (line.mid(sep + 1).trimmed()
                                != QStringLiteral("connected"))
                            continue;
                        const QString dev =
                            nmcliUnescape(line.left(sep).trimmed());
                        if (!dev.isEmpty()
                            && dev != QStringLiteral("lo"))
                            devices.append(dev);
                    }
                    if (devices.isEmpty()) {
                        m_meteredState =
                            StoreDownloadPolicy::MeteredState::Unknown;
                        m_meteredDetail = QStringLiteral(
                            "no connected NetworkManager device");
                    } else {
                        QList<StoreDownloadPolicy::MeteredState> states;
                        QStringList notes;
                        for (const QString& dev : devices) {
                            QString value, valueErr;
                            if (runCaptureSync(nmcli,
                                    {QStringLiteral("-g"),
                                     QStringLiteral("GENERAL.METERED"),
                                     QStringLiteral("device"),
                                     QStringLiteral("show"), dev},
                                    value, valueErr)) {
                                states.append(
                                    StoreDownloadPolicy::
                                        parseMeteredValue(value));
                                notes.append(QStringLiteral("%1: %2")
                                                 .arg(dev, value));
                            } else {
                                states.append(
                                    StoreDownloadPolicy::
                                        MeteredState::Unknown);
                                notes.append(QStringLiteral(
                                    "%1: unreadable").arg(dev));
                            }
                        }
                        m_meteredState =
                            StoreDownloadPolicy::combineMetered(states);
                        m_meteredDetail = notes.join(
                            QStringLiteral(", "));
                    }
                }
            }
        }
        if (m_meteredState != prevState
            || m_meteredDetail != prevDetail)
            dirty = true;
    }
    if (reconcileOffload || offloadChanged) {
        const QString prevStatus = m_offloadStatus;
        reconcileOffloadTimer();
        if (m_offloadStatus != prevStatus) dirty = true;
    }
    if (dirty) emit changed();
}
QString StoreBackend::meteredText() const {
    const QString state =
        m_meteredState == StoreDownloadPolicy::MeteredState::Metered
            ? QStringLiteral("metered")
        : m_meteredState == StoreDownloadPolicy::MeteredState::Unmetered
            ? QStringLiteral("not metered")
            : QStringLiteral("unknown");
    QString text;
    if (m_allowMetered)
        text = QStringLiteral(
            "Downloads over metered connections are allowed "
            "(Settings > Apps). Current connection: %1 (%2).")
            .arg(state, m_meteredDetail);
    else if (downloadsPausedForMetered())
        text = QStringLiteral(
            "This connection is metered (%1) and Settings > Apps "
            "disallows metered downloads — automatic queued retries "
            "wait for an unmetered connection. Anything you tap "
            "yourself still runs.")
            .arg(m_meteredDetail);
    else if (meteredStateKnown())
        text = QStringLiteral(
            "This connection is not metered (%1), so installs and "
            "updates download normally. Metered downloads are off "
            "in Settings > Apps.").arg(m_meteredDetail);
    else
        text = QStringLiteral(
            "Whether this connection is metered is unknown (%1), "
            "so downloads proceed and report their own errors. "
            "Metered downloads are off in Settings > Apps; the "
            "pause applies when NetworkManager reports a metered "
            "connection.").arg(m_meteredDetail);
    if (m_meteredForced)
        text += QStringLiteral(" (test override)");
    return text;
}
void StoreBackend::reconcileOffloadTimer() {
    const QString unitDir =
        QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        + QStringLiteral("/systemd/user");
    const QString servicePath =
        unitDir + QStringLiteral("/glass-offload-unused.service");
    const QString timerPath =
        unitDir + QStringLiteral("/glass-offload-unused.timer");
    const QString systemctl =
        trustedExe(QStringLiteral("systemctl"));
    auto removeUnits = [&] {
        // Nothing installed (no units, no enable symlink): do not
        // touch systemctl at all — startup stays instant and a
        // session without a user bus is not probed for nothing.
        const bool had = QFile::exists(servicePath)
            || QFile::exists(timerPath)
            || QFileInfo::exists(
                   unitDir + QStringLiteral(
                       "/timers.target.wants/"
                       "glass-offload-unused.timer"));
        if (!had) return false;
        QString out, err;
        if (!systemctl.isEmpty())
            runCaptureSync(systemctl,
                {QStringLiteral("--user"), QStringLiteral("disable"),
                 QStringLiteral("--now"),
                 QStringLiteral("glass-offload-unused.timer")},
                out, err, 10000);
        QFile::remove(servicePath);
        QFile::remove(timerPath);
        if (!systemctl.isEmpty())
            runCaptureSync(systemctl,
                {QStringLiteral("--user"),
                 QStringLiteral("daemon-reload")}, out, err, 10000);
        return true;
    };
    if (!appManagementMasterOn()) {
        const bool had = removeUnits();
        m_offloadStatus = had
            ? QStringLiteral("App Management is off in Settings — "
                             "the weekly offload timer was disabled "
                             "and its units removed; nothing is "
                             "uninstalled automatically.")
            : QStringLiteral("App Management is off in Settings — "
                             "no offload timer is installed and "
                             "nothing is uninstalled automatically.");
        return;
    }
    if (!m_offloadPref) {
        const bool had = removeUnits();
        m_offloadStatus = had
            ? QStringLiteral("Offload unused apps is off — the "
                             "weekly timer was disabled and its "
                             "units removed.")
            : QStringLiteral("Offload unused apps is off — no "
                             "weekly timer is installed.");
        return;
    }
    if (m_exe.isEmpty()) {
        removeUnits();
        m_offloadStatus = QStringLiteral(
            "Offload unused apps is on in Settings, but Flatpak "
            "is not installed, so no timer is enabled and nothing "
            "is removed.");
        return;
    }
    if (systemctl.isEmpty()) {
        m_offloadStatus = QStringLiteral(
            "Offload unused apps is on in Settings, but systemctl "
            "is not installed, so the weekly timer cannot be "
            "enabled.");
        return;
    }
    QDir().mkpath(unitDir);
    auto writeIfChanged = [](const QString& path,
                             const QString& content) {
        QFile existing(path);
        if (existing.open(QIODevice::ReadOnly)
            && QString::fromUtf8(existing.readAll()) == content)
            return true;
        QFile f(path);
        return f.open(QIODevice::WriteOnly | QIODevice::Truncate)
            && f.write(content.toUtf8()) == content.toUtf8().size();
    };
    if (!writeIfChanged(servicePath,
                        StoreDownloadPolicy::offloadServiceUnit(m_exe))
        || !writeIfChanged(timerPath,
                           StoreDownloadPolicy::offloadTimerUnit())) {
        m_offloadStatus = QStringLiteral(
            "Offload unused apps is on, but writing the weekly "
            "timer units in %1 failed.").arg(unitDir);
        return;
    }
    QString out, err;
    if (!runCaptureSync(systemctl,
            {QStringLiteral("--user"),
             QStringLiteral("daemon-reload")}, out, err, 10000)
        || !runCaptureSync(systemctl,
            {QStringLiteral("--user"), QStringLiteral("enable"),
             QStringLiteral("--now"),
             QStringLiteral("glass-offload-unused.timer")},
            out, err, 10000)) {
        m_offloadStatus = QStringLiteral(
            "Offload unused apps is on, but systemd could not "
            "enable the weekly timer: %1")
            .arg((err.isEmpty() ? out : err).left(200));
        return;
    }
    QString enabled, enabledErr;
    const bool verified = runCaptureSync(systemctl,
        {QStringLiteral("--user"), QStringLiteral("is-enabled"),
         QStringLiteral("glass-offload-unused.timer")},
        enabled, enabledErr, 10000)
        && enabled == QStringLiteral("enabled");
    m_offloadStatus = verified
        ? QStringLiteral("Offload unused apps is on — a weekly "
                         "systemd user timer runs flatpak "
                         "uninstall --unused --user -y (unused "
                         "runtimes only; apps are never removed).")
        : QStringLiteral("Offload unused apps is on, but the "
                         "weekly timer does not re-read as "
                         "enabled (%1).")
              .arg(enabled.isEmpty() ? enabledErr : enabled);
}

// No offline catalogue cache (Pratik Dec 26): search, category
// and update lists live in memory for this run only and are
// fetched live on every open/tap. Startup only reads the
// restart latch and deletes the cache keys older builds wrote,
// so a stale partial list can never resurface.
static QJsonArray rowsToJson(const QVariantList& rows) {
    QJsonArray arr;
    for (const QVariant& v : rows) arr.append(QJsonValue::fromVariant(v));
    return arr;
}
static QVariantList rowsFromJson(const QJsonValue& v) {
    QVariantList rows;
    for (const QJsonValue& e : v.toArray()) rows.append(e.toVariant());
    return rows;
}
void StoreBackend::initPersistedState() {
    QSettings st = storeSettings();
    if (restartLatchState() == 1) m_restartRequired = true;
    st.remove(QStringLiteral("cache/results"));
    st.remove(QStringLiteral("cache/updates"));
    st.remove(QStringLiteral("cache/systemUpdates"));
    st.sync();
}
// Remove superseded rows (applied/removed/remote-gone) from
// both update lists.
void StoreBackend::pruneUpdateRows(const QString& source, const QString& appId) {
    auto prune = [&](const QVariantList& rows) {
        QVariantList out;
        for (const QVariant& v : rows) {
            const bool hit = rowSource(v) == source
                && (appId.isEmpty()
                    || v.toMap().value(QStringLiteral("appId")).toString() == appId);
            if (!hit) out.append(v);
        }
        return out;
    };
    m_updates = prune(m_updates);
    m_systemUpdates = prune(m_systemUpdates);
    if (source == QStringLiteral("AUR")) m_previousAurRows.clear();
    noteReboot(m_systemUpdates);
}
// Drain checks requested while busy: exactly once each, waiting
// (polling) while a chained stage runs, regardless of which
// branch the previous job ended through.
void StoreBackend::schedulePendingChecks() {
    if (m_pendingCheckTimer) return;
    if (!m_pendingSystemCheck && !m_pendingUpdateCheck
        && m_pendingCatalogKind.isEmpty()) return;
    m_pendingCheckTimer = true;
    QTimer::singleShot(60, this, [this] {
        m_pendingCheckTimer = false;
        if (m_busy || m_chainPending) { schedulePendingChecks(); return; }
        // Catalog first: it is what the user is looking at
        // (Discover seeding behind the startup installed-list
        // refresh was dropped as "busy" and never retried).
        if (!m_pendingCatalogKind.isEmpty()) {
            const QString kind = m_pendingCatalogKind;
            const QString arg = m_pendingCatalogArg;
            m_pendingCatalogKind.clear(); m_pendingCatalogArg.clear();
            if (kind == QStringLiteral("refresh")) refresh();
            else if (kind == QStringLiteral("remotes")) refreshRemotes();
            else if (kind == QStringLiteral("search")) search(arg);
            else browseCategory(arg);
        } else if (m_pendingSystemCheck) {
            m_pendingSystemCheck = false;
            m_forceSystemCheck = true;
            checkSystemUpdates();
        } else if (m_pendingUpdateCheck) {
            m_pendingUpdateCheck = false;
            m_forceUpdateCheck = true;
            checkUpdates();
        }
        // The other check may still be pending behind the one
        // just started; its finish will also reschedule, but do
        // not rely on a single path.
        schedulePendingChecks();
    });
}
// Park the queue item the current job serves as failed/manual:
// used when a job cannot even start, so the retry timer cannot
// spin on it forever.
void StoreBackend::failActiveQueueItem(const QString& reason) {
    for (QVariant& v : m_queue) {
        QVariantMap item = v.toMap();
        if (item.value(QStringLiteral("id")).toString() != m_activeQueueId)
            continue;
        item[QStringLiteral("state")] = QStringLiteral("failed");
        item[QStringLiteral("nextRetryAt")] = 0;
        item[QStringLiteral("lastError")] = reason;
        v = item;
    }
    m_activeQueueId.clear();
    saveQueue();
}
// Queue: persisted, deduped by kind+source+app. Flatpak items retry
// automatically and never give up on network failures (capped
// backoff, Pratik Dec 20); Arch/system items always need a manual
// tap because they ask for admin authorisation.
void StoreBackend::loadQueue() {
    const QJsonArray arr = QJsonDocument::fromJson(
        storeSettings().value(QStringLiteral("queue/actions")).toByteArray()).array();
    m_queue = rowsFromJson(arr);
    // Repair items queued before the Discover source fix: an
    // Arch install with remote "flathub" was the fabricated
    // default, not a repo. The package name was real, so drop
    // the invented prefix and let pacman resolve the bare name
    // (also correct if a repo really is named flathub).
    for (QVariant& v : m_queue) {
        QVariantMap item = v.toMap();
        if (item.value(QStringLiteral("kind")).toString()
                == QStringLiteral("install")
            && item.value(QStringLiteral("source")).toString()
                == QStringLiteral("Arch")
            && item.value(QStringLiteral("remote")).toString()
                == QStringLiteral("flathub")) {
            item[QStringLiteral("remote")] = QString();
            item[QStringLiteral("label")] =
                QStringLiteral("Install %1 (Arch)")
                    .arg(item.value(QStringLiteral("appId")).toString());
            v = item;
        }
    }
}
void StoreBackend::saveQueue() {
    storeSettings().setValue(QStringLiteral("queue/actions"),
        QJsonDocument(rowsToJson(m_queue)).toJson(QJsonDocument::Compact));
}
QString StoreBackend::enqueue(const QString& kind, const QString& source,
                              const QString& remote, const QString& appId,
                              const QString& label, const QString& lastError,
                              bool countAttempt) {
    const QString id = kind + QLatin1Char('|') + source + QLatin1Char('|') + appId;
    for (QVariant& v : m_queue) {
        QVariantMap item = v.toMap();
        if (item.value(QStringLiteral("id")).toString() != id) continue;
        // Re-queueing a failed/cancelled item is a fresh user ask:
        // reset its backoff so it retries promptly.
        if (item.value(QStringLiteral("state")).toString() == QStringLiteral("failed"))
            item[QStringLiteral("attempts")] = countAttempt ? 1 : 0;
        else if (countAttempt)
            item[QStringLiteral("attempts")] =
                item.value(QStringLiteral("attempts")).toInt() + 1;
        if (!lastError.isEmpty()) item[QStringLiteral("lastError")] = lastError;
        item[QStringLiteral("remote")] = remote;
        item[QStringLiteral("label")] = label;
        item[QStringLiteral("auto")] = source == QStringLiteral("Flatpak");
        item[QStringLiteral("nextRetryAt")] = 0;
        item[QStringLiteral("state")] = QStringLiteral("queued");
        v = item; saveQueue(); emit changed();
        return id;
    }
    m_queue.append(QVariantMap{
        {QStringLiteral("id"), id}, {QStringLiteral("kind"), kind},
        {QStringLiteral("source"), source}, {QStringLiteral("remote"), remote},
        {QStringLiteral("appId"), appId}, {QStringLiteral("label"), label},
        {QStringLiteral("queuedAt"),
         QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
        {QStringLiteral("queuedAtText"),
         prettyTime(QDateTime::currentDateTimeUtc().toString(Qt::ISODate))},
        {QStringLiteral("attempts"), countAttempt ? 1 : 0},
        {QStringLiteral("nextRetryAt"), 0},
        {QStringLiteral("state"), QStringLiteral("queued")},
        {QStringLiteral("auto"), source == QStringLiteral("Flatpak")},
        {QStringLiteral("lastError"), lastError}});
    saveQueue(); emit changed();
    return id;
}
bool StoreBackend::startQueued(const QVariantMap& item) {
    const QString kind = item.value(QStringLiteral("kind")).toString();
    const QString source = item.value(QStringLiteral("source")).toString();
    const QString remote = item.value(QStringLiteral("remote")).toString();
    const QString appId = item.value(QStringLiteral("appId")).toString();
    // Master turned OFF after queueing: app jobs stay queued
    // (never parked/failed); system-update is exempt.
    if (kind != QStringLiteral("system-update")
            && !appManagementMasterOn()) {
        m_status = kAppManagementOffNote;
        emit changed();
        return false;
    }
    m_activeQueueId = item.value(QStringLiteral("id")).toString();
    m_pendingJobKind = kind; m_pendingJobSource = source;
    m_pendingJobRemote = remote; m_pendingJobAppId = appId;
    if (kind == QStringLiteral("install") && source == QStringLiteral("Flatpak")) {
        if (!safeId(remote) || !safeId(appId)) {
            m_activeQueueId.clear(); m_pendingJobKind.clear();
            m_status = QStringLiteral("Queued Flatpak install of %1 has no known remote — not guessing one; remove it and search again.").arg(appId);
            emit changed(); return false;
        }
        // Batch1095 gate on replay too: a restriction turned
        // on after queueing binds the retry. Automatic retries
        // never pop the approval prompt (mayPrompt only on a
        // manual retry); refusal parks the item as failed.
        if (!flatpakInstallGateAllows(
                QStringLiteral("install of %1").arg(appId),
                m_queueManualRetry)) {
            m_activeQueueId.clear(); m_pendingJobKind.clear();
            return false;
        }
        run({QStringLiteral("install"), QStringLiteral("--user"),
             QStringLiteral("--noninteractive"), remote, appId},
            QStringLiteral("install of %1 from %2 (queued retry)").arg(appId, remote));
    } else if (kind == QStringLiteral("install") && source == QStringLiteral("Arch")) {
        QString err;
        if (!checkArchIds(remote, appId, err)) {
            m_activeQueueId.clear(); m_pendingJobKind.clear();
            m_status = err; emit changed(); return false;
        }
        const QString pk = pkexecPath();
        if (pk.isEmpty() || m_pacman.isEmpty()) {
            m_activeQueueId.clear(); m_pendingJobKind.clear();
            m_status = QStringLiteral("pkexec/pacman unavailable — the queued Arch "
                                      "install stays queued, nothing faked.");
            emit changed(); return false;
        }
        run({m_pacman, QStringLiteral("-S"), QStringLiteral("--needed"),
             QStringLiteral("--noconfirm"), archTarget(remote, appId)},
            QStringLiteral("Arch install of %1 (queued retry)").arg(archTarget(remote, appId)), pk);
    } else if (kind == QStringLiteral("update-one")) {
        // Persisted queue state is user-writable: revalidate like
        // the install branch, or a tampered appId starting with
        // '-' becomes flatpak options on replay.
        if (!safeId(appId)) {
            m_activeQueueId.clear(); m_pendingJobKind.clear();
            m_status = QStringLiteral("Queued Flatpak update has an unsafe app id — not running it; remove it and search again.");
            emit changed(); return false;
        }
        run({QStringLiteral("update"), QStringLiteral("--user"),
             QStringLiteral("--noninteractive"), appId},
            QStringLiteral("Flatpak update of %1 (queued retry)").arg(appId));
    } else if (kind == QStringLiteral("update-all")) {
        run({QStringLiteral("update"), QStringLiteral("--user"),
             QStringLiteral("--noninteractive")},
            QStringLiteral("Flatpak update (queued retry)"));
    } else if (kind == QStringLiteral("system-update")) {
        // Manual retry is the confirmation. Updates are never
        // blocked: no snapshot tool still updates directly.
        applySystemUpdate(false);
        if (!m_busy) { // could not start (e.g. AUR-only): keep queued
            m_activeQueueId.clear(); m_pendingJobKind.clear();
            return false;
        }
    } else {
        m_status = QStringLiteral("That queued action (%1/%2) is not recognised — remove it and try again.")
                       .arg(kind, source);
        failActiveQueueItem(m_status); // park it; never timer-retry
        m_pendingJobKind.clear();
        emit changed();
        return false;
    }
    return m_busy;
}
void StoreBackend::processQueue() {
    // No knownOffline() gate: reachability guesses (Local/Site
    // behind VM NAT) used to strand the queue forever while the
    // network worked. Attempt; a real network failure re-queues
    // with backoff and never gives up.
    if (m_busy || m_queue.isEmpty()) return;
    // Metered gate (automatic retries only): queued downloads
    // wait for an unmetered
    // connection (the 5s timer re-probes while work waits). Say so
    // once per pause, not on every tick.
    refreshDownloadPolicy(false, false);
    if (downloadsPausedForMetered()) {
        bool anyAutoQueued = false;
        for (const QVariant& v : m_queue) {
            const QVariantMap item = v.toMap();
            if (item.value(QStringLiteral("auto")).toBool()
                && item.value(QStringLiteral("state")).toString()
                       == QStringLiteral("queued"))
                anyAutoQueued = true;
        }
        if (anyAutoQueued && !m_meteredPauseNotified) {
            m_meteredPauseNotified = true;
            m_status = QStringLiteral("Downloads paused — this connection is metered and Settings disallows metered downloads. Queued installs/updates will retry on an unmetered connection; nothing is installed yet.");
            emit changed();
        }
        return;
    }
    m_meteredPauseNotified = false;
    for (const QVariant& v : m_queue) {
        const QVariantMap item = v.toMap();
        if (!item.value(QStringLiteral("auto")).toBool()) continue;
        if (item.value(QStringLiteral("kind")).toString()
                != QStringLiteral("system-update")
                && !appManagementMasterOn())
            continue; // stays queued until master back on
        if (item.value(QStringLiteral("state")).toString() != QStringLiteral("queued"))
            continue;
        if (item.value(QStringLiteral("nextRetryAt")).toLongLong()
                > QDateTime::currentSecsSinceEpoch())
            continue; // backing off after a network failure
        if (startQueued(item))
            return; // one at a time; the timer/finish chain picks the next
        // A head item that cannot start must neither block later
        // actions nor be retried by every 5s tick forever: if it
        // is still marked queued after a failed start, park it as
        // failed for manual retry.
        for (QVariant& qv : m_queue) {
            QVariantMap qi = qv.toMap();
            if (qi.value(QStringLiteral("id")).toString()
                    != item.value(QStringLiteral("id")).toString())
                continue;
            if (qi.value(QStringLiteral("state")).toString()
                    == QStringLiteral("queued")) {
                qi[QStringLiteral("state")] = QStringLiteral("failed");
                qi[QStringLiteral("nextRetryAt")] = 0;
                if (qi.value(QStringLiteral("lastError")).toString().isEmpty())
                    qi[QStringLiteral("lastError")] = m_status;
                qv = qi; saveQueue(); emit changed();
            }
        }
    }
}
void StoreBackend::retryQueued(const QString& id) {
    if (m_busy) {
        m_status = QStringLiteral("busy: %1 still running").arg(m_job);
        emit changed(); return;
    }
    for (QVariant& v : m_queue) {
        QVariantMap item = v.toMap();
        if (item.value(QStringLiteral("id")).toString() != id) continue;
        // Manual retry is an explicit user action: no offline/
        // metered pre-gate (Pratik Dec 20).
        item[QStringLiteral("state")] = QStringLiteral("queued");
        item[QStringLiteral("attempts")] = 0; // manual retry resets backoff
        item[QStringLiteral("nextRetryAt")] = 0; // ...and any backoff
        v = item; saveQueue();
        // Manual retry may prompt for Ask to buy approval
        // (batch1095); automatic retries may not.
        m_queueManualRetry = true;
        const bool started = startQueued(item);
        m_queueManualRetry = false;
        if (!started && !m_busy) {
            // Park like processQueue does, or the 5s timer
            // would retry a refused install forever.
            item[QStringLiteral("state")] = QStringLiteral("failed");
            item[QStringLiteral("nextRetryAt")] = 0;
            if (item.value(QStringLiteral("lastError"))
                    .toString().isEmpty())
                item[QStringLiteral("lastError")] = m_status;
            v = item; saveQueue();
        }
        emit changed();
        return;
    }
    m_status = QStringLiteral("That queued action no longer exists.");
    emit changed();
}
void StoreBackend::removeQueued(const QString& id) {
    for (int i = 0; i < m_queue.size(); ++i) {
        if (m_queue[i].toMap().value(QStringLiteral("id")).toString() == id) {
            const QString label =
                m_queue[i].toMap().value(QStringLiteral("label")).toString();
            m_queue.removeAt(i); saveQueue();
            m_status = QStringLiteral("Removed from the queue: %1. It was not "
                                      "installed or updated.").arg(label);
            emit changed(); return;
        }
    }
}

// Permissions sheet loader (read-only). Steps run on a separate
// process so inspecting permissions never blocks an install.
void StoreBackend::runNextPermissionStep() {
    if (m_permSteps.isEmpty()) return;
    const QStringList args = m_permSteps.takeFirst();
    // The 3-arg override step is the global (all-apps) user override.
    m_permStepLabels.append(args.join(QLatin1Char(' '))
        + (args.size() == 3 && args.first() == QStringLiteral("override")
               ? QStringLiteral(" (global)") : QString()));
    m_permProc.setProcessEnvironment(sanitizedFlatpakEnv());
    // Per-step read watchdog (batch43): remote-info can
    // blackhole on the network, info/override --show can
    // hang on a wedged flatpak; either wedged m_permBusy
    // forever. 60s matches the main read-only job watchdog.
    m_permTimer.start(60000);
    m_permProc.start(m_exe, args);
}
void StoreBackend::showPermissions(const QString& source, const QString& remote,
                                   const QString& appId, bool installed) {
    if (m_permBusy) return;
    m_permRows.clear(); m_permRaw.clear(); m_permMainOk = false;
    m_permSteps.clear(); m_permStepLabels.clear();
    m_permTitle = appId;
    m_permAppId = appId;
    m_permEditable = source == QStringLiteral("Flatpak") && installed;
    m_permEffective.clear();
    if (source != QStringLiteral("Flatpak")
        && source != QStringLiteral("Arch")
        && source != QStringLiteral("AUR")) {
        m_permNote = QStringLiteral("The install source for this listing is "
            "unknown (local metadata only), so there is no package whose "
            "permissions could be shown — and no source is guessed.");
        m_permissions = QVariantMap{
            {QStringLiteral("ok"), true}, {QStringLiteral("title"), m_permTitle},
            {QStringLiteral("note"), m_permNote},
            {QStringLiteral("rows"), QVariantList{}},
            {QStringLiteral("raw"), QString()},
            {QStringLiteral("summary"),
             QStringLiteral("Install source unknown.")}};
        emit changed(); return;
    }
    if (source != QStringLiteral("Flatpak")) {
        m_permNote = QStringLiteral("%1 packages are not sandboxed: they run with "
            "your full user permissions, and installing one asks for admin "
            "authorisation. There is no Flatpak-style permission list to show — "
            "only install %2 packages you trust.")
            .arg(source, source == QStringLiteral("AUR")
                             ? QStringLiteral("AUR") : QStringLiteral("Arch"));
        m_permissions = QVariantMap{
            {QStringLiteral("ok"), true}, {QStringLiteral("title"), m_permTitle},
            {QStringLiteral("note"), m_permNote},
            {QStringLiteral("rows"), QVariantList{permRow(
                QStringLiteral("No sandbox"), m_permNote,
                QStringLiteral("broad"), source)}},
            {QStringLiteral("raw"), QString()},
            {QStringLiteral("summary"), QStringLiteral("Not sandboxed (%1).").arg(source)}};
        emit changed(); return;
    }
    if (!safeId(appId) || (!installed && !safeId(remote))) {
        m_permissions = QVariantMap{
            {QStringLiteral("ok"), false}, {QStringLiteral("title"), appId},
            {QStringLiteral("note"), QString()},
            {QStringLiteral("rows"), QVariantList()},
            {QStringLiteral("raw"), QString()},
            {QStringLiteral("summary"),
             QStringLiteral("Refused: unsafe app/remote id.")}};
        emit changed(); return;
    }
    if (m_exe.isEmpty()) {
        m_permissions = QVariantMap{
            {QStringLiteral("ok"), false}, {QStringLiteral("title"), appId},
            {QStringLiteral("note"), QString()},
            {QStringLiteral("rows"), QVariantList()},
            {QStringLiteral("raw"), QString()},
            {QStringLiteral("summary"),
             QStringLiteral("flatpak is not installed here; permissions are "
                            "unavailable, nothing invented.")}};
        emit changed(); return;
    }
    if (installed) {
        m_permNote = QStringLiteral("What this app can reach now: the package's "
            "declared permissions with your overrides applied, then your "
            "overrides themselves. Toggles change your override only — "
            "the package is never modified.");
        m_permSteps = {{QStringLiteral("info"), QStringLiteral("--user"),
                        QStringLiteral("--show-permissions"), appId},
                       {QStringLiteral("override"), QStringLiteral("--user"),
                        QStringLiteral("--show"), appId},
                       {QStringLiteral("override"), QStringLiteral("--user"),
                        QStringLiteral("--show")}};
    } else {
        m_permNote = QStringLiteral("Declared by the package metadata on %1, "
            "before install. Overrides don't exist yet; after installing, "
            "Installed shows the effective permissions.").arg(remote);
        m_permSteps = {{QStringLiteral("remote-info"), QStringLiteral("--user"),
                        QStringLiteral("--show-metadata"), remote, appId}};
    }
    m_permBusy = true;
    m_permissions = QVariantMap{
        {QStringLiteral("ok"), false}, {QStringLiteral("title"), m_permTitle},
        {QStringLiteral("note"), m_permNote}, {QStringLiteral("rows"), QVariantList()},
        {QStringLiteral("raw"), QString()},
        {QStringLiteral("summary"), QStringLiteral("Reading permissions…")}};
    emit changed();
    runNextPermissionStep();
}
void StoreBackend::setPermission(const QString& key, bool on) {
    if (refuseIfMasterOff()) return;
    // Security batch1010: Privacy > Full Disk Access master
    // OFF = no app is granted whole-host / home-folder
    // filesystem access. Revoking stays allowed.
    if (fulldiskprivacy::isFullDiskGrant(key, on)
        && !fulldiskprivacy::fullDiskAccessMasterOn()) {
        m_status = QStringLiteral(
            "Full Disk Access is off in Settings > Privacy > "
            "Full Disk Access, so this app cannot be given "
            "access to every file. Nothing changed.");
        emit changed();
        return;
    }
    if (m_permBusy) {
        m_status = QStringLiteral("Permissions are still loading — "
                                  "wait a moment, then toggle again.");
        emit changed();
        return;
    }
    if (!m_permEditable || m_exe.isEmpty() || !safeId(m_permAppId)) {
        m_status = QStringLiteral("Permissions can only be changed for "
                                  "an installed Flatpak app.");
        emit changed();
        return;
    }
    const QStringList args =
        StorePermEdit::overrideArgs(m_permAppId, key, on);
    if (args.isEmpty()) {
        m_status = QStringLiteral("Unknown permission: %1. Nothing changed.")
                       .arg(key);
        emit changed();
        return;
    }
    m_permBusy = true;
    m_permEditLabel = args.join(QLatin1Char(' '));
    emit changed();
    m_permEditProc.setProcessEnvironment(sanitizedFlatpakEnv());
    m_permEditProc.start(m_exe, args);
}
