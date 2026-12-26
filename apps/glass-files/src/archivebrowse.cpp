#include "archivebrowse.h"
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QtEndian>
#include <sys/stat.h>

namespace ArchiveBrowse {
namespace {

constexpr int kListTimeoutMs = 30000;
constexpr int kExtractTimeoutMs = 60000;

struct RunResult {
    bool started = false;
    bool timedOut = false;
    bool cappedOut = false; // killed for exceeding the byte cap
    int exitCode = -1;
    QByteArray out;
    QByteArray err;
};

// Trusted archive tools only (security batch42): bsdtar/tar/
// unzip were findExecutable (PATH) resolved, so a ~/.local/bin
// shadow could fake a listing (hiding link/special/encrypted
// entries the extract refusal judges) or fake entry bytes.
// Trusted system dirs only, absent = honest refusal; temp-dir
// fake only under explicit GLASS_FILES_TEST_HARNESS=1.
QString trustedExe(const QString& name) {
    if (qEnvironmentVariable("GLASS_FILES_TEST_HARNESS")
        == QStringLiteral("1")) {
        const QString found = QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) {
            const QString canon = QFileInfo(found).canonicalFilePath();
            if (canon.startsWith(QStringLiteral("/tmp/"))
                || canon.startsWith(QStringLiteral("/var/tmp/"))
                || canon.startsWith(QStringLiteral("/dev/shm/")))
                return canon;
        }
    }
    for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                          "/usr/sbin", "/usr/bin", "/sbin", "/bin"}) {
        const QString cand = QLatin1String(d) + QLatin1Char('/') + name;
        if (QFileInfo(cand).isExecutable()) return cand;
    }
    return QString();
}

// Run a tool with an argument list (never a shell), stdin from
// the null device so a password prompt can never hang the UI,
// stdout capped so a huge archive cannot exhaust memory.
RunResult runTool(const QString& program, const QStringList& args,
                  qint64 maxOutBytes, int timeoutMs) {
    RunResult r;
    QProcess proc;
    proc.setProgram(program);
    proc.setArguments(args);
    // Tool option env vars must not widen extraction: $UNZIP
    // could carry -K (keep setuid bits) and $TAR_OPTIONS
    // --xattrs/--acls/--absolute-names. The argument list is
    // the whole policy.
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    // Batch81: UNZIPOPT is read by unzip identically to
    // UNZIP (-j flatten, -K keep setuid), and tar's
    // gzip/xz/bzip2 children obey GZIP/XZ_OPT/XZ_DEFAULTS/
    // BZIP/BZIP2 -- none may widen the argument policy.
    for (const char* name : {"UNZIP", "UNZIPOPT",
                             "TAR_OPTIONS", "GZIP", "XZ_OPT",
                             "XZ_DEFAULTS", "BZIP", "BZIP2"})
        env.remove(QLatin1String(name));
    // Fixed trusted PATH (tar's compressor children cannot be
    // shadowed), loader/shell hooks stripped (batch42).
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
    const bool harnessFake = program.startsWith(QStringLiteral("/tmp/"))
        || program.startsWith(QStringLiteral("/var/tmp/"))
        || program.startsWith(QStringLiteral("/dev/shm/"));
    env.insert(QStringLiteral("PATH"),
               harnessFake ? trustedPath + QLatin1Char(':')
                                 + qEnvironmentVariable("PATH")
                           : trustedPath);
    proc.setProcessEnvironment(env);
    proc.setStandardInputFile(QProcess::nullDevice());
    proc.start();
    if (!proc.waitForStarted(5000)) return r;
    r.started = true;
    QElapsedTimer clock;
    clock.start();
    // Drain BOTH pipes on every pass, whether or not
    // waitForReadyRead fired: it only reports the stdout read
    // channel, so a tool flooding stderr (or flooding it past
    // the kept cap) while stdout stays quiet would fill the
    // 64K pipe buffer and deadlock against our wait. Bytes
    // past the stderr cap are read and discarded, never left
    // in the pipe.
    const auto drain = [&proc, &r] {
        r.out += proc.readAllStandardOutput();
        const QByteArray err = proc.readAllStandardError();
        if (r.err.size() < 65536)
            r.err += err.left(65536 - r.err.size());
    };
    while (proc.state() != QProcess::NotRunning) {
        proc.waitForReadyRead(50); // wakeup only; drain regardless
        drain();
        if (r.out.size() > maxOutBytes) {
            r.cappedOut = true;
            proc.kill();
            break;
        }
        if (proc.state() != QProcess::NotRunning
            && clock.elapsed() > timeoutMs) {
            r.timedOut = true;
            proc.kill();
            break;
        }
    }
    proc.waitForFinished(5000);
    drain();
    r.exitCode = proc.exitCode();
    return r;
}

QString firstLine(const QByteArray& bytes) {
    const QString text = QString::fromUtf8(bytes).trimmed();
    const int nl = text.indexOf(QLatin1Char('\n'));
    return (nl >= 0 ? text.left(nl) : text).trimmed();
}

// Escape a stored name for tools that match it as a glob pattern
// (unzip, bsdtar): a file literally named "a[1]*.txt" must match
// itself, not its neighbours.
QString escapePattern(const QString& raw) {
    QString out;
    for (const QChar c : raw) {
        if (c == QLatin1Char('\\') || c == QLatin1Char('*')
            || c == QLatin1Char('?') || c == QLatin1Char('[')
            || c == QLatin1Char(']'))
            out += QLatin1Char('\\');
        out += c;
    }
    return out;
}

int modeFromPerms(const QString& perms) {
    // "rwxr-xr-x" (9 chars) -> mode bits incl. setuid/setgid/sticky.
    static const int bits[9] = {0400, 0200, 0100, 0040, 0020,
                                0010, 0004, 0002, 0001};
    int mode = 0;
    for (int i = 0; i < 9 && i < perms.size(); ++i) {
        const QChar c = perms.at(i);
        if (c == QLatin1Char('r') || c == QLatin1Char('w')
            || c == QLatin1Char('x'))
            mode |= bits[i];
        else if (c == QLatin1Char('s') || c == QLatin1Char('t')) {
            mode |= bits[i];
            mode |= (i == 2 ? 04000 : i == 5 ? 02000 : 01000);
        } else if (c == QLatin1Char('S') || c == QLatin1Char('T'))
            mode |= (i == 2 ? 04000 : i == 5 ? 02000 : 01000);
    }
    return mode;
}

// Dedupe (a later entry with the same path is what extraction
// would produce, so it is what browsing shows) and synthesise
// the folders an archive implies but never stored ("a/b/c.txt"
// with no "a/" or "a/b/" entry still browses as folders).
Listing finalise(QList<Entry> raw, bool truncated, int skipped,
                 bool linkOrSpecialSeen = false) {
    Listing out;
    out.ok = true;
    out.truncated = truncated;
    out.skipped = skipped;
    // Link/special entries whose path was refused (root or
    // unsafe) never reach raw; callers report them here so
    // they cannot evade the extraction pre-check.
    out.hasLinkOrSpecial = linkOrSpecialSeen;
    QHash<QString, int> index;
    for (const Entry& e : raw) {
        ++out.rawEntryCount;
        if (!e.isDir) {
            const qint64 room = qint64(4e18) - out.totalUncompressed;
            out.totalUncompressed += qMin(qMax<qint64>(e.size, 0), room);
            out.maxEntrySize = qMax(out.maxEntrySize, e.size);
        }
        if (e.compressedSize >= 0) {
            if (out.totalCompressed < 0) out.totalCompressed = 0;
            const qint64 room = qint64(4e18) - out.totalCompressed;
            out.totalCompressed += qMin(e.compressedSize, room);
        }
        // Judge link/special presence on the raw stored
        // entries, before dedupe: extraction processes every
        // entry in order, so a symlink later overwritten by a
        // same-name regular file has already redirected the
        // writes that passed through it.
        if (e.isSymlink || e.isHardlink || e.isSpecial)
            out.hasLinkOrSpecial = true;
        const auto it = index.constFind(e.path);
        if (it != index.constEnd()) out.entries[it.value()] = e;
        else {
            index.insert(e.path, int(out.entries.size()));
            out.entries.append(e);
        }
    }
    const int stored = int(out.entries.size());
    for (int i = 0; i < stored; ++i) {
        QString parent = out.entries.at(i).path;
        int slash;
        while ((slash = parent.lastIndexOf(QLatin1Char('/'))) > 0) {
            parent = parent.left(slash);
            if (index.contains(parent)) break;
            Entry dir;
            dir.path = parent;
            dir.rawPath = parent + QLatin1Char('/');
            dir.isDir = true;
            dir.implicit = true;
            index.insert(parent, int(out.entries.size()));
            out.entries.append(dir);
        }
    }
    return out;
}

// The archive root itself ("." / "./", stored by tar created
// from "." and some zippers): not an entry, and not an
// unsafe skip either -- whole-archive extraction refuses on
// skipped entries it could not verify, and the root must
// not trip that.
bool isRootEntryName(const QString& raw) {
    QString name = raw;
    while (name.endsWith(QLatin1Char('/'))) name.chop(1);
    return name == QStringLiteral(".");
}

// ---- Zip: central-directory parse -------------------------------

quint16 le16(const QByteArray& b, qsizetype at) {
    return qFromLittleEndian<quint16>(
        reinterpret_cast<const uchar*>(b.constData() + at));
}
quint32 le32(const QByteArray& b, qsizetype at) {
    return qFromLittleEndian<quint32>(
        reinterpret_cast<const uchar*>(b.constData() + at));
}
quint64 le64(const QByteArray& b, qsizetype at) {
    return qFromLittleEndian<quint64>(
        reinterpret_cast<const uchar*>(b.constData() + at));
}

QDateTime dosDateTime(quint16 date, quint16 time) {
    const int year = 1980 + ((date >> 9) & 0x7F);
    const int month = (date >> 5) & 0x0F;
    const int day = date & 0x1F;
    const int hour = (time >> 11) & 0x1F;
    const int minute = (time >> 5) & 0x3F;
    const int second = (time & 0x1F) * 2;
    const QDate d(year, month, day);
    const QTime t(hour, minute, second);
    if (!d.isValid() || !t.isValid()) return {};
    return QDateTime(d, t);
}

Listing listZip(const QString& archivePath, int cap) {
    Listing fail;
    QFile f(archivePath);
    if (!f.open(QIODevice::ReadOnly)) {
        fail.error = QStringLiteral("Could not open %1: %2")
                         .arg(QFileInfo(archivePath).fileName(),
                              f.errorString());
        return fail;
    }
    const qint64 fileSize = f.size();
    if (fileSize < 22) {
        fail.error = QStringLiteral("%1 is not a readable zip archive.")
                         .arg(QFileInfo(archivePath).fileName());
        return fail;
    }
    // End of central directory: last 22 bytes plus up to 64K of
    // archive comment. The comment length must land exactly on
    // EOF, or the signature found is inside file data.
    const qint64 tailSize = qMin<qint64>(fileSize, 22 + 65535);
    f.seek(fileSize - tailSize);
    const QByteArray tail = f.read(tailSize);
    qsizetype eocd = -1;
    for (qsizetype i = tail.size() - 22; i >= 0; --i) {
        if (le32(tail, i) == 0x06054b50
            && i + 22 + le16(tail, i + 20) == tail.size()) {
            eocd = i;
            break;
        }
    }
    if (eocd < 0) {
        fail.error = QStringLiteral(
            "%1 is not a readable zip archive (no central directory).")
                         .arg(QFileInfo(archivePath).fileName());
        return fail;
    }
    quint64 count = le16(tail, eocd + 10);
    quint64 cdSize = le32(tail, eocd + 12);
    quint64 cdOffset = le32(tail, eocd + 16);
    const quint16 disk = le16(tail, eocd + 4);
    const quint16 cdDisk = le16(tail, eocd + 6);
    if (disk != 0 || cdDisk != 0) {
        fail.error = QStringLiteral(
            "%1 is a multi-disk zip archive, which Files cannot browse.")
                         .arg(QFileInfo(archivePath).fileName());
        return fail;
    }
    if (count == 0xFFFF || cdSize == 0xFFFFFFFF
        || cdOffset == 0xFFFFFFFF) {
        // Zip64: locator sits immediately before the EOCD.
        if (eocd < 20 || le32(tail, eocd - 20) != 0x07064b50) {
            fail.error = QStringLiteral(
                "%1 has a damaged zip64 directory.")
                             .arg(QFileInfo(archivePath).fileName());
            return fail;
        }
        const quint64 recordAt = le64(tail, eocd - 20 + 8);
        if (recordAt + 56 > quint64(fileSize)
            || !f.seek(qint64(recordAt))) {
            fail.error = QStringLiteral(
                "%1 has a damaged zip64 directory.")
                             .arg(QFileInfo(archivePath).fileName());
            return fail;
        }
        const QByteArray record = f.read(56);
        if (record.size() < 56 || le32(record, 0) != 0x06064b50) {
            fail.error = QStringLiteral(
                "%1 has a damaged zip64 directory.")
                             .arg(QFileInfo(archivePath).fileName());
            return fail;
        }
        count = le64(record, 32);
        cdSize = le64(record, 40);
        cdOffset = le64(record, 48);
    }
    if (cdOffset > quint64(fileSize)
        || cdSize > quint64(fileSize) - cdOffset) {
        fail.error = QStringLiteral(
            "%1 is damaged: its directory points outside the file.")
                         .arg(QFileInfo(archivePath).fileName());
        return fail;
    }
    if (!f.seek(qint64(cdOffset))) {
        fail.error = QStringLiteral("Could not read %1: %2")
                         .arg(QFileInfo(archivePath).fileName(),
                              f.errorString());
        return fail;
    }
    // Read the directory in one bounded pass; a directory larger
    // than the cap needs only its first `cap` entries parsed, but
    // entries are variable-length, so read up to a generous bound
    // and stop parsing at the cap.
    const qint64 cdRead = qMin<qint64>(
        qint64(cdSize), qint64(cap) * 4096 + 1048576);
    const QByteArray cd = f.read(cdRead);
    QList<Entry> raw;
    int skipped = 0;
    bool linkOrSpecialSeen = false;
    // Parse every central record the directory actually
    // holds, NOT the EOCD entry count: unzip/bsdtar scan the
    // directory itself, so a count that under-reports would
    // hide a symlink record from this listing while the
    // extractor still creates it (verified against unzip).
    // Any count/directory divergence is a skipped entry, and
    // whole-archive extraction refuses on skipped entries.
    bool truncated = count > quint64(cap)
        || cdSize > quint64(cdRead);
    quint64 recordsParsed = 0;
    qsizetype at = 0;
    while (at + 46 <= cd.size() && le32(cd, at) == 0x02014b50) {
        if (raw.size() + skipped >= cap) { truncated = true; break; }
        ++recordsParsed;
        const quint16 madeBy = le16(cd, at + 4);
        const quint16 flags = le16(cd, at + 8);
        const quint16 modTime = le16(cd, at + 12);
        const quint16 modDate = le16(cd, at + 14);
        quint64 uncompressed = le32(cd, at + 24);
        quint64 compressed = le32(cd, at + 20);
        const quint16 nameLen = le16(cd, at + 28);
        const quint16 extraLen = le16(cd, at + 30);
        const quint16 commentLen = le16(cd, at + 32);
        quint64 localOffset = le32(cd, at + 42);
        const quint32 extAttrs = le32(cd, at + 38);
        if (at + 46 + nameLen + extraLen + commentLen > cd.size()) {
            truncated = true;
            break;
        }
        const QByteArray nameBytes =
            cd.mid(at + 46, nameLen);
        const QByteArray extra =
            cd.mid(at + 46 + nameLen, extraLen);
        // Zip64 extra field carries the real values, in order,
        // for whichever fixed fields overflowed.
        for (qsizetype e = 0; e + 4 <= extra.size();) {
            const quint16 id = le16(extra, e);
            const quint16 len = le16(extra, e + 2);
            if (e + 4 + len > extra.size()) break;
            if (id == 0x0001) {
                qsizetype p = e + 4;
                const qsizetype end = p + len;
                if (uncompressed == 0xFFFFFFFF && p + 8 <= end) {
                    uncompressed = le64(extra, p); p += 8;
                }
                if (compressed == 0xFFFFFFFF && p + 8 <= end) {
                    compressed = le64(extra, p); p += 8;
                }
                if (localOffset == 0xFFFFFFFF && p + 8 <= end)
                    localOffset = le64(extra, p);
            }
            e += 4 + len;
        }
        at += 46 + nameLen + extraLen + commentLen;
        // The local header the extractor will actually read
        // must agree with this central record (name, and the
        // sizes when they are stored locally): a divergence
        // means the checked entry is not the extracted entry.
        // Counted as skipped, so extraction refuses; browsing
        // still shows the central view. (A size lie repeated
        // in both headers is caught by the extraction size
        // monitor, not here.)
        {
            bool localOk = localOffset + 30 <= quint64(fileSize)
                && f.seek(qint64(localOffset));
            const QByteArray local = localOk ? f.read(30) : QByteArray();
            localOk = local.size() == 30
                && le32(local, 0) == 0x04034b50
                && le16(local, 26) == nameLen
                && f.read(nameLen) == nameBytes;
            if (localOk && !(flags & 0x0008)) {
                const quint32 localCompressed = le32(local, 18);
                const quint32 localUncompressed = le32(local, 22);
                if ((localCompressed != 0xFFFFFFFF
                     && localCompressed != compressed)
                    || (localUncompressed != 0xFFFFFFFF
                        && localUncompressed != uncompressed))
                    localOk = false;
            }
            if (!localOk) ++skipped;
        }
        // Names are UTF-8 when flag bit 11 says so; older tools
        // wrote CP437, which Latin-1 approximates for display.
        // Extraction matches the decoded name, so a name that
        // does not round-trip fails honestly at open time.
        QString name;
        if (flags & 0x0800)
            name = QString::fromUtf8(nameBytes);
        else {
            const QString utf8 = QString::fromUtf8(nameBytes);
            name = utf8.toUtf8() == nameBytes
                ? utf8 : QString::fromLatin1(nameBytes);
        }
        bool wasDir = false;
        const QString path = normaliseEntryPath(name, &wasDir);
        // Link/special type bits are judged whatever creator
        // the record claims: unzip/bsdtar ignore them for a
        // non-unix creator today, but extraction safety must
        // not rest on every tool keeping that rule.
        const int unixMode = int(extAttrs >> 16);
        const bool linkOrSpecial = S_ISLNK(unixMode)
            || ((unixMode & S_IFMT) != 0 && !S_ISREG(unixMode)
                && !S_ISDIR(unixMode));
        if (path.isEmpty()) {
            if (linkOrSpecial) linkOrSpecialSeen = true;
            if (!isRootEntryName(name)) ++skipped;
            continue;
        }
        Entry entry;
        entry.path = path;
        entry.rawPath = name;
        entry.encrypted = (flags & 0x0001) != 0;
        entry.size = qint64(uncompressed);
        entry.compressedSize = qint64(compressed);
        entry.modified = dosDateTime(modDate, modTime);
        entry.isDir = wasDir;
        if ((madeBy >> 8) == 3) // created on unix: mode is real
            entry.mode = unixMode & 07777;
        if (S_ISDIR(unixMode)) entry.isDir = true;
        else if (S_ISLNK(unixMode)) entry.isSymlink = true;
        else if (linkOrSpecial) entry.isSpecial = true;
        if (entry.isDir) entry.size = 0;
        raw.append(entry);
    }
    if (recordsParsed == 0 && count > 0) {
        fail.error = QStringLiteral(
            "%1 is damaged: its directory cannot be read.")
                         .arg(QFileInfo(archivePath).fileName());
        return fail;
    }
    // Directory bytes the record scan did not consume, or a
    // count that disagrees with the records present: the
    // extractor may see entries this listing did not judge.
    if (!truncated
        && (recordsParsed != count || at != qsizetype(cdSize)))
        ++skipped;
    return finalise(raw, truncated, skipped, linkOrSpecialSeen);
}

// ---- Tar: bsdtar / GNU tar listing ------------------------------

Listing listTar(const QString& archivePath, int cap) {
    Listing fail;
    const QString bsdtar =
        trustedExe(QStringLiteral("bsdtar"));
    const QString tool = !bsdtar.isEmpty()
        ? bsdtar
        : trustedExe(QStringLiteral("tar"));
    if (tool.isEmpty()) {
        fail.error = QStringLiteral(
            "Browsing %1 needs bsdtar or tar, which is not installed.")
                         .arg(QFileInfo(archivePath).fileName());
        return fail;
    }
    const bool isBsd = QFileInfo(tool).fileName()
        == QStringLiteral("bsdtar");
    // --full-time/--quoting-style are GNU spellings; bsdtar's
    // default listing already carries a year or a time.
    const QStringList args = isBsd
        ? QStringList{QStringLiteral("-tvf"), archivePath}
        : QStringList{QStringLiteral("--full-time"),
                      QStringLiteral("--quoting-style=literal"),
                      QStringLiteral("-tvf"), archivePath};
    const qint64 maxOut = qint64(cap) * 512 + 1048576;
    const RunResult run = runTool(tool, args, maxOut, kListTimeoutMs);
    if (!run.started) {
        fail.error = QStringLiteral("Could not start %1 to list %2.")
                         .arg(QFileInfo(tool).fileName(),
                              QFileInfo(archivePath).fileName());
        return fail;
    }
    // GNU:  -rw-r--r-- user/group 123 2026-12-19 11:14:36 name
    // bsdtar: -rw-r--r-- 0 user group 123 Dec 19 2026 name
    static const QRegularExpression gnuLine(QStringLiteral(
        R"(^(.)(.........)\s+\S+\s+(\d+)\s+(\d{4}-\d{2}-\d{2})\s+(\d{2}:\d{2}(?::\d{2})?)\s+(.*)$)"));
    static const QRegularExpression bsdLine(QStringLiteral(
        R"(^(.)(.........)\s+\d+\s+\S+\s+\S+\s+(\d+)\s+(\w{3})\s+(\d{1,2})\s+(\d{4}|\d{1,2}:\d{2})\s+(.*)$)"));
    static const QHash<QString, int> months = {
        {QStringLiteral("Jan"), 1}, {QStringLiteral("Feb"), 2},
        {QStringLiteral("Mar"), 3}, {QStringLiteral("Apr"), 4},
        {QStringLiteral("May"), 5}, {QStringLiteral("Jun"), 6},
        {QStringLiteral("Jul"), 7}, {QStringLiteral("Aug"), 8},
        {QStringLiteral("Sep"), 9}, {QStringLiteral("Oct"), 10},
        {QStringLiteral("Nov"), 11}, {QStringLiteral("Dec"), 12}};
    QList<Entry> raw;
    int skipped = 0;
    bool linkOrSpecialSeen = false;
    bool truncated = run.cappedOut;
    const QStringList lines =
        QString::fromUtf8(run.out).split(QLatin1Char('\n'));
    for (const QString& line : lines) {
        if (line.isEmpty()) continue;
        if (raw.size() + skipped >= cap) { truncated = true; break; }
        QRegularExpressionMatch m = gnuLine.match(line);
        const bool gnu = m.hasMatch();
        if (!gnu) m = bsdLine.match(line);
        if (!m.hasMatch()) { ++skipped; continue; }
        const QChar type = m.captured(1).at(0);
        QString name = m.captured(gnu ? 6 : 7);
        QString linkTarget;
        // Only link entries carry the " -> "/" link to " suffix;
        // a regular file may legitimately contain those words.
        if (type == QLatin1Char('l')) {
            const int at = name.indexOf(QStringLiteral(" -> "));
            if (at >= 0) {
                linkTarget = name.mid(at + 4);
                name = name.left(at);
            }
        } else if (type == QLatin1Char('h')) {
            const int at = name.indexOf(QStringLiteral(" link to "));
            if (at >= 0) {
                linkTarget = name.mid(at + 9);
                name = name.left(at);
            }
        }
        bool wasDir = false;
        const QString path = normaliseEntryPath(name, &wasDir);
        if (path.isEmpty()) {
            if (type != QLatin1Char('-')
                && type != QLatin1Char('d'))
                linkOrSpecialSeen = true;
            if (!isRootEntryName(name)) ++skipped;
            continue;
        }
        Entry entry;
        entry.path = path;
        entry.rawPath = name;
        entry.isDir = type == QLatin1Char('d') || wasDir;
        entry.isSymlink = type == QLatin1Char('l');
        entry.isHardlink = type == QLatin1Char('h');
        entry.isSpecial = type != QLatin1Char('-')
            && type != QLatin1Char('d') && type != QLatin1Char('l')
            && type != QLatin1Char('h');
        entry.size = entry.isDir ? 0 : m.captured(3).toLongLong();
        entry.mode = modeFromPerms(m.captured(2));
        entry.linkTarget = linkTarget;
        if (gnu) {
            entry.modified = QDateTime::fromString(
                m.captured(4) + QLatin1Char(' ') + m.captured(5),
                m.captured(5).size() > 5
                    ? QStringLiteral("yyyy-MM-dd HH:mm:ss")
                    : QStringLiteral("yyyy-MM-dd HH:mm"));
        } else {
            const int month = months.value(m.captured(4), 0);
            const QString yearOrTime = m.captured(6);
            if (month > 0) {
                if (yearOrTime.contains(QLatin1Char(':'))) {
                    // ls grammar: a time means "within the last
                    // six months"; pick the year that makes the
                    // date not-future, like ls readers expect.
                    const QDate today = QDate::currentDate();
                    QDate d(today.year(), month,
                            m.captured(5).toInt());
                    if (d.isValid() && d > today.addDays(1))
                        d = d.addYears(-1);
                    entry.modified = QDateTime(
                        d, QTime::fromString(yearOrTime,
                                             QStringLiteral("H:mm")));
                } else {
                    entry.modified = QDateTime(
                        QDate(yearOrTime.toInt(), month,
                              m.captured(5).toInt()),
                        QTime(0, 0));
                }
            }
        }
        raw.append(entry);
    }
    if (raw.isEmpty() && !truncated) {
        if (run.timedOut) {
            fail.error = QStringLiteral(
                "Listing %1 timed out — the archive may be damaged "
                "or too large to browse.")
                             .arg(QFileInfo(archivePath).fileName());
            return fail;
        }
        if (run.exitCode != 0) {
            const QString why = firstLine(run.err);
            fail.error = why.isEmpty()
                ? QStringLiteral("Could not list %1.")
                      .arg(QFileInfo(archivePath).fileName())
                : QStringLiteral("Could not list %1: %2")
                      .arg(QFileInfo(archivePath).fileName(), why);
            return fail;
        }
        // Exit 0 with no entries: a genuinely empty archive.
    }
    if (run.timedOut && raw.size() + skipped < cap) {
        fail.error = QStringLiteral(
            "Listing %1 timed out — the archive may be damaged "
            "or too large to browse.")
                         .arg(QFileInfo(archivePath).fileName());
        return fail;
    }
    return finalise(raw, truncated, skipped, linkOrSpecialSeen);
}

} // namespace

Kind kindForName(const QString& name) {
    const QString lower = name.toLower();
    if (lower.endsWith(QStringLiteral(".zip"))) return Kind::Zip;
    static const QStringList tarSuffixes = {
        QStringLiteral(".tar"), QStringLiteral(".tar.gz"),
        QStringLiteral(".tgz"), QStringLiteral(".tar.bz2"),
        QStringLiteral(".tbz2"), QStringLiteral(".tbz"),
        QStringLiteral(".tar.xz"), QStringLiteral(".txz"),
        QStringLiteral(".tar.zst"), QStringLiteral(".tzst")};
    for (const QString& suffix : tarSuffixes)
        if (lower.endsWith(suffix)) return Kind::Tar;
    return Kind::NotArchive;
}

bool isArchiveName(const QString& name) {
    return kindForName(name) != Kind::NotArchive;
}

QString normaliseEntryPath(const QString& raw, bool* wasDir) {
    if (wasDir) *wasDir = raw.endsWith(QLatin1Char('/'));
    if (raw.contains(QChar('\0'))) return {};
    QStringList parts;
    for (const QString& part : raw.split(QLatin1Char('/'))) {
        if (part.isEmpty() || part == QStringLiteral(".")) continue;
        if (part == QStringLiteral("..")) return {};
        parts.append(part);
    }
    // An absolute name ("/etc/passwd") loses its leading slash
    // above; refuse it outright rather than quietly rebasing it
    // into the archive — extraction tools disagree about it, and
    // browsing must never present it as a safe inner file.
    if (raw.startsWith(QLatin1Char('/'))) return {};
    return parts.join(QLatin1Char('/'));
}

Listing listArchive(const QString& archivePath, int cap) {
    Listing fail;
    if (!QFileInfo(archivePath).isFile()) {
        fail.error = QStringLiteral("%1 no longer exists.")
                         .arg(QFileInfo(archivePath).fileName());
        return fail;
    }
    switch (kindForName(archivePath)) {
    case Kind::Zip: return listZip(archivePath, cap);
    case Kind::Tar: return listTar(archivePath, cap);
    case Kind::NotArchive:
        fail.error = QStringLiteral(
            "%1 is not an archive Files can browse (.zip or .tar).")
                         .arg(QFileInfo(archivePath).fileName());
        return fail;
    }
    return fail;
}

Listing listZipArchive(const QString& archivePath, int cap) {
    Listing fail;
    if (!QFileInfo(archivePath).isFile()) {
        fail.error = QStringLiteral("%1 no longer exists.")
                         .arg(QFileInfo(archivePath).fileName());
        return fail;
    }
    return listZip(archivePath, cap);
}

Extracted extractEntry(const QString& archivePath, const Entry& entry,
                       qint64 maxBytes) {
    Extracted out;
    const QString archiveName = QFileInfo(archivePath).fileName();
    const QString entryName =
        QFileInfo(entry.path).fileName();
    if (entry.isDir) {
        out.error = QStringLiteral("%1 is a folder inside %2.")
                        .arg(entryName, archiveName);
        return out;
    }
    if (entry.isSymlink || entry.isHardlink) {
        out.error = QStringLiteral(
            "%1 is an alias inside %2; Files will not follow it "
            "out of the archive.")
                        .arg(entryName, archiveName);
        return out;
    }
    if (entry.isSpecial) {
        out.error = QStringLiteral(
            "%1 is a special file inside %2 and cannot be opened.")
                        .arg(entryName, archiveName);
        return out;
    }
    if (entry.encrypted) {
        out.error = QStringLiteral(
            "%1 is password-protected inside %2. Files cannot "
            "open it without the password.")
                        .arg(entryName, archiveName);
        return out;
    }
    if (normaliseEntryPath(entry.rawPath).isEmpty()
        && normaliseEntryPath(entry.path).isEmpty()) {
        out.error = QStringLiteral(
            "%1 has an unsafe path inside %2 and was refused.")
                        .arg(entryName, archiveName);
        return out;
    }
    Kind kind = kindForName(archivePath);
    if (kind == Kind::NotArchive) {
        // Zip-container document (.docx/.odt/.epub...): the
        // unzip fallback must still apply when bsdtar is absent.
        QFile magic(archivePath);
        if (magic.open(QIODevice::ReadOnly)
            && magic.read(2) == QByteArrayLiteral("PK"))
            kind = Kind::Zip;
    }
    const QString bsdtar =
        trustedExe(QStringLiteral("bsdtar"));
    QString tool;
    QStringList args;
    if (!bsdtar.isEmpty()) {
        tool = bsdtar;
        args = {QStringLiteral("-xOf"), archivePath,
                escapePattern(entry.rawPath)};
    } else if (kind == Kind::Zip) {
        tool = trustedExe(QStringLiteral("unzip"));
        args = {QStringLiteral("-p"), QStringLiteral("-q"),
                QStringLiteral("--"), archivePath,
                escapePattern(entry.rawPath)};
    } else if (kind == Kind::Tar) {
        tool = trustedExe(QStringLiteral("tar"));
        args = {QStringLiteral("-xOf"), archivePath,
                QStringLiteral("--no-wildcards"),
                QStringLiteral("--"), entry.rawPath};
    }
    if (tool.isEmpty()) {
        out.error = QStringLiteral(
            "Opening items inside %1 needs %2, which is not installed.")
                        .arg(archiveName,
                             kind == Kind::Zip
                                 ? QStringLiteral("bsdtar or unzip")
                                 : QStringLiteral("bsdtar or tar"));
        return out;
    }
    const RunResult run =
        runTool(tool, args, maxBytes, kExtractTimeoutMs);
    if (!run.started) {
        out.error = QStringLiteral("Could not start %1.")
                        .arg(QFileInfo(tool).fileName());
        return out;
    }
    if (run.timedOut) {
        out.error = QStringLiteral(
            "Reading %1 from %2 timed out.")
                        .arg(entryName, archiveName);
        return out;
    }
    out.data = run.out;
    out.truncated = run.cappedOut;
    if (out.truncated) {
        out.data.truncate(int(maxBytes));
        out.ok = true; // a capped head is what preview asked for
        return out;
    }
    // unzip exit 1 is a warning (e.g. extra bytes); with the full
    // entry in hand the data is usable. Anything else is failure.
    const bool warningOnly = kind == Kind::Zip && bsdtar.isEmpty()
        && run.exitCode == 1
        && out.data.size() == entry.size;
    if (run.exitCode != 0 && !warningOnly) {
        const QString why = firstLine(run.err);
        out.data.clear();
        out.error = why.isEmpty()
            ? QStringLiteral("Could not read %1 from %2.")
                  .arg(entryName, archiveName)
            : QStringLiteral("Could not read %1 from %2: %3")
                  .arg(entryName, archiveName, why);
        return out;
    }
    if (entry.size >= 0 && out.data.size() != entry.size) {
        out.data.clear();
        out.error = QStringLiteral(
            "%1 inside %2 is damaged (expected %3 bytes, got %4).")
                        .arg(entryName, archiveName)
                        .arg(entry.size)
                        .arg(out.data.size());
        return out;
    }
    out.ok = true;
    return out;
}

} // namespace ArchiveBrowse
