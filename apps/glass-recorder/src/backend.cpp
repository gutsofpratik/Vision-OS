#include "backend.h"
#include "glasswallpaper.h"
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QGuiApplication>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <algorithm>
#include <sys/stat.h>

namespace {
// pw-record/arecord are never PATH-resolved (security batch45):
// a ~/.local/bin shadow first on PATH could fake a recording
// (exit 0, junk WAV) or really capture the microphone itself
// and keep it. Trusted system dirs only; a temp-dir fake is
// accepted ONLY under explicit GLASS_RECORDER_TEST_HARNESS=1
// (harnesses cannot write /usr/bin); a home shadow never is.
// Absent from trusted dirs = honest unavailable.
bool exeIsHarnessFake(const QString& exe) {
    return exe.startsWith(QStringLiteral("/tmp/"))
        || exe.startsWith(QStringLiteral("/var/tmp/"))
        || exe.startsWith(QStringLiteral("/dev/shm/"));
}
QString trustedRecorderTool() {
    const QStringList names{QStringLiteral("pw-record"),
                            QStringLiteral("arecord")};
    if (qEnvironmentVariable("GLASS_RECORDER_TEST_HARNESS")
        == QStringLiteral("1")) {
        for (const QString& name : names) {
            const QString found =
                QStandardPaths::findExecutable(name);
            if (!found.isEmpty()) {
                const QString canon =
                    QFileInfo(found).canonicalFilePath();
                if (exeIsHarnessFake(canon)) return canon;
            }
        }
    }
    for (const QString& name : names)
        for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                              "/usr/sbin", "/usr/bin", "/sbin", "/bin"}) {
            const QString cand = QLatin1String(d)
                + QLatin1Char('/') + name;
            if (QFileInfo(cand).isExecutable()) return cand;
        }
    return QString();
}
QString trustedTool(const QString& name) {
    if (qEnvironmentVariable("GLASS_RECORDER_TEST_HARNESS")
        == QStringLiteral("1")) {
        const QString found =
            QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) {
            const QString canon =
                QFileInfo(found).canonicalFilePath();
            if (exeIsHarnessFake(canon)) return canon;
        }
    }
    for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                          "/usr/sbin", "/usr/bin", "/sbin", "/bin"}) {
        const QString cand = QLatin1String(d)
            + QLatin1Char('/') + name;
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
} // namespace

RecorderBackend::RecorderBackend(QObject* parent) : QObject(parent) {
    m_tool = trustedRecorderTool();
    refreshList();
}
RecorderBackend::~RecorderBackend() {
    // Quitting mid-recording must not leave the tool holding
    // the microphone (or a destroyed-while-running QProcess).
    if (m_proc && m_proc->state() != QProcess::NotRunning) {
        m_proc->kill();
        m_proc->waitForFinished(2000);
    }
}
QString RecorderBackend::folder() const {
    return QStandardPaths::writableLocation(QStandardPaths::HomeLocation)
        + QStringLiteral("/Recordings");
}
namespace {
// Backend batch473: refresh() runs on the GUI thread in the
// constructor and on every Refresh/delete/finish. It listed
// ~/Recordings with entryInfoList and no bound at all: a flooded
// folder loaded every *.wav into m_recordings (and the QML
// Repeater), freezing Voice Memos on open. Cap both the entries
// scanned and the recordings kept, and say so honestly when a
// cap is hit instead of silently truncating.
constexpr int kMaxRecordings = 10000;
constexpr int kMaxScannedEntries = 50000;
constexpr int kMaxNameChars = 512;
const QString kCapNote = QStringLiteral(
    "Showing the first 10,000 recordings — your Recordings "
    "folder holds more than Voice Memos can list at once.");
const QString kScanNote = QStringLiteral(
    "Your Recordings folder holds more files than Voice Memos "
    "can scan at once — some recordings may be missing.");

// QDir::Files lists a symlink whatever it points at, so a link
// to a FIFO/device named *.wav was listed as a deletable memo.
// Judge the real file type with stat (following symlinks, so a
// link to a regular memo still lists; delete still removes the
// link itself, never the target).
bool isRegularFile(const QString& path) {
    struct stat st {};
    return ::stat(path.toUtf8().constData(), &st) == 0
        && S_ISREG(st.st_mode);
}

// A filename is attacker-controlled display text: bidi overrides
// and control characters in it spoof the list/delete-alert name
// (e.g. "Safe<U+202E>evil.wav"). Strip them for display only;
// the path stays byte-exact so Delete targets the real file.
QString cleanName(const QFileInfo& fi) {
    const QString raw = fi.fileName();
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
    return out.isEmpty() ? QStringLiteral("Recording.wav") : out;
}
} // namespace

void RecorderBackend::refresh() {
    // User Refresh: re-probe the backend (installed after
    // launch must appear, F8) and drop any stale error.
    m_tool = trustedRecorderTool();
    m_error.clear();
    refreshList();
}
void RecorderBackend::refreshList() {
    m_recordings.clear();
    QList<QFileInfo> found;
    int scanned = 0;
    bool truncated = false;
    QDirIterator it(folder(), {QStringLiteral("*.wav")}, QDir::Files);
    while (it.hasNext()) {
        if (++scanned > kMaxScannedEntries
            || found.size() >= kMaxRecordings) {
            truncated = true;
            break;
        }
        QFileInfo fi(it.next());
        if (!isRegularFile(fi.absoluteFilePath())) continue;
        found << fi;
    }
    // Newest first, as QDir::Time listed them before.
    std::sort(found.begin(), found.end(),
              [](const QFileInfo& a, const QFileInfo& b) {
                  if (a.lastModified() != b.lastModified())
                      return a.lastModified() > b.lastModified();
                  return a.fileName() < b.fileName();
              });
    for (const QFileInfo& fi : found) {
        m_recordings << QVariantMap{
            {QStringLiteral("name"), cleanName(fi)},
            {QStringLiteral("path"), fi.absoluteFilePath()},
            // qint64, not int: a >2 TiB memo wrapped sizeKb
            // negative through the int cast.
            {QStringLiteral("sizeBytes"), fi.size()},
            {QStringLiteral("sizeKb"), qint64(fi.size() / 1024)},
            {QStringLiteral("modified"),
             fi.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm"))}};
    }
    // Callers set m_error then refresh() (delete/finish paths),
    // so a cap note must never clobber that specific error; and
    // a stale cap note clears once the folder fits again.
    if (truncated && m_error.isEmpty())
        m_error = found.size() >= kMaxRecordings ? kCapNote : kScanNote;
    else if (!truncated && (m_error == kCapNote || m_error == kScanNote))
        m_error.clear();
    emit changed();
}
namespace {
// Security batch915: Settings Privacy > Microphone master
// switch. Settings enforces OFF only against the flatpak
// permission ledger; native Voice Memos never read the switch,
// so a Record tap still spawned pw-record/arecord and captured
// the microphone directly, bypassing the portal. Mirror
// Settings' privacyMasterOn() exactly: shared store first,
// legacy Settings-local copy second, default on.
bool microphoneMasterOn() {
    const QString key = QStringLiteral(
        "customize/privacy-cap-allow-apps-to-request-app-microphone");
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

void RecorderBackend::startRecording() {
    if (m_recording) return;
    if (!microphoneMasterOn()) {
        // Master OFF: no tool lookup, no folder/file, no capture.
        m_error = QStringLiteral(
            "Microphone is off in Settings, so Voice Memos can't "
            "record. Turn it on in Settings, under Privacy, then "
            "try again.");
        emit changed(); return;
    }
    m_tool = trustedRecorderTool();
    if (m_tool.isEmpty()) {
        m_error = QStringLiteral("No recorder found: neither pw-record (PipeWire) "
                                 "nor arecord (ALSA) is installed, so nothing can record.");
        emit changed(); return;
    }
    if (!QDir().mkpath(folder()) || !QFileInfo(folder()).isDir()) {
        m_error = QStringLiteral("Could not create the recordings folder ")
            + folder()
            + QStringLiteral(", so nothing can record. Check that the "
                             "path is not blocked by a file and is writable.");
        emit changed(); return;
    }
    // Reserve the memo file before spawning: the name has only
    // second resolution, so start/stop/start within one second
    // would reuse it and pw-record/arecord would silently
    // truncate the previous memo. NewOnly creation is the
    // reservation (also across app instances); a taken name
    // gets the Finder-style " (2)", " (3)", ... suffix. The
    // tool truncates and writes the reserved empty file.
    const QString base = folder() + QStringLiteral("/Memo ")
        + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH.mm.ss"));
    m_currentPath.clear();
    for (int n = 1; n < 1000; ++n) {
        const QString candidate = n == 1
            ? base + QStringLiteral(".wav")
            : base + QStringLiteral(" (%1).wav").arg(n);
        QFile reserve(candidate);
        if (reserve.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            reserve.close();
            m_currentPath = candidate;
            break;
        }
        // Backend batch838: a dangling symlink at the candidate
        // name is taken, like a real file. exists() follows
        // links, so it read the planted link as free and the
        // NewOnly refusal became a hard "could not create"
        // instead of the next suffix (the link target was
        // never written through; recording just never started).
        if (!QFileInfo::exists(candidate)
                && !QFileInfo(candidate).isSymLink()) {
            m_error = QStringLiteral("Could not create a recording in ")
                + folder() + QStringLiteral(": ") + reserve.errorString();
            emit changed(); return;
        }
    }
    if (m_currentPath.isEmpty()) {
        m_error = QStringLiteral("Could not find a free memo name in ")
            + folder() + QStringLiteral(", so nothing can record.");
        emit changed(); return;
    }
    m_stopRequested = false;
    QProcess* proc = new QProcess(this);
    m_proc = proc;
    const QString currentPath = m_currentPath;
    connect(proc, &QProcess::errorOccurred, this,
            [this, proc, currentPath](QProcess::ProcessError error) {
        // Only FailedToStart is a start failure (and it never
        // emits finished()). Crashed also lands here, before
        // finished() -- reporting it here called every crash,
        // and every SIGTERM user stop, "failed to start".
        if (error != QProcess::FailedToStart || m_proc != proc)
            return;
        m_error = QStringLiteral("Recorder failed to start: ")
            + proc->errorString();
        // The tool never ran, so the reserved file is still
        // empty -- do not list a memo that was never recorded.
        if (QFileInfo(currentPath).size() == 0)
            QFile::remove(currentPath);
        refreshList();
        m_recording = false;
        m_stopRequested = false;
        m_proc = nullptr;
        proc->deleteLater();
        emit changed();
    });
    connect(proc, &QProcess::finished, this,
            [this, proc, currentPath](int code,
                                      QProcess::ExitStatus status) {
        if (m_proc != proc) return; // superseded; not ours
        m_proc = nullptr;
        proc->deleteLater();
        m_recording = false;
        const bool userStop = m_stopRequested;
        m_stopRequested = false;
        // The recorder runs until the user presses stop, so any
        // exit the user did not ask for is a failure to name --
        // even a clean one, and even after a partial WAV was
        // written (a truncated memo is not a finished memo).
        if (!userStop && status == QProcess::CrashExit)
            m_error = QStringLiteral("Recorder crashed unexpectedly. Partial recording kept in ")
                + folder()
                + QStringLiteral(" — it may be incomplete.");
        else if (!userStop && code != 0
                 && QFileInfo(currentPath).size() <= 44)
            m_error = QStringLiteral("Recording produced no audio (exit ")
                + QString::number(code)
                + QStringLiteral("). Check that a microphone is connected and not muted.");
        else if (!userStop && code != 0)
            m_error = QStringLiteral("Recorder stopped unexpectedly (exit ")
                + QString::number(code)
                + QStringLiteral("). Partial recording kept in ")
                + folder()
                + QStringLiteral(" — it may be incomplete.");
        else if (!userStop)
            m_error = QStringLiteral("Recorder stopped on its own before you pressed stop. Partial recording kept in ")
                + folder()
                + QStringLiteral(" — it may be incomplete.");
        refreshList();
    });
    QStringList args;
    if (m_tool.endsWith(QStringLiteral("arecord")))
        args = {QStringLiteral("-f"), QStringLiteral("cd"), m_currentPath};
    else
        args = {m_currentPath};
    m_error.clear();
    m_proc->setProcessEnvironment(scrubbedEnvironment());
    m_proc->start(m_tool, args);
    m_recording = true;
    emit changed();
}
void RecorderBackend::stopRecording() {
    if (!m_recording || !m_proc || m_stopRequested) return;
    m_stopRequested = true;
    // recording stays true until finished(): claiming stopped
    // while the tool still holds the microphone would let a
    // second recording start over the first. A tool that
    // ignores SIGTERM is killed after a grace period so stop
    // can never wedge the app in "recording" forever.
    QProcess* proc = m_proc;
    proc->terminate();
    int graceMs = 3000;
    if (qEnvironmentVariable("GLASS_RECORDER_TEST_HARNESS")
        == QStringLiteral("1")) {
        bool ok = false;
        const int v = qEnvironmentVariableIntValue(
            "GLASS_RECORDER_TEST_STOP_MS", &ok);
        if (ok && v > 0) graceMs = v;
    }
    QTimer::singleShot(graceMs, this, [this, proc] {
        if (m_proc == proc
            && proc->state() != QProcess::NotRunning)
            proc->kill();
    });
    emit changed();
}
void RecorderBackend::removeRecording(const QString& path) {
    QString clean = QDir::cleanPath(path);
    if (!clean.startsWith(QDir::cleanPath(folder()) + QLatin1Char('/'))) {
        m_error = QStringLiteral("Could not delete ")
            + QFileInfo(clean).fileName()
            + QStringLiteral(": it is not in ") + folder() + QLatin1Char('.');
        refreshList();
        return;
    }
    // A refresh mid-recording lists the in-progress memo;
    // deleting it under the recorder would lose the take and
    // leave the tool writing to an unlinked file.
    if (m_recording && clean == QDir::cleanPath(m_currentPath)) {
        m_error = QStringLiteral("That recording is still in progress. "
                                 "Stop it before deleting it.");
        refreshList();
        return;
    }
    if (QFile::remove(clean))
        m_error.clear(); // a stale error must not outlive success
    else
        m_error = QStringLiteral("Could not delete ") + QFileInfo(clean).fileName();
    refreshList();
}

bool RecorderBackend::inFolder(const QString& path,
                               QString& clean) const {
    clean = QDir::cleanPath(path);
    return clean.startsWith(QDir::cleanPath(folder())
                            + QLatin1Char('/'));
}
void RecorderBackend::openRecording(const QString& path) {
    QString clean;
    if (!inFolder(path, clean) || !QFileInfo(clean).isFile()) {
        m_error = QStringLiteral("Could not open ")
            + QFileInfo(clean).fileName()
            + QStringLiteral(": it is not a recording in ")
            + folder() + QLatin1Char('.');
        refreshList();
        return;
    }
    const QString exe = trustedTool(QStringLiteral("xdg-open"));
    QProcess proc;
    proc.setProgram(exe);
    proc.setArguments({clean});
    proc.setProcessEnvironment(scrubbedEnvironment());
    if (exe.isEmpty() || !proc.startDetached()) {
        m_error = QStringLiteral("No app answered to open ")
            + QFileInfo(clean).fileName() + QLatin1Char('.');
        refreshList();
        return;
    }
    m_error.clear();
    emit changed();
}
void RecorderBackend::revealRecording(const QString& path) {
    QString clean;
    if (!inFolder(path, clean)) {
        m_error = QStringLiteral("Could not reveal ")
            + QFileInfo(clean).fileName()
            + QStringLiteral(": it is not in ") + folder()
            + QLatin1Char('.');
        refreshList();
        return;
    }
    const QString exe = trustedTool(QStringLiteral("xdg-open"));
    QProcess proc;
    proc.setProgram(exe);
    proc.setArguments({folder()});
    proc.setProcessEnvironment(scrubbedEnvironment());
    if (exe.isEmpty() || !proc.startDetached()) {
        m_error = QStringLiteral("No file manager answered to "
                                 "reveal the recordings folder.");
        refreshList();
        return;
    }
    m_error.clear();
    emit changed();
}
void RecorderBackend::copyPath(const QString& path) {
    QString clean;
    if (!inFolder(path, clean)) return;
    if (QClipboard* clipboard = QGuiApplication::clipboard())
        clipboard->setText(clean);
}
