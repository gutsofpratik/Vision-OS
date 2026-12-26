#include "filesmodel.h"
#include "appinstall.h"
#include "archivebrowse.h"
#include "pathsafety.h"
#include "contextmenu.h"
#include "glasswallpaper.h"
#include "contentsniff.h"
#include "extractsweep.h"
#include "filekind.h"
#include "grouping.h"
#include "mimeicon.h"
#include "openwith.h"
#include "docview.h"
#include "permissions.h"
#include "savedsearch.h"
#include "tagscan.h"
#include <QClipboard>
#include <QCoreApplication>
#include <QMimeDatabase>
#include <QDesktopServices>
#include <QDirIterator>
#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QImageReader>
#include <QMimeData>
#include <QRegularExpression>
#include <QLocale>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QVariantMap>
#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <QElapsedTimer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QThread>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QtEndian>
#include <algorithm>
#include <atomic>
#include <functional>
#include <memory>
#include <cerrno>
#include <cstring>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <grp.h>
#include <pwd.h>
#include <unistd.h>

// Trusted tools only (security batch41 udisksctl, batch42
// archive tools, batch56 terminal launches): a PATH shadow
// (~/.local/bin) exiting 0 would fake "Ejected" while the
// volume stays mounted, fake an archive listing/extraction,
// or run as the terminal itself ("Open Terminal Here" and
// Terminal=true wrapping via xdg-terminal-exec/$TERMINAL).
// Trusted system dirs only, absent = honest refusal; temp-dir
// fake only under explicit GLASS_FILES_TEST_HARNESS=1. An
// absolute path ($TERMINAL) is honoured under the same rule:
// trusted dir, or canonical temp fake under the opt-in; a
// home-directory path is never honoured.
static QString trustedToolExe(const QString& name) {
    const auto harnessTemp = [](const QString& path) {
        if (qEnvironmentVariable("GLASS_FILES_TEST_HARNESS")
            != QStringLiteral("1"))
            return QString();
        const QString canon = QFileInfo(path).canonicalFilePath();
        if (canon.startsWith(QStringLiteral("/tmp/"))
            || canon.startsWith(QStringLiteral("/var/tmp/"))
            || canon.startsWith(QStringLiteral("/dev/shm/")))
            return canon;
        return QString();
    };
    if (name.contains(QLatin1Char('/'))) {
        const QFileInfo fi(name);
        if (!fi.isAbsolute() || !fi.isExecutable()) return QString();
        for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                              "/usr/sbin", "/usr/bin", "/sbin",
                              "/bin"})
            if (fi.absolutePath() == QLatin1String(d)) return name;
        return harnessTemp(name);
    }
    if (qEnvironmentVariable("GLASS_FILES_TEST_HARNESS")
        == QStringLiteral("1")) {
        // Scan every PATH entry: a shadow earlier on PATH must
        // not hide the temp fake (batch64 absolute-Exec case
        // puts the shadow first on purpose).
        for (const QString& dir :
             qEnvironmentVariable("PATH")
                 .split(QLatin1Char(':'), Qt::SkipEmptyParts)) {
            const QString cand = dir + QLatin1Char('/') + name;
            if (!QFileInfo(cand).isExecutable()) continue;
            const QString canon = harnessTemp(cand);
            if (!canon.isEmpty()) return canon;
        }
    }
    for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                          "/usr/sbin", "/usr/bin", "/sbin", "/bin"}) {
        const QString cand = QLatin1String(d) + QLatin1Char('/') + name;
        if (QFileInfo(cand).isExecutable()) return cand;
    }
    return QString();
}
// Scrubbed env for trusted launches: fixed trusted PATH for
// children, loader/shell hooks gone, session env kept. A
// harness temp fake keeps the inherited PATH appended (its
// own children may live beside it); a real trusted binary
// never sees a user-writable PATH entry.
static QProcessEnvironment trustedLaunchEnv(const QString& exe) {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    for (const QString& key : env.keys())
        if (key.startsWith(QStringLiteral("LD_"))
            || key.startsWith(QStringLiteral("DYLD_")))
            env.remove(key);
    // Security batch74: Qt plugin/QML import paths and
    // GLIBC_TUNABLES join the scrub list (batch73 shell
    // list). Session scripts unset them at login, but a
    // value reaching this app's env afterwards (user
    // manager environment.d import, dbus activation) must
    // not ride into trusted launches -- a user-writable
    // QT_PLUGIN_PATH/QML2_IMPORT_PATH shadows packaged Qt
    // plugins/QML imports inside the launched app.
    for (const char* key : {"BASH_ENV", "ENV", "SHELLOPTS",
                            "BASHOPTS", "IFS", "CDPATH",
                            "PYTHONPATH", "PYTHONHOME",
                            "PYTHONSTARTUP", "PERL5LIB",
                            "PERL5OPT", "RUBYLIB", "RUBYOPT",
                            "NODE_OPTIONS", "GIT_SSH",
                            "GIT_SSH_COMMAND", "SUDO_ASKPASS",
                            "SSH_ASKPASS",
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
                            "SSL_CERT_DIR",
                            "QT_PLUGIN_PATH",
                            "QML_IMPORT_PATH",
                            "QML2_IMPORT_PATH",
                            "QT_QPA_PLATFORM_PLUGIN_PATH"})
        env.remove(QLatin1String(key));
    const QString trustedPath = QStringLiteral(
        "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:"
        "/sbin:/bin");
    const bool harnessFake = exe.startsWith(QStringLiteral("/tmp/"))
        || exe.startsWith(QStringLiteral("/var/tmp/"))
        || exe.startsWith(QStringLiteral("/dev/shm/"));
    env.insert(QStringLiteral("PATH"),
               harnessFake ? trustedPath + QLatin1Char(':')
                                 + qEnvironmentVariable("PATH")
                           : trustedPath);
    return env;
}

// First-party glass-* desktop launches (security batch64):
// non-terminal Open-With / .desktop / default-handler launches
// inherited the full env, so LD_PRELOAD/BASH_ENV rode into
// Photos/Text/Archive/... and a bare Exec=glass-* PATH-resolved
// to a ~/.local/bin shadow. Same boundary as the shell
// (batch60/63): a bare first-party name, or the absolute form
// in a trusted dir, re-resolves trusted-only with the scrubbed
// env and honest refusal when absent; an explicit user-dir
// path with a first-party name and every genuine user app stay
// plain launches, unchanged. glass-installer-autostart is
// deliberately absent (installer launch chain untouched).
static bool isFirstPartyGlassProgram(const QString& program) {
    static const QStringList apps = {
        QStringLiteral("glass-about"), QStringLiteral("glass-archive"),
        QStringLiteral("glass-books"), QStringLiteral("glass-browser"),
        QStringLiteral("glass-calculator"),
        QStringLiteral("glass-calendar"), QStringLiteral("glass-camera"),
        QStringLiteral("glass-clock"), QStringLiteral("glass-code"),
        QStringLiteral("glass-contacts"),
        QStringLiteral("glass-dictionary"), QStringLiteral("glass-disks"),
        QStringLiteral("glass-files"), QStringLiteral("glass-fonts"),
        QStringLiteral("glass-help"), QStringLiteral("glass-mail"),
        QStringLiteral("glass-maps"), QStringLiteral("glass-messages"),
        QStringLiteral("glass-monitor"), QStringLiteral("glass-music"),
        QStringLiteral("glass-notes"), QStringLiteral("glass-passwords"),
        QStringLiteral("glass-photos"), QStringLiteral("glass-podcasts"),
        QStringLiteral("glass-presentation"),
        QStringLiteral("glass-preview"),
        QStringLiteral("glass-recorder"),
        QStringLiteral("glass-reminders"),
        QStringLiteral("glass-screenshot"),
        QStringLiteral("glass-settings"), QStringLiteral("glass-shell"),
        QStringLiteral("glass-spreadsheet"),
        QStringLiteral("glass-stickies"), QStringLiteral("glass-store"),
        QStringLiteral("glass-terminal"), QStringLiteral("glass-text"),
        QStringLiteral("glass-translate"), QStringLiteral("glass-weather"),
        QStringLiteral("glass-writer")};
    if (apps.contains(program)) return true;
    const QFileInfo fi(program);
    if (!fi.isAbsolute() || !apps.contains(fi.fileName()))
        return false;
    for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                          "/usr/sbin", "/usr/bin", "/sbin", "/bin"})
        if (fi.absolutePath() == QLatin1String(d)) return true;
    return false;
}

static const char* kTagXattr = TagScan::kTagXattr;

// Run a tool to completion draining stdout and stderr
// CONCURRENTLY. A bare waitForFinished() deadlocks against
// any tool that writes more than the 64K pipe buffer before
// exiting (an archive listing does this routinely): the tool
// blocks writing, we block waiting, and only the timeout
// breaks it. waitForReadyRead only reports stdout, so both
// channels are drained on every pass regardless; bytes past
// the keep caps are read and discarded, never left in the
// pipe. stdin is the null device so a prompt can never hang
// the UI. outTruncated means stdout exceeded maxOutKeep and
// the kept prefix must not be treated as the whole output.
struct DrainedRun {
    bool started = false;
    bool finished = false; // exited on its own before timeout
    bool outTruncated = false;
    bool watchdogTripped = false; // killed by the watchdog
    int exitCode = -1;
    QByteArray out;
    QByteArray err; // first 64K kept
};
// `watchdog`, when given, is polled while the tool runs;
// returning false kills the tool (extraction size monitor:
// declared archive sizes can lie, so the bytes landing on
// disk are judged as they land, not only beforehand).
static DrainedRun runToolDrained(
        const QString& program, const QStringList& args,
        int timeoutMs, qint64 maxOutKeep,
        const std::function<bool()>& watchdog = {},
        bool trustedTool = false) {
    DrainedRun r;
    QProcess proc;
    proc.setProgram(program);
    proc.setArguments(args);
    // $UNZIP could carry -K (keep setuid bits) and
    // $TAR_OPTIONS --xattrs/--absolute-names: the argument
    // list is the whole extraction policy.
    // Verdict/extraction must come from the real tool
    // (udisksctl eject, archive list/extract): trusted env
    // (fixed PATH, loader/shell hooks gone) when trustedTool.
    QProcessEnvironment env = trustedTool
        ? trustedLaunchEnv(program)
        : QProcessEnvironment::systemEnvironment();
    // Batch81: UNZIPOPT is read by unzip identically to
    // UNZIP (-j flatten, -K keep setuid), and tar's
    // gzip/xz/bzip2 children obey GZIP/XZ_OPT/XZ_DEFAULTS/
    // BZIP/BZIP2 -- none may widen the argument policy.
    for (const char* name : {"UNZIP", "UNZIPOPT",
                             "TAR_OPTIONS", "GZIP", "XZ_OPT",
                             "XZ_DEFAULTS", "BZIP", "BZIP2"})
        env.remove(QLatin1String(name));
    proc.setProcessEnvironment(env);
    proc.setStandardInputFile(QProcess::nullDevice());
    proc.start();
    if (!proc.waitForStarted(5000)) return r;
    r.started = true;
    QElapsedTimer clock;
    clock.start();
    qint64 totalOut = 0;
    const auto drain = [&proc, &r, maxOutKeep, &totalOut] {
        const QByteArray out = proc.readAllStandardOutput();
        totalOut += out.size();
        if (totalOut > maxOutKeep) r.outTruncated = true;
        if (r.out.size() < maxOutKeep)
            r.out += out.left(qsizetype(qMin<qint64>(
                maxOutKeep - r.out.size(), out.size())));
        const QByteArray err = proc.readAllStandardError();
        if (r.err.size() < 65536)
            r.err += err.left(65536 - r.err.size());
    };
    bool timedOut = false;
    while (proc.state() != QProcess::NotRunning) {
        proc.waitForReadyRead(50); // wakeup only; drain regardless
        drain();
        if (watchdog && proc.state() != QProcess::NotRunning
            && !watchdog()) {
            r.watchdogTripped = true;
            proc.kill();
            break;
        }
        if (proc.state() != QProcess::NotRunning
            && clock.elapsed() > timeoutMs) {
            timedOut = true;
            proc.kill();
            break;
        }
    }
    // Reap, but do not trust waitForFinished's return alone:
    // it returns false when the process already finished
    // during the drain loop, which is the common case.
    const bool reaped = proc.state() == QProcess::NotRunning
        || proc.waitForFinished(5000);
    r.finished = !timedOut && reaped
        && proc.exitStatus() == QProcess::NormalExit;
    drain();
    r.exitCode = proc.exitCode();
    return r;
}
static bool isImageSuffix(const QString& suffix) {
    static const QSet<QString> exts = {QStringLiteral("png"), QStringLiteral("jpg"),
        QStringLiteral("jpeg"), QStringLiteral("gif"), QStringLiteral("webp"),
        QStringLiteral("bmp"), QStringLiteral("svg"), QStringLiteral("avif")};
    return exts.contains(suffix.toLower());
}
static QString nameKindOf(const QFileInfo& fi) {
    return FileKind::kindFor(fi.fileName(), fi.suffix(),
                             fi.isDir());
}
QString FilesModel::kindOf(const QFileInfo& fi) const {
    const QString named = nameKindOf(fi);
    if (fi.isDir() || !ContentSniff::isGenericKind(named))
        return named;
    const QString sniffed = sniffedFor(fi).kind;
    return sniffed.isEmpty() ? named : sniffed;
}
OpenWith::App FilesModel::desktopAppFor(const QFileInfo& fi) const {
    if (!fi.isFile()
        || fi.suffix().compare(QStringLiteral("desktop"),
                               Qt::CaseInsensitive) != 0)
        return {};
    const QString key = fi.absoluteFilePath()
        + QLatin1Char('|') + QString::number(fi.size())
        + QLatin1Char('|')
        + QString::number(fi.lastModified().toMSecsSinceEpoch());
    const auto cached = m_desktopCache.constFind(key);
    if (cached != m_desktopCache.constEnd()) return cached.value();
    OpenWith::App app = OpenWith::appForDesktopFile(fi.absoluteFilePath());
    if (m_desktopCache.size() > 4096) m_desktopCache.clear();
    m_desktopCache.insert(key, app);
    return app;
}
QString FilesModel::displayNameFor(const QFileInfo& fi) const {
    const QString name = desktopAppFor(fi).name;
    // Batch1055: an untrusted launcher shows its real filename,
    // not the Name it claims ("Invoice.pdf").
    if (name.isEmpty()
        || !OpenWith::desktopFileTrusted(fi.absoluteFilePath()))
        return fi.fileName();
    return name;
}
ContentSniff::Sniffed FilesModel::sniffedFor(
        const QFileInfo& fi) const {
    if (!fi.isFile() || fi.size() <= 0) return {};
    const QString key = fi.absoluteFilePath()
        + QLatin1Char('|') + QString::number(fi.size())
        + QLatin1Char('|')
        + QString::number(fi.lastModified().toMSecsSinceEpoch());
    const auto cached = m_sniffCache.constFind(key);
    if (cached != m_sniffCache.constEnd()) return cached.value();
    ContentSniff::Sniffed result;
    QFile f(fi.absoluteFilePath());
    if (f.open(QIODevice::ReadOnly))
        result = ContentSniff::sniff(f.read(512));
    if (m_sniffCache.size() > 4096) m_sniffCache.clear();
    m_sniffCache.insert(key, result);
    return result;
}
bool FilesModel::isImageEntry(const QFileInfo& fi) const {
    // Regular files only: a symlink to a FIFO/device/socket named
    // "*.png" is listed (its target type is not a file), and
    // handing it to the QML Image loader blocks the pixmap-reader
    // thread on open() forever -- thumbnails stall and the app
    // cannot exit (verified gallery hang, Dec 22). Drawn icon instead.
    if (!fi.isFile()) return false;
    if (isImageSuffix(fi.suffix())) return true;
    return ContentSniff::isGenericKind(nameKindOf(fi))
        && sniffedFor(fi).kind == QStringLiteral("Image");
}
static QString humanSize(const QFileInfo& fi) {
    if (fi.isDir()) return QStringLiteral("—");
    if (fi.size() == 1) return QStringLiteral("1 byte");
    return QLocale().formattedDataSize(fi.size());
}
static QString humanBytes(qint64 bytes) {
    if (bytes == 1) return QStringLiteral("1 byte");
    return QLocale().formattedDataSize(bytes);
}

// A broken symlink still occupies its name: QFileInfo::exists()
// follows the link and reports false, so collision checks that use
// it alone pick the occupied name (QFile::rename then lands the
// file at the link's target, outside the destination folder).
static bool lexists(const QString& path) {
    const QFileInfo fi(path);
    return fi.exists() || fi.isSymLink();
}

// FAT/exFAT/NTFS destinations are case-insensitive and reject
// <>:"\|?*, trailing dots/spaces and DOS device names. A copy of
// "Foo.txt" next to "foo.txt" (or of "a:b" at all) used to fail
// mid-transfer or silently merge; uniquify/sanitise up front.
static bool caseInsensitiveFs(const QString& dirPath) {
    const QByteArray type = QStorageInfo(dirPath).fileSystemType().toLower();
    return type == "vfat" || type == "fat" || type == "exfat"
        || type == "ntfs" || type == "ntfs3" || type == "msdos";
}
static QString fatSafeName(QString name) {
    for (QChar& c : name)
        if (c.unicode() < 0x20 || QStringLiteral("<>:\"\\|?*").contains(c))
            c = QLatin1Char('-');
    while (name.endsWith(QLatin1Char('.')) || name.endsWith(QLatin1Char(' ')))
        name.chop(1);
    const int dotAt = name.indexOf(QLatin1Char('.'));
    const QString stem = (dotAt < 0 ? name : name.left(dotAt)).toUpper();
    static const QStringList reserved = {QStringLiteral("CON"),
        QStringLiteral("PRN"), QStringLiteral("AUX"), QStringLiteral("NUL"),
        QStringLiteral("COM1"), QStringLiteral("COM2"), QStringLiteral("COM3"),
        QStringLiteral("COM4"), QStringLiteral("COM5"), QStringLiteral("COM6"),
        QStringLiteral("COM7"), QStringLiteral("COM8"), QStringLiteral("COM9"),
        QStringLiteral("LPT1"), QStringLiteral("LPT2"), QStringLiteral("LPT3"),
        QStringLiteral("LPT4"), QStringLiteral("LPT5"), QStringLiteral("LPT6"),
        QStringLiteral("LPT7"), QStringLiteral("LPT8"), QStringLiteral("LPT9")};
    if (reserved.contains(stem)) name += QLatin1Char('-');
    return name.isEmpty() ? QStringLiteral("untitled") : name;
}
// Folded names already occupying dirPath (empty on case-sensitive fs
// is fine: callers only consult it when caseInsensitiveFs()).
static QSet<QString> foldedNamesIn(const QString& dirPath) {
    QSet<QString> out;
    for (const QString& n : QDir(dirPath).entryList(
             QDir::AllEntries | QDir::Hidden | QDir::System
             | QDir::NoDotAndDotDot))
        out.insert(n.toCaseFolded());
    return out;
}
static QString cleanAbs(const QString& path) {
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}
static QString displayPathName(const QString& path);
// Protected root/system paths (src/pathsafety.*, Dec 26):
// trash/rename/cut/move refuse these in the backend even
// when the UI is bypassed. Returns the display names of
// the protected subset, for the honest refusal message.
static QStringList protectedNames(const QStringList& paths) {
    QStringList names;
    for (const QString& p : PathSafety::protectedAmong(paths))
        names.append(displayPathName(p));
    return names;
}
// Symlink-resolved form for identity comparisons (drop guards must
// see through a symlinked destination folder, or a folder can be
// copied into itself forever). Falls back to the cleaned lexical
// path for things that do not exist (broken links, missing trash).
static QString canonicalOrClean(const QString& path) {
    const QString canon = QFileInfo(path).canonicalFilePath();
    return canon.isEmpty() ? cleanAbs(path) : canon;
}
static bool isDescendantOf(const QString& path, const QString& ancestor) {
    return path.startsWith(ancestor == QStringLiteral("/")
                               ? ancestor : ancestor + QLatin1Char('/'));
}
// A payload naming both a folder and something inside it (recursive
// search, tags, recents, external drags) must act on the folder
// only: the inner item rides along, and acting on it separately
// after the folder moved just errors (or duplicates it on copy).
static QStringList filterDescendants(const QStringList& paths) {
    QStringList dirs;
    for (const QString& pth : paths) {
        const QFileInfo fi(pth);
        if (fi.isDir() && !fi.isSymLink()) dirs.append(cleanAbs(pth));
    }
    QStringList out;
    for (const QString& pth : paths) {
        const QString clean = cleanAbs(pth);
        bool nested = false;
        for (const QString& d : dirs)
            if (clean != d && isDescendantOf(clean, d)) { nested = true; break; }
        if (!nested) out.append(pth);
    }
    return out;
}
// Remove a tree we just created (partial copy cleanup); never
// follows symlinks.
static void removeTree(const QString& path) {
    const QFileInfo fi(path);
    if (fi.isDir() && !fi.isSymLink()) QDir(path).removeRecursively();
    else QFile::remove(path);
}
// Carry the tags xattr across a copy (QFile::copy drops xattrs, so
// copies and cross-volume moves silently lost their tags). Returns
// true when tags were present and landed on the destination.
static bool copyTagsXattr(const QString& src, const QString& dst) {
    const QByteArray sp = QFile::encodeName(src);
    const ssize_t size = ::getxattr(sp.constData(), kTagXattr, nullptr, 0);
    if (size <= 0) return false;
    QByteArray buf(int(size), Qt::Uninitialized);
    const ssize_t got = ::getxattr(sp.constData(), kTagXattr, buf.data(),
                                   size_t(buf.size()));
    if (got <= 0) return false;
    const QByteArray dp = QFile::encodeName(dst);
    return ::setxattr(dp.constData(), kTagXattr, buf.constData(),
                      size_t(got), 0) == 0;
}

QList<FilesModel::UndoEntry> FilesModel::s_undo;
static QList<FilesModel*>& allInstances() {
    static QList<FilesModel*> instances;
    return instances;
}
// One tag scan at a time, shared by every pane: the walk runs on a
// worker thread and only the merge touches models/QSettings.
static std::atomic<bool>& tagScanActive() {
    static std::atomic<bool> active{false};
    return active;
}
static std::shared_ptr<std::atomic<bool>>& tagScanCancelFlag() {
    static std::shared_ptr<std::atomic<bool>> flag;
    return flag;
}
FilesModel::~FilesModel() {
    allInstances().removeAll(this);
    // Nobody left to receive the result: stop the walk.
    if (allInstances().isEmpty() && tagScanCancelFlag())
        tagScanCancelFlag()->store(true);
}
void FilesModel::rebuildTagIndexAll() {
    for (FilesModel* m : allInstances()) m->rebuildTagIndex();
}
void FilesModel::emitUndoChangedAll() {
    for (FilesModel* m : allInstances()) emit m->undoChanged();
}
void FilesModel::emitClipboardChangedAll() {
    for (FilesModel* m : allInstances()) emit m->clipboardChanged();
}
FilesModel::FilesModel(QObject* parent)
    : QAbstractListModel(parent), m_dir(QDir::homePath()) {
    allInstances().append(this);
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-files"));
    const QString mode = s.value(QStringLiteral("viewMode"),
                                 QStringLiteral("list")).toString();
    if (mode == QStringLiteral("columns") || mode == QStringLiteral("gallery")
        || mode == QStringLiteral("icons"))
        m_viewMode = mode;
    m_sortKey = s.value(QStringLiteral("sortKey"), QStringLiteral("name")).toString();
    m_sortAscending = s.value(QStringLiteral("sortAscending"), true).toBool();
    m_groupBy = grouping::normalisedKey(
        s.value(QStringLiteral("groupBy"), QStringLiteral("none")).toString());
    m_showHidden = s.value(QStringLiteral("showHidden"), false).toBool();
    m_dualPane = s.value(QStringLiteral("dualPane"), false).toBool();
    rebuildTagIndex();
    reload();
}
int FilesModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : int(m_entries.size());
}
QHash<int, QByteArray> FilesModel::roleNames() const {
    return {{NameRole, "name"}, {PathRole, "path"}, {IsDirRole, "isDir"},
            {SizeRole, "size"}, {ModifiedRole, "modified"},
            {SuffixRole, "suffix"}, {IsImageRole, "isImage"},
            {TagsRole, "tags"}, {KindRole, "kind"}, {SizeBytesRole, "sizeBytes"},
            {GroupRole, "groupLabel"}, {GroupStartRole, "groupStart"},
            {IconUrlRole, "iconUrl"}, {DisplayNameRole, "displayName"},
            {AddedRole, "added"}};
}

// Finder date grammar (video f-0242 "Yesterday at 10:50 PM"):
// relative day for today/yesterday, plain date otherwise.
static QString finderDate(const QDateTime& dt)
{
    if (!dt.isValid()) return QStringLiteral("—");
    const QDate today = QDate::currentDate();
    const QString time = dt.toString(QStringLiteral("h:mm AP"));
    if (dt.date() == today)
        return FilesModel::tr("Today at %1").arg(time);
    if (dt.date() == today.addDays(-1))
        return FilesModel::tr("Yesterday at %1").arg(time);
    return dt.toString(QStringLiteral("d MMM yyyy, h:mm AP"));
}
QVariant FilesModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_entries.size()) return {};
    const QFileInfo& fi = m_entries.at(index.row());
    // Archive rows are synthetic paths; the entry carries the
    // facts (folder-ness, size, date) the filesystem cannot.
    const ArchiveBrowse::Entry* v = virtualFor(fi);
    switch (role) {
    case NameRole: return fi.fileName();
    case DisplayNameRole: return v ? fi.fileName() : displayNameFor(fi);
    case PathRole: return fi.absoluteFilePath();
    case IsDirRole: return v ? v->isDir : fi.isDir();
    case SizeRole:
        return v ? (v->isDir ? QStringLiteral("—")
                             : humanBytes(v->size))
                 : humanSize(fi);
    case ModifiedRole:
        return finderDate(v ? v->modified : fi.lastModified());
    case AddedRole:
        // Date Added = birth time (when the item arrived here);
        // filesystems without btime fall back to modified.
        return finderDate(v ? v->modified
                            : (fi.birthTime().isValid()
                                   ? fi.birthTime()
                                   : fi.lastModified()));
    case SuffixRole: return fi.suffix();
    case IsImageRole:
        return v ? (!v->isDir && !v->isSymlink && isImageSuffix(fi.suffix()))
                 : isImageEntry(fi);
    case TagsRole:
        return v ? QStringList() : readTags(fi.absoluteFilePath());
    case KindRole:
        return v ? (v->isSymlink ? tr("Alias")
                                 : FileKind::kindFor(fi.fileName(),
                                                     fi.suffix(),
                                                     v->isDir))
                 : kindOf(fi);
    case IconUrlRole:
        return v ? iconUrlFor(fi.fileName(), v->isDir)
                 : iconUrlForEntry(fi);
    case SizeBytesRole:
        return v ? (v->isDir ? qint64(-1) : v->size)
                 : (fi.isDir() ? qint64(-1) : fi.size());
    case GroupRole:
        return groupLabelFor(fi, QDateTime::currentDateTime());
    case GroupStartRole: {
        // First row of a group: the list view draws the header
        // inside that row (Qt 6.4 section delegates do not
        // instantiate under ComponentBehavior: Bound).
        if (m_groupBy == QStringLiteral("none")) return false;
        if (index.row() == 0) return true;
        const QDateTime now = QDateTime::currentDateTime();
        return groupLabelFor(fi, now)
            != groupLabelFor(m_entries.at(index.row() - 1), now);
    }
    default: return {};
    }
}
// ---- Saved searches: storage helpers ----
// One QSettings key holding the JSON array SavedSearch::toJson
// writes. Reading goes through fromJson, which drops anything
// invalid, so a hand-edited settings file degrades to fewer
// searches, never to a crash or a phantom sidebar row.
static QList<SavedSearch::Criteria> loadSavedSearches() {
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-files"));
    const QByteArray raw =
        s.value(QStringLiteral("savedSearches")).toByteArray();
    if (raw.isEmpty()) return {};
    return SavedSearch::fromJson(QJsonDocument::fromJson(raw).array());
}
static void storeSavedSearches(const QList<SavedSearch::Criteria>& list) {
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-files"));
    s.setValue(QStringLiteral("savedSearches"),
               QJsonDocument(SavedSearch::toJson(list))
                   .toJson(QJsonDocument::Compact));
    s.sync();
}
static QVariantMap savedSearchMap(const SavedSearch::Criteria& c) {
    QVariantMap m;
    m[QStringLiteral("name")] = c.name;
    m[QStringLiteral("scope")] = c.scope;
    m[QStringLiteral("query")] = c.query;
    m[QStringLiteral("kind")] = c.kind;
    m[QStringLiteral("modifiedDays")] = c.modifiedDays;
    m[QStringLiteral("minSizeBytes")] = double(c.minSizeBytes);
    m[QStringLiteral("tag")] = c.tag;
    m[QStringLiteral("recursive")] = c.recursive;
    m[QStringLiteral("summary")] = SavedSearch::summary(c);
    return m;
}

// ---- Archive browsing (read-only folders) -----------------------
// One listing cache for every pane: walking in/out of inner
// folders, searching and sorting must never re-list (a tar.gz
// listing decompresses the whole archive). Keyed by path and
// verified against size+mtime, so a replaced archive re-lists.
struct CachedListing {
    qint64 size = -1;
    qint64 mtime = -1;
    ArchiveBrowse::Listing listing;
};
static QHash<QString, CachedListing>& listingCache() {
    static QHash<QString, CachedListing> cache;
    return cache;
}
static ArchiveBrowse::Listing listingFor(const QString& archive) {
    const QFileInfo fi(archive);
    const qint64 mtime = fi.lastModified().toMSecsSinceEpoch();
    auto& cache = listingCache();
    const auto it = cache.constFind(archive);
    if (it != cache.constEnd() && it->size == fi.size()
        && it->mtime == mtime)
        return it->listing;
    ArchiveBrowse::Listing listing =
        ArchiveBrowse::listArchive(archive);
    if (listing.ok) {
        if (cache.size() > 8) cache.clear();
        cache.insert(archive, {fi.size(), mtime, listing});
    }
    return listing;
}
bool FilesModel::splitArchivePath(const QString& path,
                                  QString* archive,
                                  QString* inner) {
    const QString clean = QDir::cleanPath(path);
    if (!clean.startsWith(QLatin1Char('/'))) return false;
    const QStringList segs =
        clean.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QString prefix;
    for (int i = 0; i < segs.size(); ++i) {
        prefix += QLatin1Char('/') + segs.at(i);
        // The first archive file on the path owns everything
        // below it: "/a/b.zip/c.zip/d" is c.zip/d inside b.zip,
        // never a real folder. A folder merely named *.zip is
        // not a file and does not count.
        if (ArchiveBrowse::isArchiveName(segs.at(i))
            && QFileInfo(prefix).isFile()) {
            if (archive) *archive = prefix;
            if (inner)
                *inner = segs.mid(i + 1).join(QLatin1Char('/'));
            return true;
        }
    }
    return false;
}
const ArchiveBrowse::Entry* FilesModel::virtualFor(
        const QFileInfo& fi) const {
    if (!inArchive()) return nullptr;
    const auto it = m_virtual.constFind(fi.absoluteFilePath());
    return it == m_virtual.constEnd() ? nullptr : &it.value();
}
const ArchiveBrowse::Entry* FilesModel::archiveEntry(
        const QString& inner) const {
    for (const ArchiveBrowse::Entry& e : m_archiveAll)
        if (e.path == inner) return &e;
    return nullptr;
}
void FilesModel::leaveArchive() {
    m_archivePath.clear();
    m_archiveInner.clear();
    m_archiveAll.clear();
    m_virtual.clear();
    m_archiveTruncated = false;
    m_archiveCrumbs.clear();
    m_archiveStampSize = -1;
    m_archiveStampMtime = -1;
}
QString FilesModel::currentLocation() const { return path(); }
bool FilesModel::enterArchive(const QString& archive,
                              const QString& inner,
                              const QStringList& crumbs) {
    const ArchiveBrowse::Listing listing = listingFor(archive);
    if (!listing.ok) {
        emit error(listing.error);
        return false;
    }
    if (!inner.isEmpty()) {
        bool isFolder = false;
        for (const ArchiveBrowse::Entry& e : listing.entries)
            if (e.path == inner && e.isDir) isFolder = true;
        if (!isFolder) {
            emit error(tr("%1 is not a folder inside %2.")
                           .arg(QFileInfo(inner).fileName(),
                                QFileInfo(archive).fileName()));
            return false;
        }
    }
    const bool sameArchive = archive == m_archivePath;
    m_archivePath = archive;
    m_archiveInner = inner;
    m_archiveAll = listing.entries;
    m_archiveTruncated = listing.truncated;
    const QFileInfo fi(archive);
    m_archiveStampSize = fi.size();
    m_archiveStampMtime = fi.lastModified().toMSecsSinceEpoch();
    if (!crumbs.isEmpty()) m_archiveCrumbs = crumbs;
    else if (!sameArchive) m_archiveCrumbs.clear();
    m_dir = fi.absoluteDir();
    m_tagFilter.clear();
    m_special.clear();
    m_activeSavedSearch.clear();
    reload();
    return true;
}
// Human name for a path in user-facing messages: never a raw
// Unix path ("/mnt/work/x" -> "x", home -> "Home", "/" -> "Computer").
static QStringList crumbsForPath(const QString& absPath);
static QString displayPathName(const QString& path) {
    const QString clean = QDir::cleanPath(path);
    if (clean == QStringLiteral("/")) return QStringLiteral("Computer");
    if (clean == QDir::homePath()) return QStringLiteral("Home");
    const QString base = QFileInfo(clean).fileName();
    return base.isEmpty() ? QStringLiteral("that folder") : base;
}
bool FilesModel::applyLocation(const QString& location) {
    QString archive, inner;
    if (splitArchivePath(location, &archive, &inner))
        return enterArchive(archive, inner);
    QDir next(location);
    if (!next.exists()) {
        emit error(tr("The folder \u201c%1\u201d could not be found.").arg(displayPathName(location)));
        return false;
    }
    leaveArchive();
    m_dir = next;
    m_tagFilter.clear();
    m_special.clear();
    m_activeSavedSearch.clear();
    reload();
    return true;
}
static bool anyArchiveEntry(const QStringList& paths,
                            QString* archiveOut = nullptr) {
    for (const QString& path : paths) {
        QString archive;
        // Same split as FilesModel::splitArchivePath, duplicated
        // because that helper is private to the model.
        const QString clean = QDir::cleanPath(path);
        const QStringList segs =
            clean.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        QString prefix;
        bool hit = false;
        for (int i = 0; i < segs.size() && !hit; ++i) {
            prefix += QLatin1Char('/') + segs.at(i);
            if (ArchiveBrowse::isArchiveName(segs.at(i))
                && QFileInfo(prefix).isFile()
                && i + 1 < segs.size()) {
                archive = prefix;
                hit = true;
            }
        }
        if (hit) {
            if (archiveOut) *archiveOut = archive;
            return true;
        }
    }
    return false;
}
bool FilesModel::refuseInArchive(const QString& verb) {
    if (!inArchive()) return false;
    emit error(tr("Archives are read-only in Files — extract "
                  "%1 first to %2.")
                   .arg(archiveName(), verb));
    return true;
}
QStringList FilesModel::archiveBaseCrumbs(
        const QString& archive) const {
    if (archive == m_archivePath && !m_archiveCrumbs.isEmpty())
        return m_archiveCrumbs;
    return crumbsForPath(archive);
}
QString FilesModel::extractEntryToTemp(
        const QString& archive, const ArchiveBrowse::Entry& entry,
        qint64 maxBytes, QString* errorOut) const {
    auto fail = [&](const QString& why) {
        if (errorOut) *errorOut = why;
        return QString();
    };
    if (entry.isDir || entry.isSymlink || entry.isHardlink
        || entry.isSpecial || entry.encrypted)
        return fail(ArchiveBrowse::extractEntry(archive, entry, 0)
                        .error);
    const QFileInfo afi(archive);
    const QString key = QString::fromLatin1(
        QCryptographicHash::hash(
            (archive + QLatin1Char('|')
             + QString::number(afi.size()) + QLatin1Char('|')
             + QString::number(
                   afi.lastModified().toMSecsSinceEpoch())
             + QLatin1Char('|') + entry.path)
                .toUtf8(),
            QCryptographicHash::Sha256)
            .toHex());
    const QString dir = QStandardPaths::writableLocation(
                            QStandardPaths::CacheLocation)
        + QStringLiteral("/glass-files-archive/") + key;
    const QString dst =
        QDir(dir).filePath(QFileInfo(entry.path).fileName());
    if (QFileInfo(dst).isFile()
        && QFileInfo(dst).size() == entry.size)
        return dst;
    const ArchiveBrowse::Extracted got =
        ArchiveBrowse::extractEntry(archive, entry, maxBytes);
    if (!got.ok) return fail(got.error);
    if (got.truncated)
        return fail(tr("%1 is larger than %2 inside %3 — "
                       "extract the archive to open it.")
                        .arg(QFileInfo(entry.path).fileName(),
                             humanBytes(maxBytes),
                             afi.fileName()));
    if (!QDir().mkpath(dir))
        return fail(tr("Could not create a temporary folder "
                       "for %1.")
                        .arg(QFileInfo(entry.path).fileName()));
    // Write beside then rename, so a half-written copy is never
    // mistaken for the cached whole one. The name on disk is
    // only the entry's basename inside our own cache folder:
    // the archive's path never steers the write (no zip-slip).
    const QString tmp = dst + QStringLiteral(".part");
    QFile f(tmp);
    if (!f.open(QIODevice::WriteOnly)
        || f.write(got.data) != got.data.size()) {
        QFile::remove(tmp);
        return fail(tr("Could not write a temporary copy of %1.")
                        .arg(QFileInfo(entry.path).fileName()));
    }
    f.close();
    QFile::setPermissions(tmp, QFileDevice::ReadOwner
                                   | QFileDevice::WriteOwner);
    QFile::remove(dst);
    if (!QFile::rename(tmp, dst)) {
        QFile::remove(tmp);
        return fail(tr("Could not write a temporary copy of %1.")
                        .arg(QFileInfo(entry.path).fileName()));
    }
    return dst;
}
bool FilesModel::isArchiveEntryPath(const QString& path) const {
    QString archive, inner;
    return splitArchivePath(path, &archive, &inner)
        && !inner.isEmpty();
}
bool FilesModel::pathIsArchive(const QString& path) const {
    QString archive, inner;
    if (splitArchivePath(path, &archive, &inner))
        return inner.isEmpty()
            || ArchiveBrowse::isArchiveName(
                   QFileInfo(inner).fileName());
    return ArchiveBrowse::isArchiveName(QFileInfo(path).fileName());
}
// Formats Settings' Wallpaper picker accepts; Set as
// Wallpaper is offered only for these (src/contextmenu.h).
static bool isWallpaperSuffix(const QString& suffix) {
    static const QSet<QString> exts = {
        QStringLiteral("jpg"), QStringLiteral("jpeg"),
        QStringLiteral("png"), QStringLiteral("webp"),
        QStringLiteral("bmp")};
    return exts.contains(suffix.toLower());
}

// Protected root/system paths for menu construction (Dec 26):
// Move to Trash / Rename / Cut are removed for these, never
// faded. MERGE NOTE: the install-safety lane's
// src/pathsafety.* is the full version (backend refusal,
// symlink/volume rules); when it lands, replace this helper
// with PathSafety::isProtectedPath and delete it -- the
// Context fields it feeds already match that lane exactly.
static bool isProtectedMenuPath(const QString& path) {
    const QString clean = QDir::cleanPath(path);
    if (clean == QStringLiteral("/")) return true;
    // Every top-level folder (/usr, /etc, /home, ...).
    if (clean.count(QLatin1Char('/')) == 1) return true;
    static const QStringList systemRoots = {
        QStringLiteral("/usr"), QStringLiteral("/etc"),
        QStringLiteral("/var"), QStringLiteral("/boot"),
        QStringLiteral("/dev"), QStringLiteral("/proc"),
        QStringLiteral("/sys"), QStringLiteral("/run"),
        QStringLiteral("/opt"), QStringLiteral("/srv"),
        QStringLiteral("/root")};
    for (const QString& r : systemRoots)
        if (clean == r || clean.startsWith(r + QLatin1Char('/')))
            return true;
    const QString home = QDir::cleanPath(QDir::homePath());
    if (clean == home) return true;
    using SP = QStandardPaths;
    const QStringList userRoots = {
        SP::writableLocation(SP::DesktopLocation),
        SP::writableLocation(SP::DocumentsLocation),
        SP::writableLocation(SP::DownloadLocation),
        SP::writableLocation(SP::PicturesLocation),
        SP::writableLocation(SP::MusicLocation),
        SP::writableLocation(SP::MoviesLocation),
        home + QStringLiteral("/Applications"),
        home + QStringLiteral("/.local"),
        home + QStringLiteral("/.local/share"),
        home + QStringLiteral("/.local/share/applications"),
        home + QStringLiteral("/.config"),
        home + QStringLiteral("/.cache")};
    for (const QString& r : userRoots)
        if (!r.isEmpty() && clean == QDir::cleanPath(r))
            return true;
    return false;
}
QStringList FilesModel::contextMenuIds(
        const QStringList& paths) const {
    FileContextMenu::Context ctx;
    ctx.selectionCount = int(paths.size());
    if (paths.isEmpty()) return {};
    ctx.inTrash = inTrash();
    ctx.inArchive = inArchive()
        || isArchiveEntryPath(paths.first());
    if (paths.size() > 1) {
        for (const QString& p : paths)
            if (isProtectedMenuPath(p)) {
                ctx.anyProtected = true;
                break;
            }
        ctx.anyProtected =
            !PathSafety::protectedAmong(paths).isEmpty();
        if (ctx.inArchive) {
            // Copy out is real only when every selected entry
            // is a plain file (folders/links/specials refuse).
            ctx.allCopyable = true;
            for (const QString& p : paths) {
                QString archive, inner;
                const ArchiveBrowse::Entry* found = nullptr;
                if (splitArchivePath(p, &archive, &inner)
                    && !inner.isEmpty()) {
                    const ArchiveBrowse::Listing listing =
                        archive == m_archivePath
                            ? ArchiveBrowse::Listing{
                                  true, QString(), m_archiveAll,
                                  m_archiveTruncated, 0}
                            : listingFor(archive);
                    for (const ArchiveBrowse::Entry& e
                         : listing.entries)
                        if (e.path == inner) found = &e;
                }
                if (!found || found->isDir || found->isSymlink
                    || found->isHardlink || found->isSpecial) {
                    ctx.allCopyable = false;
                    break;
                }
            }
        }
        return FileContextMenu::itemIds(ctx);
    }
    const QString path = paths.first();
    const QFileInfo fi(path);
    QString archive, inner;
    if (splitArchivePath(path, &archive, &inner)
        && !inner.isEmpty()) {
        const ArchiveBrowse::Listing listing =
            archive == m_archivePath
                ? ArchiveBrowse::Listing{true, QString(),
                                         m_archiveAll,
                                         m_archiveTruncated, 0}
                : listingFor(archive);
        const ArchiveBrowse::Entry* found = nullptr;
        for (const ArchiveBrowse::Entry& e : listing.entries)
            if (e.path == inner) found = &e;
        if (!found) return {QStringLiteral("info")};
        ctx.isDir = found->isDir;
        ctx.regularFile = !found->isDir && !found->isSymlink
            && !found->isHardlink && !found->isSpecial;
        ctx.kind = found->isSymlink
            ? tr("Alias")
            : FileKind::kindFor(fi.fileName(), fi.suffix(),
                                found->isDir);
        ctx.isImage = ctx.regularFile
            && isImageSuffix(fi.suffix());
        ctx.browsableArchive = ctx.regularFile
            && ArchiveBrowse::isArchiveName(fi.fileName());
        ctx.wallpaperEligible = ctx.regularFile
            && isWallpaperSuffix(fi.suffix());
        ctx.executable = ctx.regularFile
            && (found->mode & 0111) != 0;
        return FileContextMenu::itemIds(ctx);
    }
    ctx.isDir = fi.isDir();
    ctx.regularFile = fi.isFile();
    ctx.protectedPath = PathSafety::isProtected(path);
    // Shallow only: a right-click never lists an archive.
    {
        const AppInstall::Candidate cand =
            AppInstall::inspectShallow(path);
        ctx.installable = cand.ok
            && !AppInstall::isInstalledLocation(
                   cand, AppInstall::systemRoots());
    }
    ctx.kind = kindOf(fi);
    ctx.isImage = isImageEntry(fi);
    ctx.browsableArchive = ctx.regularFile
        && ArchiveBrowse::isArchiveName(fi.fileName());
    ctx.wallpaperEligible = ctx.regularFile
        && isWallpaperSuffix(fi.suffix());
    ctx.executable = ctx.regularFile && fi.isExecutable();
    ctx.protectedPath = isProtectedMenuPath(path);
    return FileContextMenu::itemIds(ctx);
}
FileContextMenu::BackgroundContext
FilesModel::backgroundContext(int tabCount) const {
    FileContextMenu::BackgroundContext ctx;
    ctx.inArchive = inArchive();
    ctx.inTrash = inTrash();
    ctx.itemCount = rowCount();
    ctx.tabCount = tabCount;
    ctx.clipboardHasFiles = clipboardHasFiles();
    ctx.canUndo = canUndo();
    ctx.saveSearchApplicable = !inArchive()
        && m_tagFilter.isEmpty()
        && (m_special.isEmpty()
            || m_special == QStringLiteral("saved"));
    ctx.tagScanRunning = tagScanRunning();
    // Creation verbs need a real writable folder: not an
    // archive, the Trash, a special/tag view, or a read-only
    // system folder (where New Folder would only error).
    ctx.canCreate = !inArchive() && !inTrash()
        && m_tagFilter.isEmpty() && m_special.isEmpty()
        && QFileInfo(m_dir.absolutePath()).isWritable();
    return ctx;
}
QStringList FilesModel::backgroundMenuIds(int tabCount) const {
    return FileContextMenu::backgroundItemIds(
        backgroundContext(tabCount));
}
QStringList FilesModel::moreMenuIds() const {
    return FileContextMenu::moreItemIds(backgroundContext(1));
}
bool FilesModel::pathsProtected(
        const QStringList& paths) const {
    return !PathSafety::protectedAmong(paths).isEmpty();
}
QVariantMap FilesModel::appInstallInfo(
        const QString& path) const {
    const AppInstall::Candidate cand = AppInstall::inspect(path);
    const AppInstall::Roots roots = AppInstall::systemRoots();
    QVariantMap m;
    m[QStringLiteral("candidate")] = cand.ok;
    m[QStringLiteral("path")] = path;
    m[QStringLiteral("name")] = cand.appName;
    m[QStringLiteral("kind")] = cand.kind;
    m[QStringLiteral("error")] = cand.error;
    m[QStringLiteral("alreadyInstalled")] =
        cand.ok && AppInstall::alreadyInstalled(cand, roots);
    m[QStringLiteral("installedLocation")] =
        cand.ok && AppInstall::isInstalledLocation(cand, roots);
    m[QStringLiteral("applicationsDir")] =
        roots.applicationsDir;
    // The sheet's app icon: the payload's own artwork when
    // it carries one, else the theme's executable artwork
    // (never a guessed path).
    QString iconUrl;
    if (cand.ok && !cand.iconRel.isEmpty()
        && cand.kind == QStringLiteral("appdir")) {
        const QString iconPath =
            QDir(path).filePath(cand.iconRel);
        if (QFileInfo(iconPath).isFile())
            iconUrl = QUrl::fromLocalFile(iconPath).toString();
    }
    if (iconUrl.isEmpty() && cand.ok)
        iconUrl = iconUrlFor(QFileInfo(path).fileName(),
                             QFileInfo(path).isDir());
    m[QStringLiteral("iconUrl")] = iconUrl;
    return m;
}
QVariantMap FilesModel::installApp(const QString& path) {
    const AppInstall::Candidate cand = AppInstall::inspect(path);
    const AppInstall::Result res = AppInstall::install(cand);
    QVariantMap m;
    m[QStringLiteral("ok")] = res.ok;
    m[QStringLiteral("error")] = res.error;
    m[QStringLiteral("installedPath")] = res.installedPath;
    m[QStringLiteral("replaced")] = res.replaced;
    m[QStringLiteral("name")] = cand.appName;
    if (res.ok) {
        emit notice(tr("%1 is in Applications and the "
                       "Launcher.")
                        .arg(cand.appName));
        reload();
    } else if (!res.error.isEmpty()) {
        emit error(res.error);
    }
    return m;
}
bool FilesModel::openInstalledApp(const QString& path) {
    const AppInstall::Candidate cand = AppInstall::inspect(path);
    if (!cand.ok) return false;
    const QString exe = AppInstall::launchPathFor(
        cand, AppInstall::systemRoots());
    if (exe.isEmpty() || !QFileInfo(exe).isExecutable()) {
        emit error(tr("%1 could not be opened.").arg(cand.appName));
        return false;
    }
    if (!QProcess::startDetached(exe, {})) {
        emit error(tr("%1 could not be opened.").arg(cand.appName));
        return false;
    }
    return true;
}
bool FilesModel::setAsWallpaper(const QString& path,
                                const QString& target) {
    if (target != QStringLiteral("desktop")
        && target != QStringLiteral("lock")) {
        emit error(tr("Unknown wallpaper target “%1”.")
                       .arg(target));
        return false;
    }
    // Resolve a real readable picture: an archive entry is
    // extracted to a temp copy first (the import below then
    // copies it into the wallpaper store for good).
    QString src = path;
    QString archive, inner;
    if (splitArchivePath(path, &archive, &inner)
        && !inner.isEmpty()) {
        const ArchiveBrowse::Listing listing =
            archive == m_archivePath
                ? ArchiveBrowse::Listing{true, QString(),
                                         m_archiveAll,
                                         m_archiveTruncated, 0}
                : listingFor(archive);
        const ArchiveBrowse::Entry* found = nullptr;
        for (const ArchiveBrowse::Entry& e : listing.entries)
            if (e.path == inner) found = &e;
        if (!found) {
            emit error(tr("%1 is no longer inside %2.")
                           .arg(QFileInfo(inner).fileName(),
                                QFileInfo(archive).fileName()));
            return false;
        }
        QString why;
        src = extractEntryToTemp(archive, *found,
                                 256 * 1024 * 1024, &why);
        if (src.isEmpty()) { emit error(why); return false; }
    }
    const QFileInfo info(path);
    if (!QFileInfo(src).isFile()
        || !isWallpaperSuffix(info.suffix())) {
        emit error(tr("“%1” is not a picture Vision can use "
                      "as wallpaper (JPG, PNG, WebP or BMP).")
                       .arg(info.fileName()));
        return false;
    }
    // The ONE shared apply contract (common/glasswallpaper.h,
    // same path Settings' Wallpaper pane takes): real-decode
    // validation + size/dimension caps, copy into the wallpaper
    // store under a content-hash name (moving/deleting the
    // original cannot break desktop/lock), wallpaper/* keys in
    // one sync (shell repaints live; lock also clears
    // lockSame), and the SDDM greeter mirror refreshed so the
    // lock picture survives logout/reboot.
    const auto applied =
        GlassWallpaper::applyCustomWallpaper(target, src);
    if (!applied.ok) {
        emit error(applied.error);
        return false;
    }
    if (!applied.warning.isEmpty()) emit error(applied.warning);
    emit notice(target == QStringLiteral("desktop")
                    ? tr("Desktop wallpaper set to “%1”.")
                          .arg(info.fileName())
                    : tr("Lock screen wallpaper set to “%1”.")
                          .arg(info.fileName()));
    return true;
}
void FilesModel::reload() {
    if (inArchive()) {
        // The archive may have been replaced or deleted under
        // us (other pane, another app): re-list on change, fall
        // back to the containing folder when it is gone.
        const QFileInfo afi(m_archivePath);
        if (!afi.isFile()) {
            const QString name = archiveName();
            leaveArchive();
            emit error(tr("%1 no longer exists.").arg(name));
        } else {
            if (afi.size() != m_archiveStampSize
                || afi.lastModified().toMSecsSinceEpoch()
                       != m_archiveStampMtime) {
                const ArchiveBrowse::Listing listing =
                    listingFor(m_archivePath);
                if (!listing.ok) {
                    leaveArchive();
                    emit error(listing.error);
                } else {
                    m_archiveAll = listing.entries;
                    m_archiveTruncated = listing.truncated;
                    m_archiveStampSize = afi.size();
                    m_archiveStampMtime =
                        afi.lastModified().toMSecsSinceEpoch();
                    if (!m_archiveInner.isEmpty()
                        && !archiveEntry(m_archiveInner))
                        m_archiveInner.clear();
                }
            }
            if (inArchive()) {
                beginResetModel();
                m_entries.clear();
                m_virtual.clear();
                m_tagGroupCache.clear();
                const QString prefix = m_archiveInner.isEmpty()
                    ? QString()
                    : m_archiveInner + QLatin1Char('/');
                const bool recursive = m_searchRecursive
                    && !m_filter.isEmpty();
                for (const ArchiveBrowse::Entry& e : m_archiveAll) {
                    if (!e.path.startsWith(prefix)) continue;
                    const QString rest = e.path.mid(prefix.size());
                    if (rest.isEmpty()) continue;
                    if (!recursive && rest.contains(QLatin1Char('/')))
                        continue;
                    const QString name =
                        QFileInfo(e.path).fileName();
                    if (!m_showHidden) {
                        bool hidden = false;
                        for (const QString& part :
                             rest.split(QLatin1Char('/')))
                            if (part.startsWith(QLatin1Char('.')))
                                hidden = true;
                        if (hidden) continue;
                    }
                    if (!m_filter.isEmpty()
                        && !SavedSearch::nameMatchesQuery(name, m_filter))
                        continue;
                    const QString synthetic =
                        m_archivePath + QLatin1Char('/') + e.path;
                    m_entries.append(QFileInfo(synthetic));
                    m_virtual.insert(synthetic, e);
                }
                sortEntries();
                endResetModel();
                emit pathChanged();
                return;
            }
        }
    }
    // Resolve the open saved search before the model reset: if it
    // was deleted under us (other pane) or its scope vanished, this
    // pane falls back to the folder it was showing.
    SavedSearch::Criteria savedCriteria;
    if (m_special == QStringLiteral("saved")) {
        bool found = false;
        for (const SavedSearch::Criteria& c : loadSavedSearches()) {
            if (c.name.compare(m_activeSavedSearch,
                               Qt::CaseInsensitive) == 0) {
                savedCriteria = c; found = true; break;
            }
        }
        if (!found || !QDir(savedCriteria.scope).exists()) {
            m_special.clear(); m_activeSavedSearch.clear();
        }
    }
    beginResetModel();
    m_entries.clear();
    m_tagGroupCache.clear(); // tags may have changed on disk
    m_savedSearchTruncated = false;
    m_searchTruncated = false;
    if (m_special == QStringLiteral("saved")) {
        // Live evaluation: walk the scope now, every reload, so a
        // file created a second ago already matches. Caps keep a
        // huge scope (Home, Computer) from hanging the window; the
        // truncated flag makes the cap visible instead of silent.
        const SavedSearch::Criteria& criteria = savedCriteria;
        const QDateTime now = QDateTime::currentDateTime();
        const QString scopePrefix = criteria.scope.endsWith(QLatin1Char('/'))
            ? criteria.scope : criteria.scope + QLatin1Char('/');
        QDirIterator it(criteria.scope,
                        QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden,
                        criteria.recursive
                            ? QDirIterator::Subdirectories
                            : QDirIterator::NoIteratorFlags);
        // No FollowSymlinks: a symlinked folder is listed as an
        // item but never descended into (cycles, scope escape).
        qint64 scanned = 0;
        while (it.hasNext()) {
            it.next();
            if (++scanned > 200000) { m_savedSearchTruncated = true; break; }
            const QFileInfo fi = it.fileInfo();
            if (!m_showHidden) {
                // Any hidden component under the scope hides the
                // item (a file inside ~/.cache is hidden too).
                const QString rel =
                    fi.absoluteFilePath().mid(scopePrefix.size());
                bool hidden = false;
                for (const QString& part : rel.split(QLatin1Char('/')))
                    if (part.startsWith(QLatin1Char('.'))) hidden = true;
                if (hidden) continue;
            }
            if (!m_filter.isEmpty() &&
                !SavedSearch::nameMatchesQuery(
                    fi.fileName() + QLatin1Char(' ')
                        + displayNameFor(fi), m_filter))
                continue;
            const QStringList tags = criteria.tag.isEmpty()
                ? QStringList() : readTags(fi.absoluteFilePath());
            if (!SavedSearch::matches(fi, criteria, now, tags)) continue;
            m_entries.append(fi);
            if (m_entries.size() >= 2000) {
                m_savedSearchTruncated = it.hasNext();
                break;
            }
        }
    } else if (m_special == QStringLiteral("recents")) {
        QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-files"));
        for (const QString& pth : s.value(QStringLiteral("recentPaths")).toStringList()) {
            QFileInfo fi(pth);
            if (!fi.exists()) continue;
            if (!m_filter.isEmpty() && !SavedSearch::nameMatchesQuery(
                fi.fileName() + QLatin1Char(' ')
                    + displayNameFor(fi), m_filter)) continue;
            m_entries.append(fi);
        }
    } else if (!m_tagFilter.isEmpty()
               || m_special == QStringLiteral("alltags")) {
        // Tag mode: the verified index, filtered by the live xattr.
        // All Tags keeps every item carrying at least one tag.
        QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-files"));
        const QStringList indexed =
            s.value(QStringLiteral("taggedPaths")).toStringList();
        for (const QString& p : indexed) {
            QFileInfo fi(p);
            if (!fi.exists()) continue;
            if (m_tagFilter.isEmpty() ? readTags(p).isEmpty()
                                      : !readTags(p).contains(m_tagFilter))
                continue;
            if (!m_filter.isEmpty() &&
                !SavedSearch::nameMatchesQuery(
                    fi.fileName() + QLatin1Char(' ')
                        + displayNameFor(fi), m_filter)) continue;
            m_entries.append(fi);
        }
        std::sort(m_entries.begin(), m_entries.end(),
                  [](const QFileInfo& a, const QFileInfo& b) {
            if (a.isDir() != b.isDir()) return a.isDir();
            return a.fileName().toLower() < b.fileName().toLower();
        });
    } else {
        if (m_searchRecursive && !m_filter.isEmpty()) {
            QDirIterator it(m_dir.absolutePath(),
                            QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden,
                            QDirIterator::Subdirectories);
            // Cap SCANNED entries, not just matches: reload()
            // runs synchronously on the UI thread per search
            // keystroke, so a rare term under a huge tree
            // (home, Computer) walked the whole filesystem and
            // froze the window -- read as a crash. Same 200k
            // budget the saved-search walk already uses; the
            // status line says when it stopped early.
            qint64 scanned = 0;
            while (it.hasNext() && m_entries.size() < 2000) {
                if (++scanned > 200000) {
                    m_searchTruncated = true;
                    break;
                }
                it.next(); const QFileInfo fi = it.fileInfo();
                if (!m_showHidden && fi.fileName().startsWith(QLatin1Char('.'))) continue;
                if (SavedSearch::nameMatchesQuery(
                    fi.fileName() + QLatin1Char(' ')
                        + displayNameFor(fi), m_filter))
                    m_entries.append(fi);
            }
        } else {
            const QFileInfoList all = m_dir.entryInfoList(
                QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden,
                QDir::DirsFirst | QDir::Name | QDir::IgnoreCase);
            for (const QFileInfo& fi : all) {
                if (!m_showHidden && fi.fileName().startsWith(QLatin1Char('.'))) continue;
                if (!m_filter.isEmpty() &&
                    !SavedSearch::nameMatchesQuery(
                        fi.fileName() + QLatin1Char(' ')
                            + displayNameFor(fi), m_filter)) continue;
                m_entries.append(fi);
            }
        }
    }
    if (m_special != QStringLiteral("recents")) sortEntries();
    else if (m_groupBy != QStringLiteral("none")) sortByGroupOnly();
    endResetModel();
    emit pathChanged();
}
void FilesModel::setFilter(const QString& f) {
    if (m_filter == f) return; m_filter = f; emit filterChanged(); reload();
}
void FilesModel::setViewMode(const QString& mode) {
    if (mode != QStringLiteral("list") && mode != QStringLiteral("columns") &&
        mode != QStringLiteral("gallery") && mode != QStringLiteral("icons")) return;
    if (m_viewMode == mode) return;
    m_viewMode = mode;
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-files"));
    s.setValue(QStringLiteral("viewMode"), mode);
    emit viewModeChanged();
}
void FilesModel::navigate(const QString& path) {
    const bool plain = m_tagFilter.isEmpty() && m_special.isEmpty();
    const QString before = currentLocation();
    QString archive, inner;
    if (splitArchivePath(path, &archive, &inner)) {
        // An archive (or a folder inside one) opens as a folder.
        if (!enterArchive(archive, inner)) return;
        if (plain && before != currentLocation()) {
            m_back.append(before); trimHistory();
            m_forward.clear();
            emit pathChanged(); // canGoBack changed after reload
        }
        return;
    }
    QDir next(path);
    if (!next.exists()) {
        emit error(tr("The folder \u201c%1\u201d could not be found.").arg(displayPathName(path)));
        return;
    }
    if (plain && next.absolutePath() != before) {
        m_back.append(before); trimHistory();
        m_forward.clear();
    }
    leaveArchive();
    m_dir = next;
    m_tagFilter.clear(); m_special.clear(); m_activeSavedSearch.clear();
    reload();
}
void FilesModel::openIndex(int row) {
    if (row < 0 || row >= m_entries.size()) return;
    openPath(m_entries.at(row).absoluteFilePath());
}
static void recordRecent(const QString& absPath) {
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-files"));
    QStringList rec = s.value(QStringLiteral("recentPaths")).toStringList();
    rec.removeAll(absPath);
    rec.prepend(absPath);
    while (rec.size() > 40) rec.removeLast();
    s.setValue(QStringLiteral("recentPaths"), rec);
}
void FilesModel::openPath(const QString& path) {
    QString archive, inner;
    if (splitArchivePath(path, &archive, &inner)
        && !inner.isEmpty()) {
        // Inside an archive: folders walk deeper, a nested
        // archive browses from a temp extraction, a file opens
        // as a read-only temp copy (edits never write back).
        const ArchiveBrowse::Listing listing =
            archive == m_archivePath
                ? ArchiveBrowse::Listing{true, QString(),
                                         m_archiveAll,
                                         m_archiveTruncated, 0}
                : listingFor(archive);
        if (!listing.ok) { emit error(listing.error); return; }
        const ArchiveBrowse::Entry* found = nullptr;
        for (const ArchiveBrowse::Entry& e : listing.entries)
            if (e.path == inner) found = &e;
        if (!found) {
            emit error(tr("That item is no longer inside %1.")
                           .arg(QFileInfo(archive).fileName()));
            return;
        }
        const ArchiveBrowse::Entry entry = *found;
        if (entry.isDir) { navigate(path); return; }
        // Batch1055: a launcher inside an archive is never run
        // from its temp extraction; extract it first, inspect
        // it, and mark it executable only if trusted.
        if (QFileInfo(entry.path).suffix().compare(
                QStringLiteral("desktop"),
                Qt::CaseInsensitive) == 0) {
            emit error(tr("\u201c%1\u201d is an application "
                          "launcher inside an archive, so it "
                          "was not run. Extract it first and "
                          "mark it executable only if you "
                          "trust it.")
                           .arg(QFileInfo(entry.path).fileName()));
            return;
        }
        QString why;
        const QString temp = extractEntryToTemp(
            archive, entry, 256 * 1024 * 1024, &why);
        if (temp.isEmpty()) { emit error(why); return; }
        if (ArchiveBrowse::isArchiveName(entry.path)) {
            QStringList crumbs = archiveBaseCrumbs(archive);
            QString joined;
            for (const QString& seg :
                 inner.split(QLatin1Char('/'))) {
                joined = joined.isEmpty()
                    ? seg : joined + QLatin1Char('/') + seg;
                crumbs << seg
                       << archive + QLatin1Char('/') + joined;
            }
            crumbs.last() = temp; // the nested archive itself
            const bool plain = m_tagFilter.isEmpty()
                && m_special.isEmpty();
            const QString before = currentLocation();
            if (!enterArchive(temp, QString(), crumbs)) return;
            if (plain && before != currentLocation()) {
                m_back.append(before); trimHistory();
                m_forward.clear();
                emit pathChanged();
            }
            return;
        }
        if (!launchDefaultFirstParty(temp)
            && !QDesktopServices::openUrl(QUrl::fromLocalFile(temp)))
            emit error(tr("No default app could open %1.")
                           .arg(QFileInfo(inner).fileName()));
        else
            emit notice(tr("Opened a read-only copy of %1 from "
                           "%2; changes will not be saved back "
                           "into the archive.")
                            .arg(QFileInfo(inner).fileName(),
                                 QFileInfo(archive).fileName()));
        return;
    }
    const QFileInfo fi(path);
    if (!fi.exists()) { emit error(tr("\u201c%1\u201d could not be found.").arg(displayPathName(path))); return; }
    // Downloaded app (Dec 26): opening an AppImage/.app
    // bundle, or an archive containing one, shows the
    // drag-to-Applications install sheet instead of
    // navigating into it / launching it uninstalled. An
    // app already in ~/Applications launches, mac-style.
    // A Mach-O-only .app is not a candidate and keeps
    // opening as a folder below.
    {
        const AppInstall::Candidate cand =
            AppInstall::inspect(fi.absoluteFilePath());
        if (cand.ok) {
            if (AppInstall::isInstalledLocation(
                    cand, AppInstall::systemRoots())) {
                if (openInstalledApp(fi.absoluteFilePath()))
                    recordRecent(fi.absoluteFilePath());
                return;
            }
            emit appInstallRequested(
                appInstallInfo(fi.absoluteFilePath()));
            return;
        }
    }
    if (fi.isDir()) navigate(fi.absoluteFilePath());
    else if (ArchiveBrowse::isArchiveName(fi.fileName()))
        navigate(fi.absoluteFilePath()); // browse inside it
    else {
        // A .desktop entry launches its app (Type=Link opens its
        // URL); routing it through the default text editor showed
        // the raw entry instead of running anything.
        const OpenWith::App app = desktopAppFor(fi);
        // Batch1055: a downloaded launcher (not executable, not
        // installed) never runs its Exec or opens its URL.
        if (!app.name.isEmpty()
            && !OpenWith::desktopFileTrusted(
                   fi.absoluteFilePath())) {
            emit error(tr("\u201c%1\u201d is an application "
                          "launcher that is not marked "
                          "executable, so it was not run. If you "
                          "trust it, mark it executable in Get "
                          "Info; otherwise open it with a text "
                          "editor to inspect it.")
                           .arg(fi.fileName()));
            return;
        }
        if (!app.name.isEmpty() && !app.url.isEmpty() && app.exec.isEmpty()) {
            recordRecent(fi.absoluteFilePath());
            if (!QDesktopServices::openUrl(QUrl(app.url)))
                emit error(tr("No default app could open \u201c%1\u201d.").arg(displayPathName(app.name.isEmpty()?app.url:app.name)));
            return;
        }
        if (!app.name.isEmpty() && !app.exec.isEmpty()) {
            if (launchApp(app, {}))
                recordRecent(fi.absoluteFilePath());
            return;
        }
        recordRecent(fi.absoluteFilePath());
        // Default handler is first-party: trusted scrubbed
        // launch (batch64), not openUrl with the full env.
        // Any other default keeps the exact openUrl route.
        if (!launchDefaultFirstParty(fi.absoluteFilePath())
            && !QDesktopServices::openUrl(QUrl::fromLocalFile(fi.absoluteFilePath())))
            emit error(tr("No default app could open %1.").arg(fi.fileName()));
    }
}
// ---- Open With ----
static QString mimeOf(const QFileInfo& fi) {
    if (fi.isDir()) return QStringLiteral("inode/directory");
    return QMimeDatabase().mimeTypeForFile(fi).name();
}
static QStringList mimeChain(const QString& mime) {
    QStringList chain{mime};
    // Breadth-first over parent types (text/x-c -> text/plain ->
    // application/octet-stream), cycle-safe.
    for (int i = 0; i < chain.size(); ++i)
        for (const QString& parent :
             QMimeDatabase().mimeTypeForName(chain.at(i)).parentMimeTypes())
            if (!chain.contains(parent)) chain.append(parent);
    return chain;
}
QString FilesModel::themeIconUrl(const QString& name) {
    const QString theme = QIcon::themeName();
    // "-" when no theme is named (fallback-theme artwork):
    // still a distinct segment from any real theme, so
    // naming one later changes the URL like a switch does.
    const QString segment = theme.isEmpty()
        ? QStringLiteral("-")
        : QString::fromLatin1(QUrl::toPercentEncoding(theme));
    return QStringLiteral("image://mimeicon/") + segment
        + QLatin1Char('/') + name;
}
QString FilesModel::iconUrlForApp(const OpenWith::App& app) const {
    // An absolute-path Icon that exists is the artwork,
    // whatever the theme holds. Checked fresh on every
    // chooser open (one stat per app), never cached, so an
    // icon file installed mid-session shows up at once; a
    // missing file falls through to the theme candidates
    // (its basename stem among them).
    if (app.icon.startsWith(QLatin1Char('/'))
        && QFileInfo(app.icon).isFile())
        return QUrl::fromLocalFile(app.icon).toString();
    const QString key = QStringLiteral("app|")
        + QIcon::themeName() + QLatin1Char('|') + app.icon
        + QLatin1Char('|') + app.id;
    const auto cached = m_iconUrlCache.constFind(key);
    if (cached != m_iconUrlCache.constEnd()) return cached.value();
    QString url;
    for (const QString& candidate :
         MimeIcon::appCandidates(app.icon, app.id)) {
        if (QIcon::hasThemeIcon(candidate)) {
            url = themeIconUrl(candidate);
            break;
        }
    }
    m_iconUrlCache.insert(key, url);
    return url;
}
QVariantMap FilesModel::appMap(const OpenWith::App& app) const {
    QVariantMap m;
    m[QStringLiteral("id")] = app.id;
    m[QStringLiteral("name")] = app.name;
    m[QStringLiteral("comment")] = app.comment;
    m[QStringLiteral("icon")] = app.icon;
    m[QStringLiteral("iconUrl")] = iconUrlForApp(app);
    m[QStringLiteral("terminal")] = app.terminal;
    m[QStringLiteral("isDefault")] = app.isDefault;
    return m;
}
QVariantList FilesModel::openWithApps(const QString& path) const {
    const QFileInfo fi(path);
    QString archive, inner;
    const bool inArch = splitArchivePath(path, &archive, &inner)
        && !inner.isEmpty();
    if (!inArch && !fi.exists()) return {};
    const QString mime = inArch
        ? QMimeDatabase()
              .mimeTypeForFile(fi.fileName(),
                               QMimeDatabase::MatchExtension)
              .name()
        : mimeOf(fi);
    QVariantList out;
    for (const OpenWith::App& app : OpenWith::appsFor(mime, mimeChain(mime)))
        out.append(appMap(app));
    return out;
}
QVariantList FilesModel::allOpenWithApps(const QString& path) const {
    const QFileInfo fi(path);
    QString archive, inner;
    const bool inArch = splitArchivePath(path, &archive, &inner)
        && !inner.isEmpty();
    if (!inArch && !fi.exists()) return {};
    const QString mime = inArch
        ? QMimeDatabase()
              .mimeTypeForFile(fi.fileName(),
                               QMimeDatabase::MatchExtension)
              .name()
        : mimeOf(fi);
    QSet<QString> recommended;
    QString defaultId;
    for (const OpenWith::App& app : OpenWith::appsFor(mime, mimeChain(mime))) {
        recommended.insert(app.id);
        if (app.isDefault) defaultId = app.id;
    }
    QVariantList out;
    for (OpenWith::App app : OpenWith::allApps()) {
        app.isDefault = app.id == defaultId;
        QVariantMap m = appMap(app);
        m[QStringLiteral("recommended")] = recommended.contains(app.id);
        out.append(m);
    }
    return out;
}
QString FilesModel::defaultAppName(const QString& path) const {
    const QFileInfo fi(path);
    QString archive, inner;
    const bool inArch = splitArchivePath(path, &archive, &inner)
        && !inner.isEmpty();
    if (!inArch && (!fi.exists() || fi.isDir())) return {};
    const QString mime = inArch
        ? QMimeDatabase()
              .mimeTypeForFile(fi.fileName(),
                               QMimeDatabase::MatchExtension)
              .name()
        : mimeOf(fi);
    for (const OpenWith::App& app : OpenWith::appsFor(mime, mimeChain(mime)))
        if (app.isDefault) return app.name;
    return {};
}
bool FilesModel::launchDefaultFirstParty(const QString& path) {
    const QFileInfo fi(path);
    const QString mime = mimeOf(fi);
    for (const OpenWith::App& app :
         OpenWith::appsFor(mime, mimeChain(mime))) {
        if (!app.isDefault) continue;
        const QStringList argv =
            OpenWith::expandExec(app, {fi.absoluteFilePath()});
        if (argv.isEmpty()
            || !isFirstPartyGlassProgram(argv.first()))
            return false; // genuine user default: openUrl route
        // Handled even on failure: launchApp emitted the honest
        // error; falling through to openUrl would reintroduce
        // the inherited env / PATH shadow this route removes.
        launchApp(app, {fi.absoluteFilePath()});
        return true;
    }
    return false;
}
bool FilesModel::openWithPaths(const QStringList& paths,
                               const QString& appId, bool always) {
    QStringList abs;
    for (const QString& p : paths) {
        QString archive, inner;
        if (splitArchivePath(p, &archive, &inner)
            && !inner.isEmpty()) {
            const ArchiveBrowse::Listing listing =
                archive == m_archivePath
                    ? ArchiveBrowse::Listing{true, QString(),
                                             m_archiveAll,
                                             m_archiveTruncated, 0}
                    : listingFor(archive);
            const ArchiveBrowse::Entry* found = nullptr;
            for (const ArchiveBrowse::Entry& e : listing.entries)
                if (e.path == inner) found = &e;
            if (!found) {
                emit error(tr("That item is no longer inside %1.")
                               .arg(QFileInfo(archive).fileName()));
                return false;
            }
            QString why;
            const QString temp = extractEntryToTemp(
                archive, *found, 256 * 1024 * 1024, &why);
            if (temp.isEmpty()) { emit error(why); return false; }
            abs.append(temp);
            continue;
        }
        const QFileInfo fi(p);
        if (!fi.exists()) {
            emit error(tr("\u201c%1\u201d could not be found.").arg(displayPathName(p)));
            return false;
        }
        abs.append(fi.absoluteFilePath());
    }
    if (abs.isEmpty()) return false;
    const OpenWith::App app = OpenWith::findApp(appId);
    if (app.id.isEmpty()) {
        emit error(tr("That application is no longer installed."));
        return false;
    }
    if (!launchApp(app, abs)) return false;
    if (always) {
        const QString mime = mimeOf(QFileInfo(abs.first()));
        QString err;
        if (OpenWith::setDefault(mime, app.id, OpenWith::systemRoots(), &err))
            emit notice(tr("%1 will now open in %2.")
                            .arg(QMimeDatabase().mimeTypeForName(mime).comment(),
                                 app.name));
        else
            emit error(tr("Opened in %1, but the default could not be "
                          "saved: %2").arg(app.name, err));
    }
    return true;
}
bool FilesModel::launchApp(const OpenWith::App& app,
                           const QStringList& abs) {
    // Terminal apps need a real terminal to run in. Prefer the
    // freedesktop launcher, then $TERMINAL -e; refuse exactly
    // rather than starting an invisible process that hangs.
    // Both resolve trusted-only (batch56): a ~/.local/bin
    // xdg-terminal-exec/$TERMINAL shadow must not run as the
    // terminal, and the wrapped launch gets the scrubbed env.
    QStringList terminalPrefix;
    if (app.terminal) {
        const QString xdgTerm =
            trustedToolExe(QStringLiteral("xdg-terminal-exec"));
        const QString envTerm = qEnvironmentVariable("TERMINAL");
        if (!xdgTerm.isEmpty()) terminalPrefix = {xdgTerm, QStringLiteral("--")};
        else if (!envTerm.isEmpty()) {
            const QString exe = trustedToolExe(envTerm);
            if (!exe.isEmpty()) terminalPrefix = {exe, QStringLiteral("-e")};
        }
        if (terminalPrefix.isEmpty()) {
            emit error(tr("%1 runs in a terminal, and no terminal "
                          "launcher (xdg-terminal-exec or $TERMINAL) "
                          "is available.").arg(app.name));
            return false;
        }
    }
    // No files = launch the app itself: still exactly one
    // invocation, even for a %f app (expandExec drops the bare
    // %f), or opening its .desktop entry would silently do
    // nothing.
    const QList<QStringList> invocations =
        (abs.isEmpty() || OpenWith::execIsMulti(app))
            ? QList<QStringList>{abs}
            : [&] {
                  QList<QStringList> one;
                  for (const QString& f : abs) one.append({f});
                  return one;
              }();
    for (const QStringList& files : invocations) {
        QStringList argv = OpenWith::expandExec(app, files);
        if (argv.isEmpty()) {
            emit error(tr("%1 has no command to run.").arg(app.name));
            return false;
        }
        QProcess proc;
        if (!terminalPrefix.isEmpty()) {
            argv = terminalPrefix + argv;
            proc.setProgram(argv.takeFirst());
            proc.setArguments(argv);
            proc.setProcessEnvironment(
                trustedLaunchEnv(terminalPrefix.first()));
        } else if (isFirstPartyGlassProgram(argv.first())) {
            // Batch64: re-resolve trusted-only (bare name never
            // PATH-resolved; absolute form keeps its trusted
            // dir, harness temp fake via the bare lookup) and
            // scrub loader/shell hooks + pin trusted PATH.
            QString exe = trustedToolExe(argv.first());
            if (exe.isEmpty())
                exe = trustedToolExe(
                    QFileInfo(argv.first()).fileName());
            if (exe.isEmpty()) {
                emit error(tr("Could not start %1: %2 is not "
                              "installed.")
                               .arg(app.name,
                                    QFileInfo(argv.first())
                                        .fileName()));
                return false;
            }
            proc.setProgram(exe);
            proc.setArguments(argv.mid(1));
            proc.setProcessEnvironment(trustedLaunchEnv(exe));
        } else {
            proc.setProgram(argv.takeFirst());
            proc.setArguments(argv);
        }
        if (!app.workingDir.isEmpty() && QFileInfo(app.workingDir).isDir())
            proc.setWorkingDirectory(app.workingDir);
        if (!proc.startDetached()) {
            emit error(tr("Could not start %1: %2")
                           .arg(app.name, proc.errorString()));
            return false;
        }
    }
    for (const QString& f : abs)
        if (!QFileInfo(f).isDir()) recordRecent(f);
    return true;
}
void FilesModel::goUp() {
    if (inArchive()) {
        if (m_archiveInner.isEmpty()) {
            navigate(m_dir.absolutePath()); // out of the archive
        } else {
            const int slash =
                m_archiveInner.lastIndexOf(QLatin1Char('/'));
            navigate(slash < 0
                         ? m_archivePath
                         : m_archivePath + QLatin1Char('/')
                               + m_archiveInner.left(slash));
        }
        return;
    }
    if (!m_tagFilter.isEmpty() || !m_special.isEmpty()) {
        m_tagFilter.clear(); m_special.clear(); m_activeSavedSearch.clear(); reload(); return;
    }
    QDir up = m_dir;
    if (up.cdUp()) navigate(up.absolutePath());
}
// batch642 (testing639 F4/F6/F12)
void FilesModel::trimHistory() {
    while (m_back.size() > 50) m_back.removeFirst();
    while (m_forward.size() > 50) m_forward.removeFirst();
}
static QVariantList historyList(const QStringList& stack) {
    QVariantList out;
    for (int i = stack.size() - 1; i >= 0; --i) {
        QVariantMap e;
        e[QStringLiteral("label")] = displayPathName(stack.at(i));
        e[QStringLiteral("id")] = QString::number(stack.size() - 1 - i);
        out.append(e);
    }
    return out;
}
QVariantList FilesModel::backHistory() const { return historyList(m_back); }
QVariantList FilesModel::forwardHistory() const { return historyList(m_forward); }
QString FilesModel::backDestination() const {
    if (!m_tagFilter.isEmpty() || !m_special.isEmpty())
        return tr("All files");
    if (!m_back.isEmpty()) return displayPathName(m_back.last());
    if (inArchive()) return displayPathName(m_dir.absolutePath());
    return QString();
}
QString FilesModel::forwardDestination() const {
    return m_forward.isEmpty() ? QString()
                               : displayPathName(m_forward.last());
}
void FilesModel::jumpBack(int index) {
    // index 0 = nearest; repeated goBack keeps intermediates on
    // the forward stack. Failed applyLocation emits error()
    // (F12: never silent) and stops the jump.
    for (int i = 0; i <= index && canGoBack(); ++i) {
        const QString before = currentLocation();
        goBack();
        if (currentLocation() == before) break;
    }
}
void FilesModel::jumpForward(int index) {
    for (int i = 0; i <= index && canGoForward(); ++i) {
        const QString before = currentLocation();
        goForward();
        if (currentLocation() == before) break;
    }
}
void FilesModel::goBack() {
    if (!m_tagFilter.isEmpty() || !m_special.isEmpty()) {
        m_tagFilter.clear(); m_special.clear(); m_activeSavedSearch.clear(); reload(); return;
    }
    // Entered an archive without a history push (tab restore):
    // Back still leaves it, to its containing folder.
    const QString target = !m_back.isEmpty() ? m_back.last()
        : inArchive() ? m_dir.absolutePath() : QString();
    if (target.isEmpty()) return;
    const QString before = currentLocation();
    if (!applyLocation(target)) return;
    if (!m_back.isEmpty()) m_back.removeLast();
    m_forward.append(before); trimHistory();
    emit pathChanged();
}
void FilesModel::goForward() {
    if (m_forward.isEmpty()) return;
    const QString before = currentLocation();
    if (!applyLocation(m_forward.last())) return;
    m_forward.removeLast();
    m_back.append(before); trimHistory();
    emit pathChanged();
}
void FilesModel::showRecents() {
    leaveArchive();
    m_special = QStringLiteral("recents"); m_tagFilter.clear();
    m_activeSavedSearch.clear(); reload();
}
void FilesModel::showAllTags() {
    leaveArchive();
    m_special = QStringLiteral("alltags"); m_tagFilter.clear();
    m_activeSavedSearch.clear(); reload();
}
// batch762 (Testing 759 F4): sorting reorders in place, never
// reload() -- reload emitted pathChanged (selection cleared)
// and reset the view scroll. Recents keeps recency order, so
// applySort is inert there and persists nothing.
void FilesModel::applySort(const QString& key, bool ascending) {
    if (m_special == QStringLiteral("recents")) return;
    if (m_sortKey == key && m_sortAscending == ascending) return;
    m_sortKey = key; m_sortAscending = ascending;
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-files"));
    s.setValue(QStringLiteral("sortKey"), key);
    s.setValue(QStringLiteral("sortAscending"), ascending);
    emit sortChanged();
    resortInPlace();
}
void FilesModel::setSortKey(const QString& k) {
    applySort(k, m_sortAscending);
}
void FilesModel::setSortAscending(bool a) {
    applySort(m_sortKey, a);
}
void FilesModel::setGroupBy(const QString& k) {
    const QString key = grouping::normalisedKey(k);
    if (m_groupBy == key) return; m_groupBy = key;
    QSettings(QStringLiteral("GlassOS"), QStringLiteral("glass-files"))
        .setValue(QStringLiteral("groupBy"), key);
    emit groupChanged(); reload();
}
void FilesModel::setShowHidden(bool v) {
    if (m_showHidden == v) return; m_showHidden = v;
    QSettings(QStringLiteral("GlassOS"), QStringLiteral("glass-files"))
        .setValue(QStringLiteral("showHidden"), v);
    emit showHiddenChanged(); reload();
}
void FilesModel::setSearchRecursive(bool v) {
    if (m_searchRecursive == v) return; m_searchRecursive = v;
    emit filterChanged(); reload();
}
QString FilesModel::groupLabelFor(const QFileInfo& fi,
                                  const QDateTime& now) const {
    if (const ArchiveBrowse::Entry* v = virtualFor(fi))
        return grouping::labelFor(
            m_groupBy, fi.fileName(),
            v->isSymlink ? tr("Alias")
                         : FileKind::kindFor(fi.fileName(),
                                             fi.suffix(), v->isDir),
            v->isDir, v->size, v->modified, now);
    if (m_groupBy != QStringLiteral("tags"))
        // "added" reads the birth time (when the item was created
        // on this volume); every other key that needs a date reads
        // the mtime. No birth time -> invalid -> "Unknown Date".
        return grouping::labelFor(
            m_groupBy, fi.fileName(), kindOf(fi), fi.isDir(), fi.size(),
            m_groupBy == QStringLiteral("added") ? fi.birthTime()
                                                 : fi.lastModified(),
            now);
    // Tags live in an xattr: one read per path per listing, cached,
    // never one per sort comparison or header paint.
    const QString path = fi.absoluteFilePath();
    auto it = m_tagGroupCache.constFind(path);
    if (it != m_tagGroupCache.constEnd()) return it.value();
    const QString label = grouping::labelFor(
        m_groupBy, fi.fileName(), kindOf(fi), fi.isDir(), fi.size(),
        fi.lastModified(), now, readTags(path));
    m_tagGroupCache.insert(path, label);
    return label;
}
int FilesModel::rowForPath(const QString& path) const {
    for (int i = 0; i < m_entries.size(); ++i)
        if (m_entries.at(i).absoluteFilePath() == path) return i;
    return -1;
}
QVariantList FilesModel::groupSections() const {
    QVariantList out;
    if (m_entries.isEmpty()) return out;
    if (m_groupBy == QStringLiteral("none")) {
        out << QVariantMap{{QStringLiteral("label"), QString()},
                           {QStringLiteral("start"), 0},
                           {QStringLiteral("count"),
                            int(m_entries.size())}};
        return out;
    }
    const QDateTime now = QDateTime::currentDateTime();
    QString label;
    int start = 0;
    for (int i = 0; i <= m_entries.size(); ++i) {
        const QString next = i < m_entries.size()
            ? groupLabelFor(m_entries.at(i), now) : QString();
        if (i == 0) { label = next; continue; }
        if (i == m_entries.size() || next != label) {
            out << QVariantMap{{QStringLiteral("label"), label},
                               {QStringLiteral("start"), start},
                               {QStringLiteral("count"), i - start}};
            label = next; start = i;
        }
    }
    return out;
}
QVariantMap FilesModel::entryForRow(int row) const {
    QVariantMap m;
    if (row < 0 || row >= m_entries.size()) return m;
    const QFileInfo& fi = m_entries.at(row);
    const ArchiveBrowse::Entry* v = virtualFor(fi);
    m[QStringLiteral("name")] = fi.fileName();
    m[QStringLiteral("path")] = fi.absoluteFilePath();
    m[QStringLiteral("isDir")] = v ? v->isDir : fi.isDir();
    m[QStringLiteral("isImage")] =
        v ? (!v->isDir && !v->isSymlink && isImageSuffix(fi.suffix()))
          : isImageEntry(fi);
    m[QStringLiteral("displayName")] =
        v ? fi.fileName() : displayNameFor(fi);
    m[QStringLiteral("suffix")] = fi.suffix();
    m[QStringLiteral("kind")] =
        v ? (v->isSymlink ? tr("Alias")
                          : FileKind::kindFor(fi.fileName(),
                                              fi.suffix(), v->isDir))
          : kindOf(fi);
    m[QStringLiteral("iconUrl")] =
        v ? iconUrlFor(fi.fileName(), v->isDir)
          : iconUrlForEntry(fi);
    m[QStringLiteral("tags")] =
        v ? QStringList() : readTags(fi.absoluteFilePath());
    return m;
}
void FilesModel::sortByGroupOnly() {
    // Recents keeps recency order within each group; only the
    // group order is imposed (stable sort), or headers would
    // repeat whenever the recency list crosses a bucket twice.
    const QString key = m_groupBy;
    const QDateTime now = QDateTime::currentDateTime();
    std::stable_sort(m_entries.begin(), m_entries.end(),
        [&](const QFileInfo& a, const QFileInfo& b) {
            const QString la = groupLabelFor(a, now);
            const QString lb = groupLabelFor(b, now);
            const int ra = grouping::rankFor(key, la);
            const int rb = grouping::rankFor(key, lb);
            if (ra != rb) return ra < rb;
            const int gc = la.compare(lb, Qt::CaseInsensitive);
            if (gc != 0) return gc < 0;
            // Labels differing only by case (distinct custom
            // tags) must stay contiguous, or their headers
            // repeat whenever the within-group order crosses.
            return la.compare(lb) < 0;
        });
}
void FilesModel::resortInPlace() {
    if (m_entries.isEmpty()) return;
    emit entriesWillReorder();
    layoutAboutToBeChanged();
    if (m_special == QStringLiteral("recents")) sortByGroupOnly();
    else sortEntries();
    layoutChanged();
    emit dataChanged(index(0), index(int(m_entries.size()) - 1));
    emit entriesReordered();
}
void FilesModel::sortEntries() {
    const QString key = m_sortKey; const bool asc = m_sortAscending;
    const QString group = m_groupBy;
    const QDateTime now = QDateTime::currentDateTime();
    auto groupLabel = [&](const QFileInfo& fi) {
        return groupLabelFor(fi, now);
    };
    std::stable_sort(m_entries.begin(), m_entries.end(),
        [&](const QFileInfo& a, const QFileInfo& b) {
            if (group != QStringLiteral("none")) {
                // Group order is fixed (Today first, A-Z, Folders
                // first) whatever the sort direction; direction
                // applies within the group only.
                const QString la = groupLabel(a), lb = groupLabel(b);
                const int ra = grouping::rankFor(group, la);
                const int rb = grouping::rankFor(group, lb);
                if (ra != rb) return ra < rb;
                const int gc = la.compare(lb, Qt::CaseInsensitive);
                if (gc != 0) return gc < 0;
                // Labels differing only by case (distinct custom
                // tags) must stay contiguous, or their headers
                // repeat whenever the within-group sort crosses.
                const int gs = la.compare(lb);
                if (gs != 0) return gs < 0;
            }
            const ArchiveBrowse::Entry* va = virtualFor(a);
            const ArchiveBrowse::Entry* vb = virtualFor(b);
            const bool aDir = va ? va->isDir : a.isDir();
            const bool bDir = vb ? vb->isDir : b.isDir();
            if (key == QStringLiteral("name") && aDir != bDir)
                return aDir;
            int cmp = 0;
            if (key == QStringLiteral("size")) {
                const qint64 as = va ? va->size : a.size();
                const qint64 bs = vb ? vb->size : b.size();
                cmp = (as < bs) ? -1 : (as > bs ? 1 : 0);
            } else if (key == QStringLiteral("modified")
                       || key == QStringLiteral("added")) {
                const bool added = key == QStringLiteral("added");
                auto when = [&](const QFileInfo& fi,
                                const ArchiveBrowse::Entry* v) {
                    if (v) return v->modified;
                    return added && fi.birthTime().isValid()
                        ? fi.birthTime() : fi.lastModified();
                };
                const QDateTime am = when(a, va);
                const QDateTime bm = when(b, vb);
                cmp = (am < bm) ? -1 : (am > bm ? 1 : 0);
            } else if (key == QStringLiteral("kind")) {
                auto kind = [&](const QFileInfo& fi,
                                const ArchiveBrowse::Entry* v) {
                    return v ? FileKind::kindFor(fi.fileName(),
                                                 fi.suffix(),
                                                 v->isDir)
                             : kindOf(fi);
                };
                cmp = kind(a, va).compare(kind(b, vb),
                                          Qt::CaseInsensitive);
            }
            if (cmp == 0)
                cmp = a.fileName().compare(b.fileName(), Qt::CaseInsensitive);
            return asc ? cmp < 0 : cmp > 0;
        });
}
void FilesModel::goHome() { navigate(QDir::homePath()); }
QString FilesModel::standardPath(const QString& kind) const {
    using SP = QStandardPaths;
    if (kind == QStringLiteral("home")) return QDir::homePath();
    if (kind == QStringLiteral("computer")) return QStringLiteral("/");
    if (kind == QStringLiteral("applications"))
        return QStringLiteral("/usr/share/applications");
    if (kind == QStringLiteral("documents"))
        return SP::writableLocation(SP::DocumentsLocation);
    if (kind == QStringLiteral("downloads"))
        return SP::writableLocation(SP::DownloadLocation);
    if (kind == QStringLiteral("desktop"))
        return SP::writableLocation(SP::DesktopLocation);
    if (kind == QStringLiteral("pictures"))
        return SP::writableLocation(SP::PicturesLocation);
    if (kind == QStringLiteral("music"))
        return SP::writableLocation(SP::MusicLocation);
    if (kind == QStringLiteral("movies"))
        return SP::writableLocation(SP::MoviesLocation);
    if (kind == QStringLiteral("trash"))
        // Freedesktop trash files dir; QStandardPaths has no TrashLocation.
        return SP::writableLocation(SP::GenericDataLocation) +
               QStringLiteral("/Trash/files");
    return {};
}
void FilesModel::navigateStandard(const QString& kind) {
    const QString p = standardPath(kind);
    // A fresh install may have none of the XDG user folders yet
    // (nothing has run xdg-user-dirs): Desktop/Documents/Downloads
    // in the sidebar must open, not error "does not exist yet".
    // Create the user's own standard folders on first open, the
    // same way Trash/files was already created here. System
    // locations (home, computer, applications) are never created.
    static const QStringList kUserKinds = {
        QStringLiteral("desktop"), QStringLiteral("documents"),
    if (PathSafety::isProtected(oldPath)) {
        emit error(tr("\u201c%1\u201d is a system folder and "
                      "cannot be renamed.")
                       .arg(displayPathName(oldPath)));
        return false;
    }
        QStringLiteral("downloads"), QStringLiteral("pictures"),
        QStringLiteral("music"), QStringLiteral("movies")};
    if (!p.isEmpty() && kUserKinds.contains(kind)
        && !QDir(p).exists() && !QDir().mkpath(p)) {
        emit error(tr("Could not create the %1 folder.").arg(displayPathName(p)));
        return;
    }
    if (kind == QStringLiteral("trash") && !p.isEmpty()) {
        // Trash/files is only created by the first trashing; opening
        // (or dropping on) Trash before that must still work.
        QDir().mkpath(p);
        QDir().mkpath(QFileInfo(p).absolutePath() + QStringLiteral("/info"));
    }
    if (p.isEmpty() || !QDir(p).exists()) {
        emit error(tr("That location does not exist yet."));
        return;
    }
    navigate(p);
}
bool FilesModel::createFolder(const QString& name) {
    if (refuseInArchive(tr("create folders in it"))) return false;
    if (!m_tagFilter.isEmpty() || !m_special.isEmpty()) {
        emit error(tr("Open a folder first \u2014 there is nowhere to "
                      "create a folder in this view."));
        return false;
    }
    const QString trimmed = name.trimmed();
    if (trimmed.contains(QLatin1Char('/')) || trimmed == QStringLiteral(".")
        || trimmed == QStringLiteral("..")) {
        // "existing/sub" would silently create inside another folder.
        emit error(tr("A name cannot contain \u201c/\u201d."));
        return false;
    }
    const QString actual = uniqueName(trimmed.isEmpty()
        ? tr("untitled folder") : trimmed);
    if (!m_dir.mkdir(actual)) {
        emit error(tr("Could not create that folder in \u201c%1\u201d.").arg(displayPathName(path())));
        return false;
    }
    pushUndo(tr("New Folder"), {QString()}, {m_dir.filePath(actual)});
    reload(); return true;
}
bool FilesModel::createFile(const QString& kind) {
    // + New submenu types: plain-text formats an empty file
    // is already valid in, so the created file really opens
    // in Text/Writer/Browser -- never a fake empty .xlsx.
    static const QHash<QString, QString> kTypes = {
        {QStringLiteral("text"), QStringLiteral("untitled.txt")},
        {QStringLiteral("markdown"),
         QStringLiteral("untitled.md")},
        {QStringLiteral("html"),
         QStringLiteral("untitled.html")}};
    const auto it = kTypes.constFind(kind);
    if (it == kTypes.constEnd()) {
        emit error(tr("Unknown new-file type \u201c%1\u201d.")
                       .arg(kind));
        return false;
    }
    if (refuseInArchive(tr("create files in it"))) return false;
    if (!m_tagFilter.isEmpty() || !m_special.isEmpty()
        || inTrash()) {
        emit error(tr("Open a folder first \u2014 there is nowhere to "
                      "create a file in this view."));
        return false;
    }
    const QString actual = uniqueName(it.value());
    QFile f(m_dir.filePath(actual));
    if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        emit error(tr("Could not create that file in \u201c%1\u201d.")
                       .arg(displayPathName(path())));
        return false;
    }
    f.close();
    pushUndo(tr("New File"), {QString()},
             {m_dir.filePath(actual)});
    reload(); return true;
}
bool FilesModel::renameIndex(int row, const QString& newName) {
    if (row < 0 || row >= m_entries.size()) return false;
    return renamePath(m_entries.at(row).absoluteFilePath(), newName);
}
bool FilesModel::renamePath(const QString& path, const QString& newName) {
    if (refuseInArchive(tr("rename its contents"))) return false;
    if (path.isEmpty() || !lexists(path) || newName.trimmed().isEmpty())
        return false;
    const QString trimmed = newName.trimmed();
    if (trimmed.contains(QLatin1Char('/')) || trimmed == QStringLiteral(".")
        || trimmed == QStringLiteral("..")) {
        emit error(tr("A name cannot contain \u201c/\u201d."));
        return false;
    }
    const QString oldPath = path;
    const QString newPath = QFileInfo(oldPath).absoluteDir().filePath(trimmed);
    if (newPath == oldPath) return true;
    const QString parentDir = QFileInfo(oldPath).absolutePath();
    if (caseInsensitiveFs(parentDir)
        && trimmed.toCaseFolded()
               == QFileInfo(oldPath).fileName().toCaseFolded()) {
        // Case-only rename: the destination "exists" because it is
        // this same file. Go via a temp name or FAT refuses/no-ops.
        const QString tmp = uniquePathIn(parentDir,
            QStringLiteral(".glass-case-rename"), true);
        if (!QFile::rename(oldPath, tmp) || !QFile::rename(tmp, newPath)) {
            QFile::rename(tmp, oldPath); // best-effort restore
            emit error(tr("Could not rename that item to %1.").arg(trimmed));
            return false;
        }
        retargetTagIndex(oldPath, newPath);
        pushUndo(tr("Rename"), {oldPath}, {newPath});
        reload(); return true;
    }
    if (lexists(newPath)
        || (caseInsensitiveFs(parentDir)
            && foldedNamesIn(parentDir).contains(trimmed.toCaseFolded()))) {
        emit error(tr("An item named \u201c%1\u201d already exists there.")
                       .arg(trimmed));
        return false;
    }
    if (!QFile::rename(oldPath, newPath)) {
        emit error(tr("Could not rename that item to %1.").arg(trimmed));
        return false;
    }
    // Tags ride in the xattr, so they survive; only the index moves.
    retargetTagIndex(oldPath, newPath);
    pushUndo(tr("Rename"), {oldPath}, {newPath});
    reload(); return true;
}
bool FilesModel::trashIndex(int row) {
    if (refuseInArchive(tr("move its contents to Trash")))
        return false;
    if (row < 0 || row >= m_entries.size()) return false;
    const QString p = m_entries.at(row).absoluteFilePath();
    if (PathSafety::isProtected(p)) {
        emit error(tr("\u201c%1\u201d is a system folder and "
                      "cannot be moved to Trash.")
                       .arg(displayPathName(p)));
        return false;
    }
    const QString trashFiles = standardPath(QStringLiteral("trash"));
    QDir().mkpath(trashFiles);
    QDir().mkpath(QFileInfo(trashFiles).absolutePath()
                  + QStringLiteral("/info"));
    QString trashed;
    if (!QFile::moveToTrash(p, &trashed)) {
        emit error(tr("Could not move \u201c%1\u201d to Trash.").arg(displayPathName(p)));
        return false;
    }
    removeFromTagIndex(p);
    if (!trashed.isEmpty()) pushUndo(tr("Move to Trash"), {p}, {trashed});
    reload(); return true;
}
QString FilesModel::infoFor(int row) const {
    if (row < 0 || row >= m_entries.size()) return {};
    const QFileInfo& fi = m_entries.at(row);
    if (const ArchiveBrowse::Entry* v = virtualFor(fi)) {
        return tr("Name: %1\nKind: %2\nSize: %3\nModified: %4\n"
                  "Where: %5 (read-only archive)")
            .arg(fi.fileName(),
                 v->isDir ? tr("Folder")
                          : FileKind::kindFor(fi.fileName(),
                                              fi.suffix(), false),
                 v->isDir ? QStringLiteral("—")
                          : humanBytes(v->size),
                 v->modified.isValid()
                     ? v->modified.toString("d MMM yyyy, h:mm AP")
                     : QStringLiteral("—"),
                 archiveName()
                     + (m_archiveInner.isEmpty()
                            ? QString()
                            : QLatin1Char('/') + m_archiveInner));
    }
    const QStringList tags = readTags(fi.absoluteFilePath());
    QString text = tr("Name: %1\nKind: %2\nSize: %3\nModified: %4\nWhere: %5")
        .arg(fi.fileName(),
             fi.isDir() ? tr("Folder")
                        : (fi.suffix().isEmpty() ? tr("File") : fi.suffix()),
             humanSize(fi),
             fi.lastModified().toString("d MMM yyyy, h:mm AP"),
             fi.absolutePath());
    if (fi.birthTime().isValid())
        text += tr("\nCreated: %1")
                    .arg(fi.birthTime().toString("d MMM yyyy, h:mm AP"));
    text += tr("\nTags: %1")
                .arg(tags.isEmpty() ? tr("none") : tags.join(QStringLiteral(", ")));
    return text;
}
QString FilesModel::fileUrl(const QString& path) const {
    QString archive, inner;
    if (splitArchivePath(path, &archive, &inner)
        && !inner.isEmpty()) {
        const ArchiveBrowse::Listing listing =
            archive == m_archivePath
                ? ArchiveBrowse::Listing{true, QString(),
                                         m_archiveAll,
                                         m_archiveTruncated, 0}
                : listingFor(archive);
        if (!listing.ok) return {};
        for (const ArchiveBrowse::Entry& e : listing.entries) {
            if (e.path != inner) continue;
            if (e.isDir) return {}; // no folder drag-out (yet)
            const QString temp = extractEntryToTemp(
                archive, e, 64 * 1024 * 1024);
            return temp.isEmpty()
                ? QString()
                : QUrl::fromLocalFile(temp).toString();
        }
        return {};
    }
    return QUrl::fromLocalFile(path).toString();
}
QString FilesModel::iconUrlForEntry(const QFileInfo& fi) const {
    if (fi.isDir()) return iconUrlFor(fi.fileName(), true);
    // A .desktop entry wears its app's icon, not a generic
    // document/mimetype tile.
    const OpenWith::App app = desktopAppFor(fi);
    // Batch1055: untrusted launchers keep the generic tile, not
    // the Icon they claim.
    if (!app.name.isEmpty()
        && OpenWith::desktopFileTrusted(fi.absoluteFilePath())) {
        const QString url = iconUrlForApp(app);
        if (!url.isEmpty()) return url;
    }
    // A name that says nothing gets its contents' artwork; a
    // known extension keeps its own, like its Kind word.
    if (ContentSniff::isGenericKind(nameKindOf(fi))) {
        const QString mime = sniffedFor(fi).mime;
        if (!mime.isEmpty()) return iconUrlForMime(mime, false);
    }
    return iconUrlFor(fi.fileName(), false);
}
QString FilesModel::iconUrlFor(const QString& name, bool isDir) const {
    const QString mime = isDir
        ? QStringLiteral("inode/directory")
        : QMimeDatabase()
              .mimeTypeForFile(name, QMimeDatabase::MatchExtension)
              .name();
    return iconUrlForMime(mime, isDir);
}
QString FilesModel::iconUrlForMime(const QString& mime,
                                   bool isDir) const {
    const QString key = QIcon::themeName() + QLatin1Char('|') + mime
        + (isDir ? QStringLiteral("|dir") : QString());
    const auto cached = m_iconUrlCache.constFind(key);
    if (cached != m_iconUrlCache.constEnd()) return cached.value();
    QString url;
    for (const QString& candidate : MimeIcon::candidates(mime, isDir)) {
        if (QIcon::hasThemeIcon(candidate)) {
            url = themeIconUrl(candidate);
            break;
        }
    }
    m_iconUrlCache.insert(key, url);
    return url;
}
bool FilesModel::pathExists(const QString& path) const {
    return lexists(path);
}
QVariantList FilesModel::entriesFor(const QString& path) const {
    QVariantList rows;
    QString archive, inner;
    if (splitArchivePath(path, &archive, &inner)) {
        const ArchiveBrowse::Listing listing =
            archive == m_archivePath
                ? ArchiveBrowse::Listing{true, QString(),
                                         m_archiveAll,
                                         m_archiveTruncated, 0}
                : listingFor(archive);
        if (!listing.ok) return rows;
        const QString prefix = inner.isEmpty()
            ? QString() : inner + QLatin1Char('/');
        QVector<ArchiveBrowse::Entry> matched;
        for (const ArchiveBrowse::Entry& e : listing.entries) {
            if (!e.path.startsWith(prefix)) continue;
            const QString rest = e.path.mid(prefix.size());
            if (rest.isEmpty()
                || rest.contains(QLatin1Char('/')))
                continue;
            const QString name = QFileInfo(e.path).fileName();
            if (!m_showHidden
                && name.startsWith(QLatin1Char('.')))
                continue;
            if (!m_filter.isEmpty()
                && !SavedSearch::nameMatchesQuery(name, m_filter))
                continue;
            matched.append(e);
        }
        // Column view honours the same sort as list/icons/gallery
        // (batch764 F6): dirs first only for Name, direction
        // applies to the key, name breaks ties.
        std::stable_sort(matched.begin(), matched.end(),
            [this](const ArchiveBrowse::Entry& a,
                   const ArchiveBrowse::Entry& b) {
            if (m_sortKey == QStringLiteral("name") && a.isDir != b.isDir)
                return a.isDir;
            int cmp = 0;
            if (m_sortKey == QStringLiteral("size"))
                cmp = (a.size < b.size) ? -1 : (a.size > b.size ? 1 : 0);
            else if (m_sortKey == QStringLiteral("modified")
                     || m_sortKey == QStringLiteral("added"))
                cmp = (a.modified < b.modified) ? -1
                    : (a.modified > b.modified ? 1 : 0);
            else if (m_sortKey == QStringLiteral("kind")) {
                auto kind = [](const ArchiveBrowse::Entry& e) {
                    const QString n = QFileInfo(e.path).fileName();
                    return e.isSymlink ? QStringLiteral("Alias")
                        : FileKind::kindFor(n, QFileInfo(n).suffix(),
                                            e.isDir); };
                cmp = kind(a).compare(kind(b), Qt::CaseInsensitive);
            }
            if (cmp == 0)
                cmp = QFileInfo(a.path).fileName().compare(
                    QFileInfo(b.path).fileName(), Qt::CaseInsensitive);
            return m_sortAscending ? cmp < 0 : cmp > 0;
        });
        for (const ArchiveBrowse::Entry& e : matched) {
            const QString name = QFileInfo(e.path).fileName();
            QVariantMap m;
            m[QStringLiteral("name")] = name;
            m[QStringLiteral("path")] =
                archive + QLatin1Char('/') + e.path;
            m[QStringLiteral("displayName")] = name;
            m[QStringLiteral("isDir")] = e.isDir;
            m[QStringLiteral("size")] =
                e.isDir ? QStringLiteral("—") : humanBytes(e.size);
            m[QStringLiteral("modified")] =
                e.modified.isValid()
                    ? e.modified.toString("d MMM yyyy, h:mm AP")
                    : QStringLiteral("—");
            m[QStringLiteral("suffix")] =
                QFileInfo(name).suffix();
            m[QStringLiteral("isImage")] =
                !e.isDir && !e.isSymlink && isImageSuffix(QFileInfo(name).suffix());
            m[QStringLiteral("tags")] = QStringList();
            m[QStringLiteral("kind")] =
                e.isSymlink ? tr("Alias")
                            : FileKind::kindFor(
                                  name, QFileInfo(name).suffix(),
                                  e.isDir);
            m[QStringLiteral("iconUrl")] =
                iconUrlFor(name, e.isDir);
            rows.append(m);
        }
        return rows;
    }
    const QDir dir(path);
    if (!dir.exists()) return rows;
    QFileInfoList all = dir.entryInfoList(
        QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden,
        QDir::Name | QDir::IgnoreCase);
    // Same sort grammar as sortEntries() for the other views.
    std::stable_sort(all.begin(), all.end(),
        [this](const QFileInfo& a, const QFileInfo& b) {
        if (m_sortKey == QStringLiteral("name") && a.isDir() != b.isDir())
            return a.isDir();
        int cmp = 0;
        if (m_sortKey == QStringLiteral("size"))
            cmp = (a.size() < b.size()) ? -1 : (a.size() > b.size() ? 1 : 0);
        else if (m_sortKey == QStringLiteral("modified")
                 || m_sortKey == QStringLiteral("added")) {
            const bool added = m_sortKey == QStringLiteral("added");
            auto when = [added](const QFileInfo& fi) {
                return added && fi.birthTime().isValid()
                    ? fi.birthTime() : fi.lastModified(); };
            cmp = (when(a) < when(b)) ? -1 : (when(a) > when(b) ? 1 : 0);
        } else if (m_sortKey == QStringLiteral("kind"))
            cmp = kindOf(a).compare(kindOf(b), Qt::CaseInsensitive);
        if (cmp == 0)
            cmp = a.fileName().compare(b.fileName(), Qt::CaseInsensitive);
        return m_sortAscending ? cmp < 0 : cmp > 0;
    });
    for (const QFileInfo& fi : all) {
        if (!m_showHidden && fi.fileName().startsWith(QLatin1Char('.'))) continue;
        if (!m_filter.isEmpty() &&
            !SavedSearch::nameMatchesQuery(
                fi.fileName() + QLatin1Char(' ')
                    + displayNameFor(fi), m_filter)) continue;
        QVariantMap m;
        m[QStringLiteral("name")] = fi.fileName();
        m[QStringLiteral("path")] = fi.absoluteFilePath();
        m[QStringLiteral("displayName")] = displayNameFor(fi);
        m[QStringLiteral("isDir")] = fi.isDir();
        m[QStringLiteral("size")] = humanSize(fi);
        m[QStringLiteral("modified")] =
            fi.lastModified().toString("d MMM yyyy, h:mm AP");
        m[QStringLiteral("suffix")] = fi.suffix();
        m[QStringLiteral("isImage")] = isImageEntry(fi);
        m[QStringLiteral("tags")] = readTags(fi.absoluteFilePath());
        m[QStringLiteral("kind")] = kindOf(fi);
        m[QStringLiteral("iconUrl")] =
            iconUrlForEntry(fi);
        rows.append(m);
    }
    return rows;
}


QString FilesModel::uniqueName(const QString& base) const {
    return QFileInfo(uniquePathIn(m_dir.absolutePath(), base, true)).fileName();
}
QString FilesModel::uniquePathIn(const QString& dirPath, const QString& name,
                                 bool isDir) const {
    QDir dir(dirPath);
    const bool insensitive = caseInsensitiveFs(dirPath);
    const QString wanted = insensitive ? fatSafeName(name) : name;
    const QSet<QString> folded = insensitive ? foldedNamesIn(dirPath)
                                             : QSet<QString>();
    auto taken = [&](const QString& candidate) {
        return insensitive ? folded.contains(candidate.toCaseFolded())
                           : lexists(dir.filePath(candidate));
    };
    if (!taken(wanted)) return dir.filePath(wanted);
    // Extension split only for plain files with a real suffix:
    // ".hidden" has no extension, and a folder named "v1.2" must
    // become "v1.2 2", not "v1 2.2".
    QString stem = wanted, ext;
    if (!isDir) {
        const int dot = wanted.lastIndexOf(QLatin1Char('.'));
        if (dot > 0 && dot < wanted.size() - 1) {
            stem = wanted.left(dot);
            ext = wanted.mid(dot);
        }
    }
    for (int i = 2; i < 10000; ++i) {
        const QString cand = QStringLiteral("%1 %2%3").arg(stem).arg(i).arg(ext);
        if (!taken(cand)) return dir.filePath(cand);
    }
    return dir.filePath(wanted);
}
bool FilesModel::copyRecursively(const QString& src, const QString& dst,
                                 QStringList* taggedOut) const {
    const QFileInfo fi(src);
    if (lexists(dst)) return false; // never merge into / clobber
    if (fi.isSymLink()) {
        // Preserve the raw link target: QFileInfo::symLinkTarget()
        // absolutizes relative links, so a copied "sibling.txt" link
        // would keep pointing at the original folder.
        const QByteArray sp = QFile::encodeName(src);
        QByteArray buf(4096, Qt::Uninitialized);
        ssize_t n = ::readlink(sp.constData(), buf.data(), size_t(buf.size()));
        if (n < 0) return false;
        if (n == buf.size()) { // possibly truncated; grow once, generously
            buf.resize(65536);
            n = ::readlink(sp.constData(), buf.data(), size_t(buf.size()));
            if (n < 0 || n == buf.size()) return false;
        }
        buf.truncate(int(n));
        // Raw bytes: a link target need not be valid UTF-8, and
        // QString round-tripping would corrupt it.
        return ::symlink(buf.constData(),
                         QFile::encodeName(dst).constData()) == 0;
    }
    if (!fi.isDir()) {
        struct stat st {};
        if (::stat(QFile::encodeName(src).constData(), &st) != 0
            || !S_ISREG(st.st_mode))
            return false; // FIFO/socket/device: copying would block or lie
    }
    if (!fi.isDir()) {
        if (!QFile::copy(src, dst)) return false;
        QFile(dst).setFileTime(fi.lastModified(),
                               QFileDevice::FileModificationTime);
        if (copyTagsXattr(src, dst) && taggedOut) taggedOut->append(dst);
        return true;
    }
    if (!QDir().mkpath(dst)) return false;
    // QDir::System so FIFOs/sockets/devices are seen and refused
    // below instead of silently omitted from the copy.
    const QFileInfoList kids = QDir(src).entryInfoList(
        QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden
        | QDir::System);
    for (const QFileInfo& k : kids) {
        // Route through uniquePathIn: siblings differing only by
        // case (Foo.txt/foo.txt) collide on FAT/exFAT, and illegal
        // characters must be sanitised before the copy starts.
        if (!copyRecursively(k.absoluteFilePath(),
                             uniquePathIn(dst, k.fileName(),
                                          k.isDir() && !k.isSymLink()),
                             taggedOut)) {
            removeTree(dst); // no partial tree left behind on failure
            return false;
        }
    }
    QFile::setPermissions(dst, fi.permissions());
    QFile(dst).setFileTime(fi.lastModified(),
                           QFileDevice::FileModificationTime);
    if (copyTagsXattr(src, dst) && taggedOut) taggedOut->append(dst);
    return true;
}
bool FilesModel::duplicateIndex(int row) {
    if (row < 0 || row >= m_entries.size()) return false;
    return duplicatePaths({m_entries.at(row).absoluteFilePath()});
}
bool FilesModel::duplicatePath(const QString& path) {
    // batch962 path form (columns selection); plural is the
    // batch702 implementation.
    if (path.isEmpty()) return false;
    return duplicatePaths({path});
}
bool FilesModel::duplicatePaths(const QStringList& paths) {
    if (refuseInArchive(tr("duplicate its contents")))
        return false;
    if (paths.isEmpty()) return false;
    QStringList made;
    for (const QString& path : paths) {
    const QFileInfo fi(path);
    if (!lexists(path)) continue;
    const bool realDir = fi.isDir() && !fi.isSymLink();
    const QString copyName = realDir || fi.isSymLink()
        ? fi.fileName() + tr(" copy")
        : (fi.completeBaseName() + tr(" copy")
           + (fi.suffix().isEmpty() ? QString() : QLatin1Char('.') + fi.suffix()));
    const QString dst = uniquePathIn(fi.absolutePath(), copyName,
                                     realDir || fi.isSymLink());
    QStringList tagged;
    if (!copyRecursively(fi.absoluteFilePath(), dst, &tagged)) {
        emit error(tr("Could not duplicate %1.").arg(fi.fileName()));
        if (!made.isEmpty()) {
            pushUndo(tr("Duplicate"),
                     QStringList(made.size(), QString()), made);
            reload();
        }
        return false;
    }
    addToTagIndex(tagged);
    made.append(dst);
    if (!m_tagFilter.isEmpty() || !m_special.isEmpty())
        // The copy lands beside the original, which this view may
        // not show; say so instead of looking like a no-op.
        emit notice(tr("Duplicated as \u201c%1\u201d in %2.")
                        .arg(QFileInfo(dst).fileName(), fi.absolutePath()));
    }
    if (made.isEmpty()) return false;
    pushUndo(tr("Duplicate"),
             QStringList(made.size(), QString()), made);
    reload(); return true;
}
bool FilesModel::trashPaths(const QStringList& paths) {
    return trashPathsInternal(paths, nullptr);
}
bool FilesModel::trashPathsInternal(const QStringList& paths, int* doneOut) {
    QString archiveOf;
    if (anyArchiveEntry(paths, &archiveOf)) {
        emit error(tr("Archives are read-only in Files — extract "
                      "%1 first to move its contents to Trash.")
                       .arg(QFileInfo(archiveOf).fileName()));
        return false;
    }
    // moveToTrash cannot establish Trash when even the data
    // directory does not exist yet (fresh profile, first trash).
    const QString trashFiles = standardPath(QStringLiteral("trash"));
    QDir().mkpath(trashFiles);
    QDir().mkpath(QFileInfo(trashFiles).absolutePath()
                  + QStringLiteral("/info"));
    int done = 0;
    QStringList from, to, failed;
    // Protected roots refuse here too (drag onto Trash,
    // Delete key, stale menu): named in the failure list,
    // never moved.
    for (const QString& name : protectedNames(paths))
        failed.append(tr("%1 (system folder)").arg(name));
    QStringList work;
    for (const QString& pth : filterDescendants(paths))
        if (!PathSafety::isProtected(pth)) work.append(pth);
    for (const QString& pth : work) {
        QString trashed;
        if (!QFile::moveToTrash(pth, &trashed)) {
            failed.append(QFileInfo(pth).fileName());
        } else {
            done++;
            // The index must not keep listing trashed files as tagged.
            removeFromTagIndex(pth);
            if (!trashed.isEmpty()) { from.append(pth); to.append(trashed); }
        }
    }
    if (doneOut) *doneOut = done;
    if (!from.isEmpty()) pushUndo(tr("Move to Trash"), from, to);
    if (!failed.isEmpty())
        emit error(done > 0
            ? tr("Could not move %1 item(s) to Trash: %2. %3 item(s) were moved.")
                  .arg(failed.size()).arg(failed.join(QStringLiteral(", "))).arg(done)
            : tr("Could not move to Trash: %1")
                  .arg(failed.join(QStringLiteral(", "))));
    reload(); return failed.isEmpty() && done > 0;
}
bool FilesModel::clipboardHasFiles() const {
    const QMimeData* md = QGuiApplication::clipboard()->mimeData();
    return md && md->hasUrls();
}
void FilesModel::copyPaths(const QStringList& paths, bool cut) {
    if (cut) {
        const QStringList names = protectedNames(paths);
        if (!names.isEmpty()) {
            emit error(tr("\u201c%1\u201d is a system folder "
                          "and cannot be cut.")
                           .arg(names.join(QStringLiteral(", "))));
            return;
        }
    }
    QStringList effective;
    for (const QString& pth : paths) {
        QString archive, inner;
        if (splitArchivePath(pth, &archive, &inner)
            && !inner.isEmpty()) {
            if (cut) {
                emit error(tr("Archives are read-only in Files — "
                              "items inside %1 can be copied out, "
                              "not cut.")
                               .arg(QFileInfo(archive).fileName()));
                return;
            }
            const ArchiveBrowse::Listing listing =
                archive == m_archivePath
                    ? ArchiveBrowse::Listing{true, QString(),
                                             m_archiveAll,
                                             m_archiveTruncated, 0}
                    : listingFor(archive);
            const ArchiveBrowse::Entry* found = nullptr;
            for (const ArchiveBrowse::Entry& e : listing.entries)
                if (e.path == inner) found = &e;
            if (!found || found->isDir) {
                emit error(tr("Folders inside %1 cannot be "
                              "copied out yet — extract the "
                              "archive first.")
                               .arg(QFileInfo(archive).fileName()));
                return;
            }
            QString why;
            const QString temp = extractEntryToTemp(
                archive, *found, 256 * 1024 * 1024, &why);
            if (temp.isEmpty()) { emit error(why); return; }
            effective.append(temp);
        } else {
            effective.append(pth);
        }
    }
    QList<QUrl> urls;
    for (const QString& pth : effective)
        if (!pth.isEmpty()) urls.append(QUrl::fromLocalFile(pth));
    if (urls.isEmpty()) return;
    auto* md = new QMimeData;
    md->setUrls(urls);
    // GNOME/KDE cut convention so other file managers honour the move:
    // "cut\n" then every URL, newline-separated.
    QByteArray gnome(cut ? "cut" : "copy");
    for (const QUrl& u : urls) gnome += "\n" + u.toString().toUtf8();
    md->setData(QStringLiteral("x-special/gnome-copied-files"), gnome);
    QGuiApplication::clipboard()->setMimeData(md);
    m_clipboardCut = cut;
    emitClipboardChangedAll();
}
bool FilesModel::pasteHere() {
    if (refuseInArchive(tr("paste into it"))) return false;
    if (!m_tagFilter.isEmpty() || !m_special.isEmpty()) {
        emit error(tr("Open a folder first \u2014 there is nowhere to "
                      "paste in this view."));
        return false;
    }
    const QMimeData* md = QGuiApplication::clipboard()->mimeData();
    if (!md || !md->hasUrls()) {
        emit error(tr("Nothing to paste — copy a file first.")); return false;
    }
    bool cut = m_clipboardCut;
    if (md->hasFormat(QStringLiteral("x-special/gnome-copied-files")))
        cut = md->data(QStringLiteral("x-special/gnome-copied-files"))
                  .startsWith("cut");
    if (!cut && inTrash()) {
        // A copy-paste into Trash must never turn into moving the
        // originals there (the transfer engine trashes its input).
        emit error(tr("Items cannot be copied into Trash."));
        return false;
    }
    QStringList paths;
    for (const QUrl& u : md->urls()) paths.append(u.toString());
    const bool ok = transferPaths(paths, m_dir.absolutePath(),
                                  cut ? QStringLiteral("move")
                                      : QStringLiteral("copy"));
    // Only a fully successful cut consumes the clipboard; clearing
    // it after a failed/no-op paste silently loses the cut.
    if (cut && ok) { QGuiApplication::clipboard()->clear();
                     m_clipboardCut = false;
                     emitClipboardChangedAll(); }
    return ok;
}
// POSIX ACLs for Get Info: real system.posix_acl_* xattrs,
// parsed by FilePermissions. Only extended access ACLs and
// default ACLs (folders) produce rows — a base ACL is just the
// mode bits already shown. No ACL xattr is not an error; a
// filesystem that cannot report ACLs says so in `note`.
struct AclRead {
    bool ok = false;      // read (or known-absent) successfully
    bool present = false; // an xattr was actually there
    FilePermissions::Acl acl;
    QString note;
};
static AclRead readAcl(const QString& path, const char* xattrName) {
    AclRead out;
    const QByteArray raw = QFile::encodeName(path);
    ssize_t size = ::getxattr(raw.constData(), xattrName,
                              nullptr, 0);
    if (size < 0) {
        if (errno == ENODATA) { out.ok = true; return out; }
        out.note = (errno == EOPNOTSUPP || errno == ENOTSUP)
            ? QStringLiteral(
                  "ACLs are not supported on this filesystem.")
            : QStringLiteral("Could not read the ACL: %1")
                  .arg(QString::fromLocal8Bit(
                      std::strerror(errno)));
        return out;
    }
    QByteArray buf(int(size), Qt::Uninitialized);
    const ssize_t got = ::getxattr(raw.constData(), xattrName,
                                   buf.data(), size_t(buf.size()));
    if (got < 0) {
        if (errno == ENODATA) { out.ok = true; return out; }
        out.note = QStringLiteral("Could not read the ACL: %1")
                       .arg(QString::fromLocal8Bit(
                           std::strerror(errno)));
        return out;
    }
    buf.resize(int(got));
    out.acl = FilePermissions::parsePosixAcl(buf);
    if (!out.acl.valid) {
        out.note = QStringLiteral(
            "This item's ACL could not be understood.");
        return out;
    }
    out.ok = true;
    out.present = true;
    return out;
}
static QString aclPrincipalName(const FilePermissions::AclEntry& e) {
    if (!e.hasId) return QString();
    QString name;
    if (e.tag == QStringLiteral("named-user")) {
        if (passwd* pw = ::getpwuid(uid_t(e.id)))
            name = QString::fromLocal8Bit(pw->pw_name);
    } else if (struct group* gr = ::getgrgid(gid_t(e.id))) {
        name = QString::fromLocal8Bit(gr->gr_name);
    }
    return name.isEmpty() ? QString::number(e.id) : name;
}
// Structured editable rows for one ACL. The access ACL hides
// owner/everyone (the mode rows own them); a folder default
// ACL shows every entry, because those defaults are exactly
// what new items inherit and no mode row represents them.
static QVariantList aclEntryRows(
        const FilePermissions::Acl& acl, bool includeBase) {
    QVariantList entries;
    for (const FilePermissions::AclEntry& e : acl.entries) {
        if (!includeBase
                && (e.tag == QStringLiteral("owner")
                    || e.tag == QStringLiteral("everyone")))
            continue;
        QVariantMap row;
        row[QStringLiteral("tag")] = e.tag;
        row[QStringLiteral("id")] = e.hasId ? int(e.id) : 0;
        row[QStringLiteral("label")] =
            e.tag == QStringLiteral("mask")
                ? QStringLiteral("Mask (cap)")
            : e.tag == QStringLiteral("group")
                ? QStringLiteral("Owning group")
                : e.tag == QStringLiteral("owner")
                    ? QStringLiteral("Owner")
                : e.tag == QStringLiteral("everyone")
                    ? QStringLiteral("Everyone")
                    : FilePermissions::aclEntryLabel(
                          e, aclPrincipalName(e));
        row[QStringLiteral("perms")] = e.perms;
        row[QStringLiteral("read")] = (e.perms & 4) != 0;
        row[QStringLiteral("write")] = (e.perms & 2) != 0;
        row[QStringLiteral("execute")] = (e.perms & 1) != 0;
        row[QStringLiteral("effective")] =
            e.hasEffective && e.effective != e.perms
            ? QStringLiteral("effective %1")
                  .arg(FilePermissions::aclPerms(e.effective))
            : QString();
        // Granted vs effective as data, not just the caption:
        // a chip granted past the mask must read capped.
        row[QStringLiteral("effectivePerms")] =
            e.hasEffective ? e.effective : e.perms;
        row[QStringLiteral("capped")] =
            e.hasEffective && e.effective != e.perms;
        row[QStringLiteral("removable")] =
            e.tag == QStringLiteral("named-user")
            || e.tag == QStringLiteral("named-group");
        entries.append(row);
    }
    return entries;
}
QVariantMap FilesModel::infoMap(int row) const {
    QVariantMap m;
    if (row < 0 || row >= m_entries.size()) return m;
    const QFileInfo& fi = m_entries.at(row);
    if (const ArchiveBrowse::Entry* v = virtualFor(fi)) {
        m[QStringLiteral("name")] = fi.fileName();
        m[QStringLiteral("path")] = fi.absoluteFilePath();
        m[QStringLiteral("isDir")] = v->isDir;
        m[QStringLiteral("isImage")] =
            !v->isDir && !v->isSymlink && isImageSuffix(fi.suffix());
        m[QStringLiteral("displayName")] = fi.fileName();
        m[QStringLiteral("suffix")] = fi.suffix();
        m[QStringLiteral("kind")] =
            v->isSymlink ? tr("Alias")
                         : FileKind::kindFor(fi.fileName(),
                                             fi.suffix(), v->isDir);
        m[QStringLiteral("iconUrl")] =
            iconUrlFor(fi.fileName(), v->isDir);
        m[QStringLiteral("size")] =
            v->isDir ? QStringLiteral("—") : humanBytes(v->size);
        m[QStringLiteral("modified")] =
            v->modified.isValid()
                ? v->modified.toString("d MMM yyyy, h:mm AP")
                : QStringLiteral("—");
        m[QStringLiteral("created")] = QStringLiteral("—");
        const QString parentInner =
            v->path.contains(QLatin1Char('/'))
                ? v->path.left(v->path.lastIndexOf(QLatin1Char('/')))
                : QString();
        m[QStringLiteral("where")] =
            archiveName()
            + (parentInner.isEmpty()
                   ? QString()
                   : QLatin1Char('/') + parentInner);
        m[QStringLiteral("readable")] = true;
        m[QStringLiteral("writable")] = false;
        m[QStringLiteral("inArchiveEntry")] = true;
        m[QStringLiteral("isSymlink")] = v->isSymlink;
        m[QStringLiteral("permMode")] =
            v->mode ? FilePermissions::octal(v->mode)
                    : QStringLiteral("—");
        m[QStringLiteral("permSymbolic")] =
            v->mode ? FilePermissions::symbolic(v->mode)
                    : QStringLiteral("—");
        m[QStringLiteral("owner")] = QStringLiteral("—");
        m[QStringLiteral("group")] = QStringLiteral("—");
        m[QStringLiteral("canEditPermissions")] = false;
        m[QStringLiteral("permEditWhy")] =
            tr("Inside %1, which Files browses read-only. "
               "Extract the archive to change permissions.")
                .arg(archiveName());
        m[QStringLiteral("aclEntries")] = QVariantList();
        m[QStringLiteral("hasAcl")] = false;
        m[QStringLiteral("aclDefaultEntries")] = QVariantList();
        m[QStringLiteral("hasDefaultAcl")] = false;
        m[QStringLiteral("aclNote")] = QString();
        m[QStringLiteral("hidden")] =
            fi.fileName().startsWith(QLatin1Char('.'));
        if (v->isDir) {
            const QString prefix = v->path + QLatin1Char('/');
            int n = 0;
            for (const ArchiveBrowse::Entry& e : m_archiveAll) {
                if (!e.path.startsWith(prefix)) continue;
                const QString rest = e.path.mid(prefix.size());
                if (!rest.isEmpty()
                    && !rest.contains(QLatin1Char('/')))
                    ++n;
            }
            m[QStringLiteral("items")] = n;
        } else {
            const QString mime =
                QMimeDatabase()
                    .mimeTypeForFile(fi.fileName(),
                                     QMimeDatabase::MatchExtension)
                    .name();
            m[QStringLiteral("mime")] = mime;
            QString defaultApp;
            for (const OpenWith::App& app :
                 OpenWith::appsFor(mime, mimeChain(mime)))
                if (app.isDefault) defaultApp = app.name;
            m[QStringLiteral("defaultApp")] = defaultApp;
        }
        return m;
    }
    m[QStringLiteral("name")] = fi.fileName();
    m[QStringLiteral("path")] = fi.absoluteFilePath();
    m[QStringLiteral("isDir")] = fi.isDir();
    m[QStringLiteral("isImage")] = isImageEntry(fi);
    m[QStringLiteral("displayName")] = displayNameFor(fi);
    m[QStringLiteral("suffix")] = fi.suffix();
    m[QStringLiteral("kind")] = kindOf(fi);
    m[QStringLiteral("iconUrl")] =
        iconUrlForEntry(fi);
    if (!fi.isDir()) {
        // Get Info is one file, so it may look inside even when
        // the name claims a known kind: a PNG named ".txt" is
        // reported as the image it is, with the name's claim
        // kept beside it instead of silently winning. Listings
        // keep trusting known extensions (kindOf).
        const ContentSniff::Sniffed sniffed = sniffedFor(fi);
        if (sniffed.known())
            m[QStringLiteral("contentMime")] = sniffed.mime;
        if (!sniffed.kind.isEmpty()
                && sniffed.kind != nameKindOf(fi)) {
            m[QStringLiteral("kind")] = sniffed.kind;
            if (!ContentSniff::isGenericKind(nameKindOf(fi))) {
                m[QStringLiteral("contentKind")] = sniffed.kind;
                m[QStringLiteral("extensionKind")] = nameKindOf(fi);
            }
            m[QStringLiteral("iconUrl")] =
                iconUrlForMime(sniffed.mime, false);
            if (sniffed.kind == QStringLiteral("Image"))
                m[QStringLiteral("isImage")] = true;
        }
    }
    m[QStringLiteral("size")] = humanSize(fi);
    m[QStringLiteral("modified")] = fi.lastModified().toString("d MMM yyyy, h:mm AP");
    m[QStringLiteral("created")] = fi.birthTime().isValid()
        ? fi.birthTime().toString("d MMM yyyy, h:mm AP") : QStringLiteral("—");
    m[QStringLiteral("where")] = fi.absolutePath();
    m[QStringLiteral("protected")] =
        PathSafety::isProtected(fi.absoluteFilePath());
    m[QStringLiteral("readable")] = fi.isReadable();
    m[QStringLiteral("writable")] = fi.isWritable();
    // Sharing & Permissions facts from a fresh stat (QFileInfo may
    // cache): owner/group names, mode, per-class bits, editability.
    {
        struct stat st {};
        const QByteArray raw = QFile::encodeName(fi.absoluteFilePath());
        const bool ok = ::lstat(raw.constData(), &st) == 0;
        const int mode = ok ? int(st.st_mode & 07777) : 0;
        m[QStringLiteral("isSymlink")] = fi.isSymLink();
        m[QStringLiteral("permMode")] =
            ok ? FilePermissions::octal(mode) : QStringLiteral("—");
        m[QStringLiteral("permSymbolic")] =
            ok ? FilePermissions::symbolic(mode) : QStringLiteral("—");
        QString owner = fi.owner(), group = fi.group();
        if (ok && owner.isEmpty())
            if (passwd* pw = ::getpwuid(st.st_uid))
                owner = QString::fromLocal8Bit(pw->pw_name);
        if (ok && group.isEmpty())
            if (struct group* gr = ::getgrgid(st.st_gid))
                group = QString::fromLocal8Bit(gr->gr_name);
        if (ok && owner.isEmpty()) owner = QString::number(st.st_uid);
        if (ok && group.isEmpty()) group = QString::number(st.st_gid);
        m[QStringLiteral("owner")] = owner;
        m[QStringLiteral("group")] = group;
        const bool mine = ok && (st.st_uid == ::getuid()
                                 || ::getuid() == 0);
        m[QStringLiteral("canEditPermissions")] =
            ok && mine && !fi.isSymLink();
        m[QStringLiteral("permEditWhy")] =
            !ok ? tr("Could not read this item's permissions.")
            : fi.isSymLink()
                ? tr("Permissions belong to the item this alias points to.")
            : !mine ? tr("Only %1 can change these permissions.").arg(owner)
                    : QString();
        for (const QString& who : {QStringLiteral("owner"),
                                   QStringLiteral("group"),
                                   QStringLiteral("everyone")}) {
            const QString cap = who.left(1).toUpper() + who.mid(1);
            m[QStringLiteral("perm") + cap + QStringLiteral("Read")] =
                FilePermissions::has(mode, who, QStringLiteral("read"));
            m[QStringLiteral("perm") + cap + QStringLiteral("Write")] =
                FilePermissions::has(mode, who, QStringLiteral("write"));
            m[QStringLiteral("perm") + cap + QStringLiteral("Execute")] =
                FilePermissions::has(mode, who,
                                     QStringLiteral("execute"));
            m[QStringLiteral("perm") + cap + QStringLiteral("Label")] =
                FilePermissions::accessLabel(mode, who);
        }
    }
    // ACLs beyond the mode classes. The access ACL's named
    // users/groups, owning group and mask are structured rows
    // Get Info edits in place; a folder's default ACL gets the
    // same treatment (all entries, owner/everyone included).
    // A symlink's ACL belongs to its target, like its
    // permissions, so it is not read here.
    {
        QVariantList entries;
        QVariantList defaultEntries;
        QString note;
        if (!fi.isSymLink()) {
            const AclRead read = readAcl(
                fi.absoluteFilePath(), "system.posix_acl_access");
            if (!read.ok) note = read.note;
            else if (read.present && read.acl.extended)
                entries = aclEntryRows(read.acl, false);
            if (fi.isDir() && note.isEmpty()) {
                const AclRead def = readAcl(
                    fi.absoluteFilePath(),
                    "system.posix_acl_default");
                if (!def.ok) note = def.note;
                else if (def.present)
                    defaultEntries =
                        aclEntryRows(def.acl, true);
            }
        }
        m[QStringLiteral("aclEntries")] = entries;
        m[QStringLiteral("hasAcl")] = !entries.isEmpty();
        m[QStringLiteral("aclDefaultEntries")] = defaultEntries;
        m[QStringLiteral("hasDefaultAcl")] =
            !defaultEntries.isEmpty();
        m[QStringLiteral("aclNote")] = note;
    }
    m[QStringLiteral("hidden")] = fi.fileName().startsWith(QLatin1Char('.'));
    if (fi.isDir()) {
        const int n = int(QDir(fi.absoluteFilePath()).entryList(
            QDir::AllEntries | QDir::NoDotAndDotDot).size());
        m[QStringLiteral("items")] = n;
    } else {
        // Inspector "Open with:" row (Finder Get Info grammar).
        m[QStringLiteral("mime")] = mimeOf(fi);
        m[QStringLiteral("defaultApp")] =
            defaultAppName(fi.absoluteFilePath());
    }
    return m;
}
bool FilesModel::setPermissionForRow(int row, const QString& who,
                                     const QString& kind, bool on) {
    if (refuseInArchive(tr("change permissions inside it")))
        return false;
    if (row < 0 || row >= m_entries.size()) {
        emit error(tr("That item is no longer in this folder."));
        return false;
    }
    const QFileInfo fi = m_entries.at(row);
    const QString path = fi.absoluteFilePath();
    if (fi.isSymLink()) {
        emit error(tr("“%1” is an alias — change permissions on the "
                      "item it points to.").arg(fi.fileName()));
        return false;
    }
    struct stat st {};
    const QByteArray raw = QFile::encodeName(path);
    if (::lstat(raw.constData(), &st) != 0) {
        emit error(tr("Could not read permissions for %1: %2")
                       .arg(fi.fileName(),
                            QString::fromLocal8Bit(std::strerror(errno))));
        return false;
    }
    if (st.st_uid != ::getuid() && ::getuid() != 0) {
        emit error(tr("Only the owner can change permissions for %1.")
                       .arg(fi.fileName()));
        return false;
    }
    if (!QStringList{QStringLiteral("owner"), QStringLiteral("group"),
                     QStringLiteral("everyone")}.contains(who)
            || !QStringList{QStringLiteral("read"),
                            QStringLiteral("write"),
                            QStringLiteral("execute")}.contains(kind)) {
        emit error(tr("Unknown permission: %1 / %2.").arg(who, kind));
        return false;
    }
    const int before = int(st.st_mode & 07777);
    const int after = FilePermissions::withBit(before, who, kind, on);
    if (after == before) return true; // already in that state
    if (::chmod(raw.constData(), mode_t(after)) != 0) {
        emit error(tr("Could not change permissions for %1: %2")
                       .arg(fi.fileName(),
                            QString::fromLocal8Bit(std::strerror(errno))));
        return false;
    }
    // Verify, don't trust: re-stat and compare the bit that moved.
    struct stat check {};
    if (::lstat(raw.constData(), &check) != 0
            || int(check.st_mode & 07777) != after) {
        emit error(tr("Permissions for %1 did not change as asked "
                      "(now %2).")
                       .arg(fi.fileName(),
                            FilePermissions::octal(
                                int(check.st_mode & 07777))));
        reload();
        return false;
    }
    emit notice(tr("%1: %2 %3 %4 (%5).")
                    .arg(fi.fileName(), who, kind,
                         on ? tr("on") : tr("off"),
                         FilePermissions::octal(after)));
    reload();
    return true;
}
bool FilesModel::applyAclEdit(int row, const QString& op,
                              const QString& tag, quint32 id,
                              int perms,
                              const QString& description,
                              bool defaultAcl) {
    if (refuseInArchive(tr("change permissions inside it")))
        return false;
    const char* xattrName = defaultAcl
        ? "system.posix_acl_default"
        : "system.posix_acl_access";
    if (row < 0 || row >= m_entries.size()) {
        emit error(tr("That item is no longer in this folder."));
        return false;
    }
    const QFileInfo fi = m_entries.at(row);
    const QString path = fi.absoluteFilePath();
    if (fi.isSymLink()) {
        emit error(tr("“%1” is an alias — change the ACL on the "
                      "item it points to.").arg(fi.fileName()));
        return false;
    }
    if (defaultAcl && !fi.isDir()) {
        emit error(tr("Only folders have a default ACL — %1 "
                      "cannot carry one.").arg(fi.fileName()));
        return false;
    }
    struct stat st {};
    const QByteArray raw = QFile::encodeName(path);
    if (::lstat(raw.constData(), &st) != 0) {
        emit error(tr("Could not read permissions for %1: %2")
                       .arg(fi.fileName(),
                            QString::fromLocal8Bit(
                                std::strerror(errno))));
        return false;
    }
    if (st.st_uid != ::getuid() && ::getuid() != 0) {
        emit error(tr("Only the owner can change the ACL for %1.")
                       .arg(fi.fileName()));
        return false;
    }
    if ((perms & ~7) != 0) {
        emit error(tr("Unknown ACL permissions: %1.").arg(perms));
        return false;
    }
    // A named principal that is already the owner/owning group
    // would duplicate the base entry; point at the row that
    // owns it instead of writing a redundant ACL.
    if (op == QStringLiteral("add")
            && tag == QStringLiteral("named-user")
            && id == quint32(st.st_uid)) {
        emit error(tr("%1 already owns %2 — use the Owner row.")
                       .arg(description, fi.fileName()));
        return false;
    }
    if (op == QStringLiteral("add")
            && tag == QStringLiteral("named-group")
            && id == quint32(st.st_gid)) {
        emit error(tr("%1 is already the owning group of %2 — "
                      "use the Owning group entry.")
                       .arg(description, fi.fileName()));
        return false;
    }
    // Read fresh, transform purely, write once. No xattr yet
    // means the base ACL the mode implies.
    const AclRead read = readAcl(path, xattrName);
    if (!read.ok) {
        emit error(tr("%1 Nothing was changed.").arg(read.note));
        return false;
    }
    const FilePermissions::Acl before = read.present
        ? read.acl
        : FilePermissions::aclFromMode(int(st.st_mode & 0777));
    FilePermissions::Acl after;
    if (op == QStringLiteral("add"))
        after = FilePermissions::withAddedAclEntry(
            before, tag, id, perms);
    else if (op == QStringLiteral("set"))
        after = FilePermissions::withAclEntryPerms(
            before, tag, id, perms, defaultAcl);
    else if (op == QStringLiteral("remove"))
        after = FilePermissions::withoutAclEntry(before, tag, id);
    const QByteArray bytes =
        FilePermissions::serializePosixAcl(after);
    if (!after.valid || bytes.isEmpty()) {
        emit error(tr("That ACL change is not valid for %1. "
                      "Nothing was changed.").arg(fi.fileName()));
        return false;
    }
    // A base default ACL means "no default ACL": remove the
    // xattr instead of storing the mode-implied entries (the
    // kernel would keep them as explicit defaults). The access
    // ACL keeps the setxattr; the kernel drops a base one.
    const bool removeXattr = defaultAcl && !after.extended;
    const int writeRc = removeXattr
        ? ::removexattr(raw.constData(), xattrName)
        : ::setxattr(raw.constData(), xattrName,
                     bytes.constData(), size_t(bytes.size()), 0);
    if (writeRc != 0
            && !(removeXattr && errno == ENODATA)) {
        emit error(tr("Could not change the ACL for %1: %2")
                       .arg(fi.fileName(),
                            QString::fromLocal8Bit(
                                std::strerror(errno))));
        return false;
    }
    // Verify, don't trust: re-read and compare the whole ACL.
    // A base result drops the xattr entirely (ENODATA), which
    // is the same ACL by definition.
    const AclRead check = readAcl(path, xattrName);
    bool verified = check.ok;
    if (verified && after.extended)
        verified = check.present
            && FilePermissions::serializePosixAcl(check.acl)
                   == bytes;
    else if (verified)
        verified = !check.present
            || FilePermissions::serializePosixAcl(check.acl)
                   == bytes;
    if (!verified) {
        emit error(tr("The ACL for %1 did not change as asked.")
                       .arg(fi.fileName()));
        reload();
        return false;
    }
    emit notice(defaultAcl
        ? tr("%1 default ACL: %2.")
              .arg(fi.fileName(), description)
        : tr("%1: %2.").arg(fi.fileName(), description));
    reload();
    return true;
}
bool FilesModel::addAclEntryForRow(int row,
                                   const QString& principalKind,
                                   const QString& name, int perms) {
    return addAclEntry(row, principalKind, name, perms, false);
}
bool FilesModel::addDefaultAclEntryForRow(
        int row, const QString& principalKind,
        const QString& name, int perms) {
    return addAclEntry(row, principalKind, name, perms, true);
}
bool FilesModel::addAclEntry(int row,
                             const QString& principalKind,
                             const QString& name, int perms,
                             bool defaultAcl) {
    const QString trimmed = name.trimmed();
    const bool user = principalKind == QStringLiteral("user");
    if (!user && principalKind != QStringLiteral("group")) {
        emit error(tr("Unknown principal kind: %1.")
                       .arg(principalKind));
        return false;
    }
    if (trimmed.isEmpty()) {
        emit error(tr("Type a %1 name first.")
                       .arg(user ? tr("user") : tr("group")));
        return false;
    }
    quint32 id = 0;
    bool numeric = false;
    const qulonglong parsed = trimmed.toULongLong(&numeric);
    if (numeric) {
        if (parsed > 0xfffffffeULL) {
            emit error(tr("“%1” is not a valid %2 id.")
                           .arg(trimmed,
                                user ? tr("user") : tr("group")));
            return false;
        }
        id = quint32(parsed);
    } else if (user) {
        passwd* pw = ::getpwnam(
            QFile::encodeName(trimmed).constData());
        if (!pw) {
            emit error(tr("No user named “%1” on this computer.")
                           .arg(trimmed));
            return false;
        }
        id = quint32(pw->pw_uid);
    } else {
        struct group* gr = ::getgrnam(
            QFile::encodeName(trimmed).constData());
        if (!gr) {
            emit error(tr("No group named “%1” on this computer.")
                           .arg(trimmed));
            return false;
        }
        id = quint32(gr->gr_gid);
    }
    const QString label = user
        ? tr("Named user %1").arg(trimmed)
        : tr("Named group %1").arg(trimmed);
    return applyAclEdit(
        row, QStringLiteral("add"),
        user ? QStringLiteral("named-user")
             : QStringLiteral("named-group"),
        id, perms,
        tr("%1 granted %2")
            .arg(label, FilePermissions::aclPerms(perms)),
        defaultAcl);
}
static QString aclEditLabel(const QString& tag, int id) {
    FilePermissions::AclEntry probe;
    probe.tag = tag; probe.id = quint32(id); probe.hasId = id >= 0;
    return tag == QStringLiteral("group")
        ? QStringLiteral("Owning group")
        : tag == QStringLiteral("owner")
            ? QStringLiteral("Owner")
        : tag == QStringLiteral("everyone")
            ? QStringLiteral("Everyone")
            : FilePermissions::aclEntryLabel(
                  probe, aclPrincipalName(probe));
}
bool FilesModel::setAclEntryForRow(int row, const QString& tag,
                                   int id, int perms) {
    return applyAclEdit(
        row, QStringLiteral("set"), tag, quint32(id), perms,
        tr("%1 now %2").arg(aclEditLabel(tag, id),
                            FilePermissions::aclPerms(perms)),
        false);
}
bool FilesModel::setDefaultAclEntryForRow(
        int row, const QString& tag, int id, int perms) {
    return applyAclEdit(
        row, QStringLiteral("set"), tag, quint32(id), perms,
        tr("%1 now %2").arg(aclEditLabel(tag, id),
                            FilePermissions::aclPerms(perms)),
        true);
}
bool FilesModel::removeAclEntryForRow(int row, const QString& tag,
                                      int id) {
    return applyAclEdit(
        row, QStringLiteral("remove"), tag, quint32(id), 0,
        tr("%1 removed").arg(aclEditLabel(tag, id)), false);
}
bool FilesModel::removeDefaultAclEntryForRow(
        int row, const QString& tag, int id) {
    return applyAclEdit(
        row, QStringLiteral("remove"), tag, quint32(id), 0,
        tr("%1 removed").arg(aclEditLabel(tag, id)), true);
}
QVariantMap FilesModel::applyPermissionsToEnclosedForRow(
        int row) {
    if (refuseInArchive(tr("change permissions inside it")))
        return {};
    if (row < 0 || row >= m_entries.size()) {
        emit error(tr("That item is no longer in this folder."));
        return QVariantMap();
    }
    const QFileInfo fi = m_entries.at(row);
    const QString path = fi.absoluteFilePath();
    if (fi.isSymLink()) {
        emit error(tr("“%1” is an alias — apply permissions "
                      "from the folder it points to.")
                       .arg(fi.fileName()));
        return QVariantMap();
    }
    if (!fi.isDir()) {
        emit error(tr("Only a folder has enclosed items — "
                      "%1 is not a folder.").arg(fi.fileName()));
        return QVariantMap();
    }
    struct stat st {};
    const QByteArray raw = QFile::encodeName(path);
    if (::lstat(raw.constData(), &st) != 0) {
        emit error(tr("Could not read permissions for %1: %2")
                       .arg(fi.fileName(),
                            QString::fromLocal8Bit(
                                std::strerror(errno))));
        return QVariantMap();
    }
    if (st.st_uid != ::getuid() && ::getuid() != 0) {
        emit error(tr("Only the owner can apply permissions "
                      "from %1.").arg(fi.fileName()));
        return QVariantMap();
    }
    // Source ACLs, read fresh: the access ACL (or the base
    // ACL the mode implies) and the default ACL when one
    // exists. An unreadable ACL stops everything — applying
    // a guess to a whole tree is worse than applying nothing.
    const AclRead accessRead =
        readAcl(path, "system.posix_acl_access");
    if (!accessRead.ok) {
        emit error(tr("%1 Nothing was changed.")
                       .arg(accessRead.note));
        return QVariantMap();
    }
    const FilePermissions::Acl sourceAccess = accessRead.present
        ? accessRead.acl
        : FilePermissions::aclFromMode(int(st.st_mode & 0777));
    const AclRead defaultRead =
        readAcl(path, "system.posix_acl_default");
    if (!defaultRead.ok) {
        emit error(tr("%1 Nothing was changed.")
                       .arg(defaultRead.note));
        return QVariantMap();
    }
    const bool hasDefault = defaultRead.present;
    const QByteArray defaultBytes = hasDefault
        ? FilePermissions::serializePosixAcl(defaultRead.acl)
        : QByteArray();
    if (hasDefault && defaultBytes.isEmpty()) {
        emit error(tr("This folder's default ACL could not be "
                      "understood. Nothing was changed."));
        return QVariantMap();
    }

    // Collect the enclosed tree first (so progress has a
    // total): hidden items included, aliases listed but
    // never descended into, unreadable folders recorded as
    // refusals while their siblings still apply.
    struct Enclosed {
        QString path;
        bool isDir = false;
        bool isSymlink = false;
        quint32 owner = 0;
        int mode = 0;
    };
    QVector<Enclosed> items;
    QVariantList refusals;
    FilePermissions::EnclosedCounts counts;
    auto refuse = [&](const QString& itemPath,
                      const QString& reason) {
        if (refusals.size() < 50) {
            QVariantMap entry;
            entry[QStringLiteral("path")] = itemPath;
            entry[QStringLiteral("reason")] = reason;
            refusals.append(entry);
        }
    };
    if (::access(raw.constData(), R_OK | X_OK) != 0) {
        emit error(tr("Could not open %1 to see its enclosed "
                      "items: %2. Nothing was changed.")
                       .arg(fi.fileName(),
                            QString::fromLocal8Bit(
                                std::strerror(errno))));
        return QVariantMap();
    }
    QSet<QString> unreadable;
    QStringList stack{path};
    while (!stack.isEmpty()) {
        const QString dirPath = stack.takeLast();
        const QByteArray dirRaw = QFile::encodeName(dirPath);
        if (::access(dirRaw.constData(), R_OK | X_OK) != 0) {
            // Counted once, as that folder's failure, in the
            // apply loop below; its contents stay unknown.
            unreadable.insert(dirPath);
            refuse(dirPath,
                   tr("folder could not be opened, so its "
                      "contents were left alone: %1")
                       .arg(QString::fromLocal8Bit(
                           std::strerror(errno))));
            continue;
        }
        const QFileInfoList children =
            QDir(dirPath).entryInfoList(
                QDir::AllEntries | QDir::Hidden
                | QDir::NoDotAndDotDot,
                QDir::Name | QDir::DirsFirst);
        // Push subfolders reversed so the walk (and the
        // refusal order) reads top-down by name.
        QStringList subdirs;
        for (const QFileInfo& child : children) {
            Enclosed item;
            item.path = child.absoluteFilePath();
            item.isSymlink = child.isSymLink();
            item.isDir = !item.isSymlink && child.isDir();
            struct stat cst {};
            if (::lstat(QFile::encodeName(item.path).constData(),
                        &cst) == 0) {
                item.owner = quint32(cst.st_uid);
                item.mode = int(cst.st_mode & 07777);
            }
            items.append(item);
            if (item.isDir) subdirs.append(item.path);
        }
        for (int i = int(subdirs.size()) - 1; i >= 0; --i)
            stack.append(subdirs.at(i));
    }

    const int total = int(items.size());
    const quint32 euid = quint32(::getuid());
    int done = 0;
    for (const Enclosed& item : items) {
        ++done;
        if (done % 32 == 0 || done == total) {
            emit applyEnclosedProgress(
                done, total,
                FilePermissions::enclosedProgressText(done,
                                                      total));
            // Let the progress text paint without letting a
            // click re-enter the model mid-walk.
            if (done % 128 == 0)
                QCoreApplication::processEvents(
                    QEventLoop::ExcludeUserInputEvents);
        }
        if (unreadable.contains(item.path)) {
            ++counts.failed;
            continue;
        }
        switch (FilePermissions::enclosedDecision(
                    item.isSymlink, item.owner, euid)) {
        case FilePermissions::EnclosedDecision::SkipSymlink:
            ++counts.skippedSymlinks;
            continue;
        case FilePermissions::EnclosedDecision::SkipNotOwned:
            ++counts.skippedNotOwned;
            refuse(item.path,
                   tr("not owned by you — left alone"));
            continue;
        case FilePermissions::EnclosedDecision::Apply:
            break;
        }
        const FilePermissions::Acl wanted =
            FilePermissions::enclosedAccessAcl(
                sourceAccess, item.isDir, item.mode);
        const QByteArray bytes =
            FilePermissions::serializePosixAcl(wanted);
        const QByteArray itemRaw = QFile::encodeName(item.path);
        bool ok = !bytes.isEmpty()
            && ::setxattr(itemRaw.constData(),
                          "system.posix_acl_access",
                          bytes.constData(),
                          size_t(bytes.size()), 0) == 0;
        QString why;
        if (!ok)
            why = bytes.isEmpty()
                ? tr("the folder's ACL is not valid")
                : QString::fromLocal8Bit(std::strerror(errno));
        if (ok && item.isDir) {
            // Subfolders match the folder's default ACL,
            // including having none.
            const int rc = hasDefault
                ? ::setxattr(itemRaw.constData(),
                             "system.posix_acl_default",
                             defaultBytes.constData(),
                             size_t(defaultBytes.size()), 0)
                : ::removexattr(itemRaw.constData(),
                                "system.posix_acl_default");
            if (rc != 0 && (hasDefault || errno != ENODATA)) {
                ok = false;
                why = tr("access ACL applied, but the "
                         "default ACL failed: %1")
                          .arg(QString::fromLocal8Bit(
                              std::strerror(errno)));
            }
        }
        if (ok) {
            // Verify, don't trust: re-read and compare. A
            // base result drops the xattr (ENODATA), which
            // is the same ACL by definition.
            const AclRead check =
                readAcl(item.path, "system.posix_acl_access");
            ok = check.ok
                && (wanted.extended
                        ? check.present
                              && FilePermissions::
                                     serializePosixAcl(
                                         check.acl)
                                     == bytes
                        : !check.present
                              || FilePermissions::
                                     serializePosixAcl(
                                         check.acl)
                                     == bytes);
            if (!ok)
                why = tr("permissions did not change as asked");
        }
        if (ok) {
            ++counts.applied;
            if (item.isDir) ++counts.folders;
            else ++counts.files;
        } else {
            ++counts.failed;
            refuse(item.path, why);
        }
    }

    const QString summary = FilePermissions::enclosedSummaryText(
        fi.fileName(), counts);
    QVariantMap result;
    result[QStringLiteral("applied")] = counts.applied;
    result[QStringLiteral("folders")] = counts.folders;
    result[QStringLiteral("files")] = counts.files;
    result[QStringLiteral("skippedSymlinks")] =
        counts.skippedSymlinks;
    result[QStringLiteral("skippedNotOwned")] =
        counts.skippedNotOwned;
    result[QStringLiteral("failed")] = counts.failed;
    result[QStringLiteral("total")] = total;
    result[QStringLiteral("refusals")] = refusals;
    result[QStringLiteral("summary")] = summary;
    if (counts.failed > 0) {
        QString first;
        if (!refusals.isEmpty()) {
            const QVariantMap entry =
                refusals.first().toMap();
            first = tr(" First: %1 — %2.")
                        .arg(entry.value(QStringLiteral("path"))
                                 .toString(),
                             entry.value(
                                      QStringLiteral("reason"))
                                 .toString());
        }
        emit error(summary + first);
    } else {
        emit notice(summary);
    }
    reload();
    return result;
}
QString FilesModel::previewText(const QString& path) const {
    QString archive, inner;
    if (splitArchivePath(path, &archive, &inner)
        && !inner.isEmpty()) {
        const ArchiveBrowse::Listing listing =
            archive == m_archivePath
                ? ArchiveBrowse::Listing{true, QString(),
                                         m_archiveAll,
                                         m_archiveTruncated, 0}
                : listingFor(archive);
        if (!listing.ok) return {};
        for (const ArchiveBrowse::Entry& e : listing.entries) {
            if (e.path != inner || e.isDir) continue;
            const ArchiveBrowse::Extracted got =
                ArchiveBrowse::extractEntry(archive, e, 65536);
            if (!got.ok || got.data.contains('\0')) return {};
            return QString::fromUtf8(got.data);
        }
        return {};
    }
    // Regular files only (see isImageEntry): opening a FIFO/device
    // symlink here blocks the UI thread in open() forever.
    if (!QFileInfo(path).isFile()) return {};
    // Documents (PDF/Office/ODF/EPUB/archive listing): Space
    // Quick Look shows the same DocView reading view the
    // system Preview handler opens full-window; malformed
    // files show the exact error instead of a bare icon.
    if (DocView::isDocumentPath(path)) {
        const QString suffix = QFileInfo(path).suffix().toLower();
        static const QSet<QString> plain = {
            QStringLiteral("txt"), QStringLiteral("md"),
            QStringLiteral("markdown"), QStringLiteral("csv"),
            QStringLiteral("tsv"), QStringLiteral("json"),
            QStringLiteral("log")};
        if (!plain.contains(suffix)) {
            const DocView::Document doc = DocView::load(path);
            if (doc.kind == QStringLiteral("image")) return {};
            return DocView::plainText(doc);
        }
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray head = f.read(65536);
    if (head.contains('\0')) return {};
    return QString::fromUtf8(head);
}
QString FilesModel::selectionSummary(const QVariantList& rows) const {
    qint64 bytes = 0; int files = 0;
    for (const QVariant& v : rows) {
        const int r = v.toInt();
        if (r < 0 || r >= m_entries.size()) continue;
        const ArchiveBrowse::Entry* ve = virtualFor(m_entries.at(r));
        if (ve) {
            if (!ve->isDir) { bytes += ve->size; files++; }
        } else if (!m_entries.at(r).isDir()) {
            bytes += m_entries.at(r).size(); files++;
        }
    }
    if (files == 0) return QString();
    return QLocale().formattedDataSize(bytes);
}
// Breadcrumb crumbs (alternating label,path) with machine
// prefixes collapsed the Finder way: Home for the home subtree,
// the volume name for a removable mount, "Temporary Items" for
// /tmp -- never Computer > mnt > work or Computer > home > user.
static QStringList crumbsForPath(const QString& absPath) {
    const QString clean = QDir::cleanPath(absPath);
    const QString home = QDir::homePath();
    QStringList out;
    QString rest = clean;
    auto under = [&clean](const QString& prefix) {
        return clean == prefix
            || clean.startsWith(prefix + QLatin1Char('/'));
    };
    if (clean == QStringLiteral("/")) {
        out << QStringLiteral("Computer") << clean;
        return out;
    }
    if (under(home)) {
        out << QStringLiteral("Home") << home;
        rest = clean.mid(home.size());
    } else {
        static const QStringList volRoots = {
            QStringLiteral("/run/media"), QStringLiteral("/media"),
            QStringLiteral("/mnt")};
        bool collapsed = false;
        for (const QString& vr : volRoots) {
            if (!clean.startsWith(vr + QLatin1Char('/'))) continue;
            const QStringList segs = clean.mid(vr.size() + 1)
                .split(QLatin1Char('/'), Qt::SkipEmptyParts);
            if (segs.isEmpty()) break;
            // /run/media/<user>/<volume>: volume is segment 2.
            const int volSeg = vr == QStringLiteral("/run/media")
                                   && segs.size() > 1 ? 1 : 0;
            QString mount = vr;
            for (int i = 0; i <= volSeg; ++i)
                mount += QLatin1Char('/') + segs.at(i);
            QString label = segs.at(volSeg);
            if (!label.isEmpty()) label[0] = label.at(0).toUpper();
            out << label << mount;
            rest = clean.mid(mount.size());
            collapsed = true;
            break;
        }
        if (!collapsed && under(QStringLiteral("/tmp"))) {
            out << QStringLiteral("Temporary Items")
                << QStringLiteral("/tmp");
            rest = clean.mid(4);
        } else if (!collapsed) {
            out << QStringLiteral("Computer") << QStringLiteral("/");
            rest = clean;
        }
    }
    QString acc = out.last();
    if (acc == QStringLiteral("/")) acc.clear();
    for (const QString& seg :
         rest.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        acc += QLatin1Char('/') + seg;
        out << seg << acc;
    }
    return out;
}
QStringList FilesModel::pathParts() const {
    if (inArchive()) {
        QStringList out = archiveBaseCrumbs(m_archivePath);
        QString joined;
        for (const QString& seg :
             m_archiveInner.split(QLatin1Char('/'),
                                  Qt::SkipEmptyParts)) {
            joined = joined.isEmpty()
                ? seg : joined + QLatin1Char('/') + seg;
            out << seg
                << m_archivePath + QLatin1Char('/') + joined;
        }
        return out;
    }
    return crumbsForPath(m_dir.absolutePath());
}

// --- Tags (xattr user.glass.tags + verified index) -------------------------
QStringList FilesModel::readTags(const QString& path) {
    return TagScan::readTags(path); // one definition of the xattr read
}
QStringList FilesModel::tagsForPath(const QString& path) const {
    QString archive, inner;
    if (splitArchivePath(path, &archive, &inner)
        && !inner.isEmpty())
        return {}; // tags live in xattrs; entries have none
    return readTags(path);
}
bool FilesModel::setTagsForPath(const QString& path, const QStringList& tags) {
    QString archive, inner;
    if (splitArchivePath(path, &archive, &inner)
        && !inner.isEmpty()) {
        emit error(tr("Archives are read-only in Files — extract "
                      "%1 first to tag its contents.")
                       .arg(QFileInfo(archive).fileName()));
        return false;
    }
    QStringList clean;
    for (const QString& t : tags) {
        // Commas are the storage separator; strip rather than corrupt.
        const QString c = t.trimmed().remove(QLatin1Char(','));
        if (!c.isEmpty() && !clean.contains(c)) clean.append(c);
    }
    const QByteArray p = QFile::encodeName(path);
    bool ok = false;
    if (clean.isEmpty()) {
        ok = ::removexattr(p.constData(), kTagXattr) == 0 || errno == ENODATA;
    } else {
        const QByteArray value = clean.join(QLatin1Char(',')).toUtf8();
        ok = ::setxattr(p.constData(), kTagXattr, value.constData(),
                        size_t(value.size()), 0) == 0;
    }
    if (!ok) {
        emit error(tr("Could not save tags on %1: %2. This filesystem may "
                      "not support extended attributes.")
                       .arg(QFileInfo(path).fileName(),
                            QString::fromLocal8Bit(std::strerror(errno))));
        return false;
    }
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-files"));
    QStringList indexed = s.value(QStringLiteral("taggedPaths")).toStringList();
    if (clean.isEmpty()) indexed.removeAll(path);
    else if (!indexed.contains(path)) indexed.append(path);
    s.setValue(QStringLiteral("taggedPaths"), indexed);
    rebuildTagIndexAll();
    for (FilesModel* other : allInstances()) {
        other->m_tagGroupCache.remove(path); // its group may move
        if (other == this || other->m_entries.isEmpty()) continue;
        if (!other->m_tagFilter.isEmpty()
            || other->m_special == QStringLiteral("saved"))
            other->reload(); // tag/saved-search membership may change
        else if (other->m_groupBy == QStringLiteral("tags"))
            other->resortInPlace(); // group order follows the edit
        else emit other->dataChanged(other->index(0),
                                     other->index(int(other->m_entries.size()) - 1),
                                     {TagsRole});
    }
    if (!m_tagFilter.isEmpty()
        || m_special == QStringLiteral("saved")) {
        reload(); // tag/saved-search membership may have changed
    } else if (m_groupBy == QStringLiteral("tags")) {
        // Reorder in place (Recents included): a full reload would
        // reset the selection and close the inspector mid-edit,
        // while leaving the order stale would repeat group headers.
        resortInPlace();
    } else if (!m_entries.isEmpty()) {
        // Refresh tag dots in place; a full reload would reset the
        // selection and close the inspector mid-edit.
        emit dataChanged(index(0), index(int(m_entries.size()) - 1),
                         {TagsRole});
    }
    return true;
}
QStringList FilesModel::tagsForRow(int row) const {
    if (row < 0 || row >= m_entries.size()) return {};
    return readTags(m_entries.at(row).absoluteFilePath());
}
bool FilesModel::setTagsForRow(int row, const QStringList& tags) {
    if (row < 0 || row >= m_entries.size()) return false;
    return setTagsForPath(m_entries.at(row).absoluteFilePath(), tags);
}
void FilesModel::showTag(const QString& tag) {
    leaveArchive();
    // One virtual view at a time: a tag list replaces Recents / a
    // saved search instead of silently stacking under it.
    m_tagFilter = tag;
    m_special.clear(); m_activeSavedSearch.clear();
    reload();
}
void FilesModel::clearTag() {
    // Leaves any virtual view (tag list or saved search) for the
    // folder underneath — the Columns button relies on this, as
    // Miller columns need a real folder.
    if (m_tagFilter.isEmpty()
        && m_special != QStringLiteral("saved")) return;
    m_tagFilter.clear();
    if (m_special == QStringLiteral("saved")) {
        m_special.clear(); m_activeSavedSearch.clear();
    }
    reload();
}
QVariantList FilesModel::savedSearches() const {
    QVariantList out;
    for (const SavedSearch::Criteria& c : loadSavedSearches())
        out.append(savedSearchMap(c));
    return out;
}
QVariantMap FilesModel::savedSearch(const QString& name) const {
    for (const SavedSearch::Criteria& c : loadSavedSearches())
        if (c.name.compare(name, Qt::CaseInsensitive) == 0)
            return savedSearchMap(c);
    return {};
}
void FilesModel::savedSearchesChangedAll(const QString& affectedName) {
    for (FilesModel* m : allInstances()) {
        emit m->savedSearchesChanged();
        if (m->m_special == QStringLiteral("saved")
            && m->m_activeSavedSearch.compare(affectedName,
                                              Qt::CaseInsensitive) == 0)
            // Edited: re-run with the new criteria (and follow a
            // rename). Deleted: reload() finds nothing and falls
            // back to the folder.
            m->reload();
    }
}
bool FilesModel::saveSearch(const QString& name, const QString& query,
                            const QString& kind, int modifiedDays,
                            double minSizeBytes, const QString& tag,
                            bool recursive) {
    if (inArchive()) {
        emit error(tr("Open a folder first — a saved search "
                      "cannot search inside %1.").arg(archiveName()));
        return false;
    }
    if (!m_tagFilter.isEmpty() || !m_special.isEmpty()) {
        emit error(tr("Open a folder first — a saved search needs a "
                      "folder to search in."));
        return false;
    }
    SavedSearch::Criteria c;
    c.name = name; c.scope = m_dir.absolutePath(); c.query = query;
    c.kind = kind; c.modifiedDays = modifiedDays;
    c.minSizeBytes = qint64(minSizeBytes); c.tag = tag;
    c.recursive = recursive;
    QString problem;
    if (!SavedSearch::sanitize(&c, &problem)) {
        emit error(problem); return false;
    }
    QList<SavedSearch::Criteria> list = loadSavedSearches();
    for (const SavedSearch::Criteria& existing : list) {
        if (existing.name.compare(c.name, Qt::CaseInsensitive) == 0) {
            emit error(tr("A saved search named “%1” already exists. "
                          "Edit it from the sidebar, or choose "
                          "another name.").arg(existing.name));
            return false;
        }
    }
    list.append(c);
    storeSavedSearches(list);
    savedSearchesChangedAll(c.name);
    emit notice(tr("Saved search “%1” added to the sidebar.").arg(c.name));
    return true;
}
bool FilesModel::updateSavedSearch(const QString& oldName,
                                   const QString& name,
                                   const QString& query,
                                   const QString& kind, int modifiedDays,
                                   double minSizeBytes, const QString& tag,
                                   bool recursive) {
    QList<SavedSearch::Criteria> list = loadSavedSearches();
    int at = -1;
    for (int i = 0; i < list.size(); ++i)
        if (list.at(i).name.compare(oldName, Qt::CaseInsensitive) == 0)
            at = i;
    if (at < 0) {
        emit error(tr("That saved search no longer exists: %1").arg(oldName));
        return false;
    }
    SavedSearch::Criteria c = list.at(at); // scope is kept
    c.name = name; c.query = query; c.kind = kind;
    c.modifiedDays = modifiedDays;
    c.minSizeBytes = qint64(minSizeBytes); c.tag = tag;
    c.recursive = recursive;
    QString problem;
    if (!SavedSearch::sanitize(&c, &problem)) {
        emit error(problem); return false;
    }
    for (int i = 0; i < list.size(); ++i) {
        if (i != at
            && list.at(i).name.compare(c.name, Qt::CaseInsensitive) == 0) {
            emit error(tr("A saved search named “%1” already exists.")
                           .arg(list.at(i).name));
            return false;
        }
    }
    list[at] = c;
    storeSavedSearches(list);
    // A pane showing it under the old name follows the rename.
    for (FilesModel* m : allInstances())
        if (m->m_special == QStringLiteral("saved")
            && m->m_activeSavedSearch.compare(oldName,
                                              Qt::CaseInsensitive) == 0)
            m->m_activeSavedSearch = c.name;
    savedSearchesChangedAll(c.name);
    emit notice(tr("Saved search “%1” updated.").arg(c.name));
    return true;
}
bool FilesModel::deleteSavedSearch(const QString& name) {
    QList<SavedSearch::Criteria> list = loadSavedSearches();
    QString removed;
    for (int i = 0; i < list.size(); ++i) {
        if (list.at(i).name.compare(name, Qt::CaseInsensitive) == 0) {
            removed = list.at(i).name;
            list.removeAt(i);
            break;
        }
    }
    if (removed.isEmpty()) {
        emit error(tr("That saved search no longer exists: %1").arg(name));
        return false;
    }
    storeSavedSearches(list);
    savedSearchesChangedAll(removed);
    emit notice(tr("Saved search “%1” removed. No files were "
                   "deleted.").arg(removed));
    return true;
}
bool FilesModel::showSavedSearch(const QString& name) {
    for (const SavedSearch::Criteria& c : loadSavedSearches()) {
        if (c.name.compare(name, Qt::CaseInsensitive) != 0) continue;
        if (!QDir(c.scope).exists()) {
            emit error(tr("The folder “%1” searches in no longer "
                          "exists: %2").arg(c.name, c.scope));
            return false;
        }
        // The scope becomes the pane's folder underneath, so Back /
        // Go Up / clearing the view lands in the searched folder.
        if (m_tagFilter.isEmpty() && m_special.isEmpty()
            && c.scope != m_dir.absolutePath()) {
            m_back.append(m_dir.absolutePath()); trimHistory();
            m_forward.clear();
        }
        leaveArchive();
        m_dir = QDir(c.scope);
        m_tagFilter.clear();
        m_special = QStringLiteral("saved");
        m_activeSavedSearch = c.name;
        reload();
        return true;
    }
    emit error(tr("That saved search no longer exists: %1").arg(name));
    return false;
}
void FilesModel::rebuildTagIndex() {
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-files"));
    const QStringList indexed =
        s.value(QStringLiteral("taggedPaths")).toStringList();
    QStringList kept;
    QSet<QString> tagSet;
    for (const QString& p : indexed) {
        if (!QFileInfo::exists(p)) continue; // prune vanished files
        const QStringList tags = readTags(p);
        if (tags.isEmpty()) continue;        // xattr is the truth
        kept.append(p);
        for (const QString& t : tags) tagSet.insert(t);
    }
    if (kept != indexed) s.setValue(QStringLiteral("taggedPaths"), kept);
    QStringList all(tagSet.constBegin(), tagSet.constEnd());
    std::sort(all.begin(), all.end(),
              [](const QString& a, const QString& b) {
                  return a.toLower() < b.toLower();
              });
    m_allTags = all;
    emit tagsChanged();
}
bool FilesModel::tagScanRunning() const { return tagScanActive().load(); }
bool FilesModel::findTagsOnThisComputer() {
    bool expected = false;
    if (!tagScanActive().compare_exchange_strong(expected, true)) {
        emit notice(tr("Already searching for tags…"));
        return false;
    }
    // Scope, stated in the completion notice: home + mounted
    // volumes. The root filesystem is not walked — system folders
    // cannot carry user tags, and a 200,000-item cap spent in /usr
    // would crowd out the files that can.
    QStringList roots{QDir::homePath()};
    for (const QVariant& v : volumes()) {
        const QString mount = v.toMap().value(QStringLiteral("mount"))
                                  .toString();
        if (mount.startsWith(QStringLiteral("/media/"))
            || mount.startsWith(QStringLiteral("/mnt/"))
            || mount.startsWith(QStringLiteral("/run/media/")))
            roots.append(mount);
    }
    TagScan::Options options;
    // Trash (so trashed tagged items stay gone) and the cache
    // (huge, and nothing user-tagged lives there by intent).
    const QString trashFiles = standardPath(QStringLiteral("trash"));
    if (!trashFiles.isEmpty())
        options.excludeDirs.append(
            QFileInfo(trashFiles).absolutePath());
    options.excludeDirs.append(QDir::homePath()
                               + QStringLiteral("/.cache"));

    auto cancel = std::make_shared<std::atomic<bool>>(false);
    tagScanCancelFlag() = cancel;
    for (FilesModel* m : allInstances())
        emit m->tagScanRunningChanged();
    emit notice(tr("Searching your home folder and mounted volumes "
                   "for tagged items…"));
    QPointer<FilesModel> self(this);
    QThread* worker = QThread::create([self, roots, options, cancel]() {
        const TagScan::Result r = TagScan::scan(
            roots, options, [cancel]() { return cancel->load(); });
        // Merge on the UI thread, via the originating pane when it
        // survives, else any pane; the app object is the queued
        // context so delivery works even if that pane closed.
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [self, r]() {
                FilesModel* target = self.data();
                if (!target && !allInstances().isEmpty())
                    target = allInstances().first();
                if (target)
                    target->finishTagScan(r.taggedPaths, r.truncated,
                                          r.cancelled, r.unreadableDirs,
                                          r.missingRoots);
                else
                    tagScanActive().store(false);
            },
            Qt::QueuedConnection);
    });
    connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
    return true;
}
void FilesModel::cancelTagScan() {
    if (tagScanCancelFlag()) tagScanCancelFlag()->store(true);
}
void FilesModel::finishTagScan(const QStringList& found, bool truncated,
                               bool cancelled, int unreadableDirs,
                               const QStringList& missingRoots) {
    tagScanActive().store(false);
    tagScanCancelFlag().reset();
    // Union only: a scan that was capped, cancelled, or pointed at
    // an unmounted volume must never prune tags already known.
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-files"));
    QStringList indexed =
        s.value(QStringLiteral("taggedPaths")).toStringList();
    int added = 0;
    for (const QString& p : found) {
        if (!indexed.contains(p)) { indexed.append(p); ++added; }
    }
    if (added > 0) s.setValue(QStringLiteral("taggedPaths"), indexed);
    rebuildTagIndexAll();
    for (FilesModel* m : allInstances()) {
        emit m->tagScanRunningChanged();
        // Externally tagged items may sit in a listed folder: a
        // pane grouped by tags re-reads and re-orders in place.
        m->m_tagGroupCache.clear();
        if (!m->m_tagFilter.isEmpty()) m->reload();
        else if (m->m_groupBy == QStringLiteral("tags"))
            m->resortInPlace();
    }
    QString message;
    if (cancelled)
        message = tr("Tag search stopped. %n tagged item(s) found, "
                     "%1 newly added to the sidebar.", "",
                     int(found.size())).arg(added);
    else if (found.isEmpty())
        message = tr("No tagged items found in your home folder or "
                     "mounted volumes.");
    else
        message = tr("Found %n tagged item(s) in your home folder "
                     "and mounted volumes; %1 newly added to the "
                     "sidebar.", "", int(found.size())).arg(added);
    if (truncated)
        message += tr(" The search stopped at its limit, so some "
                      "tagged items may still be missing.");
    if (unreadableDirs > 0)
        message += tr(" %n folder(s) could not be read.", "",
                      unreadableDirs);
    if (!missingRoots.isEmpty())
        message += tr(" Not searched (missing): %1.")
                       .arg(missingRoots.join(QStringLiteral(", ")));
    emit notice(message);
    emit tagScanFinished(int(found.size()), added, truncated);
}

// --- Team-2 completeness: volumes, archives, batch rename, trash
// lifecycle, undo journal, checksum, terminal handoff. -------------
void FilesModel::pushUndo(const QString& label, const QStringList& from,
                          const QStringList& to) {
    s_undo.append({label, from, to});
    while (s_undo.size() > 20) s_undo.removeFirst();
    emitUndoChangedAll();
}
bool FilesModel::undoLast() {
    if (s_undo.isEmpty()) return false;
    const UndoEntry e = s_undo.takeLast();
    emitUndoChangedAll();
    QStringList failedFrom, failedTo, failedNames, renamedAs;
    const QString trashFiles = cleanAbs(standardPath(QStringLiteral("trash")));
    for (int i = e.to.size() - 1; i >= 0; --i) {
        const QString cur = e.to.at(i), orig = e.from.value(i);
        // Undo must never move/trash a protected root away
        // (e.g. an entry recorded before this guard existed).
        if (PathSafety::isProtected(cur)) {
            failedFrom.append(orig); failedTo.append(cur);
            failedNames.append(QFileInfo(cur).fileName());
            continue;
        }
        if (!lexists(cur)) {
            failedFrom.append(orig); failedTo.append(cur);
            failedNames.append(QFileInfo(cur).fileName());
            continue;
        }
        if (orig.isEmpty()) { // created item: trash it, never hard-delete
            if (!QFile::moveToTrash(cur)) {
                failedFrom.append(orig); failedTo.append(cur);
                failedNames.append(QFileInfo(cur).fileName());
            } else removeFromTagIndex(cur);
            continue;
        }
        QDir().mkpath(QFileInfo(orig).absolutePath());
        const bool realDir = QFileInfo(cur).isDir() && !QFileInfo(cur).isSymLink();
        const QString dst = lexists(orig)
            ? uniquePathIn(QFileInfo(orig).absolutePath(),
                           QFileInfo(orig).fileName(), realDir) : orig;
        bool restored = QFile::rename(cur, dst);
        if (!restored) {
            // Cross-volume move undo: copy back, then remove.
            QStringList tagged;
            const bool copied = copyRecursively(cur, dst, &tagged);
            restored = copied && (realDir ? QDir(cur).removeRecursively()
                                          : QFile::remove(cur));
            if (copied && !restored) addToTagIndex(tagged);
        }
        if (!restored) {
            failedFrom.append(orig); failedTo.append(cur);
            failedNames.append(QFileInfo(cur).fileName());
            continue;
        }
        if (dst != orig) renamedAs.append(QFileInfo(dst).fileName());
        retargetTagIndex(cur, dst);
        if (cleanAbs(QFileInfo(cur).absolutePath()) == trashFiles)
            QFile::remove(QFileInfo(trashFiles).absolutePath()
                          + QStringLiteral("/info/")
                          + QFileInfo(cur).fileName()
                          + QStringLiteral(".trashinfo"));
    }
    if (!failedTo.isEmpty()) {
        // Keep the unrestored remainder undoable instead of dropping
        // the whole entry after a partial failure.
        QStringList rf, rt;
        for (int i = failedTo.size() - 1; i >= 0; --i) {
            rf.append(failedFrom.at(i)); rt.append(failedTo.at(i));
        }
        s_undo.append({e.label, rf, rt});
        emitUndoChangedAll();
        emit error(tr("Undo %1 could not restore: %2.")
                       .arg(e.label, failedNames.join(QStringLiteral(", "))));
    } else if (!renamedAs.isEmpty()) {
        emit notice(tr("Undid %1. Restored as %2 because the original "
                       "name was taken.")
                        .arg(e.label, renamedAs.join(QStringLiteral(", "))));
    } else {
        emit notice(tr("Undid %1.").arg(e.label));
    }
    rebuildTagIndexAll();
    reload(); return failedTo.isEmpty();
}
bool FilesModel::inTrash() const {
    return !inArchive() && m_tagFilter.isEmpty() && m_special.isEmpty()
        && m_dir.absolutePath() == standardPath(QStringLiteral("trash"));
}
QVariantList FilesModel::volumes() const {
    // Finder Locations grammar: the internal disk plus real
    // removable volumes (USB/SD/network mounts the system puts in
    // /media or /run/media).
    // Never every mount: tmpfs, /proc, /sys, bind mounts and dev
    // shares (virtiofs/9p under /mnt in a VM) are not places a
    // person chose, and listing them leaks machine plumbing
    // ("Repo", "Icons", "Work", /tmp) into the sidebar.
    static const QSet<QString> pseudoFs = {
        QStringLiteral("tmpfs"), QStringLiteral("ramfs"),
        QStringLiteral("proc"), QStringLiteral("sysfs"),
        QStringLiteral("devtmpfs"), QStringLiteral("devpts"),
        QStringLiteral("cgroup"), QStringLiteral("cgroup2"),
        QStringLiteral("overlay"), QStringLiteral("squashfs"),
        QStringLiteral("mqueue"), QStringLiteral("debugfs"),
        QStringLiteral("tracefs"), QStringLiteral("securityfs"),
        QStringLiteral("pstore"), QStringLiteral("bpf"),
        QStringLiteral("configfs"), QStringLiteral("fusectl"),
        QStringLiteral("hugetlbfs"), QStringLiteral("autofs"),
        QStringLiteral("9p"), QStringLiteral("virtiofs"),
        QStringLiteral("fuse.portal"), QStringLiteral("fuse.gvfsd-fuse")};
    QVariantList out;
    QSet<QString> seenMounts;
    for (const QStorageInfo& v : QStorageInfo::mountedVolumes()) {
        if (!v.isValid() || !v.isReady()) continue;
        const QString root = QDir::cleanPath(v.rootPath());
        if (!QFileInfo(root).isDir()) continue; // bind-mounted files
        if (seenMounts.contains(root)) continue;
        const QString device = QString::fromLocal8Bit(v.device());
        const QString fs = QString::fromLocal8Bit(v.fileSystemType());
        const bool removableArea =
            root.startsWith(QStringLiteral("/media/"))
            || root.startsWith(QStringLiteral("/run/media/"));
        if (!v.isRoot() && !removableArea) continue;
        if (!v.isRoot() && pseudoFs.contains(fs)) continue;
        seenMounts.insert(root);
        QString name = v.displayName().trimmed();
        if (name.isEmpty() || name.startsWith(QLatin1Char('/'))
            || name == root)
            name = v.isRoot() ? tr("Vision OS")
                   : QFileInfo(root).fileName();
        if (!v.isRoot() && !name.isEmpty())
            name[0] = name.at(0).toUpper();
        QVariantMap m;
        m[QStringLiteral("name")] = name;
        m[QStringLiteral("mount")] = root;
        m[QStringLiteral("device")] = device;
        m[QStringLiteral("total")] = QLocale().formattedDataSize(v.bytesTotal());
        m[QStringLiteral("avail")] = QLocale().formattedDataSize(v.bytesAvailable());
        m[QStringLiteral("ejectable")] = removableArea;
        out.append(m);
    }
    return out;
}
// trustedToolExe/trustedLaunchEnv: top of file (batch56).
static QString trustedUdisksctl() {
    return trustedToolExe(QStringLiteral("udisksctl"));
}
bool FilesModel::ejectVolume(const QString& device) {
    const QString exe = trustedUdisksctl();
    if (exe.isEmpty()) {
        emit error(tr("Eject is not available on this system.")); return false;
    }
    const DrainedRun run = runToolDrained(
        exe, {QStringLiteral("unmount"),
              QStringLiteral("--block-device"), device},
        15000, 65536, {}, true);
    QString volName = tr("the disk");
    for (const QVariant& v : volumes())
        if (v.toMap().value(QStringLiteral("device")).toString() == device)
            volName = v.toMap().value(QStringLiteral("name")).toString();
    if (!run.finished) {
        emit error(tr("Ejecting \u201c%1\u201d timed out.").arg(volName));
        return false;
    }
    if (run.exitCode != 0) {
        emit error(tr("\u201c%1\u201d could not be ejected. "
                      "Close any files open from it and try again.")
                       .arg(volName));
        return false;
    }
    emit notice(tr("Ejected \u201c%1\u201d.").arg(volName));
    reload(); return true;
}
static quint32 crc32Of(const QByteArray& data) {
    static quint32 table[256]; static bool ready = false;
    if (!ready) { for (quint32 i = 0; i < 256; ++i) { quint32 c = i;
        for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        table[i] = c; } ready = true; }
    quint32 crc = 0xFFFFFFFFu;
    for (char ch : data) crc = table[(crc ^ uchar(ch)) & 0xFF] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
}
bool FilesModel::compressPaths(const QStringList& paths) {
    return compressPathsAs(paths, QString());
}
bool FilesModel::compressPathsAs(const QStringList& paths,
                                 const QString& archiveName) {
    QString archiveOf;
    if (anyArchiveEntry(paths, &archiveOf)) {
        emit error(tr("Archives are read-only in Files — extract "
                      "%1 first to compress its contents.")
                       .arg(QFileInfo(archiveOf).fileName()));
        return false;
    }
    if (paths.isEmpty()) return false;
    struct Entry { QString arc; QByteArray data; bool dir = false; };
    QList<Entry> entries;
    QSet<QString> usedArcNames;
    for (const QString& pth : filterDescendants(paths)) {
        const QFileInfo fi(pth);
        if (!fi.exists() && !fi.isSymLink()) continue;
        // Same-named items from different folders (tag/search
        // selections) must not collide inside the archive, where
        // extraction would silently overwrite one with the other.
        QString arcName = fi.fileName();
        if (usedArcNames.contains(arcName)) {
            const int dot = (fi.isDir() && !fi.isSymLink())
                ? -1 : arcName.lastIndexOf(QLatin1Char('.'));
            const QString stem = dot > 0 ? arcName.left(dot) : arcName;
            const QString ext = dot > 0 ? arcName.mid(dot) : QString();
            int n = 2;
            while (usedArcNames.contains(
                       QStringLiteral("%1 %2%3").arg(stem).arg(n).arg(ext)))
                ++n;
            arcName = QStringLiteral("%1 %2%3").arg(stem).arg(n).arg(ext);
        }
        usedArcNames.insert(arcName);
        if (!fi.isDir()) {
            if (!fi.isFile()) {
                emit error(tr("Could not read %1.").arg(fi.fileName())); return false;
            }
            QFile f(pth);
            if (!f.open(QIODevice::ReadOnly)) {
                emit error(tr("Could not read %1.").arg(fi.fileName())); return false;
            }
            entries.append({arcName, f.readAll(), false});
        } else {
            entries.append({arcName + QLatin1Char('/'), {}, true});
            QDirIterator it(pth, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden,
                            QDirIterator::Subdirectories);
            while (it.hasNext()) {
                it.next(); const QFileInfo k = it.fileInfo();
                const QString rel = arcName + QLatin1Char('/')
                    + QDir(pth).relativeFilePath(k.absoluteFilePath());
                if (k.isDir()) entries.append({rel + QLatin1Char('/'), {}, true});
                else if (!k.isFile()) {
                    emit error(tr("Could not read %1.").arg(k.fileName())); return false; }
                else { QFile f(k.absoluteFilePath());
                    if (!f.open(QIODevice::ReadOnly)) {
                        emit error(tr("Could not read %1.").arg(k.fileName())); return false; }
                    entries.append({rel, f.readAll(), false}); }
            }
        }
    }
    if (entries.isEmpty()) { emit error(tr("Nothing to compress.")); return false; }
    QString base = archiveName.trimmed();
    if (base.endsWith(QStringLiteral(".zip"), Qt::CaseInsensitive))
        base.chop(4);
    if (base.contains(QLatin1Char('/'))) {
        emit error(tr("A name cannot contain \u201c/\u201d.")); return false;
    }
    if (base.isEmpty())
        base = paths.size() == 1
            ? QFileInfo(paths.first()).completeBaseName() : tr("Archive");
    const QString dst = uniquePathIn(m_dir.absolutePath(), base + QStringLiteral(".zip"));
    QFile out(dst);
    if (!out.open(QIODevice::WriteOnly)) {
        emit error(tr("Could not create %1.").arg(QFileInfo(dst).fileName())); return false;
    }
    auto w16 = [&out](quint16 v) { quint16 le = qToLittleEndian(v); out.write(reinterpret_cast<const char*>(&le), 2); };
    auto w32 = [&out](quint32 v) { quint32 le = qToLittleEndian(v); out.write(reinterpret_cast<const char*>(&le), 4); };
    const QDateTime now = QDateTime::currentDateTime();
    const quint16 dosTime = quint16((now.time().hour() << 11) | (now.time().minute() << 5) | (now.time().second() / 2));
    const quint16 dosDate = quint16(((now.date().year() - 1980) << 9) | (now.date().month() << 5) | now.date().day());
    struct Central { QByteArray name; quint32 crc; quint32 size; quint32 offset; bool dir; };
    QList<Central> centrals;
    for (const Entry& e : entries) {
        const QByteArray name = e.arc.toUtf8();
        const quint32 crc = e.dir ? 0 : crc32Of(e.data);
        const quint32 offset = quint32(out.pos());
        w32(0x04034b50); w16(20); w16(0x0800); w16(0); w16(dosTime); w16(dosDate);
        w32(crc); w32(quint32(e.data.size())); w32(quint32(e.data.size()));
        w16(quint16(name.size())); w16(0); out.write(name); out.write(e.data);
        centrals.append({name, crc, quint32(e.data.size()), offset, e.dir});
    }
    const quint32 cdStart = quint32(out.pos());
    for (const Central& c : centrals) {
        w32(0x02014b50); w16(20); w16(20); w16(0x0800); w16(0);
        w16(dosTime); w16(dosDate); w32(c.crc); w32(c.size); w32(c.size);
        w16(quint16(c.name.size())); w16(0); w16(0); w16(0); w16(0);
        w32(c.dir ? 0x10u : 0u); w32(c.offset); out.write(c.name);
    }
    const quint32 cdSize = quint32(out.pos()) - cdStart;
    w32(0x06054b50); w16(0); w16(0); w16(quint16(centrals.size()));
    w16(quint16(centrals.size())); w32(cdSize); w32(cdStart); w16(0);
    out.close();
    pushUndo(tr("Compress"), {QString()}, {dst});
    emit notice(tr("Created %1.").arg(QFileInfo(dst).fileName()));
    reload(); return true;
}
// Archive tool detection shared by extractPath and
// archiveListing: bsdtar handles both families; without it,
// unzip for .zip and tar for the .tar family. Sets isZip/isTar
// from the name (both false = not an archive Glass handles);
// returns the tool path, "" when the needed tool is missing.
static QString archiveToolFor(const QString& fileName,
                              bool* isZip, bool* isTar) {
    const QString lower = fileName.toLower();
    *isZip = lower.endsWith(QStringLiteral(".zip"));
    *isTar = lower.contains(QStringLiteral(".tar"))
        || lower.endsWith(QStringLiteral(".tgz"));
    if (!*isZip && !*isTar) return QString();
    const QString bsdtar = trustedToolExe(QStringLiteral("bsdtar"));
    if (!bsdtar.isEmpty()) return bsdtar;
    return trustedToolExe(
        *isZip ? QStringLiteral("unzip") : QStringLiteral("tar"));
}
static QStringList archiveListArgs(const QString& tool,
                                   const QString& path) {
    return QFileInfo(tool).fileName() == QStringLiteral("unzip")
        ? QStringList{QStringLiteral("-Z1"), path}
        : QStringList{QStringLiteral("-tf"), path};
}
// An entry that would land outside the extraction folder:
// absolute, or climbing with a ".." segment. extractPath
// refuses the whole archive over one; archiveListing flags
// it so the sheet can show why Extract is unavailable.
static bool archiveEntryUnsafe(const QString& name) {
    return name.startsWith(QLatin1Char('/'))
        || name.split(QLatin1Char('/'))
               .contains(QStringLiteral(".."));
}
// Post-extraction sweep + zip-bomb limits live in
// extractsweep.h, fd-relative with the destination identity
// pinned at creation (security batch22 P2-5): a subfolder
// swapped for a symlink mid-sweep is judged as the link
// itself, never descended into, chmodded through or deleted
// through, and a destination swapped for another folder is
// refused on identity mismatch. The wrappers below keep the
// call sites reading as before.
static ExtractSweep::Limits extractLimits() {
    ExtractSweep::Limits limits;
    // Test hook (security batch536): honoured only under the
    // explicit GLASS_FILES_TEST_HARNESS=1 opt-in, and even
    // then the environment may only LOWER the total cap (so
    // the size monitor can be exercised with a small crafted
    // archive); it can never raise a limit. In production a
    // leaked session env (…=1) must not break every
    // extraction.
    if (qEnvironmentVariable("GLASS_FILES_TEST_HARNESS")
        != QStringLiteral("1"))
        return limits;
    bool ok = false;
    const qint64 lowered = qEnvironmentVariable(
        "GLASS_FILES_EXTRACT_MAX_TOTAL_BYTES").toLongLong(&ok);
    if (ok && lowered > 0)
        limits.maxTotalBytes = qMin(limits.maxTotalBytes, lowered);
    return limits;
}
bool FilesModel::extractPath(const QString& path) {
    QString archive, inner;
    if (splitArchivePath(path, &archive, &inner)
        && !inner.isEmpty()) {
        // A nested archive extracts beside the outer archive,
        // the folder the user is actually looking at.
        if (!ArchiveBrowse::isArchiveName(
                QFileInfo(inner).fileName())) {
            emit error(tr("%1 is inside %2 — extract %2 first, "
                          "or copy the item out.")
                           .arg(QFileInfo(inner).fileName(),
                                QFileInfo(archive).fileName()));
            return false;
        }
        const ArchiveBrowse::Listing listing =
            archive == m_archivePath
                ? ArchiveBrowse::Listing{true, QString(),
                                         m_archiveAll,
                                         m_archiveTruncated, 0}
                : listingFor(archive);
        const ArchiveBrowse::Entry* found = nullptr;
        for (const ArchiveBrowse::Entry& e : listing.entries)
            if (e.path == inner) found = &e;
        if (!found) {
            emit error(tr("That item is no longer inside %1.")
                           .arg(QFileInfo(archive).fileName()));
            return false;
        }
        QString why;
        const QString temp = extractEntryToTemp(
            archive, *found, 1024 * 1024 * 1024, &why);
        if (temp.isEmpty()) { emit error(why); return false; }
        return extractArchiveTo(
            temp, QFileInfo(archive).absolutePath());
    }
    return extractArchiveTo(path, QFileInfo(path).absolutePath());
}
bool FilesModel::extractArchiveTo(const QString& path,
                                  const QString& destParent) {
    const QFileInfo fi(path);
    bool isZip = false, isTar = false;
    const QString tool = archiveToolFor(fi.fileName(), &isZip, &isTar);
    if (!isZip && !isTar) {
        emit error(tr("%1 is not a .zip or .tar archive Glass can extract.").arg(fi.fileName()));
        return false;
    }
    if (tool.isEmpty()) {
        emit error(tr("Extract needs bsdtar%1, which is not installed.")
                       .arg(isZip ? tr(" or unzip") : tr(" or tar")));
        return false;
    }
    // Refuse traversal entries before extracting anything.
    // The listing is drained concurrently (runToolDrained):
    // a big archive's name list alone overflows the pipe
    // buffer and would deadlock a bare waitForFinished.
    const DrainedRun list = runToolDrained(
        tool, archiveListArgs(tool, path), 30000, 128 * 1024 * 1024,
        {}, true);
    if (!list.finished || list.exitCode != 0 || list.outTruncated) {
        emit error(tr("Could not list %1: %2").arg(fi.fileName(),
            list.outTruncated
                ? tr("too many entries to verify safely")
                : QString::fromUtf8(list.err).trimmed()));
        return false;
    }
    for (const QString& name : QString::fromUtf8(list.out)
             .split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        if (archiveEntryUnsafe(name)) {
            emit error(tr("Refused: %1 contains an unsafe path (%2).").arg(fi.fileName(), name));
            return false;
        }
    }
    // Refuse link/special entries before extracting anything:
    // a symlink (or hardlink) entry followed by a file entry
    // under it writes outside the destination folder, however
    // safe each name looks alone. The typed listing judges
    // the raw stored entries, so a link later overwritten by
    // a same-name file still refuses. A listing we cannot
    // fully parse (truncated/skipped) cannot prove the
    // archive link-free, so it refuses too.
    const ArchiveBrowse::Listing typed =
        ArchiveBrowse::listArchive(path, 500000);
    if (!typed.ok || typed.truncated || typed.skipped > 0) {
        emit error(tr("Refused: %1 could not be fully verified "
                      "before extracting (%2).")
                       .arg(fi.fileName(),
                            typed.ok ? tr("unreadable entries")
                                     : typed.error));
        return false;
    }
    if (typed.hasLinkOrSpecial) {
        emit error(tr("Refused: %1 contains a link or special "
                      "file entry, which could redirect "
                      "extraction outside its folder.")
                       .arg(fi.fileName()));
        return false;
    }
    // Zip-bomb pre-check on the declared raw totals (the
    // runtime monitor below re-judges the actual bytes,
    // because declared sizes can lie). Ratio is against the
    // archive file itself, which covers tar.gz and nested
    // payloads alike.
    const ExtractSweep::Limits limits = extractLimits();
    const QLocale locale;
    const auto refuseBomb = [this, &fi](const QString& detail) {
        emit error(tr("Refused: %1 %2 — extracting it could "
                      "fill the disk (zip-bomb protection).")
                       .arg(fi.fileName(), detail));
        return false;
    };
    if (typed.rawEntryCount > limits.maxEntries)
        return refuseBomb(tr("contains %1 entries (limit %2)")
                              .arg(typed.rawEntryCount)
                              .arg(limits.maxEntries));
    if (typed.maxEntrySize > limits.maxFileBytes)
        return refuseBomb(tr("contains a %1 file (limit %2)")
                              .arg(locale.formattedDataSize(
                                       typed.maxEntrySize),
                                   locale.formattedDataSize(
                                       limits.maxFileBytes)));
    if (typed.totalUncompressed > limits.maxTotalBytes)
        return refuseBomb(tr("expands to %1 (limit %2)")
                              .arg(locale.formattedDataSize(
                                       typed.totalUncompressed),
                                   locale.formattedDataSize(
                                       limits.maxTotalBytes)));
    const qint64 freeBytes =
        QStorageInfo(destParent).bytesAvailable();
    if (freeBytes > 0 && typed.totalUncompressed > freeBytes)
        return refuseBomb(tr("expands to %1 but only %2 is free")
                              .arg(locale.formattedDataSize(
                                       typed.totalUncompressed),
                                   locale.formattedDataSize(freeBytes)));
    if (typed.totalUncompressed >= limits.ratioFloorBytes
        && fi.size() > 0
        && typed.totalUncompressed / fi.size() > limits.maxRatio)
        return refuseBomb(tr("expands %1× its own size (limit %2×)")
                              .arg(typed.totalUncompressed / fi.size())
                              .arg(limits.maxRatio));
    // Create the destination exclusively and pin its
    // identity: a name planted between the unique-name pick
    // and creation (a symlink above all) must never be
    // extracted through, and every later sweep/removal
    // refuses if the folder at this path is no longer the
    // folder created here (ExtractSweep, batch22 P2-5).
    QString dst;
    QString dstIdentity;
    for (int attempt = 0; attempt < 100; ++attempt) {
        dst = uniquePathIn(destParent, fi.completeBaseName(),
                           true);
        if (ExtractSweep::createFreshDir(dst, &dstIdentity))
            break;
        if (errno != EEXIST || attempt == 99) {
            emit error(tr("Could not create %1.").arg(dst));
            return false;
        }
    }
    // Never restore the archive's permissions/ownership:
    // --no-same-permissions applies the umask and drops
    // setuid/setgid/sticky (bsdtar and GNU tar spell it the
    // same); unzip drops those bits unless -K is given, and
    // -X (restore uid/gid) is never passed. The post sweep
    // strips anything a tool restored anyway.
    const bool isUnzip = QFileInfo(tool).fileName()
        == QStringLiteral("unzip");
    const bool isBsdTar = QFileInfo(tool).fileName()
        == QStringLiteral("bsdtar");
    QStringList extractArgs;
    if (isUnzip) {
        extractArgs = {QStringLiteral("-o"), path,
                       QStringLiteral("-d"), dst};
    } else {
        extractArgs = {QStringLiteral("-xf"), path,
                       QStringLiteral("--no-same-permissions"),
                       QStringLiteral("--no-same-owner")};
        // GNU tar spellings; bsdtar restores neither ACLs nor
        // xattrs unless asked, and the sweep strips a
        // capability xattr regardless.
        if (!isBsdTar)
            extractArgs += {QStringLiteral("--no-acls"),
                            QStringLiteral("--no-xattrs")};
        extractArgs += {QStringLiteral("-C"), dst};
    }
    // Size monitor: declared sizes can lie, so judge the
    // tree as it lands (throttled scan) and kill the tool
    // the moment a limit breaks. The same scan runs again
    // after a clean exit, so a fast bomb that finishes
    // between scans is still refused and removed.
    QString monitorWhy;
    QElapsedTimer scanClock;
    scanClock.start();
    const auto monitor = [&] {
        if (scanClock.elapsed() < 250) return true;
        scanClock.restart();
        return ExtractSweep::withinLimits(dst, dstIdentity,
                                          limits, &monitorWhy);
    };
    const DrainedRun proc = runToolDrained(
        tool, extractArgs, 120000, 1024 * 1024, monitor, true);
    if (proc.watchdogTripped
        || !ExtractSweep::withinLimits(dst, dstIdentity, limits,
                                       &monitorWhy)) {
        const bool removed =
            ExtractSweep::removeTree(dst, dstIdentity);
        emit error(tr("Refused: %1 broke the extraction limits "
                      "while extracting (%2); %3")
                       .arg(fi.fileName(), monitorWhy,
                            removed
                                ? tr("the partial folder was removed.")
                                : tr("the partial folder could not "
                                     "be fully removed — check %1 "
                                     "before using anything in it.")
                                      .arg(QFileInfo(dst).fileName())));
        return false;
    }
    if (!proc.finished || proc.exitCode != 0) {
        // Never leave a partial tree behind: it may hold the
        // very link/setuid entries the sweep never judged.
        // Removal is fd-relative and identity-pinned, so a
        // swapped destination/subfolder is kept and reported
        // rather than deleted through.
        const bool removed =
            ExtractSweep::removeTree(dst, dstIdentity);
        emit error(removed
                       ? tr("Extract failed: %1")
                             .arg(QString::fromUtf8(proc.err)
                                      .trimmed())
                       : tr("Extract failed: %1 The partial "
                            "folder could not be fully removed "
                            "— check %2 before using anything "
                            "in it.")
                             .arg(QString::fromUtf8(proc.err)
                                      .trimmed(),
                                  QFileInfo(dst).fileName()));
        return false;
    }
    QString badEntry;
    if (!ExtractSweep::sanitise(dst, dstIdentity, &badEntry)) {
        // Something link-like or special landed despite the
        // pre-check; do not leave it in place.
        const bool removed =
            ExtractSweep::removeTree(dst, dstIdentity);
        emit error(tr("Refused: %1 produced an unsafe entry "
                      "(%2); %3")
                       .arg(fi.fileName(),
                            QFileInfo(badEntry).fileName(),
                            removed
                                ? tr("the extracted folder was removed.")
                                : tr("the extracted folder could "
                                     "not be fully removed — check "
                                     "%1 before using anything in it.")
                                      .arg(QFileInfo(dst).fileName())));
        return false;
    }
    pushUndo(tr("Extract"), {QString()}, {dst});
    emit notice(destParent == fi.absolutePath()
                    ? tr("Extracted to %1.")
                          .arg(QFileInfo(dst).fileName())
                    : tr("Extracted to %1 in %2.")
                          .arg(QFileInfo(dst).fileName(),
                               QFileInfo(destParent).fileName()));
    reload(); return true;
}
QVariantMap FilesModel::archiveListing(const QString& path) {
    const QFileInfo fi(path);
    QVariantMap result;
    result.insert(QStringLiteral("entries"), QVariantList());
    result.insert(QStringLiteral("total"), 0);
    result.insert(QStringLiteral("truncated"), false);
    result.insert(QStringLiteral("unsafeCount"), 0);
    result.insert(QStringLiteral("error"), QString());
    const auto fail = [this, &result](const QString& message) {
        result.insert(QStringLiteral("error"), message);
        emit error(message);
        return result;
    };
    bool isZip = false, isTar = false;
    const QString tool = archiveToolFor(fi.fileName(), &isZip, &isTar);
    if (!isZip && !isTar)
        return fail(tr("%1 is not a .zip or .tar archive Glass can browse.")
                        .arg(fi.fileName()));
    if (tool.isEmpty())
        return fail(tr("Browsing an archive needs bsdtar%1, which is not installed.")
                        .arg(isZip ? tr(" or unzip") : tr(" or tar")));
    // Drained concurrently: a big archive's name list
    // overflows the pipe buffer and deadlocks a bare wait.
    const DrainedRun list = runToolDrained(
        tool, archiveListArgs(tool, path), 30000,
        128 * 1024 * 1024, {}, true);
    if (!list.finished || list.exitCode != 0)
        return fail(tr("Could not list %1: %2").arg(fi.fileName(),
            QString::fromUtf8(list.err).trimmed()));
    // Cap the rows handed to QML; total/truncated keep the
    // sheet honest about what it is not showing.
    constexpr int kMaxRows = 1000;
    QVariantList entries;
    QSet<QString> seenDirs; // folder rows already emitted
    int total = 0, unsafeCount = 0;
    bool truncated = false;
    const auto appendRow = [&entries](const QString& name, bool dir,
                                      int depth, bool unsafe) {
        if (entries.size() >= kMaxRows) return false;
        QVariantMap row;
        row.insert(QStringLiteral("name"), name);
        row.insert(QStringLiteral("dir"), dir);
        row.insert(QStringLiteral("depth"), depth);
        row.insert(QStringLiteral("unsafe"), unsafe);
        entries.append(row);
        return true;
    };
    for (const QString& raw : QString::fromUtf8(list.out)
             .split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        if (raw == QStringLiteral("./") || raw == QStringLiteral("."))
            continue; // the archive root itself, not an entry
        ++total;
        if (archiveEntryUnsafe(raw)) {
            ++unsafeCount;
            // Shown verbatim at the top level, never nested
            // into the tree as if it were browsable.
            if (!appendRow(raw, false, 0, true)) truncated = true;
            continue;
        }
        QString name = raw;
        while (name.startsWith(QStringLiteral("./")))
            name.remove(0, 2);
        if (name.isEmpty() || name == QStringLiteral("."))
            continue; // the archive root itself, not an entry
        const bool dir = name.endsWith(QLatin1Char('/'));
        const QString clean = dir ? name.chopped(1) : name;
        const QStringList parts = clean.split(QLatin1Char('/'),
                                              Qt::SkipEmptyParts);
        if (parts.isEmpty()) continue;
        // Synthesise missing ancestor folders (many zips store
        // only file paths) so depth never jumps.
        QString prefix;
        for (int i = 0; i + 1 < parts.size(); ++i) {
            prefix = prefix.isEmpty() ? parts.at(i)
                                      : prefix + QLatin1Char('/')
                                            + parts.at(i);
            if (seenDirs.contains(prefix)) continue;
            seenDirs.insert(prefix);
            if (!appendRow(prefix, true, i, false))
                truncated = true;
        }
        if (dir) {
            if (seenDirs.contains(clean)) continue; // already shown
            seenDirs.insert(clean);
        }
        if (!appendRow(clean, dir, int(parts.size()) - 1, false))
            truncated = true;
    }
    result.insert(QStringLiteral("entries"), entries);
    result.insert(QStringLiteral("total"), total);
    result.insert(QStringLiteral("truncated"), truncated);
    result.insert(QStringLiteral("unsafeCount"), unsafeCount);
    return result;
}
bool FilesModel::batchRename(const QStringList& paths, const QString& base, int startAt) {
    QString archiveOf;
    if (anyArchiveEntry(paths, &archiveOf)) {
        emit error(tr("Archives are read-only in Files — extract "
                      "%1 first to rename its contents.")
                       .arg(QFileInfo(archiveOf).fileName()));
        return false;
    }
    const QString stem = base.trimmed();
    if (paths.isEmpty() || stem.isEmpty()) return false;
    {
        const QStringList names = protectedNames(paths);
        if (!names.isEmpty()) {
            emit error(tr("\u201c%1\u201d is a system folder "
                          "and cannot be renamed.")
                           .arg(names.join(QStringLiteral(", "))));
            return false;
        }
    }
    if (stem.contains(QLatin1Char('/'))) {
        emit error(tr("A name cannot contain \u201c/\u201d."));
        return false;
    }
    // Two passes via temp names so swaps/collisions cannot clobber.
    const QStringList work = filterDescendants(paths);
    QStringList temps, finals, originals;
    for (int i = 0; i < work.size(); ++i) {
        const QFileInfo fi(work.at(i));
        const bool realDir = fi.isDir() && !fi.isSymLink();
        const QString ext = realDir || fi.suffix().isEmpty() ? QString()
            : QLatin1Char('.') + fi.suffix();
        const QString want = QStringLiteral("%1 %2%3").arg(stem).arg(startAt + i).arg(ext);
        QString tmp = fi.absoluteDir().filePath(
            QStringLiteral(".glass-rename-%1-%2").arg(i).arg(fi.fileName()));
        for (int n = 2; lexists(tmp); ++n)
            tmp = fi.absoluteDir().filePath(
                QStringLiteral(".glass-rename-%1-%2-%3").arg(i).arg(n).arg(fi.fileName()));
        if (!QFile::rename(work.at(i), tmp)) {
            emit error(tr("Batch rename stopped at %1.").arg(fi.fileName()));
            for (int j = temps.size() - 1; j >= 0; --j)
                QFile::rename(temps.at(j), originals.at(j));
            reload(); return false;
        }
        temps.append(tmp); originals.append(work.at(i));
        finals.append(fi.absoluteDir().filePath(want));
    }
    QStringList doneFrom, doneTo, failed;
    for (int i = 0; i < temps.size(); ++i) {
        const bool realDir = QFileInfo(temps.at(i)).isDir()
            && !QFileInfo(temps.at(i)).isSymLink();
        const QString dst = lexists(finals.at(i))
            ? uniquePathIn(QFileInfo(finals.at(i)).absolutePath(),
                           QFileInfo(finals.at(i)).fileName(), realDir)
            : finals.at(i);
        if (QFile::rename(temps.at(i), dst)) {
            doneFrom.append(originals.at(i)); doneTo.append(dst);
            retargetTagIndex(originals.at(i), dst);
        } else {
            failed.append(QFileInfo(originals.at(i)).fileName());
            // Never strand the item under its temp name silently.
            if (!QFile::rename(temps.at(i), originals.at(i)))
                failed.last() += tr(" (left as %1)").arg(temps.at(i));
        }
    }
    if (!doneFrom.isEmpty()) pushUndo(tr("Batch Rename"), doneFrom, doneTo);
    if (!failed.isEmpty())
        emit error(tr("Could not rename: %1.")
                       .arg(failed.join(QStringLiteral(", "))));
    else
        emit notice(doneTo.size() == 1 ? tr("Renamed 1 item.")
                                       : tr("Renamed %1 items.").arg(doneTo.size()));
    reload(); return failed.isEmpty() && !doneTo.isEmpty();
}
void FilesModel::copyPathText(const QStringList& paths) {
    QGuiApplication::clipboard()->setText(paths.join(QLatin1Char('\n')));
    emit notice(tr("Path copied."));
}
bool FilesModel::copyText(const QString& text) {
    if (text.isEmpty() || !QGuiApplication::clipboard())
        return false;
    QGuiApplication::clipboard()->setText(text);
    emit notice(tr("Copied."));
    return true;
}
void FilesModel::copyText(const QString& text) {
    QGuiApplication::clipboard()->setText(text);
    emit notice(tr("Copied."));
}
bool FilesModel::makeAlias(const QStringList& paths) {
    QString archiveOf;
    if (anyArchiveEntry(paths, &archiveOf)) {
        emit error(tr("Archives are read-only in Files — extract "
                      "%1 first to make aliases of its contents.")
                       .arg(QFileInfo(archiveOf).fileName()));
        return false;
    }
    QStringList made, failed;
    for (const QString& pth : paths) {
        const QFileInfo fi(pth);
        const QString dst = uniquePathIn(fi.absolutePath(),
                                         fi.fileName() + tr(" alias"), true);
        if (!QFile::link(pth, dst)) failed.append(fi.fileName());
        else made.append(dst);
    }
    if (!made.isEmpty()) {
        QStringList from; for (int i = 0; i < made.size(); ++i) from.append(QString());
        pushUndo(tr("Make Alias"), from, made);
        if (!m_tagFilter.isEmpty() || !m_special.isEmpty())
            emit notice(made.size() == 1
                ? tr("Alias created beside the original: %1").arg(made.first())
                : tr("%1 aliases created beside the originals.").arg(made.size()));
    }
    if (!failed.isEmpty())
        emit error(tr("Could not make an alias of: %1.")
                       .arg(failed.join(QStringLiteral(", "))));
    reload(); return failed.isEmpty() && !made.isEmpty();
}
bool FilesModel::openTerminalHere() {
    return openTerminalAt(m_dir.absolutePath(), true);
}
bool FilesModel::openTerminalAt(const QString& dirPath) {
    return openTerminalAt(dirPath, false);
}
bool FilesModel::openTerminalAt(const QString& dirPath,
                                bool here) {
    // Trusted-only (batch56): a ~/.local/bin glass-terminal
    // shadow must not run as Glass Terminal.
    const QString exe = trustedToolExe(QStringLiteral("glass-terminal"));
    if (exe.isEmpty()) {
        emit error(tr("Glass Terminal (glass-terminal) is not installed.")); return false;
    }
    if (here && inArchive())
        emit notice(tr("Opening a terminal in the folder that "
                       "contains %1.").arg(archiveName()));
    QProcessEnvironment env = trustedLaunchEnv(exe);
    env.insert(QStringLiteral("GLASS_TERMINAL_CWD"), dirPath);
    QProcess proc; proc.setProgram(exe); proc.setProcessEnvironment(env);
    if (!proc.startDetached()) {
        emit error(tr("Could not start Glass Terminal.")); return false;
    }
    return true;
}
bool FilesModel::emptyTrash() {
    const QString filesDir = standardPath(QStringLiteral("trash"));
    // Never recursively delete anything that is not recognisably
    // the Trash/files directory (empty GenericDataLocation would
    // otherwise resolve to a root-level path).
    if (!filesDir.endsWith(QStringLiteral("/Trash/files"))
            || !QDir(filesDir).exists()) {
        emit error(tr("Trash location is unavailable; nothing deleted."));
        return false;
    }
    const QString infoDir = QFileInfo(filesDir).absolutePath() + QStringLiteral("/info");
    bool ok = true; int n = 0;
    for (const QFileInfo& fi : QDir(filesDir).entryInfoList(
             QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden)) {
        const bool gone = fi.isDir() && !fi.isSymLink()
            ? QDir(fi.absoluteFilePath()).removeRecursively()
            : QFile::remove(fi.absoluteFilePath());
        if (gone) { n++; QFile::remove(QDir(infoDir).filePath(fi.fileName() + QStringLiteral(".trashinfo"))); }
        else ok = false;
    }
    rebuildTagIndexAll();
    if (!ok) emit error(tr("Some Trash items could not be deleted."));
    else emit notice(n == 1 ? tr("Emptied Trash (1 item).")
                            : tr("Emptied Trash (%1 items).").arg(n));
    reload(); return ok;
}
bool FilesModel::putBackPaths(const QStringList& paths) {
    if (anyArchiveEntry(paths)) {
        emit error(tr("Items inside an archive cannot be put "
                      "back — extract the archive first."));
        return false;
    }
    const QString infoDir = QFileInfo(standardPath(QStringLiteral("trash")))
                                .absolutePath() + QStringLiteral("/info");
    QStringList failed;
    int done = 0;
    for (const QString& pth : filterDescendants(paths)) {
        QFile info(QDir(infoDir).filePath(QFileInfo(pth).fileName()
                                          + QStringLiteral(".trashinfo")));
        QString orig;
        if (info.open(QIODevice::ReadOnly)) {
            for (const QString& line : QString::fromUtf8(info.readAll())
                     .split(QLatin1Char('\n')))
                if (line.startsWith(QStringLiteral("Path=")))
                    orig = QUrl::fromPercentEncoding(line.mid(5).toUtf8());
        }
        // Trashinfo is data, not authority: a relative or root
        // Path= must never steer a restore (relative paths would
        // land in the process cwd).
        if (orig.isEmpty() || !QFileInfo(orig).isAbsolute()
                || QDir::cleanPath(orig) == QStringLiteral("/")) {
            failed.append(QFileInfo(pth).fileName()); continue;
        }
        QDir().mkpath(QFileInfo(orig).absolutePath());
        const bool realDir = QFileInfo(pth).isDir() && !QFileInfo(pth).isSymLink();
        const QString dst = lexists(orig)
            ? uniquePathIn(QFileInfo(orig).absolutePath(),
                           QFileInfo(orig).fileName(), realDir)
            : orig;
        bool restored = QFile::rename(pth, dst);
        if (!restored) { // trash on another volume than the original
            QStringList tagged;
            restored = copyRecursively(pth, dst, &tagged)
                && (realDir ? QDir(pth).removeRecursively()
                            : QFile::remove(pth));
            if (restored) addToTagIndex(tagged);
        }
        if (!restored) { failed.append(QFileInfo(pth).fileName()); continue; }
        QFile::remove(info.fileName());
        retargetTagIndex(pth, dst); // re-index if it carries tags
        done++;
    }
    if (!failed.isEmpty())
        emit error(done > 0
            ? tr("Could not put back: %1. %2 item(s) were restored.")
                  .arg(failed.join(QStringLiteral(", "))).arg(done)
            : tr("Could not put back %1 (no original location recorded, "
                 "or the restore failed).")
                  .arg(failed.join(QStringLiteral(", "))));
    reload(); return failed.isEmpty() && done > 0;
}
bool FilesModel::goToPath(const QString& text) {
    QString p = text.trimmed();
    if (p == QStringLiteral("~") || p.startsWith(QStringLiteral("~/")))
        p = QDir::homePath() + p.mid(1);
    QString archive, inner;
    if (splitArchivePath(p, &archive, &inner)) {
        navigate(p);
        return inArchive() && m_archivePath == archive;
    }
    const QFileInfo fi(p);
    if (fi.isDir()) { navigate(fi.absoluteFilePath()); return true; }
    if (fi.exists()) { navigate(fi.absolutePath()); return true; }
    emit error(tr("\u201c%1\u201d could not be found.").arg(displayPathName(p))); return false;
}
QVariantMap FilesModel::checksumPath(const QString& path) const {
    QVariantMap m;
    QString archive, inner;
    if (splitArchivePath(path, &archive, &inner)
        && !inner.isEmpty()) {
        const ArchiveBrowse::Listing listing =
            archive == m_archivePath
                ? ArchiveBrowse::Listing{true, QString(),
                                         m_archiveAll,
                                         m_archiveTruncated, 0}
                : listingFor(archive);
        for (const ArchiveBrowse::Entry& e : listing.entries) {
            if (e.path != inner) continue;
            const ArchiveBrowse::Extracted got =
                ArchiveBrowse::extractEntry(
                    archive, e, 256 * 1024 * 1024);
            if (!got.ok || got.truncated) {
                m[QStringLiteral("error")] =
                    got.ok ? tr("%1 is too large to checksum "
                                "inside the archive.")
                                 .arg(QFileInfo(inner).fileName())
                           : got.error;
                return m;
            }
            m[QStringLiteral("sha256")] = QString::fromLatin1(
                QCryptographicHash::hash(
                    got.data, QCryptographicHash::Sha256).toHex());
            m[QStringLiteral("size")] =
                QLocale().formattedDataSize(got.data.size());
            m[QStringLiteral("name")] =
                QFileInfo(inner).fileName();
            return m;
        }
        m[QStringLiteral("error")] =
            tr("That item is no longer inside %1.")
                .arg(QFileInfo(archive).fileName());
        return m;
    }
    if (!QFileInfo(path).isFile()) {
        m[QStringLiteral("error")] = tr("Could not read %1.").arg(QFileInfo(path).fileName());
        return m;
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        m[QStringLiteral("error")] = tr("Could not read %1.").arg(QFileInfo(path).fileName());
        return m;
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&f)) {
        m[QStringLiteral("error")] = tr("Checksum failed for %1.").arg(QFileInfo(path).fileName());
        return m;
    }
    m[QStringLiteral("sha256")] = QString::fromLatin1(hash.result().toHex());
    m[QStringLiteral("size")] = QLocale().formattedDataSize(QFileInfo(path).size());
    m[QStringLiteral("name")] = QFileInfo(path).fileName();
    return m;
}

// --- Drag-and-drop + dual pane ------------------------------------
// One transfer engine behind Paste and every DropArea (pane, folder,
// sidebar, breadcrumb): identical guards, unique naming, undo and
// tag-index behaviour whichever verb the user used.
void FilesModel::setDualPane(bool v) {
    if (m_dualPane == v) return;
    m_dualPane = v;
    QSettings(QStringLiteral("GlassOS"), QStringLiteral("glass-files"))
        .setValue(QStringLiteral("dualPane"), v);
    emit dualPaneChanged();
}
void FilesModel::refresh() { reload(); }
void FilesModel::retargetTagIndex(const QString& oldPath,
                                  const QString& newPath) {
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-files"));
    QStringList indexed = s.value(QStringLiteral("taggedPaths")).toStringList();
    bool changed = indexed.removeAll(oldPath) > 0;
    // Re-index the destination whenever it actually carries tags,
    // even if the old path was never indexed (undo of a trashing,
    // Put Back): the xattr is the truth, the index must follow it.
    if (!readTags(newPath).isEmpty() && !indexed.contains(newPath)) {
        indexed.append(newPath);
        changed = true;
    }
    if (changed) {
        s.setValue(QStringLiteral("taggedPaths"), indexed);
        rebuildTagIndexAll();
    }
}
void FilesModel::addToTagIndex(const QStringList& paths) {
    if (paths.isEmpty()) return;
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-files"));
    QStringList indexed = s.value(QStringLiteral("taggedPaths")).toStringList();
    bool changed = false;
    for (const QString& pth : paths)
        if (!indexed.contains(pth)) { indexed.append(pth); changed = true; }
    if (changed) {
        s.setValue(QStringLiteral("taggedPaths"), indexed);
        rebuildTagIndexAll();
    }
}
void FilesModel::removeFromTagIndex(const QString& path) {
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-files"));
    QStringList indexed = s.value(QStringLiteral("taggedPaths")).toStringList();
    if (indexed.removeAll(path) > 0) {
        s.setValue(QStringLiteral("taggedPaths"), indexed);
        rebuildTagIndexAll();
    }
}
static QStringList localPathsFrom(const QStringList& urls) {
    QStringList out;
    QSet<QString> seen;
    for (const QString& u : urls) {
        QString pth;
        const QUrl url(u);
        if (url.scheme() == QStringLiteral("file")) {
            // Only this machine's files: file://localhost/... is the
            // same file (QUrl::toLocalFile would turn it into the
            // bogus path //localhost/...), any other host is not
            // local and must be refused, not silently reinterpreted.
            if (!url.host().isEmpty()
                && url.host() != QStringLiteral("localhost"))
                continue;
            pth = url.path(); // percent-decoded
        } else if (u.startsWith(QLatin1Char('/'))) {
            pth = u; // plain absolute path (internal payloads, paste)
        }
        if (pth.isEmpty()) continue;
        const QString abs = cleanAbs(pth);
        // Dedupe the same file reached via different symlink
        // spellings; a symlink and its target stay distinct items.
        const QFileInfo fi(abs);
        const QString key = fi.isSymLink() ? abs : canonicalOrClean(abs);
        if (!seen.contains(key)) { seen.insert(key); out.append(abs); }
    }
    return out;
}
static bool sameVolume(const QString& src, const QString& destDir) {
    const QFileInfo fi(src);
    const QString srcDir = fi.isDir() && !fi.isSymLink()
        ? fi.absoluteFilePath() : fi.absolutePath();
    // st_dev, not QStorageInfo::device(): distinct tmpfs/overlay
    // mounts share the device *name* ("tmpfs") but are different
    // volumes, and rename() cannot span them.
    struct stat a {}, b {};
    if (::stat(QFile::encodeName(srcDir).constData(), &a) != 0
        || ::stat(QFile::encodeName(destDir).constData(), &b) != 0)
        return false;
    return a.st_dev == b.st_dev;
}
QString FilesModel::dropActionFor(const QStringList& urls,
                                  const QString& destDir,
                                  bool forceCopy, bool forceMove) const {
    const QStringList paths = filterDescendants(localPathsFrom(urls));
    if (paths.isEmpty()) return {};
    QString destArchive, destInner;
    if (splitArchivePath(destDir, &destArchive, &destInner))
        return {}; // archives are read-only drop targets
    const QString destAbs = cleanAbs(destDir);
    const bool toTrash = destAbs == cleanAbs(standardPath(QStringLiteral("trash")));
    // Trash/files may not exist before the first trashing; dropping
    // on Trash is still valid (moveToTrash creates it).
    if (!toTrash && !QFileInfo(destAbs).isDir()) return {};
    const QString destCanon = canonicalOrClean(destAbs);
    bool anyCopy = false, anyMove = false;
    for (const QString& src : paths) {
        const QFileInfo fi(src);
        if (!fi.exists() && !fi.isSymLink()) continue;
        if (src == destAbs) return {}; // a folder onto itself
        if (fi.isDir() && !fi.isSymLink()) {
            const QString srcCanon = canonicalOrClean(src);
            if (destCanon == srcCanon || isDescendantOf(destCanon, srcCanon))
                return {}; // into itself / its own descendant (via
                           // symlinks too, or the copy never ends)
        }
        const QString parentCanon =
            canonicalOrClean(fi.absolutePath());
        if (PathSafety::isProtected(src)) {
            // A system folder is never drag-moved or
            // drag-trashed; a copy drag stays real.
            if (toTrash) continue;
            anyCopy = true;
        } else if (toTrash) {
            if (parentCanon == destCanon) continue; // already trashed
            anyMove = true;
        } else if (forceCopy) {
            anyCopy = true; // same-folder copy = duplicate, allowed
        } else if (parentCanon == destCanon) {
            continue; // already in this folder: a no-op for this
                      // item, not a reason to refuse the whole drop
        } else if (forceMove || sameVolume(src, destAbs)) {
            anyMove = true;
        } else {
            anyCopy = true; // other volume: Finder copies by default
        }
    }
    if (anyCopy && anyMove) return QStringLiteral("mixed");
    if (anyCopy) return QStringLiteral("copy");
    if (anyMove) return QStringLiteral("move");
    return {};
}
bool FilesModel::dropUrls(const QStringList& urls, const QString& destDir,
                          const QString& action) {
    const QString mode = action == QStringLiteral("copy")
        ? QStringLiteral("copy")
        : action == QStringLiteral("move") ? QStringLiteral("move")
                                           : QStringLiteral("auto");
    int done = 0;
    transferPaths(urls, destDir, mode, &done);
    return done > 0; // partial success still accepts the drop
}
bool FilesModel::transferPaths(const QStringList& urls,
                               const QString& destDir,
                               const QString& mode, int* doneOut) {
    if (doneOut) *doneOut = 0;
    QString destArchive, destInner;
    if (splitArchivePath(destDir, &destArchive, &destInner)) {
        emit error(tr("Archives are read-only in Files — items "
                      "cannot be dropped into %1.")
                       .arg(QFileInfo(destArchive).fileName()));
        return false;
    }
    const QStringList paths = filterDescendants(localPathsFrom(urls));
    if (paths.isEmpty()) {
        emit error(tr("Those items are not local files Glass can move."));
        return false;
    }
    const QString destAbs = cleanAbs(destDir);
    const QString trashFiles = cleanAbs(standardPath(QStringLiteral("trash")));
    // Dropping on Trash is a real trash (with .trashinfo + Put Back),
    // never a bare move into Trash/files.
    if (destAbs == trashFiles) {
        QStringList live;
        for (const QString& src : paths)
            if (canonicalOrClean(QFileInfo(src).absolutePath())
                != canonicalOrClean(trashFiles))
                live.append(src);
        if (live.isEmpty()) {
            emit notice(tr("Already in Trash."));
            return false;
        }
        // moveToTrash cannot establish Trash when even the data
        // directory does not exist yet (first-ever trash drop).
        QDir().mkpath(trashFiles);
        QDir().mkpath(QFileInfo(trashFiles).absolutePath()
                      + QStringLiteral("/info"));
        return trashPathsInternal(live, doneOut);
    }
    if (!QFileInfo(destAbs).isDir()) {
        emit error(tr("That drop destination no longer exists: %1")
                       .arg(destDir));
        return false;
    }
    const QString destCanon = canonicalOrClean(destAbs);
    int done = 0, moved = 0, copied = 0, skipped = 0;
    QStringList undoFrom, undoTo, failed, taggedCopies;
    for (const QString& src : paths) {
        const QFileInfo fi(src);
        if (!fi.exists() && !fi.isSymLink()) {
            failed.append(fi.fileName());
            continue;
        }
        const bool realDir = fi.isDir() && !fi.isSymLink();
        if (realDir) {
            const QString srcCanon = canonicalOrClean(src);
            if (destCanon == srcCanon || isDescendantOf(destCanon, srcCanon)) {
                failed.append(fi.fileName());
                continue;
            }
        }
        const bool move = mode == QStringLiteral("move")
            || (mode == QStringLiteral("auto") && sameVolume(src, destAbs));
        if (move && PathSafety::isProtected(src)) {
            failed.append(tr("%1 (system folder)")
                              .arg(displayPathName(src)));
            continue;
        }
        if (move && canonicalOrClean(fi.absolutePath()) == destCanon) {
            skipped++; // already here (possibly via a symlinked path)
            continue;
        }
        const QString dst = uniquePathIn(destAbs, fi.fileName(), realDir);
        if (!move) {
            QStringList tagged;
            if (!copyRecursively(src, dst, &tagged)) {
                failed.append(fi.fileName());
                continue;
            }
            taggedCopies += tagged;
            done++; copied++;
            undoFrom.append(QString()); // copy undo trashes dst
            undoTo.append(dst);
            continue;
        }
        if (QFile::rename(src, dst)) {
            retargetTagIndex(src, dst);
            if (canonicalOrClean(fi.absolutePath())
                == canonicalOrClean(trashFiles))
                QFile::remove(QFileInfo(trashFiles).absolutePath()
                              + QStringLiteral("/info/") + fi.fileName()
                              + QStringLiteral(".trashinfo"));
            done++; moved++;
            undoFrom.append(src);
            undoTo.append(dst);
            continue;
        }
        // Cross-device move: rename cannot span filesystems.
        QStringList tagged;
        if (!copyRecursively(src, dst, &tagged)) {
            failed.append(fi.fileName());
            continue;
        }
        taggedCopies += tagged;
        const bool removed = realDir ? QDir(src).removeRecursively()
                                     : QFile::remove(src);
        done++;
        undoTo.append(dst);
        if (removed) {
            moved++;
            retargetTagIndex(src, dst);
            undoFrom.append(src);
        } else {
            // The copy landed but the original remains: count it as
            // a copy (undo trashes the copy) and say exactly that,
            // instead of reporting total failure with a stray copy.
            copied++;
            undoFrom.append(QString());
            failed.append(tr("%1 (copied, but the original could not "
                             "be removed)").arg(fi.fileName()));
        }
    }
    addToTagIndex(taggedCopies);
    if (doneOut) *doneOut = done;
    if (done > 0) {
        pushUndo(moved > 0 && copied == 0 ? tr("Move")
                 : copied > 0 && moved == 0 ? tr("Copy") : tr("Move / Copy"),
                 undoFrom, undoTo);
    }
    const QString destName = destAbs == QDir::homePath()
        ? tr("Home") : QFileInfo(destAbs).fileName();
    if (!failed.isEmpty()) {
        emit error(done > 0
            ? tr("Could not %1 %2 item(s): %3. %4 item(s) completed.")
                  .arg(mode == QStringLiteral("copy") ? tr("copy") : tr("move"))
                  .arg(failed.size())
                  .arg(failed.join(QStringLiteral(", "))).arg(done)
            : tr("Could not %1: %2")
                  .arg(mode == QStringLiteral("copy") ? tr("copy") : tr("move"),
                       failed.join(QStringLiteral(", "))));
    } else if (done > 0) {
        emit notice(moved > 0 && copied == 0
            ? (done == 1 ? tr("Moved 1 item to %1.").arg(destName)
                         : tr("Moved %1 items to %2.").arg(done).arg(destName))
            : copied > 0 && moved == 0
            ? (done == 1 ? tr("Copied 1 item to %1.").arg(destName)
                         : tr("Copied %1 items to %2.").arg(done).arg(destName))
            : tr("Moved %1, copied %2 to %3.").arg(moved).arg(copied)
                  .arg(destName));
    } else if (skipped > 0) {
        emit notice(tr("Already in %1.").arg(destName));
    }
    reload();
    return failed.isEmpty() && done > 0;
}
