#include "backend.h"
#include <cmath>
#include "glasswallpaper.h"
#include <QDateTime>
#include <QProcess>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QStandardPaths>
#include <QUrl>
#include <QVariantMap>
#include <QClipboard>
#include <QGuiApplication>
#include <QImage>
#include <QProcessEnvironment>
#include <QSettings>
#include <QDirIterator>
#include <algorithm>
#include <sys/stat.h>

namespace {
bool copyImageToClipboard(const QString& path);
QString formatBytes(qint64 bytes) {
    // Backend batch964: the unit was chosen before rounding, so
    // a size just under a boundary printed in the smaller unit
    // as "1000.0 KB" / "1000.0 MB" / "1000.0 GB" (999,999 B,
    // 999.96 MB, ~1 TB) instead of promoting to "1.0 MB" etc.
    // Promote when the one-decimal rounding reaches 1000.0;
    // EB tops the list so the PB boundary promotes too.
    const char* units[] = {"B", "KB", "MB", "GB", "TB", "PB", "EB"};
    double v = double(bytes);
    int u = 0;
    while (v >= 1000.0 && u < 6) { v /= 1000.0; ++u; }
    if (u > 0 && u < 6 && std::round(v * 10.0) >= 10000.0) {
        v /= 1000.0;
        ++u;
    }
    return QString::number(v, 'f', u == 0 ? 0 : 1) + QLatin1Char(' ')
        + QString::fromLatin1(units[u]);
}
// Trusted spectacle only (security batch43, mirrors Archive
// batch42 / Disks batch41): spectacle was findExecutable
// (PATH) resolved, so a ~/.local/bin shadow exiting 0 faked a
// capture -- or really captured the screen itself and kept
// it, the one tool here whose whole job is reading pixels.
// Resolve only in trusted system directories, run with a
// fixed trusted PATH (spectacle's own children cannot be
// shadowed either) and loader/shell hooks stripped, session
// env (Wayland/X11) kept. Absent from trusted dirs = honest
// unavailable, never a PATH fallback. A temp-dir fake is
// accepted ONLY under explicit GLASS_SCREENSHOT_TEST_HARNESS=1
// (harnesses cannot write /usr/bin); a home shadow never is.
bool exeIsHarnessFake(const QString& exe) {
    return exe.startsWith(QStringLiteral("/tmp/"))
        || exe.startsWith(QStringLiteral("/var/tmp/"))
        || exe.startsWith(QStringLiteral("/dev/shm/"));
}
QString trustedSpectacle() {
    if (qEnvironmentVariable("GLASS_SCREENSHOT_TEST_HARNESS")
        == QStringLiteral("1")) {
        const QString found = QStandardPaths::findExecutable(
            QStringLiteral("spectacle"));
        if (!found.isEmpty()) {
            const QString canon =
                QFileInfo(found).canonicalFilePath();
            if (exeIsHarnessFake(canon)) return canon;
        }
    }
    for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                          "/usr/sbin", "/usr/bin", "/sbin", "/bin"}) {
        const QString cand = QLatin1String(d)
            + QStringLiteral("/spectacle");
        if (QFileInfo(cand).isExecutable()) return cand;
    }
    return QString();
}
QProcessEnvironment scrubbedEnvironment() {
    QProcessEnvironment env =
        QProcessEnvironment::systemEnvironment();
    for (const QString& key : env.keys())
        if (key.startsWith(QStringLiteral("LD_"))
            || key.startsWith(QStringLiteral("DYLD_")))
            env.remove(key);
    for (const char* key : {"BASH_ENV", "ENV", "SHELLOPTS",
                            "BASHOPTS", "IFS", "CDPATH",
                            "PYTHONPATH", "PYTHONHOME",
                            "PYTHONSTARTUP", "PERL5LIB",
                            "PERL5OPT", "RUBYLIB", "RUBYOPT",
                            "NODE_OPTIONS", "GIT_SSH",
                            "GIT_SSH_COMMAND", "SUDO_ASKPASS",
                            "SSH_ASKPASS",
                            "QT_PLUGIN_PATH", "QML_IMPORT_PATH",
                            "QML2_IMPORT_PATH",
                            "QT_QPA_PLATFORM_PLUGIN_PATH",
                            "GLIBC_TUNABLES",
                            "OPENSSL_CONF", "OPENSSL_MODULES",
                            "OPENSSL_ENGINES", "GIO_EXTRA_MODULES",
                            "GTK_MODULES", "GTK_PATH",
                            "GST_PLUGIN_PATH", "GST_PLUGIN_SYSTEM_PATH",
                            "SPA_PLUGIN_DIR", "ALSA_PLUGIN_DIR",
                            "GCONV_PATH", "LOCPATH",
                            "LIBGL_DRIVERS_PATH", "VK_ICD_FILENAMES",
                            "VK_LAYER_PATH",
                            "GLIBC_TUNABLES", "FONTCONFIG_FILE",
                            "FONTCONFIG_PATH", "SSL_CERT_FILE",
                            "SSL_CERT_DIR"})
        env.remove(QLatin1String(key));
    env.insert(QStringLiteral("PATH"), QStringLiteral(
        "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:"
        "/sbin:/bin"));
    return env;
}
// Handler opens (security batch66): revealInFolder/openSaveFolder used
// QDesktopServices openUrl, handing the folder to the
// user's chosen handler with the full inherited env
// (LD_PRELOAD/BASH_ENV, shadow-first PATH). Trusted xdg-open
// (xdg-utils declared) resolves the same mimeapps handler and
// spawns it with scrubbedEnvironment(); absent/unstartable is
// the honest false, never an env-inheriting fallback.
bool openUrlTrustedHandler(const QUrl& url) {
    QString exe;
    if (qEnvironmentVariable("GLASS_SCREENSHOT_TEST_HARNESS")
        == QStringLiteral("1")) {
        const QString found = QStandardPaths::findExecutable(
            QStringLiteral("xdg-open"));
        if (!found.isEmpty()) {
            const QString canon =
                QFileInfo(found).canonicalFilePath();
            if (exeIsHarnessFake(canon)) exe = canon;
        }
    }
    if (exe.isEmpty())
        for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                              "/usr/sbin", "/usr/bin", "/sbin",
                              "/bin"}) {
            const QString cand = QLatin1String(d)
                + QStringLiteral("/xdg-open");
            if (QFileInfo(cand).isExecutable()) { exe = cand; break; }
        }
    if (exe.isEmpty()) return false;
    QProcess proc;
    proc.setProgram(exe);
    proc.setArguments({url.toString(QUrl::FullyEncoded)});
    proc.setProcessEnvironment(scrubbedEnvironment());
    return proc.startDetached();
}
// Security batch925: Settings Privacy > Screen & System Audio
// Recording master switch. Settings enforces OFF only against
// the flatpak permission ledger (screencast table); native
// Screenshot never read the switch, so a Capture tap still
// spawned spectacle and read the screen pixels directly,
// bypassing the portal. Mirror Settings' privacyMasterOn()
// exactly: shared store first, legacy Settings-local copy
// second, default on. Annotating an existing image reads no
// screen pixels and stays available while OFF.
bool screenMasterOn() {
    const QString key = QStringLiteral("customize/privacy-cap-allow-apps-to-request-app-screen-system-audio-recording");
    const QVariant v = GlassWallpaper::sharedGet(key, QVariant());
    if (v.isValid()) return v.toBool();
    QSettings s(QStringLiteral("GlassOS"),
                QStringLiteral("glass-settings"));
    return s.value(QStringLiteral("glass-settings-team1/")
                       + key.mid(10),
                   true)
        .toBool();
}
} // namespace

ShotBackend::ShotBackend(QObject* parent) : QObject(parent) {
    { QSettings settings; m_options = shotoptions::load(settings); }
    m_available = !trustedSpectacle().isEmpty();
    m_status = m_available
        ? QStringLiteral("Pick a capture mode, then Capture.")
        : QStringLiteral("Capture is unavailable on this system. You can still open an existing image or a recent capture and annotate it.");
    m_isError = !m_available;
    // Hang watchdog (backend batch50): armed in capture()
    // for bounded full/window captures only. On expiry the
    // tool is killed and the finished handler reports the
    // timeout; if the tool is somehow already gone, settle
    // here so busy can never wedge (Archive probe pattern).
    m_captureTimeout.setSingleShot(true);
    connect(&m_captureTimeout, &QTimer::timeout, this, [this] {
        if (!m_busy) return;
        m_timedOut = true;
        if (m_proc.state() == QProcess::NotRunning) {
            m_busy = false;
            m_timedOut = false;
            m_cancelled = false;
            if (!m_pendingFile.isEmpty()) QFile::remove(m_pendingFile);
            m_pendingFile.clear();
            setStatus(QStringLiteral("Capture timed out — the capture tool did not answer. Nothing was saved."), true);
            emit changed();
            emit captureFinished(false);
        } else {
            m_proc.kill();
        }
    });
    connect(&m_proc, &QProcess::finished, this,
            [this](int code, QProcess::ExitStatus es) {
        m_captureTimeout.stop();
        m_busy = false;
        QString err = QString::fromUtf8(m_proc.readAllStandardError()).trimmed();
        if (m_timedOut) {
            m_timedOut = false;
            m_cancelled = false;
            if (!m_pendingFile.isEmpty()) QFile::remove(m_pendingFile);
            setStatus(QStringLiteral("Capture timed out — the capture tool did not answer. Nothing was saved."), true);
        } else if (m_cancelled) {
            m_cancelled = false;
            if (!m_pendingFile.isEmpty()) QFile::remove(m_pendingFile);
            setStatus(QStringLiteral("Capture cancelled. Nothing was saved."), false);
        } else if (es == QProcess::NormalExit && code == 0
                   && QFileInfo::exists(m_pendingFile)) {
            m_lastFile = m_pendingFile;
            describeLast();
            refreshRecents();
            bool copied = m_copyAfter && copyImageToClipboard(m_lastFile);
            setStatus(copied
                ? QStringLiteral("Saved “%1” to %2 and copied it to the clipboard.")
                      .arg(lastName(), saveLocationLabel())
                : m_copyAfter
                ? QStringLiteral("Saved “%1” to %2, but copying to the clipboard failed.")
                      .arg(lastName(), saveLocationLabel())
                : QStringLiteral("Saved “%1” to %2 — annotate it, or capture again.")
                      .arg(lastName(), saveLocationLabel()),
                m_copyAfter && !copied);
        } else if (es == QProcess::NormalExit && code == 0) {
            // The selector was dismissed (Esc in region / window
            // pick): spectacle exits 0 and writes no file. That is
            // a cancel, not a failure.
            setStatus(QStringLiteral("Capture cancelled. Nothing was saved."), false);
        } else {
            if (!m_pendingFile.isEmpty()) QFile::remove(m_pendingFile);
            setStatus(QStringLiteral("Capture failed (exit %1)%2. Nothing was saved.")
                          .arg(code)
                          .arg(err.isEmpty() ? QString()
                               : QStringLiteral(": ") + err.left(300)), true);
        }
        const bool ok = !m_lastFile.isEmpty()
            && m_lastFile == m_pendingFile;
        m_pendingFile.clear();
        emit changed();
        emit captureFinished(ok);
    });
    connect(&m_proc, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError e) {
        // FailedToStart emits no finished(): stop the watchdog
        // and clear the in-flight state here, or the timer
        // leaks into the next capture and kills a healthy one.
        if (e == QProcess::FailedToStart && m_busy) {
            m_captureTimeout.stop();
            m_busy = false;
            m_timedOut = false;
            m_cancelled = false;
            m_pendingFile.clear();
            setStatus(QStringLiteral("Capture could not start. Nothing was saved."), true);
            emit changed();
            emit captureFinished(false);
        }
    });
    refreshRecents();
}
void ShotBackend::setStatus(const QString& text, bool error) {
    m_status = text; m_isError = error;
}
QString ShotBackend::lastName() const {
    return QFileInfo(m_lastFile).fileName();
}
void ShotBackend::describeLast() {
    QFileInfo info(m_lastFile);
    QImageReader reader(m_lastFile);
    QSize size = reader.size();
    m_lastInfo = size.isValid()
        ? QStringLiteral("%1 × %2 · %3").arg(size.width()).arg(size.height())
              .arg(formatBytes(info.size()))
        : formatBytes(info.size());
}
QString ShotBackend::expand(const QString& p) const {
    QString t = p.trimmed();
    if (t.startsWith(QStringLiteral("file://")))
        t = QUrl(t).toLocalFile();
    return t.startsWith(QStringLiteral("~/")) ? QDir::homePath() + t.mid(1) : t;
}
QString ShotBackend::saveLocationLabel() const {
    if (m_options.saveLocation == QStringLiteral("custom")) {
        const QString name = QFileInfo(m_options.customDir).fileName();
        return name.isEmpty() ? QStringLiteral("Custom folder") : name;
    }
    return shotoptions::locationLabel(m_options.saveLocation);
}
QString ShotBackend::saveDir() const {
    return shotoptions::locationDir(m_options.saveLocation, QDir::homePath(),
                                    m_options.customDir);
}
QVariantList ShotBackend::locations() const {
    QVariantList list;
    for (const QString& key : shotoptions::locationKeys())
        list << QVariantMap{
            {QStringLiteral("key"), key},
            {QStringLiteral("label"), shotoptions::locationLabel(key)},
            {QStringLiteral("checked"), key == m_options.saveLocation}};
    if (!m_options.customDir.isEmpty())
        list << QVariantMap{
            {QStringLiteral("key"), QStringLiteral("custom")},
            {QStringLiteral("label"),
             QFileInfo(m_options.customDir).fileName()},
            {QStringLiteral("checked"),
             m_options.saveLocation == QStringLiteral("custom")}};
    return list;
}
void ShotBackend::persistOptions() {
    QSettings settings;
    shotoptions::save(settings, m_options);
    settings.sync();
}
void ShotBackend::setSaveLocation(const QString& key) {
    if (!shotoptions::isKnownLocation(key)) {
        setStatus(QStringLiteral("That save location is not available."), true);
        emit changed(); return;
    }
    if (key == QStringLiteral("custom") && m_options.customDir.isEmpty()) {
        setStatus(QStringLiteral("Choose Other Folder… first to pick a custom save folder."), true);
        emit changed(); return;
    }
    if (key == m_options.saveLocation) return;
    m_options.saveLocation = key;
    persistOptions();
    // Recents follow the save folder, so the strip always shows
    // where the next capture will land.
    setStatus(QStringLiteral("Captures will save to %1.")
                  .arg(saveLocationLabel()), false);
    refreshRecents(); // emits changed()
}
bool ShotBackend::setCustomSaveFolder(const QString& url) {
    const QString dir = shotoptions::sanitizeCustomDir(expand(url),
                                                       QDir::homePath());
    if (dir.isEmpty()) {
        setStatus(QStringLiteral("That folder cannot be used for screenshots."), true);
        emit changed();
        return false;
    }
    const QFileInfo info(dir);
    if (info.exists() && !info.isDir()) {
        setStatus(QStringLiteral("“%1” is a file, not a folder. Captures still save to %2.")
                      .arg(QFileInfo(dir).fileName(), saveLocationLabel()), true);
        emit changed();
        return false;
    }
    if (!QDir().mkpath(dir) || !QFileInfo(dir).isWritable()) {
        setStatus(QStringLiteral("“%1” cannot be written to. Captures still save to %2.")
                      .arg(QFileInfo(dir).fileName(), saveLocationLabel()), true);
        emit changed();
        return false;
    }
    m_options.customDir = dir;
    m_options.saveLocation = QStringLiteral("custom");
    persistOptions();
    setStatus(QStringLiteral("Captures will save to %1.")
                  .arg(saveLocationLabel()), false);
    refreshRecents(); // emits changed()
    return true;
}
void ShotBackend::setIncludePointer(bool on) {
    if (on == m_options.includePointer) return;
    m_options.includePointer = on;
    persistOptions();
    setStatus(on ? QStringLiteral("The mouse pointer will be included in captures.")
                 : QStringLiteral("The mouse pointer will not be included in captures."),
              false);
    emit changed();
}
void ShotBackend::setCopyAfter(bool on) {
    if (on == m_options.copyAfter) return;
    m_options.copyAfter = on;
    persistOptions();
    setStatus(on ? QStringLiteral("Captures will also be copied to the clipboard.")
                 : QStringLiteral("Captures will no longer be copied to the clipboard."),
              false);
    emit changed();
}
void ShotBackend::setIncludeDecorations(bool on) {
    if (on == m_options.includeDecorations) return;
    m_options.includeDecorations = on;
    persistOptions();
    setStatus(on ? QStringLiteral("Window titlebars and borders will be included in window captures.")
                 : QStringLiteral("Window titlebars and borders will be left out of window captures."),
              false);
    emit changed();
}
void ShotBackend::setOnClick(bool on) {
    if (on == m_options.onClick) return;
    m_options.onClick = on;
    persistOptions();
    setStatus(on ? QStringLiteral("Capture will wait for a click instead of using the timer.")
                 : QStringLiteral("Capture will use the timer again."),
              false);
    emit changed();
}
void ShotBackend::setIncludePopupParents(bool on) {
    if (on == m_options.includePopupParents) return;
    m_options.includePopupParents = on;
    persistOptions();
    setStatus(on ? QStringLiteral("Window-under-cursor captures will include pop-up menus and their parents.")
                 : QStringLiteral("Window-under-cursor captures will take the pop-up window only."),
              false);
    emit changed();
}
namespace {
// Backend batch478: refreshRecents() runs on the GUI thread in
// the constructor and after every capture/save/trash/location
// change. It entryInfoList-loaded EVERY matching file in the
// save folder (Pictures/Desktop/Downloads/custom) and sorted
// them before capping the strip at 18, so a flooded folder
// froze Screenshot on open. Cap both the entries scanned and
// the candidates kept, and say so honestly when a cap is hit
// instead of silently showing a possibly-incomplete strip.
constexpr int kMaxRecentCandidates = 10000;
constexpr int kMaxScannedEntries = 50000;
constexpr int kMaxNameChars = 512;
const QString kRecentsScanNote = QStringLiteral(
    "Your save folder holds more captures than Screenshot can "
    "scan at once — some recent captures may be missing.");

// QDir::Files lists a symlink whatever it points at, so a link
// to a FIFO/device named *-annotated*.png was listed as a
// recent capture; its thumbnail Image and open/copy paths then
// open the FIFO. Judge the real file type with stat (following
// symlinks, so a link to a regular capture still lists; trash
// still removes the link itself, never the target).
bool isRegularFile(const QString& path) {
    struct stat st {};
    return ::stat(path.toUtf8().constData(), &st) == 0
        && S_ISREG(st.st_mode);
}

// A filename is attacker-controlled display text: bidi
// overrides and control characters in it spoof the strip and
// accessible name. Strip them for display only; the path
// stays byte-exact so open/trash target the real file.
QString cleanRecentName(const QFileInfo& info) {
    const QString raw = info.fileName();
    QString out;
    out.reserve(raw.size());
    for (const QChar c : raw) {
        const QChar::Category cat = c.category();
        if (cat == QChar::Other_Control || cat == QChar::Other_Format
            || cat == QChar::Separator_Line
            || cat == QChar::Separator_Paragraph)
            continue;
        out.append(c);
        if (out.size() >= kMaxNameChars) break;
    }
    out = out.trimmed();
    return out.isEmpty() ? QStringLiteral("Screenshot.png") : out;
}
} // namespace

void ShotBackend::refreshRecents() {
    m_recents.clear();
    QList<QFileInfo> found;
    int scanned = 0;
    bool truncated = false;
    QDirIterator it(saveDir(),
                    {QStringLiteral("Glass Screenshot*.png"),
                     QStringLiteral("*-annotated*.png"),
                     QStringLiteral("*-cropped*.png")},
                    QDir::Files);
    while (it.hasNext()) {
        if (++scanned > kMaxScannedEntries
            || found.size() >= kMaxRecentCandidates) {
            truncated = true;
            break;
        }
        QFileInfo info(it.next());
        if (!isRegularFile(info.absoluteFilePath())) continue;
        found << info;
    }
    // Newest first, as QDir::Time listed them before.
    std::sort(found.begin(), found.end(),
              [](const QFileInfo& a, const QFileInfo& b) {
                  if (a.lastModified() != b.lastModified())
                      return a.lastModified() > b.lastModified();
                  return a.fileName() < b.fileName();
              });
    for (const QFileInfo& info : found) {
        if (m_recents.size() >= 18) break;
        m_recents << QVariantMap{
            {QStringLiteral("path"), info.absoluteFilePath()},
            {QStringLiteral("name"), cleanRecentName(info)},
            {QStringLiteral("modifiedText"),
             info.lastModified().toString(QStringLiteral("d MMM, HH:mm"))},
            {QStringLiteral("sizeText"), formatBytes(info.size())}};
    }
    // A cap note must not clobber a specific error already on
    // screen (the constructor's default pick/unavailable
    // status is not specific, so the note may replace it);
    // a stale cap note clears once the folder fits again.
    const bool defaultStatus =
        m_status == QStringLiteral("Pick a capture mode, then Capture.")
        || m_status.startsWith(QStringLiteral("Capture is unavailable"))
        || m_status == kRecentsScanNote;
    if (truncated && (defaultStatus || !m_isError))
        setStatus(kRecentsScanNote, true);
    else if (!truncated && m_status == kRecentsScanNote)
        setStatus(m_available
                      ? QStringLiteral("Pick a capture mode, then Capture.")
                      : QStringLiteral("Capture is unavailable on this system. You can still open an existing image or a recent capture and annotate it."),
                  !m_available);
    emit changed();
}
namespace {
bool copyImageToClipboard(const QString& path) {
    QImage img(path);
    if (img.isNull() || !QGuiApplication::clipboard()) return false;
    QGuiApplication::clipboard()->setImage(img);
    return true;
}
} // namespace
bool ShotBackend::copyToClipboard(const QString& path) {
    bool ok = copyImageToClipboard(path);
    setStatus(ok ? QStringLiteral("Copied %1 to the clipboard.")
                       .arg(QFileInfo(path).fileName())
                 : QStringLiteral("Could not copy %1 — it is not a readable image.")
                       .arg(QFileInfo(path).fileName()), !ok);
    emit changed();
    return ok;
}
bool ShotBackend::revealInFolder(const QString& path) {
    return openUrlTrustedHandler(
        QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
}
bool ShotBackend::moveToTrash(const QString& path) {
    QString trashed;
    if (!QFile::moveToTrash(path, &trashed)) {
        setStatus(QStringLiteral("Could not move %1 to the trash — nothing was deleted.")
                      .arg(QFileInfo(path).fileName()), true);
        emit changed(); return false;
    }
    if (m_lastFile == path) { m_lastFile.clear(); m_lastInfo.clear(); }
    setStatus(QStringLiteral("Moved %1 to the trash.")
                  .arg(QFileInfo(path).fileName()), false);
    refreshRecents();
    return true;
}
void ShotBackend::capture(const QString& mode, int delaySeconds, bool copyAfter) {
    m_copyAfter = copyAfter;
    if (m_busy) {
        setStatus(QStringLiteral("A capture is already in progress — cancel it first."), true);
        emit changed(); return;
    }
    if (!screenMasterOn()) {
        // Master OFF: no spectacle spawn, no folder/file created,
        // no screen pixels read. QML sees !busy and re-shows.
        setStatus(QStringLiteral("Screen recording is off in Settings, so Screenshot can't capture the screen. Turn it on in Settings, under Privacy, then try again. Nothing was captured."), true);
        emit changed(); return;
    }
    QString exe = trustedSpectacle();
    m_available = !exe.isEmpty();
    if (exe.isEmpty()) {
        setStatus(QStringLiteral("Capture is unavailable on this system, so nothing was captured. Open an existing image to annotate."), true);
        emit changed(); return;
    }
    const QString dir = saveDir();
    if (!QDir().mkpath(dir)) {
        setStatus(QStringLiteral("The %1 folder could not be created. Nothing was saved.").arg(saveLocationLabel()), true);
        emit changed(); return;
    }
    const QString stamp = QDateTime::currentDateTime()
                        .toString(QStringLiteral("yyyy-MM-dd HH.mm.ss"));
    const QString file = shotoptions::uniqueCapturePath(dir, stamp);
    if (file.isEmpty()) {
        // Every candidate name is taken (files or planted
        // links, security batch456): refuse honestly, run
        // nothing, never hand spectacle a linked name.
        setStatus(QStringLiteral("No free screenshot name in %1 — move some captures aside first. Nothing was saved.")
                      .arg(saveLocationLabel()), true);
        emit changed();
        return;
    }
    const QString label = shotoptions::modeLabel(mode);
    const QStringList args = shotoptions::captureArgs(
        mode, delaySeconds, m_options.includePointer,
        m_options.includeDecorations, m_options.onClick,
        m_options.includePopupParents, file);
    if (args.isEmpty()) {
        setStatus(QStringLiteral("That capture mode is not available."), true);
        emit changed(); return;
    }
    const int delay = qBound(0, delaySeconds, 60);
    m_pendingFile = file;
    m_busy = true; m_cancelled = false; m_timedOut = false;
    setStatus(m_options.onClick
        ? QStringLiteral("Capturing %1 — click when you are ready.").arg(label)
        : delay > 0
        ? QStringLiteral("Capturing %1 in %2 s — arrange your windows now, or cancel.")
              .arg(label).arg(delay)
        : QStringLiteral("Capturing %1…").arg(label), false);
    emit changed();
    // Bounded captures get the hang watchdog: the chosen
    // delay plus 30 s for the capture itself.
    // GLASS_SCREENSHOT_CAPTURE_TIMEOUT_MS overrides the total
    // (test harness / very slow machines; Photos pattern).
    // Region / window-under-cursor selection and on-click
    // captures wait for the user, so they are never armed.
    if (mode == QStringLiteral("region")
        || mode == QStringLiteral("cursor") || m_options.onClick) {
        m_captureTimeout.stop();
    } else {
        bool ok = false;
        const int overrideMs = qEnvironmentVariableIntValue(
            "GLASS_SCREENSHOT_CAPTURE_TIMEOUT_MS", &ok);
        m_captureTimeout.start(ok && overrideMs > 0
                                   ? overrideMs
                                   : (delay + 30) * 1000);
    }
    m_proc.setStandardInputFile(QProcess::nullDevice());
    m_proc.setProcessEnvironment(scrubbedEnvironment());
    m_proc.start(exe, args);
}
void ShotBackend::cancelCapture() {
    if (!m_busy) return;
    m_captureTimeout.stop(); // no late timed-out error
    m_cancelled = true;
    m_proc.kill();
}
bool ShotBackend::openExisting(const QString& path) {
    QString full = expand(path);
    QFileInfo info(full);
    if (!info.isFile()) {
        setStatus(QStringLiteral("“%1” could not be found.").arg(QFileInfo(full).fileName()), true);
        emit changed(); return false;
    }
    QImageReader reader(full);
    if (!reader.canRead()) {
        setStatus(QStringLiteral("“%1” is not a readable image.").arg(QFileInfo(full).fileName()), true);
        emit changed(); return false;
    }
    m_lastFile = full;
    describeLast();
    setStatus(QStringLiteral("Annotating %1 — the original will not be modified.")
                  .arg(info.fileName()), false);
    emit changed(); return true;
}
QString ShotBackend::annotatedPath() const {
    if (m_lastFile.isEmpty()) return QString();
    QFileInfo info(m_lastFile);
    QString dest = info.absolutePath() + QLatin1Char('/')
                 + info.completeBaseName() + QStringLiteral("-annotated.png");
    for (int n = 2; QFileInfo::exists(dest); n++)
        dest = info.absolutePath() + QLatin1Char('/') + info.completeBaseName()
             + QStringLiteral("-annotated-") + QString::number(n)
             + QStringLiteral(".png");
    return dest;
}
void ShotBackend::noteSaved(const QString& path, bool ok) {
    if (ok) {
        m_lastFile = path;
        describeLast();
        refreshRecents();
        setStatus(QStringLiteral("Annotated copy saved as “%1”.").arg(QFileInfo(path).fileName()), false);
    } else {
        setStatus(QStringLiteral("The annotated copy could not be saved."), true);
    }
    emit changed();
}
QString ShotBackend::croppedPath() const {
    if (m_lastFile.isEmpty()) return QString();
    QFileInfo info(m_lastFile);
    QString dest = info.absolutePath() + QLatin1Char('/')
                 + info.completeBaseName() + QStringLiteral("-cropped.png");
    for (int n = 2; QFileInfo::exists(dest); n++)
        dest = info.absolutePath() + QLatin1Char('/') + info.completeBaseName()
             + QStringLiteral("-cropped-") + QString::number(n)
             + QStringLiteral(".png");
    return dest;
}
bool ShotBackend::cropToFile(const QString& srcPath, const QString& destPath,
                             double nx, double ny, double nw, double nh,
                             bool deleteSource) {
    QImage src(srcPath);
    if (src.isNull() || destPath.isEmpty()) return false;
    // Clamp the normalised rect into the image; a degenerate rect
    // (under one source pixel) is a failure, never a 0-size file.
    const double x0 = qBound(0.0, nx, 1.0), y0 = qBound(0.0, ny, 1.0);
    const double x1 = qBound(x0, nx + nw, 1.0), y1 = qBound(y0, ny + nh, 1.0);
    const QRect rect(qRound(x0 * src.width()), qRound(y0 * src.height()),
                     qRound((x1 - x0) * src.width()),
                     qRound((y1 - y0) * src.height()));
    if (rect.width() < 1 || rect.height() < 1) return false;
    if (!src.copy(rect).save(destPath, "PNG")) return false;
    if (deleteSource && srcPath != destPath) QFile::remove(srcPath);
    return true;
}
void ShotBackend::noteCropped(const QString& path, bool ok) {
    if (ok) {
        m_lastFile = path;
        describeLast();
        refreshRecents();
        setStatus(QStringLiteral("Cropped copy saved as “%1” — the original is untouched.")
                      .arg(QFileInfo(path).fileName()), false);
    } else {
        setStatus(QStringLiteral("The cropped copy could not be saved — nothing was changed."), true);
    }
    emit changed();
}
void ShotBackend::openPictures() { openSaveFolder(); }
void ShotBackend::openSaveFolder() {
    const QString dir = saveDir();
    QDir().mkpath(dir);
    if (!openUrlTrustedHandler(QUrl::fromLocalFile(dir))) {
        setStatus(QStringLiteral("The %1 folder could not be opened.").arg(saveLocationLabel()), true);
        emit changed();
    }
}
