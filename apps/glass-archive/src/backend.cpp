#include "backend.h"
#include <cmath>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QUrl>
#include <QVariantMap>
#include <QSet>
#include <algorithm>
#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/xattr.h>
#include <unistd.h>

namespace {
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
QString kindOf(const QString& name, bool folder, bool link) {
    if (folder) return QStringLiteral("Folder");
    if (link) return QStringLiteral("Link");
    const QString ext = QFileInfo(name).suffix().toLower();
    // Backend batch833: the suffix is entry/source-name
    // controlled and archive entry names are not bounded by
    // the 255-byte on-disk limit, so echoing it verbatim put
    // an unbounded, multiline or bidi-spoofed string in the
    // Kind column ("x. pdf document" read " PDF DOCUMENT
    // file"). Echo only an extension-like suffix (the Files
    // kindFor rule, batch418); anything else is plain "File".
    // Legit kinds (XYZ, C++, H264) are unchanged.
    bool echoable = !ext.isEmpty() && ext.size() <= 16;
    for (const QChar c : ext) {
        if (!c.isLetterOrNumber() && c != QLatin1Char('+')
            && c != QLatin1Char('-') && c != QLatin1Char('_'))
            echoable = false;
    }
    if (!echoable) return QStringLiteral("File");
    return ext.toUpper() + QStringLiteral(" file");
}
QStringList rowNames(const QVariantList& rows) {
    QStringList names;
    for (const QVariant& rv : rows) {
        QString name = rv.toMap().value(QStringLiteral("name")).toString();
        while (name.endsWith(QLatin1Char('/'))) name.chop(1);
        if (!name.isEmpty() && !names.contains(name)) names << name;
    }
    return names;
}
QString cleanEntryName(QString name) {
    while (name.endsWith(QLatin1Char('/'))) name.chop(1);
    return name;
}
// Entry name with empty and "." components dropped: the path
// the extraction tool will actually write. "./a/evil",
// "a/./evil" and "a//evil" all land at a/evil, so every
// write-through / ancestor judgement must compare this form,
// never the raw stored name -- a raw prefix check misses all
// three spellings of writing through a link entry "a".
QString normalisedEntryPath(const QString& name) {
    QStringList parts;
    for (const QString& part : name.split(QLatin1Char('/')))
        if (!part.isEmpty() && part != QStringLiteral("."))
            parts << part;
    return parts.join(QLatin1Char('/'));
}
// Fd-relative traversal of the extraction destination: every
// scope judgement (monitor / cleanup / strip, and the scope
// checks in startExtract) walks component by component with
// openat + O_NOFOLLOW from a destination fd opened the same
// way, so an implicit-parent folder swapped for a symlink
// mid-job (or a destination swapped for one) is never
// followed — a path-based lstat/unlink/chmod only guards the
// final component and would happily act on the link target's
// children. A swapped parent simply fails the traversal
// (ELOOP/ENOTDIR) and the path is treated as not this job's.
// A destination swapped for another real folder passes the
// no-follow open, so each sweep additionally fstat-compares
// the opened destination fd against the identity recorded
// at job start (destIdentityVerified) and refuses to judge,
// unlink or chmod on a mismatch.
struct Fd {
    int fd = -1;
    explicit Fd(int f = -1) : fd(f) {}
    ~Fd() { if (fd >= 0) ::close(fd); }
    Fd(const Fd&) = delete;
    Fd& operator=(const Fd&) = delete;
    Fd(Fd&& other) noexcept : fd(other.fd) { other.fd = -1; }
    Fd& operator=(Fd&& other) noexcept {
        if (this != &other) {
            if (fd >= 0) ::close(fd);
            fd = other.fd;
            other.fd = -1;
        }
        return *this;
    }
};
int openDestDir(const QString& dest) {
    return ::open(QFile::encodeName(dest).constData(),
                  O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
}
// Open the parent folder of a normalised relative path
// fd-relative (no component followed), returning it plus the
// leaf name. Empty / "." / ".." components refuse outright:
// scope paths are normalisedEntryPath output or readdir names,
// so one appearing means the path is not ours to touch. The
// raw-byte form is the real one: fresh-folder readdir names
// are carried as the bytes on disk, never decoded, so a
// non-UTF-8 name is judged as itself instead of a mangled
// spelling whose lstat fails and escapes the bomb limits.
bool openParentRelRaw(int destFd, const QByteArray& rel,
                      Fd& parent, QByteArray& leaf) {
    const QList<QByteArray> parts = rel.split('/');
    if (destFd < 0 || parts.isEmpty()) { errno = EINVAL; return false; }
    for (const QByteArray& part : parts)
        if (part.isEmpty() || part == "." || part == "..") {
            errno = EINVAL;
            return false;
        }
    leaf = parts.last();
    Fd cur(::dup(destFd));
    if (cur.fd < 0) return false;
    for (int i = 0; i + 1 < parts.size(); ++i) {
        const int next = ::openat(
            cur.fd, parts.at(i).constData(),
            O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (next < 0) return false;
        cur = Fd(next);
    }
    parent = std::move(cur);
    return true;
}
bool openParentRel(int destFd, const QString& rel, Fd& parent,
                   QByteArray& leaf) {
    return openParentRelRaw(destFd, QFile::encodeName(rel),
                            parent, leaf);
}
bool lstatRelRaw(int destFd, const QByteArray& rel,
                 struct stat& st) {
    Fd parent;
    QByteArray leaf;
    return openParentRelRaw(destFd, rel, parent, leaf)
        && ::fstatat(parent.fd, leaf.constData(), &st,
                     AT_SYMLINK_NOFOLLOW) == 0;
}
bool lstatRel(int destFd, const QString& rel, struct stat& st) {
    return lstatRelRaw(destFd, QFile::encodeName(rel), st);
}
bool unlinkRel(int destFd, const QString& rel, bool isDir) {
    Fd parent;
    QByteArray leaf;
    return openParentRel(destFd, rel, parent, leaf)
        && ::unlinkat(parent.fd, leaf.constData(),
                      isDir ? AT_REMOVEDIR : 0) == 0;
}
QString identityOf(const struct stat& st) {
    return QStringLiteral("%1:%2").arg(qulonglong(st.st_dev))
                                  .arg(qulonglong(st.st_ino));
}
// Destination identity gate, shared by the monitor / cleanup
// / strip sweeps: the folder a sweep is about to judge,
// unlink in or chmod in must be the very folder startExtract
// recorded (dev:ino), fstat-compared on the opened fd.
// Opening by path with O_NOFOLLOW only proves the final
// component is not a link, so a destination renamed away and
// replaced by another real folder mid-job would otherwise
// have its listed-name files counted, deleted and chmodded
// as this job's. An empty recorded identity is unknown,
// never a pass: startExtract records it for a pre-existing
// destination and for a fresh folder it just created alike,
// so empty means recording failed and the folder now at the
// path was never verified as this job's.
bool destIdentityVerified(int destFd, const QString& recorded) {
    if (destFd < 0 || recorded.isEmpty()) return false;
    struct stat st {};
    return ::fstat(destFd, &st) == 0
        && identityOf(st) == recorded;
}
// Open a folder by raw relative path fd-relative (empty
// path = the destination itself), one component at a time
// with O_NOFOLLOW, holding a single fd however deep the
// path is. -1 with errno set on failure.
int openDirRelRaw(int destFd, const QByteArray& rel) {
    Fd cur(::dup(destFd));
    if (cur.fd < 0) return -1;
    if (rel.isEmpty()) {
        const int fd = cur.fd;
        cur.fd = -1;
        return fd;
    }
    for (const QByteArray& part : rel.split('/')) {
        if (part.isEmpty() || part == "." || part == "..") {
            errno = EINVAL;
            return -1;
        }
        const int next = ::openat(
            cur.fd, part.constData(),
            O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (next < 0) return -1;
        cur = Fd(next);
    }
    const int fd = cur.fd;
    cur.fd = -1;
    return fd;
}
// Fresh-folder sweep scope, collected fd-relative: a folder
// swapped for a symlink is listed as the link itself and
// never descended into. The walk is iterative over a stack
// of folder paths — no recursion, and no fd held per level:
// each folder is reopened by its relative path (components
// no-follow) and closed before the next, so a tree thousands
// of levels deep costs the same few fds as a flat one.
// Names stay raw bytes (see openParentRelRaw). The walk is
// budgeted, and blowing the budget trips the monitor instead
// of silently undercounting: more entries than the entry
// cap, a tree deeper than 512 levels, or a folder that
// cannot be read at all (a 0000 folder's contents are
// unjudgeable, and
// EMFILE must never read as "small tree"). A folder that
// vanished or was swapped for a link/file between listing
// and opening is the one tolerated miss: it is already in
// scope as itself, and the next scan (or the post-extract
// re-judge, when nothing is moving) judges what is there.
enum class ScopeCollect {
    Complete,
    TooManyEntries,
    TooDeep,
    Incomplete,
};
ScopeCollect collectScopeRel(int destFd, qint64 maxEntries,
                             QList<QByteArray>& scope) {
    constexpr int kMaxScopeDepth = 512;
    struct PendingDir {
        QByteArray rel;
        int depth;
    };
    QList<PendingDir> stack;
    stack.append({QByteArray(), 0});
    while (!stack.isEmpty()) {
        const PendingDir cur = stack.takeLast();
        Fd dirFd(openDirRelRaw(destFd, cur.rel));
        if (dirFd.fd < 0) {
            if (!cur.rel.isEmpty()
                    && (errno == ENOENT || errno == ENOTDIR
                        || errno == ELOOP))
                continue; // raced swap/vanish, re-judged
            return ScopeCollect::Incomplete;
        }
        Fd readFd(::dup(dirFd.fd));
        if (readFd.fd < 0) return ScopeCollect::Incomplete;
        DIR* dir = ::fdopendir(readFd.fd);
        if (!dir) return ScopeCollect::Incomplete;
        readFd.fd = -1; // owned by dir now
        // errno is reset before every readdir: EOF leaves it
        // untouched, so a stale ENOENT from a vanished entry
        // above must not read as a directory read error.
        while (true) {
            errno = 0;
            const dirent* ent = ::readdir(dir);
            if (!ent) break;
            const QByteArray name(ent->d_name);
            if (name == "." || name == "..") continue;
            const int depth = cur.depth + 1;
            if (depth > kMaxScopeDepth) {
                ::closedir(dir);
                return ScopeCollect::TooDeep;
            }
            const QByteArray rel = cur.rel.isEmpty()
                ? name : cur.rel + '/' + name;
            scope.append(rel);
            if (scope.size() > maxEntries) {
                ::closedir(dir);
                return ScopeCollect::TooManyEntries;
            }
            struct stat st {};
            if (::fstatat(dirFd.fd, ent->d_name, &st,
                          AT_SYMLINK_NOFOLLOW) != 0) {
                if (errno == ENOENT) continue; // vanished
                ::closedir(dir);
                return ScopeCollect::Incomplete;
            }
            if (S_ISDIR(st.st_mode))
                stack.append({rel, depth});
        }
        const int readErr = errno;
        ::closedir(dir);
        if (readErr != 0) return ScopeCollect::Incomplete;
    }
    return ScopeCollect::Complete;
}
// chmod a leaf without following it, for the case opening it
// fails (a 04000 setuid file cannot be opened O_RDONLY by its
// owner, but its bits still have to go). fchmodat2 with
// AT_SYMLINK_NOFOLLOW where the kernel has it; no path-based
// fallback — following a swapped final symlink is exactly
// what this sweep must never do.
bool chmodLeafNoFollow(int parentFd, const QByteArray& leaf,
                       mode_t mode) {
#ifdef SYS_fchmodat2
    if (::syscall(SYS_fchmodat2, parentFd, leaf.constData(),
                  mode, AT_SYMLINK_NOFOLLOW) == 0)
        return true;
#endif
    return false;
}
// Strip a restored security.capability xattr — setuid by
// another name. Extraction never asks for xattrs, but a tool
// that restored one must not leave it behind, and a removal
// that fails must be counted, never ignored: removing file
// capabilities needs CAP_SETFCAP, so an owner without it gets
// EPERM on a capability that is really there, and the user
// has to be told to check the item before running it. The
// getxattr probe first keeps absence honest on filesystems
// with no xattr support at all (ENODATA / EOPNOTSUPP = no
// capability can be stored there, nothing to strip, no false
// warning on every file extracted to a FAT stick).
bool stripCapabilityFd(int fd) {
    if (::fgetxattr(fd, "security.capability", nullptr, 0)
            >= 0)
        return ::fremovexattr(fd, "security.capability") == 0
            || errno == ENODATA;
    return errno == ENODATA || errno == EOPNOTSUPP;
}
// The unopenable-leaf form (a 0000/04000 file its owner
// cannot open O_RDONLY, and fremovexattr on an O_PATH fd is
// EBADF): lgetxattr/lremovexattr through the pinned parent
// fd via /proc/self/fd, so no parent component is ever
// re-resolved by path and a final component swapped for a
// symlink is acted on as the link itself, never its target.
// The leaf's identity is checked against the judged inode
// before and after: a swap mid-removal means the removal
// may have hit a foreign inode while the judged file still
// carries its capability — that counts as failed.
bool stripCapabilityLeaf(int parentFd, const QByteArray& leaf,
                         const struct stat& judged) {
    struct stat again {};
    if (::fstatat(parentFd, leaf.constData(), &again,
                  AT_SYMLINK_NOFOLLOW) != 0
            || identityOf(again) != identityOf(judged))
        return false;
    const QByteArray path = QByteArrayLiteral("/proc/self/fd/")
        + QByteArray::number(parentFd) + '/' + leaf;
    bool ok;
    if (::lgetxattr(path.constData(), "security.capability",
                    nullptr, 0) >= 0)
        ok = ::lremovexattr(path.constData(),
                            "security.capability") == 0
            || errno == ENODATA;
    else
        ok = errno == ENODATA || errno == EOPNOTSUPP;
    if (!ok) return false;
    struct stat after {};
    return ::fstatat(parentFd, leaf.constData(), &after,
                     AT_SYMLINK_NOFOLLOW) == 0
        && identityOf(after) == identityOf(judged);
}
// Selected roots with any root already covered by another
// selected folder dropped (selection order kept, names verbatim
// as listed): tar is named only these, because naming a folder
// and its descendant too makes tar report the descendant "not
// found" once the folder member has streamed its subtree past.
QStringList minimalRoots(const QStringList& selection) {
    QStringList roots;
    for (const QString& name : selection) {
        const QString clean = cleanEntryName(name);
        bool covered = false;
        for (const QString& other : selection) {
            const QString otherClean = cleanEntryName(other);
            if (otherClean != clean
                    && clean.startsWith(otherClean
                                        + QLatin1Char('/')))
                covered = true;
        }
        if (!covered && !roots.contains(name)) roots << name;
    }
    return roots;
}
// "'a.txt'" for one selected item, "3 selected items" for
// several -- status/job wording shared by every selection size.
QString selectionLabel(const QStringList& selection) {
    return selection.size() == 1
        ? QStringLiteral("'%1'").arg(selection.first())
        : QStringLiteral("%1 selected items").arg(selection.size());
}
// A path is unsafe when it is absolute (POSIX, backslash or drive
// letter) or any component is "..". Backslashes count as separators
// so "..\evil" cannot slip past a POSIX-only check.
bool pathUnsafe(const QString& raw) {
    QString e = raw.trimmed();
    if (e.isEmpty()) return true;
    if (e.startsWith(QLatin1Char('/')) || e.startsWith(QLatin1Char('\\')))
        return true;
    if (e.size() >= 2 && e.at(1) == QLatin1Char(':')
        && e.at(0).isLetter())
        return true;
    const QStringList parts = e.split(QRegularExpression(QStringLiteral("[/\\\\]")));
    return parts.contains(QStringLiteral(".."));
}
// A name is divergent when the listing spelling is not the
// name the tool will write, so judging / monitoring /
// cleaning up the listed spelling judges a different file:
// unzip strips control characters on extract but lists them
// in caret notation ("evil\nname.txt" lists as
// "evil^Jname.txt", extracts as "evilname.txt") and shows
// DEL raw; GNU tar lists control characters backslash-escaped
// ("\n", "\001") but writes them raw; every listing parser
// here trims trailing whitespace, and 7z sanitises trailing
// space/dot components. A lying-header entry under such a
// name would land outside the listed-only monitor/cleanup/
// strip scope (the 5ed2607c scope) and fill the disk past
// every cap, so divergent names refuse at the probe in
// every format. The caret / escape spellings also refuse a
// literal "^J" / "\n" name the listing cannot tell apart
// from the transformed one — unverifiable, so refused.
bool divergentEntryName(const QString& name,
                        const QString& format) {
    for (const QChar c : name)
        if (c.unicode() < 0x20 || c.unicode() == 0x7f)
            return true;
    for (const QString& part : name.split(QLatin1Char('/'))) {
        if (part.isEmpty() || part == QStringLiteral(".")
                || part == QStringLiteral(".."))
            continue;
        if (part.startsWith(QLatin1Char(' '))
                || part.endsWith(QLatin1Char(' '))
                || part.endsWith(QLatin1Char('.')))
            return true;
    }
    if (format == QStringLiteral("zip")) {
        for (int i = 0; i + 1 < name.size(); ++i)
            if (name.at(i) == QLatin1Char('^')
                    && (name.at(i + 1) == QLatin1Char('?')
                        || (name.at(i + 1).unicode() >= '@'
                            && name.at(i + 1).unicode() <= '_')))
                return true;
    }
    if (format == QStringLiteral("tar")) {
        for (int i = 0; i + 1 < name.size(); ++i) {
            if (name.at(i) != QLatin1Char('\\')) continue;
            const QChar next = name.at(i + 1);
            if (next == QLatin1Char('\\')) { ++i; continue; }
            if (QStringLiteral("abfnrtv").contains(next)
                    || (next >= QLatin1Char('0')
                        && next <= QLatin1Char('7')))
                return true;
        }
    }
    return false;
}
// A link target is unsafe when it is absolute (POSIX, backslash or
// drive letter), empty, or resolves — lexically, against the folder
// the link itself sits in — above the destination root. A target
// like "../a.txt" from "sub/up" stays inside and is fine for tar;
// the same target from a top-level link escapes. Hard-link targets
// are archive-root-relative instead of link-folder-relative
// (rootRelative).
bool linkTargetUnsafe(const QString& name, const QString& target,
                      bool rootRelative) {
    if (target.isEmpty()) return true;
    if (target.startsWith(QLatin1Char('/'))
            || target.startsWith(QLatin1Char('\\')))
        return true;
    if (target.size() >= 2 && target.at(1) == QLatin1Char(':')
            && target.at(0).isLetter())
        return true;
    QStringList stack;
    auto apply = [&stack](const QStringList& parts) {
        for (const QString& part : parts) {
            if (part.isEmpty() || part == QStringLiteral(".")) continue;
            if (part == QStringLiteral("..")) {
                if (stack.isEmpty()) return false; // escapes the root
                stack.removeLast();
            } else {
                stack << part;
            }
        }
        return true;
    };
    if (!rootRelative) {
        QStringList parent = name.split(QLatin1Char('/'));
        if (!parent.isEmpty()) parent.removeLast();
        if (!apply(parent)) return true;
    }
    return !apply(target.split(
        QRegularExpression(QStringLiteral("[/\\\\]"))));
}
// 23.01 accepts positive-depth targets with parent components.
// 26.06 rejects even "sub/../a.txt" after writing unrelated files.
// Use the tool banner before any archive-controlled names, and keep
// the independent containment check for every version.
bool strictSevenZipLinks(const QString& listing) {
    static const QRegularExpression banner(
        QStringLiteral(R"(\A\s*7-Zip\s+(\d+)\.(\d+)\b)"));
    const auto match = banner.match(listing.left(128));
    if (!match.hasMatch()) return true;
    const int major = match.captured(1).toInt();
    return major > 26 || (major == 26 && match.captured(2).toInt() >= 6);
}
bool sevenZipLinkDepthRefused(const QString& target, bool strict) {
    int depth = 0;
    for (const QString& part : target.split(
             QRegularExpression(QStringLiteral("[/\\\\]")))) {
        if (part.isEmpty() || part == QStringLiteral(".")) continue;
        if (strict && part == QStringLiteral("..")) return true;
        depth += part == QStringLiteral("..") ? -1 : 1;
    }
    return depth <= 0;
}
bool sevenZipLinkUnsafe(const QString& name, const QString& target, bool strict) {
    return linkTargetUnsafe(name, target, false)
        || sevenZipLinkDepthRefused(target, strict);
}
// 7z Attributes Unix mode token's type character ('-', 'd',
// 'l', 'c', 'b', 'p', 's', ...), or '-' when no mode token is
// present. A special-file token must refuse like tar's does:
// only regular files, folders and links may extract.
QChar attrsTypeChar(const QString& attrs) {
    for (const QString& token
            : attrs.split(QLatin1Char(' '), Qt::SkipEmptyParts))
        if (token.size() >= 10
                && QStringLiteral("-dlcbps").contains(token.at(0))
                && QStringLiteral("rwx-").contains(token.at(1)))
            return token.at(0);
    return QLatin1Char('-');
}
// 7z Attributes for a symbolic link carry a Unix mode token
// ("A lrwxrwxrwx", or bare "lrwxrwxrwx" on some builds).
bool attrsSayLink(const QString& attrs) {
    for (const QString& token
            : attrs.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        if (token == QStringLiteral("l")) return true;
        if (token.size() >= 10 && token.at(0) == QLatin1Char('l')
                && QStringLiteral("rwx-").contains(token.at(1)))
            return true;
    }
    return false;
}
// Tool-option environment must not widen extraction: $UNZIP
// could carry -K (keep setuid bits) or -j (flatten paths),
// $TAR_OPTIONS --absolute-names/--xattrs/--strip-components.
// The argument list is the whole extraction policy (the Files
// a27d990 rule), for listing and create children too.
// Trusted archive tools only (security batch42, mirrors shell
// trustedtool.h / Disks batch41): unzip/tar/7z/zip were
// findExecutable (PATH) resolved, so a ~/.local/bin shadow
// exiting 0 faked listing/extract/verify/create results,
// bypassed the pinned extraction policy entirely, and --
// worst -- received the archive password Archive sends on
// 7z's stdin. Resolve only in trusted system directories,
// run with a fixed trusted PATH (tar's compressor children,
// gzip/xz/zstd, cannot be shadowed either) and loader/shell
// hooks stripped. Absent from trusted dirs = honest refusal,
// never a PATH fallback. A temp-dir fake is accepted ONLY
// under explicit GLASS_ARCHIVE_TEST_HARNESS=1 (harnesses
// cannot write /usr/bin); a home-directory shadow never is.
bool exeIsHarnessFake(const QString& exe) {
    return exe.startsWith(QStringLiteral("/tmp/"))
        || exe.startsWith(QStringLiteral("/var/tmp/"))
        || exe.startsWith(QStringLiteral("/dev/shm/"));
}
QString trustedExe(const QString& name) {
    if (qEnvironmentVariable("GLASS_ARCHIVE_TEST_HARNESS")
        == QStringLiteral("1")) {
        const QString found = QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) {
            const QString canon = QFileInfo(found).canonicalFilePath();
            if (exeIsHarnessFake(canon)) return canon;
        }
    }
    for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                          "/usr/sbin", "/usr/bin", "/sbin", "/bin"}) {
        const QString cand = QLatin1String(d) + QLatin1Char('/') + name;
        if (QFileInfo(cand).isExecutable()) return cand;
    }
    return QString();
}
QProcessEnvironment scrubbedEnvironment(const QString& exe) {
    QProcessEnvironment env =
        QProcessEnvironment::systemEnvironment();
    // Compressor option vars join in batch81: tar's
    // gzip/xz/bzip2 children inherit GZIP/XZ_OPT/
    // XZ_DEFAULTS/BZIP/BZIP2 and obey them, widening or
    // breaking the pinned create/extract policy.
    for (const char* name : {"UNZIP", "UNZIPOPT", "ZIPINFO",
                             "ZIPINFOOPT", "ZIPOPT",
                             "TAR_OPTIONS", "GZIP", "XZ_OPT",
                             "XZ_DEFAULTS", "BZIP", "BZIP2"})
        env.remove(QString::fromLatin1(name));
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
    const QString trustedPath = QStringLiteral(
        "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:"
        "/sbin:/bin");
    env.insert(QStringLiteral("PATH"),
               exeIsHarnessFake(exe)
                   ? trustedPath + QLatin1Char(':')
                         + qEnvironmentVariable("PATH")
                   : trustedPath);
    return env;
}
// Zip-bomb limits, identical to Files: declared sizes are
// judged before extracting (raw scoped entries, duplicates
// counted: they extract repeatedly), and the bytes actually
// landing are judged again while/after the tool runs, because
// declared sizes can lie in both headers at once. The ratio
// rule only bites once the payload is big enough to matter;
// the absolute caps and free space bound everything else.
struct ExtractLimits {
    qint64 maxEntries = 100000;
    qint64 maxTotalBytes = qint64(16) * 1024 * 1024 * 1024;
    qint64 maxFileBytes = qint64(8) * 1024 * 1024 * 1024;
    qint64 maxRatio = 100; // uncompressed : archive bytes
    qint64 ratioFloorBytes = qint64(64) * 1024 * 1024;
};
ExtractLimits extractLimits() {
    ExtractLimits limits;
    // Test hooks (security batch536): honoured only under the
    // explicit GLASS_ARCHIVE_TEST_HARNESS=1 opt-in, and even
    // then the environment may only LOWER a cap (so the
    // monitor / count rule can be exercised with a small
    // crafted archive); it can never raise a limit. In
    // production a leaked session env (…=1) must not break
    // every extraction.
    if (qEnvironmentVariable("GLASS_ARCHIVE_TEST_HARNESS")
        != QStringLiteral("1"))
        return limits;
    bool ok = false;
    qint64 lowered = qEnvironmentVariable(
        "GLASS_ARCHIVE_EXTRACT_MAX_TOTAL_BYTES").toLongLong(&ok);
    if (ok && lowered > 0)
        limits.maxTotalBytes = qMin(limits.maxTotalBytes, lowered);
    lowered = qEnvironmentVariable(
        "GLASS_ARCHIVE_EXTRACT_MAX_ENTRIES").toLongLong(&ok);
    if (ok && lowered > 0)
        limits.maxEntries = qMin(limits.maxEntries, lowered);
    return limits;
}
// Deepest folder containing every path in `dirs` (absolute, cleaned).
// Create runs zip/7z from here with relative source paths so entries
// never embed absolute home paths; sources from one folder store as
// bare names, scattered sources keep their relative structure.
QString commonAncestor(const QStringList& dirs) {
    if (dirs.isEmpty()) return QStringLiteral("/");
    QStringList common = dirs.first().split(QLatin1Char('/'),
                                            Qt::SkipEmptyParts);
    for (int i = 1; i < dirs.size() && !common.isEmpty(); ++i) {
        QStringList parts = dirs.at(i).split(QLatin1Char('/'),
                                             Qt::SkipEmptyParts);
        int keep = 0;
        while (keep < common.size() && keep < parts.size()
               && common.at(keep) == parts.at(keep))
            ++keep;
        common = common.mid(0, keep);
    }
    return QLatin1Char('/') + common.join(QLatin1Char('/'));
}
} // namespace

ArchiveBackend::ArchiveBackend(QObject* parent) : QObject(parent),
    m_status(QStringLiteral("Drop an archive to see its contents, or drop files to create one.")) {
    connect(&m_proc, &QProcess::readyReadStandardOutput, this, [this] {
        QString chunk = QString::fromUtf8(m_proc.readAllStandardOutput());
        m_outBuffer += chunk;
        m_progressLines += chunk.count(QLatin1Char('\n'));
        // 7z reports real percents with -bsp1; other tools report lines.
        static const QRegularExpression pct(QStringLiteral("(\\d{1,3})%"));
        auto it = pct.globalMatch(chunk);
        while (it.hasNext()) m_progressPercent = qMin(100, it.next().captured(1).toInt());
        emit changed();
    });
    connect(&m_proc, &QProcess::readyReadStandardError, this, [this] {
        m_errBuffer += QString::fromUtf8(m_proc.readAllStandardError());
    });
    connect(&m_proc, &QProcess::finished, this,
            [this](int code, QProcess::ExitStatus es) {
        m_busy = false;
        m_outBuffer += QString::fromUtf8(m_proc.readAllStandardOutput());
        m_errBuffer += QString::fromUtf8(m_proc.readAllStandardError());
        QString err = m_errBuffer.trimmed();
        Job job = m_jobKind;
        m_jobKind = Job::None;
        m_extractMonitor.stop();
        // Post-check the landed tree even on a clean exit: a
        // fast bomb (declared sizes lying in both headers) can
        // finish between monitor scans. A limit break outranks
        // the tool's own exit story; the partial tree goes.
        QString limitWhy = m_limitWhy;
        const bool limitBroken = job == Job::Extract
            && !m_cancelled
            && (m_limitTripped
                || !extractTreeWithinLimits(&limitWhy));
        m_limitTripped = false;
        m_limitWhy.clear();
        if (limitBroken) {
            QString note = cleanupPartialExtract();
            note += stripExtractedSpecialBits();
            setStatus(QStringLiteral("Refused: %1 broke the extraction limits while extracting (%2) — zip-bomb protection.%3")
                          .arg(QFileInfo(m_jobArchivePath).fileName(),
                               limitWhy, note), true);
        } else if (m_cancelled) {
            m_cancelled = false;
            if (job == Job::Create && !m_partialPath.isEmpty()) {
                QFile::remove(m_partialPath);
                m_passwords.remove(m_partialPath);
                setStatus(QStringLiteral("%1 cancelled — the partial archive was removed.")
                              .arg(m_job), false);
            } else if (job == Job::Extract) {
                QString note = cleanupPartialExtract();
                note += stripExtractedSpecialBits();
                setStatus(QStringLiteral("%1 cancelled.")
                              .arg(m_job) + note, true);
            } else {
                setStatus(QStringLiteral("%1 cancelled.").arg(m_job), false);
            }
        } else if (es != QProcess::NormalExit || code != 0) {
            // Encrypted archive: pause for the password and retry the
            // same action on submit, instead of a dead-end failure.
            // (Extract's pre-probe normally catches this before any
            // writing; a wrong password can still land here.)
            if ((job == Job::List || job == Job::Verify
                 || job == Job::Extract)
                    // 7-Zip can echo the password prompt before rejecting
                    // a link. A retry cannot override that extraction policy.
                    && !err.contains(QStringLiteral("Dangerous link path"), Qt::CaseInsensitive)
                    && passwordFailure(m_outBuffer + err)) {
                const PwAction action = job == Job::List ? PwAction::List
                    : job == Job::Verify ? PwAction::Verify
                                         : PwAction::Extract;
                const bool wrong = m_jobHadPassword;
                if (job == Job::Extract) {
                    // Wrong-password partial garbage never
                    // survives into the retry.
                    cleanupPartialExtract();
                    stripExtractedSpecialBits();
                }
                m_passwords.remove(m_jobArchivePath);
                if (job == Job::List) clearListing();
                askPassword(action, m_jobArchivePath,
                            m_jobIntoNewFolder, wrong,
                            m_jobSelection);
                emit changed();
                return;
            }
            QString detail = err.isEmpty() ? QString()
                : QStringLiteral(": ") + err.left(400);
            if (job == Job::Create && !m_partialPath.isEmpty()) {
                m_passwords.remove(m_partialPath);
                if (QFile::remove(m_partialPath))
                    detail += QStringLiteral(" The partial archive was removed.");
            }
            if (job == Job::Extract) {
                detail += cleanupPartialExtract();
                detail += stripExtractedSpecialBits();
            }
            if (job == Job::List) clearListing();
            setStatus(QStringLiteral("%1 failed (exit %2)%3")
                          .arg(m_job).arg(code).arg(detail), true);
        } else if (job == Job::List) {
            qint64 total = 0;
            m_unsafeCount = parseListing(formatOf(m_pendingArchive), m_outBuffer,
                                         m_rows, m_entries, total);
            m_totalText = formatBytes(total);
            QFileInfo info(m_pendingArchive);
            // Consumer contract (batch761): entry names, the
            // archive file name, source/conflict paths and status
            // text are untrusted archive/file text handed to QML
            // verbatim -- every dynamic Text sink rendering them
            // (Archive Main.qml, GlassTitle) must stay
            // textFormat: Text.PlainText, never AutoText markup
            // (an <img> entry name would be fetched on listing).
            m_archiveName = info.fileName();
            m_archiveEncrypted = false;
            for (const QVariant& rv : m_rows)
                if (rv.toMap().value(QStringLiteral("encrypted")).toBool())
                    m_archiveEncrypted = true;
            m_archiveInfo = QStringLiteral("%1 · %2 on disk")
                .arg(formatOf(m_pendingArchive).toUpper(), formatBytes(info.size()));
            if (m_archiveEncrypted)
                m_archiveInfo += QStringLiteral(" · password-protected");
            if (m_unsafeCount > 0)
                setStatus(QStringLiteral("%1 entries, %2 uncompressed. %3 entr%4 unsafe — extract will refuse this archive.")
                              .arg(m_rows.size()).arg(m_totalText)
                              .arg(m_unsafeCount)
                              .arg(m_unsafeCount == 1 ? QStringLiteral("y is")
                                                      : QStringLiteral("ies are")), true);
            else if (m_archiveEncrypted
                     && !m_passwords.contains(m_pendingArchive))
                setStatus(QStringLiteral("%1 entries, %2 uncompressed. Password-protected — extract will ask for the password.")
                              .arg(m_rows.size()).arg(m_totalText), false);
            else
                setStatus(QStringLiteral("%1 entries, %2 uncompressed. Extract checks every path again before writing.")
                              .arg(m_rows.size()).arg(m_totalText), false);
        } else if (job == Job::Verify) {
            QFile f(m_pendingArchive);
            QString hash;
            if (f.open(QIODevice::ReadOnly)) {
                QCryptographicHash h(QCryptographicHash::Sha256);
                if (h.addData(&f)) hash = QString::fromLatin1(
                    h.result().toHex());
            }
            setStatus(hash.isEmpty() ? m_success
                : m_success + QStringLiteral(" SHA-256: ") + hash,
                false);
        } else {
            setStatus(m_success + (job == Job::Extract
                                       ? stripExtractedSpecialBits()
                                       : QString()), false);
            if (job == Job::Create) {
                // Show the new archive's contents right away.
                QString created = m_partialPath;
                m_partialPath.clear();
                emit changed();
                list(created);
                return;
            }
        }
        m_partialPath.clear();
        emit changed();
    });
    connect(&m_proc, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            // No finished signal follows, so apply the same
            // cleanup the finished-failure path does: a failed
            // List drops the previous listing whole, a failed
            // Create forgets its password and partial target.
            // Extract/Verify keep the listing -- the archive on
            // screen is still the listed one.
            m_busy = false;
            m_extractMonitor.stop();
            const Job job = m_jobKind;
            m_jobKind = Job::None;
            m_cancelled = false;
            m_limitTripped = false;
            m_limitWhy.clear();
            QString detail;
            if (job == Job::Extract) {
                cleanupPartialExtract();
                stripExtractedSpecialBits();
            } else if (job == Job::List) {
                clearListing();
            } else if (job == Job::Create
                       && !m_partialPath.isEmpty()) {
                m_passwords.remove(m_partialPath);
                if (QFile::remove(m_partialPath))
                    detail = QStringLiteral(
                        " The partial archive was removed.");
            }
            m_partialPath.clear();
            setStatus(QStringLiteral("Could not start archive tool: ")
                      + m_proc.errorString() + detail, true);
            emit changed();
        }
    });
    // Extract probe: output is accumulated as it arrives (the listing
    // lines are the honest progress count); finished/error are wired
    // per stage in startProbeStage so a stale signal cannot advance
    // the wrong stage. The timer is the old 30 s blocking wait, now
    // without freezing the UI: on expiry the stage process is killed
    // and finishProbeStage applies the timeout outcome.
    connect(&m_probeProc, &QProcess::readyReadStandardOutput, this,
            [this] {
        const QByteArray chunk = m_probeProc.readAllStandardOutput();
        m_probeOut += chunk;
        m_progressLines += chunk.count('\n');
        emit changed();
    });
    connect(&m_probeProc, &QProcess::readyReadStandardError, this,
            [this] { m_probeErr += m_probeProc.readAllStandardError(); });
    m_probeTimer.setSingleShot(true);
    m_probeTimer.setInterval(30000);
    connect(&m_probeTimer, &QTimer::timeout, this, [this] {
        if (!m_probing) return;
        m_probeTimedOut = true;
        if (m_probeProc.state() == QProcess::NotRunning)
            finishProbeStage(m_probeGeneration, -1,
                             QProcess::CrashExit);
        else
            m_probeProc.kill();
    });
    // Extraction size monitor: declared sizes can lie, so the
    // tree landing on disk is judged as it lands (250 ms scans,
    // the Files cadence) and the tool is killed the moment a
    // limit breaks; the finished handler re-judges and removes
    // the partial tree.
    m_extractMonitor.setInterval(250);
    connect(&m_extractMonitor, &QTimer::timeout, this, [this] {
        if (m_jobKind != Job::Extract || m_limitTripped) return;
        QString why;
        if (!extractTreeWithinLimits(&why)) {
            m_limitTripped = true;
            m_limitWhy = why;
            m_proc.kill();
        }
    });
}
void ArchiveBackend::setStatus(const QString& text, bool error) {
    m_status = text; m_isError = error;
}
void ArchiveBackend::clearListing() {
    m_rows.clear(); m_entries.clear(); m_unsafeCount = 0;
    m_archiveName.clear(); m_archiveInfo.clear();
    m_totalText.clear(); m_archiveEncrypted = false;
}
QString ArchiveBackend::expand(const QString& p) const {
    QString t = p.trimmed();
    if (t.startsWith(QStringLiteral("file://")))
        t = QUrl(t).toLocalFile();
    return t.startsWith(QStringLiteral("~/")) ? QDir::homePath() + t.mid(1) : t;
}
// GNU tar on Arch has no --lz4 flag or LZ4 autodetection.
// This is a fixed executable in the scrubbed process PATH, never user input.
static bool isLz4Tar(const QString& path) {
    return path.endsWith(QStringLiteral(".tar.lz4"), Qt::CaseInsensitive)
        || path.endsWith(QStringLiteral(".tlz4"), Qt::CaseInsensitive);
}
static const QString lz4Filter = QStringLiteral("--use-compress-program=lz4");

QString ArchiveBackend::formatOf(const QString& path) const {
    QString lower = path.toLower();
    if (lower.endsWith(QStringLiteral(".zip"))) return QStringLiteral("zip");
    if (lower.endsWith(QStringLiteral(".tar")) || lower.contains(QStringLiteral(".tar."))
        || lower.endsWith(QStringLiteral(".tgz"))
        || lower.endsWith(QStringLiteral(".tzst"))
        || lower.endsWith(QStringLiteral(".tlz4")))
        return QStringLiteral("tar");
    return QStringLiteral("7z");
}
bool ArchiveBackend::isArchivePath(const QString& path) const {
    QString lower = expand(path).toLower();
    static const QStringList exts = {
        QStringLiteral(".zip"), QStringLiteral(".tar"),
        QStringLiteral(".tar.gz"), QStringLiteral(".tgz"),
        QStringLiteral(".tar.xz"), QStringLiteral(".tar.bz2"),
        QStringLiteral(".tar.zst"), QStringLiteral(".tzst"),
        QStringLiteral(".tar.lz4"), QStringLiteral(".tlz4"),
        QStringLiteral(".tar.lzma"),
        QStringLiteral(".7z"), QStringLiteral(".rar")};
    for (const QString& e : exts) if (lower.endsWith(e)) return true;
    return false;
}
QVariantList ArchiveBackend::createFormats() const {
    // Picker order: the two encryptable formats bracket the tar
    // family; tar compressors run smallest-typical last is wrong
    // for scanning, so they follow speed: zst/lz4 (fast), gz
    // (universal), bz2/xz/lzma (small, slow), plain tar (none).
    static const struct { const char* label; const char* value;
                          const char* detail; } kFormats[] = {
        {"Zip", ".zip", "Opens everywhere; can be password-protected."},
        {"Tar.zst", ".tar.zst", "Fast and small; needs zstd to open."},
        {"Tar.lz4", ".tar.lz4", "Fastest; needs lz4 to open."},
        {"Tar.gz", ".tar.gz", "Opens on almost anything."},
        {"Tar.xz", ".tar.xz", "Small; slower to create."},
        {"Tar.bz2", ".tar.bz2", "Smaller than gzip; slow."},
        {"Tar.lzma", ".tar.lzma", "Legacy xz-family compression."},
        {"Tar", ".tar", "No compression; keeps permissions."},
        {"7z", ".7z", "Smallest; can encrypt file names too."},
    };
    QVariantList out;
    for (const auto& f : kFormats) {
        QVariantMap m;
        m[QStringLiteral("label")] = QString::fromLatin1(f.label);
        m[QStringLiteral("value")] = QString::fromLatin1(f.value);
        m[QStringLiteral("detail")] = QString::fromLatin1(f.detail);
        out.append(m);
    }
    return out;
}
QStringList ArchiveBackend::createExtensions() const {
    // Longest first: ".tar.gz" must win over ".tar" when the
    // picker strips the suffix the user already typed.
    QStringList exts;
    for (const QVariant& v : createFormats())
        exts << v.toMap().value(QStringLiteral("value")).toString();
    exts << QStringLiteral(".tgz") << QStringLiteral(".tzst")
         << QStringLiteral(".tlz4");
    std::sort(exts.begin(), exts.end(),
              [](const QString& a, const QString& b) {
                  return a.size() > b.size(); });
    return exts;
}
bool ArchiveBackend::toolFor(const QString& path, QString& exe,
                             QStringList& listArgs, QStringList& extractArgs,
                             const QString& dest, bool skipExisting) const {
    QString format = formatOf(path);
    if (format == QStringLiteral("zip")) {
        exe = trustedExe(QStringLiteral("unzip"));
        listArgs = {QStringLiteral("-l"), path};
        // -o overwrite / -n never overwrite (skip existing files).
        extractArgs = {skipExisting ? QStringLiteral("-n")
                                    : QStringLiteral("-o"),
                       path, QStringLiteral("-d"), dest};
    } else if (format == QStringLiteral("tar")) {
        exe = trustedExe(QStringLiteral("tar"));
        listArgs = {QStringLiteral("-tvf"), path};
        // --no-same-owner: extracted items belong to the user
        // extracting, never to the archive's recorded uid/gid.
        // As root tar would otherwise restore foreign ownership
        // (and fail with exit 2 after writing the files when that
        // owner cannot be chowned, e.g. a nogroup gid); as a
        // normal user it is already the default, so this only
        // removes the root surprise. Archive Utility likewise
        // never hands extracted files to another owner.
        // --no-same-permissions (the Files rule, b9caac54): the
        // umask applies and setuid/setgid/sticky are never
        // restored, root included -- plain tar as root restores
        // a recorded 4755 exactly. The post-extract sweep below
        // still strips anything a tool (unzip/7z, or tar under
        // a zero umask for other-write) restored anyway.
        extractArgs = {QStringLiteral("-xvf"), path,
                       QStringLiteral("--no-same-owner"),
                       QStringLiteral("--no-same-permissions")};
        // GNU tar spellings (the Files rule); bsdtar restores
        // neither ACLs nor xattrs unless asked, and the sweep
        // strips a capability xattr regardless.
        if (QFileInfo(exe).fileName()
                != QStringLiteral("bsdtar"))
            extractArgs += {QStringLiteral("--no-acls"),
                            QStringLiteral("--no-xattrs")};
        if (isLz4Tar(path)) {
            listArgs.prepend(lz4Filter);
            extractArgs.prepend(lz4Filter);
        }
        extractArgs += {QStringLiteral("-C"), dest};
        if (skipExisting)
            extractArgs << QStringLiteral("--skip-old-files");
    } else {
        exe = trustedExe(QStringLiteral("7z"));
        listArgs = {QStringLiteral("l"), QStringLiteral("-slt"), path};
        // -aoa overwrite all / -aos skip existing files.
        extractArgs = {QStringLiteral("x"), QStringLiteral("-y"),
                       QStringLiteral("-bsp1"),
                       skipExisting ? QStringLiteral("-aos")
                                    : QStringLiteral("-aoa"),
                       QStringLiteral("-o") + dest, path};
    }
    return !exe.isEmpty();
}
QStringList ArchiveBackend::conflictsIn(const QVariantList& rows,
                                        const QString& dest) const {
    QStringList conflicts;
    QSet<QString> seen;
    for (const QVariant& v : rows) {
        QVariantMap row = v.toMap();
        QString name = row.value(QStringLiteral("name")).toString();
        while (name.endsWith(QLatin1Char('/'))) name.chop(1);
        if (name.isEmpty() || seen.contains(name)) continue;
        seen.insert(name);
        // An ancestor that is a plain file (or link) blocks every
        // entry under it, even when the entry itself does not exist.
        const QStringList parts = name.split(QLatin1Char('/'));
        QString cur = dest;
        bool blocked = false;
        for (int i = 0; i + 1 < parts.size(); ++i) {
            cur += QLatin1Char('/') + parts.at(i);
            QFileInfo ancestor(cur);
            if ((ancestor.exists() || ancestor.isSymbolicLink())
                && !ancestor.isDir())
                blocked = true;
        }
        QFileInfo target(dest + QLatin1Char('/') + name);
        bool exists = target.exists() || target.isSymbolicLink();
        bool folderMerges = row.value(QStringLiteral("folder")).toBool()
            && target.isDir() && !target.isSymbolicLink();
        if (blocked || (exists && !folderMerges))
            conflicts << name;
    }
    return conflicts;
}
void ArchiveBackend::clearConflict() {
    m_conflictPending = false;
    m_extractConflicts.clear();
    m_pendingRows.clear();
    m_pendingExtractPath.clear();
    m_pendingDest.clear();
    m_pendingEntryCount = 0;
    m_pendingIntoNewFolder = false;
    m_pendingSelection.clear();
}
namespace {
// 7z prompts once per encrypted entry when the password is wrong
// (zip especially), and blocks on stdin EOF instead of failing.
// Feeding the same password repeatedly lets it fail fast with
// "Wrong password"; a correct password is consumed once and the
// rest is simply never read. Still stdin-only, never argv.
QString passwordStdin(const QString& password) {
    return (password + QLatin1Char('\n')).repeated(128);
}
} // namespace
bool ArchiveBackend::passwordFailure(const QString& output) {
    const QString o = output.toLower();
    return o.contains(QStringLiteral("enter password"))
        || o.contains(QStringLiteral("wrong password"))
        || o.contains(QStringLiteral("incorrect password"))
        || o.contains(QStringLiteral("unable to get password"))
        || o.contains(QStringLiteral("password is incorrect"))
        || o.contains(QStringLiteral("cannot open encrypted"));
}
QString ArchiveBackend::passwordArchiveName() const {
    return QFileInfo(m_pwPath).fileName();
}
void ArchiveBackend::askPassword(PwAction action, const QString& path,
                                 bool intoNewFolder, bool wrong,
                                 const QStringList& selection) {
    m_pwAction = action;
    m_pwPath = path;
    m_pwIntoNewFolder = intoNewFolder;
    m_pwSelection = selection;
    m_passwordPending = true;
    m_passwordError = wrong
        ? QStringLiteral("That password did not work — try again.")
        : QString();
    setStatus(wrong
        ? QStringLiteral("Wrong password for %1 — nothing was written.")
              .arg(QFileInfo(path).fileName())
        : QStringLiteral("%1 is password-protected — enter its password to continue. Nothing was written.")
              .arg(QFileInfo(path).fileName()), wrong);
}
void ArchiveBackend::clearPasswordPause() {
    m_passwordPending = false;
    m_pwAction = PwAction::None;
    m_pwPath.clear();
    m_pwSelection.clear();
    m_passwordError.clear();
}
void ArchiveBackend::submitPassword(const QString& password) {
    if (!m_passwordPending) return;
    const PwAction action = m_pwAction;
    const QString path = m_pwPath;
    const bool intoNewFolder = m_pwIntoNewFolder;
    const QStringList selection = m_pwSelection;
    // Session-only, in memory, keyed by archive path; forgotten on
    // cancel or when an attempt proves it wrong.
    m_passwords.insert(path, password);
    clearPasswordPause();
    if (action == PwAction::List) list(path);
    else if (action == PwAction::Verify) verify(path);
    else if (action == PwAction::Extract)
        extractImpl(path, intoNewFolder, selection);
    emit changed();
}
void ArchiveBackend::cancelPassword() {
    if (!m_passwordPending) return;
    m_passwords.remove(m_pwPath);
    clearPasswordPause();
    setStatus(QStringLiteral("Password entry cancelled — nothing was written."),
              false);
    emit changed();
}
void ArchiveBackend::startExtract(const QString& full, QString dest,
                                  bool intoNewFolder, int entryCount,
                                  bool skipExisting, int conflictCount,
                                  const QStringList& entryNames,
                                  const QStringList& skipNames,
                                  const QStringList& selection,
                                  const QStringList& memberNames) {
    if (intoNewFolder) {
        // The destination was a free name when the probe ran;
        // if anything (a folder, a dangling symlink) has been
        // planted there since -- the conflict pause can last
        // as long as the user takes -- take the next free
        // suffix instead of merging into a tree the checks
        // never saw or writing through a planted link. Done
        // before the tool arguments name the destination.
        const QFileInfo di(dest);
        if (di.exists() || di.isSymbolicLink())
            dest = extractDestination(full, true);
    }
    QString exe; QStringList la, ea;
    const bool havePassword = m_passwords.contains(full);
    const bool viaSevenZip = havePassword
        && formatOf(full) == QStringLiteral("zip");
    if (viaSevenZip) {
        // Encrypted zip through 7z: password on stdin, never unzip -P
        // on argv where a process listing would show it.
        exe = trustedExe(QStringLiteral("7z"));
        ea = {QStringLiteral("x"), QStringLiteral("-y"),
              QStringLiteral("-bsp1"),
              skipExisting ? QStringLiteral("-aos")
                           : QStringLiteral("-aoa"),
              QStringLiteral("-o") + dest, full};
        if (exe.isEmpty()) {
            setStatus(QStringLiteral("7z is needed to extract a password-protected zip without exposing the password. Nothing extracted."), true);
            emit changed(); return;
        }
    } else if (!toolFor(full, exe, la, ea, dest, skipExisting)) {
        setStatus(QStringLiteral("No archive tool installed for this format. Nothing extracted."), true);
        emit changed(); return;
    }
    if (!selection.isEmpty()) {
        // Name every member that would be written (deduped:
        // duplicate entries still extract, the tool matches all
        // of them) and make each tool take the names literally.
        QStringList members;
        for (const QString& name : memberNames.isEmpty()
                                       ? entryNames : memberNames)
            if (!members.contains(name)) members << name;
        const QString format = formatOf(full);
        if (viaSevenZip || format == QStringLiteral("7z")) {
            // -spd: no wildcard matching; "--": a dash-named
            // entry is a member, not a switch. Both belong
            // before the member names, after the archive.
            ea << QStringLiteral("-spd") << QStringLiteral("--")
               << members;
        } else if (format == QStringLiteral("zip")) {
            // unzip members are patterns: escape its wildcards
            // and a leading dash (which it would read as a
            // switch). Patterns sit between archive and -d.
            QStringList patterns;
            for (const QString& name : members) {
                QString pattern;
                for (const QChar c : name) {
                    if (c == QLatin1Char('*') || c == QLatin1Char('?')
                            || c == QLatin1Char('[')
                            || c == QLatin1Char(']'))
                        pattern += QLatin1Char('\\');
                    pattern += c;
                }
                if (pattern.startsWith(QLatin1Char('-')))
                    pattern.prepend(QLatin1Char('\\'));
                patterns << pattern;
            }
            ea = {skipExisting ? QStringLiteral("-n")
                               : QStringLiteral("-o"),
                  full};
            ea << patterns
               << QStringLiteral("-d") << dest;
        } else { // tar
            // Only the minimal selected roots: a folder member
            // extracts its whole subtree as tar streams past
            // it, and naming the descendants too makes tar
            // report them "not found" once the folder has
            // consumed them (a compressed stream cannot rewind).
            ea << QStringLiteral("--no-wildcards")
               << QStringLiteral("--") << minimalRoots(selection);
        }
    }
    if (intoNewFolder && !QDir().mkpath(dest)) {
        setStatus(QStringLiteral("Could not create folder %1. Nothing extracted.").arg(dest), true);
        emit changed(); return;
    }
    QString success;
    if (!selection.isEmpty() && conflictCount == 0)
        success = QStringLiteral("Extracted %1 (%2 %3) into %4.")
                      .arg(selectionLabel(selection)).arg(entryCount)
                      .arg(entryCount == 1 ? QStringLiteral("entry")
                                           : QStringLiteral("entries"))
                      .arg(dest);
    else if (!selection.isEmpty() && skipExisting)
        success = QStringLiteral("Extracted %1 into %2, skipping %3 existing item(s) — they were kept as they were.")
                      .arg(selectionLabel(selection)).arg(dest)
                      .arg(conflictCount);
    else if (!selection.isEmpty())
        success = QStringLiteral("Extracted %1 (%2 %3) into %4, replacing %5 existing item(s).")
                      .arg(selectionLabel(selection)).arg(entryCount)
                      .arg(entryCount == 1 ? QStringLiteral("entry")
                                           : QStringLiteral("entries"))
                      .arg(dest).arg(conflictCount);
    else if (conflictCount == 0)
        success = QStringLiteral("Extracted %1 entries into %2.")
                      .arg(entryCount).arg(dest);
    else if (skipExisting)
        success = QStringLiteral("Extracted %1 into %2, skipping %3 existing item(s) — they were kept as they were.")
                      .arg(QFileInfo(full).fileName()).arg(dest)
                      .arg(conflictCount);
    else
        success = QStringLiteral("Extracted %1 entries into %2, replacing %3 existing item(s).")
                      .arg(entryCount).arg(dest).arg(conflictCount);
    m_jobArchivePath = full;
    m_jobIntoNewFolder = intoNewFolder;
    m_jobSkipExisting = skipExisting;
    m_jobSeenIdentities.clear();
    m_jobSelection = selection;
    // Entries this job will write (skipped conflicts excluded, so
    // the special-bits strip never touches the user's own files).
    // Every scope check below traverses fd-relative from the
    // destination (openDestDir / lstatRel): a parent folder
    // swapped for a symlink is never followed, here or later.
    m_jobExtractDest = dest;
    const Fd destFd(openDestDir(dest));
    m_jobDestIdentity.clear();
    if (destFd.fd >= 0) {
        struct stat st {};
        if (::fstat(destFd.fd, &st) == 0)
            m_jobDestIdentity = identityOf(st);
    }
    m_jobExtractNames.clear();
    for (const QString& name : entryNames) {
        if (skipNames.contains(name)) continue;
        // Skip mode: a non-folder that appeared at a listed
        // path since the conflict check (the pause can last
        // as long as the user takes) will not be overwritten
        // by the tool, so it is not this job's — keep it out
        // of the monitor / cleanup / strip scope instead of
        // counting or deleting another app's file. A folder
        // still merges and stays in scope.
        if (skipExisting) {
            struct stat st {};
            if (lstatRel(destFd.fd, normalisedEntryPath(name), st)
                && !S_ISDIR(st.st_mode))
                continue;
        }
        m_jobExtractNames << name;
    }
    // Implicit parent folders: ancestors of written entries the
    // listing never names. The tool creates them with its
    // default mode (0777 under a zero umask), carrying no
    // recorded bits — but world-writable is world-writable, so
    // the strip covers the ones that do not exist yet. A parent
    // already on disk (including a skipped conflict) is the
    // user's own folder and is never touched; an explicit
    // folder entry is already in m_jobExtractNames.
    m_jobImplicitParents.clear();
    {
        QSet<QString> explicitNames;
        for (const QString& name : entryNames)
            explicitNames.insert(normalisedEntryPath(name));
        QSet<QString> seen;
        for (const QString& name : m_jobExtractNames) {
            QString parent = normalisedEntryPath(name);
            while (true) {
                const int slash = parent.lastIndexOf(
                    QLatin1Char('/'));
                if (slash <= 0) break;
                parent = parent.left(slash);
                if (explicitNames.contains(parent)
                        || seen.contains(parent))
                    continue;
                seen.insert(parent);
                struct stat st {};
                if (!lstatRel(destFd.fd, parent, st)
                        && errno == ENOENT)
                    m_jobImplicitParents << parent;
            }
        }
    }
    // Scope for the size monitor / partial cleanup: the
    // written entry names from the archive listing (skipped
    // conflicts already excluded above) plus the implicit
    // parents. Nothing else in the destination is this job's:
    // a file another app creates there while extraction runs
    // (extracting into Downloads, say) is not in the listing,
    // so it never counts toward the bomb limits and is never
    // deleted on cancel/failure. Only which written names
    // were already real folders is recorded, so cleanup can
    // leave a merged-into folder of the user's standing.
    m_jobPreExistingFolders.clear();
    m_jobExtractNameSet.clear();
    for (const QString& name : m_jobExtractNames) {
        const QString rel = normalisedEntryPath(name);
        if (!rel.isEmpty()) m_jobExtractNameSet.insert(rel);
    }
    m_limitTripped = false;
    m_limitWhy.clear();
    for (const QString& rel : m_jobExtractNameSet) {
        struct stat st {};
        if (lstatRel(destFd.fd, rel, st) && S_ISDIR(st.st_mode))
            m_jobPreExistingFolders.insert(rel);
    }
    runJob(Job::Extract, exe, ea,
           QStringLiteral("Extracting %1")
               .arg(selection.isEmpty() ? QFileInfo(full).fileName()
                                        : selectionLabel(selection)),
           success, QString(),
           havePassword ? passwordStdin(m_passwords.value(full))
                        : QString());
    if (m_busy) m_extractMonitor.start();
}
QString ArchiveBackend::stripExtractedSpecialBits() {
    const QString dest = m_jobExtractDest;
    const QStringList names = m_jobExtractNames;
    const QStringList implicitParents = m_jobImplicitParents;
    const bool skipExisting = m_jobSkipExisting;
    const QString destIdentity = m_jobDestIdentity;
    const QHash<QString, QString> seenIdentities =
        m_jobSeenIdentities;
    m_jobExtractDest.clear();
    m_jobExtractNames.clear();
    m_jobImplicitParents.clear();
    m_jobPreExistingFolders.clear();
    m_jobExtractNameSet.clear();
    m_jobSeenIdentities.clear();
    m_jobDestIdentity.clear();
    m_jobSkipExisting = false;
    int stripped = 0, worldWritable = 0, failed = 0;
    int implicitStripped = 0, specialRemoved = 0;
    // Written entries first, then the implicit parent folders
    // the tool created for them (recorded before the job, when
    // they did not exist — a pre-existing folder is the user's
    // own and never appears here). Implicit parents only count
    // when they are real folders now, never a link the extract
    // or something else put there. All traversal is
    // fd-relative with O_NOFOLLOW per component: a parent
    // folder swapped for a symlink mid-job fails the walk, so
    // the strip can never chmod/unlink through it into the
    // link target's tree.
    const Fd destFd(openDestDir(dest));
    if (destFd.fd < 0) {
        // Destination gone or swapped for a link: nothing can
        // be reached without following it, so nothing is
        // touched. Only warn when something is still there.
        struct stat st {};
        if (!names.isEmpty()
                && ::lstat(QFile::encodeName(dest).constData(),
                           &st) == 0)
            return QStringLiteral(" Could not remove setuid/setgid/sticky/world-writable bits or file capabilities from the extracted items — check them before running anything extracted.");
        return QString();
    }
    if (!destIdentityVerified(destFd.fd, destIdentity)) {
        // Destination renamed away and another real folder
        // put in its place (or its identity was never
        // recorded): the files at the listed names are not
        // known to be this job's — chmod/unlink nothing.
        if (!names.isEmpty() || !implicitParents.isEmpty())
            return QStringLiteral(" Could not remove setuid/setgid/sticky/world-writable bits or file capabilities from the extracted items — check them before running anything extracted.");
        return QString();
    }
    QStringList normalisedNames;
    for (const QString& name : names) {
        const QString rel = normalisedEntryPath(name);
        if (!rel.isEmpty()) normalisedNames << rel;
    }
    QStringList all = normalisedNames;
    for (const QString& parent : implicitParents)
        if (!all.contains(parent)) all << parent;
    for (const QString& rel : all) {
        const bool implicit = implicitParents.contains(rel)
            && !normalisedNames.contains(rel);
        Fd parent;
        QByteArray leaf;
        if (!openParentRel(destFd.fd, rel, parent, leaf))
            continue; // swapped/missing parent: not reachable, not ours
        struct stat st {};
        if (::fstatat(parent.fd, leaf.constData(), &st,
                      AT_SYMLINK_NOFOLLOW) != 0)
            continue; // not written (skipped/missing): nothing to strip
        // Links keep no mode of their own here, and chmod would
        // follow to the target — never touch them (a link entry
        // was verified inside the destination by the probe).
        if (S_ISLNK(st.st_mode)) continue;
        // Skip mode: a listed path whose identity changed
        // since the monitor first saw this job's file there
        // was replaced by another app after the tool wrote
        // it — not this job's to chmod or remove.
        if (skipExisting && !implicit) {
            const auto seen = seenIdentities.constFind(rel);
            if (seen != seenIdentities.constEnd()
                    && *seen != identityOf(st))
                continue;
        }
        if (!S_ISREG(st.st_mode) && !S_ISDIR(st.st_mode)) {
            // A device/fifo/socket landed despite the probe's
            // special-entry refusal: do not leave it in place.
            // Only entries this job wrote reach here (skipped
            // conflicts are excluded), so removing the name
            // cannot take a file the user chose to keep.
            if (!implicit
                    && ::unlinkat(parent.fd, leaf.constData(),
                                  0) == 0)
                ++specialRemoved;
            else
                ++failed;
            continue;
        }
        if (implicit && !S_ISDIR(st.st_mode)) continue;
        const bool special = st.st_mode & mode_t(07000);
        const bool otherWrite = st.st_mode & S_IWOTH;
        // Only the dangerous bits go (setuid/setgid/sticky --
        // the Files 07000 sweep -- plus other-write);
        // group-writable and exec stay as recorded. An item
        // carrying both kinds counts in both tallies (one
        // chmod removes both).
        const mode_t mode = st.st_mode & mode_t(07777)
            & ~mode_t(07000 | S_IWOTH);
        // Open the leaf itself no-follow and act on the fd, so
        // the inode judged is the inode changed.
        // O_NONBLOCK: a leaf swapped for a fifo after the
        // fstatat must not block the open (the fstat below
        // then rejects it).
        Fd leafFd(::openat(parent.fd, leaf.constData(),
                           O_RDONLY | O_NOFOLLOW | O_NONBLOCK
                               | O_CLOEXEC));
        bool changed = false;
        bool capabilityStripped = false;
        if (leafFd.fd >= 0) {
            struct stat fst {};
            if (::fstat(leafFd.fd, &fst) != 0
                    || identityOf(fst) != identityOf(st)
                    || (!S_ISREG(fst.st_mode)
                        && !S_ISDIR(fst.st_mode))) {
                if (special || otherWrite) ++failed;
                continue;
            }
            // A restored security.capability xattr is setuid
            // by another name: strip it whether or not any
            // mode bits need stripping, and count a removal
            // that fails (see stripCapabilityFd).
            capabilityStripped = stripCapabilityFd(leafFd.fd);
            if (!special && !otherWrite) {
                if (!capabilityStripped) ++failed;
                continue;
            }
            changed = ::fchmod(leafFd.fd, mode) == 0;
        } else {
            // Unopenable leaf (e.g. 0000, or 04000 setuid):
            // the capability strip still runs, parent-relative
            // (stripCapabilityLeaf), and a leaf carrying no
            // dangerous bits is not silently passed over — a
            // capability left on it counts as failed exactly
            // like one left on an openable leaf.
            capabilityStripped =
                stripCapabilityLeaf(parent.fd, leaf, st);
            if (!special && !otherWrite) {
                if (!capabilityStripped) ++failed;
                continue;
            }
            // Chmod no-follow via fchmodat2 where available,
            // after confirming the leaf is still the inode
            // judged above.
            struct stat again {};
            changed = ::fstatat(parent.fd, leaf.constData(),
                                &again, AT_SYMLINK_NOFOLLOW) == 0
                && identityOf(again) == identityOf(st)
                && chmodLeafNoFollow(parent.fd, leaf, mode);
        }
        if (changed && capabilityStripped) {
            if (special) ++stripped;
            if (otherWrite) ++worldWritable;
            if (implicit) ++implicitStripped;
        } else {
            ++failed;
        }
    }
    QString note;
    if (stripped > 0)
        note += QStringLiteral(" Setuid/setgid/sticky bits were removed from %1 item(s).")
                    .arg(stripped);
    if (specialRemoved > 0)
        note += QStringLiteral(" Removed %1 unsafe special item(s) the archive produced.")
                    .arg(specialRemoved);
    if (worldWritable > 0)
        note += QStringLiteral(" World-writable permission was removed from %1 item(s).")
                    .arg(worldWritable);
    if (implicitStripped > 0)
        note += QStringLiteral(" That includes %1 folder(s) the archive did not list, created during extraction.")
                    .arg(implicitStripped);
    if (failed > 0)
        note += QStringLiteral(" Could not remove setuid/setgid/sticky/world-writable bits or file capabilities from %1 item(s) — check them before running anything extracted.")
                    .arg(failed);
    return note;
}

QString ArchiveBackend::bombRefusal(const QVariantList& rows,
                                    const QString& archivePath,
                                    const QString& dest) const {
    // Raw scoped totals: rows keep duplicate entries (they
    // extract repeatedly, however innocent a deduped listing
    // looks) and folder rows count as stored entries. Totals
    // saturate instead of wrapping.
    const ExtractLimits limits = extractLimits();
    qint64 total = 0, maxEntry = 0;
    for (const QVariant& rv : rows) {
        const QVariantMap row = rv.toMap();
        if (row.value(QStringLiteral("folder")).toBool())
            continue;
        const qint64 size =
            row.value(QStringLiteral("size")).toLongLong();
        if (size > maxEntry) maxEntry = size;
        total = size > limits.maxTotalBytes - total
            ? limits.maxTotalBytes + 1 : total + size;
    }
    const QString name = QFileInfo(archivePath).fileName();
    const auto refuse = [&name](const QString& detail) {
        return QStringLiteral(
                   "Refused: %1 %2 — extracting it could fill "
                   "the disk (zip-bomb protection). "
                   "Nothing extracted.")
            .arg(name, detail);
    };
    if (rows.size() > limits.maxEntries)
        return refuse(QStringLiteral("contains %1 entries "
                                     "(limit %2)")
                          .arg(rows.size())
                          .arg(limits.maxEntries));
    if (maxEntry > limits.maxFileBytes)
        return refuse(QStringLiteral("contains a %1 file "
                                     "(limit %2)")
                          .arg(formatBytes(maxEntry),
                               formatBytes(limits.maxFileBytes)));
    if (total > limits.maxTotalBytes)
        return refuse(QStringLiteral("expands to %1 (limit %2)")
                          .arg(formatBytes(total),
                               formatBytes(limits.maxTotalBytes)));
    const QString freeAt = QFileInfo(dest).isDir()
        ? dest : QFileInfo(dest).absolutePath();
    const qint64 freeBytes =
        QStorageInfo(freeAt).bytesAvailable();
    if (freeBytes > 0 && total > freeBytes)
        return refuse(QStringLiteral("expands to %1 but only "
                                     "%2 is free")
                          .arg(formatBytes(total),
                               formatBytes(freeBytes)));
    const qint64 archiveSize = QFileInfo(archivePath).size();
    if (total >= limits.ratioFloorBytes && archiveSize > 0
            && total / archiveSize > limits.maxRatio)
        return refuse(QStringLiteral("expands %1x its own "
                                     "size (limit %2x)")
                          .arg(total / archiveSize)
                          .arg(limits.maxRatio));
    return QString();
}
bool ArchiveBackend::extractTreeWithinLimits(QString* why) {
    const QString dest = m_jobExtractDest;
    if (dest.isEmpty()) return true;
    // Destination opened no-follow: a destination swapped for
    // a symlink is refused, never walked through. Gone
    // entirely (not created yet / already cleaned) is fine.
    // A destination swapped for another real folder opens
    // cleanly, so the opened fd is also fstat-compared
    // against the identity recorded at job start: a mismatch
    // (or an identity that was never recorded) trips the
    // monitor like a link swap, and cleanup/strip then
    // refuse to touch the foreign folder.
    const Fd destFd(openDestDir(dest));
    if (destFd.fd < 0) {
        struct stat dst {};
        if (::lstat(QFile::encodeName(dest).constData(), &dst)
                != 0)
            return true; // not created yet / already cleaned
        if (why) *why = QStringLiteral("destination replaced");
        return false;
    }
    if (!destIdentityVerified(destFd.fd, m_jobDestIdentity)) {
        if (why) *why = QStringLiteral("destination replaced");
        return false;
    }
    const ExtractLimits limits = extractLimits();
    qint64 total = 0, count = 0;
    QSet<QString> countedInodes; // hard links share one payload
    // Judge only what this job writes: the listed entries it
    // did not skip, plus the implicit parent folders. The
    // rest of a shared destination is never walked, so a
    // file another app creates there mid-extract cannot
    // trip the bomb limits (or be mistaken for an unlisted
    // link). Backstop for a fresh destination folder this
    // job created: walk the whole folder, so a file the
    // tool wrote under a name the listing never showed
    // (any divergence the probe did not know to refuse)
    // still trips the limits. The sweep only trips — it
    // never deletes; cleanup stays listed-only, so a
    // concurrent file in the fresh folder is kept. Both
    // walks are fd-relative with O_NOFOLLOW per component:
    // an implicit parent swapped for a symlink fails the
    // traversal, so bytes behind the link are never judged
    // as this job's (and a swapped folder in the fresh
    // sweep is seen as the link itself, never descended).
    // Scope paths are raw bytes in both walks, so a fresh
    // folder entry under a non-UTF-8 name is counted as
    // itself, and the fresh walk is budgeted (entry cap /
    // depth / unreadable folder trip the monitor — see
    // collectScopeRel) instead of materialising an unbounded
    // tree or silently skipping what it could not descend.
    const bool freshSweep = m_jobIntoNewFolder;
    QList<QByteArray> scope;
    QSet<QByteArray> listedRaw;
    if (freshSweep) {
        for (const QString& name : m_jobExtractNameSet)
            listedRaw.insert(QFile::encodeName(
                normalisedEntryPath(name)));
        switch (collectScopeRel(destFd.fd, limits.maxEntries,
                                scope)) {
        case ScopeCollect::Complete:
            break;
        case ScopeCollect::TooManyEntries:
            if (why)
                *why = QStringLiteral("too many entries");
            return false;
        case ScopeCollect::TooDeep:
            if (why)
                *why = QStringLiteral("folder tree too deep");
            return false;
        case ScopeCollect::Incomplete:
            if (why)
                *why = QStringLiteral(
                    "extracted tree could not be fully checked");
            return false;
        }
    } else {
        for (const QString& name : m_jobExtractNameSet)
            scope.append(QFile::encodeName(name));
        for (const QString& parent : m_jobImplicitParents)
            if (!m_jobExtractNameSet.contains(parent))
                scope.append(QFile::encodeName(parent));
    }
    for (const QByteArray& relRaw : scope) {
        struct stat st {};
        if (!lstatRelRaw(destFd.fd, relRaw, st))
            continue; // not landed yet; re-judged after
        // Skip mode identity pin: the first identity seen at
        // a listed non-folder path is this job's file (the
        // tool never rewrites in skip mode, duplicates
        // included). A different identity there later is
        // another app's replacement — never counted, and
        // cleanup/strip leave it alone on the same pin. The
        // pin is keyed by the listed spelling, so it only
        // applies when the raw name round-trips through it;
        // a non-UTF-8 name is counted unpinned rather than
        // pinned under a mangled key another file could
        // collide with.
        if (m_jobSkipExisting && !S_ISDIR(st.st_mode)) {
            const QString rel = QFile::decodeName(relRaw);
            if (QFile::encodeName(rel) == relRaw) {
                const QString relNorm =
                    normalisedEntryPath(rel);
                if (m_jobExtractNameSet.contains(relNorm)) {
                    const auto seen =
                        m_jobSeenIdentities.constFind(relNorm);
                    if (seen == m_jobSeenIdentities.constEnd())
                        m_jobSeenIdentities.insert(
                            relNorm, identityOf(st));
                    else if (*seen != identityOf(st))
                        continue;
                }
            }
        }
        if (freshSweep && !S_ISREG(st.st_mode)
                && ++count > limits.maxEntries) {
            if (why)
                *why = QStringLiteral("too many entries");
            return false;
        }
        if (S_ISLNK(st.st_mode)) {
            // Listed link, verified inside dest. An unlisted
            // link in the fresh folder is a divergence —
            // judged on the raw name, so a link under a
            // non-UTF-8 name cannot hide behind a mangled
            // spelling.
            if (freshSweep && !listedRaw.contains(relRaw)) {
                if (why)
                    *why = QStringLiteral("unlisted entry");
                return false;
            }
            continue;
        }
        if (!S_ISREG(st.st_mode) && !S_ISDIR(st.st_mode)) {
            if (why)
                *why = QStringLiteral("special entry");
            return false;
        }
        if (S_ISREG(st.st_mode)) {
            // Files only: implicit parent folders the tool
            // synthesised are not stored entries.
            if (++count > limits.maxEntries) {
                if (why)
                    *why = QStringLiteral("too many entries");
                return false;
            }
            if (st.st_nlink > 1) {
                const QString inode = identityOf(st);
                if (countedInodes.contains(inode))
                    continue; // same payload, already judged
                countedInodes.insert(inode);
            }
            if (st.st_size > limits.maxFileBytes) {
                if (why)
                    *why = QStringLiteral("single file too large");
                return false;
            }
            total += st.st_size;
            if (total > limits.maxTotalBytes) {
                if (why)
                    *why = QStringLiteral("extracted size limit");
                return false;
            }
        }
    }
    return true;
}
QString ArchiveBackend::cleanupPartialExtract() {
    const QString dest = m_jobExtractDest;
    if (dest.isEmpty()) return QString();
    // Remove only this job's own paths, deepest first,
    // without ever following a link: the listed entries it
    // wrote (skipped conflicts excluded) plus the implicit
    // parent folders. Anything else in the destination —
    // pre-existing, or created by another app while the
    // extract ran — is not in the listing and stays. A
    // folder that was already there (merged into) stays too.
    // Traversal is fd-relative with O_NOFOLLOW per component:
    // an implicit parent swapped for a symlink fails the
    // walk, so cleanup can never unlink through it into the
    // link target's tree (the swapped link name itself,
    // being a listed/implicit path, may still be removed —
    // unlinkat removes the link, never its target).
    QStringList mine(m_jobExtractNameSet.begin(),
                     m_jobExtractNameSet.end());
    for (const QString& parent : m_jobImplicitParents)
        if (!m_jobExtractNameSet.contains(parent))
            mine << parent;
    std::sort(mine.begin(), mine.end(),
              [](const QString& a, const QString& b) {
                  return a.count(QLatin1Char('/'))
                      > b.count(QLatin1Char('/'));
              });
    const Fd destFd(openDestDir(dest));
    int removed = 0, kept = 0;
    if (destFd.fd < 0) {
        // Destination gone: the partials went with it.
        // Destination swapped for a link: reach nothing
        // through it; report the partials as kept.
        struct stat dst {};
        if (::lstat(QFile::encodeName(dest).constData(), &dst)
                == 0)
            kept = mine.size();
    } else if (!destIdentityVerified(destFd.fd,
                                      m_jobDestIdentity)) {
        // Destination renamed away and another real folder
        // put in its place (or its identity was never
        // recorded): the listed names there are a foreign
        // folder's files — unlink nothing, and never rmdir
        // the folder itself.
        kept = mine.size();
    } else {
        for (const QString& rel : mine) {
            struct stat st {};
            if (!lstatRel(destFd.fd, rel, st))
                continue; // never landed / parent swapped away
            if (S_ISDIR(st.st_mode)
                    && m_jobPreExistingFolders.contains(rel))
                continue; // merged into the user's own folder
            // Skip mode: a listed path replaced by another
            // app since the monitor pinned this job's file
            // there is that app's file now — keep it.
            if (m_jobSkipExisting && !S_ISDIR(st.st_mode)) {
                const auto seen =
                    m_jobSeenIdentities.constFind(rel);
                if (seen != m_jobSeenIdentities.constEnd()
                        && *seen != identityOf(st))
                    continue;
            }
            const bool ok = unlinkRel(destFd.fd, rel,
                                      S_ISDIR(st.st_mode));
            if (ok) ++removed; else ++kept;
        }
        // A fresh destination folder this job created goes
        // whole once emptied; a pre-existing destination
        // stays. If a concurrent file landed in the fresh
        // folder, rmdir fails and both stay — that file is
        // not this job's. Identity-checked on the path as
        // well as the opened fd above: a destination swapped
        // for another folder/link since the open is not
        // removed, and an identity that was never recorded
        // is unknown, not a pass.
        if (m_jobIntoNewFolder) {
            struct stat dst {};
            if (::lstat(QFile::encodeName(dest).constData(),
                        &dst) == 0
                    && S_ISDIR(dst.st_mode)
                    && !m_jobDestIdentity.isEmpty()
                    && identityOf(dst) == m_jobDestIdentity)
                ::rmdir(QFile::encodeName(dest).constData());
        }
    }
    m_jobPreExistingFolders.clear();
    m_jobExtractNameSet.clear();
    if (kept > 0)
        return QStringLiteral(" Removed %1 partial item(s); "
                              "%2 could not be removed — "
                              "check %3 before using anything "
                              "in it.")
            .arg(removed).arg(kept).arg(dest);
    if (removed > 0)
        return QStringLiteral(" The partial files were removed.");
    return QString();
}
void ArchiveBackend::resolveExtractConflict(bool replace) {
    if (!m_conflictPending) return;
    QString full = m_pendingExtractPath, dest = m_pendingDest;
    int entries = m_pendingEntryCount;
    int conflicts = m_extractConflicts.size();
    bool intoNewFolder = m_pendingIntoNewFolder;
    QStringList exactNames;
    for (const QVariant& rv : m_pendingRows)
        exactNames << rv.toMap()
                          .value(QStringLiteral("name")).toString();
    // The pause can last as long as the user takes: re-judge
    // the bomb limits (free space above all) before writing.
    const QString bomb = bombRefusal(m_pendingRows, full, dest);
    if (!bomb.isEmpty()) {
        clearConflict();
        setStatus(bomb, true);
        emit changed(); return;
    }
    startExtract(full, dest, intoNewFolder, entries, !replace, conflicts,
                 rowNames(m_pendingRows),
                 replace ? QStringList() : m_extractConflicts,
                 m_pendingSelection, exactNames);
    // Started: the pause is over. Refused (busy / no tool): keep the
    // choice pending so it can be retried or cancelled, with the
    // reason already in the status line.
    if (m_busy) { clearConflict(); emit changed(); }
}
void ArchiveBackend::cancelExtractConflict() {
    if (!m_conflictPending) return;
    clearConflict();
    setStatus(QStringLiteral("Extract cancelled — nothing was written."), false);
    emit changed();
}
int ArchiveBackend::parseListing(const QString& format, const QString& output,
                                 QVariantList& rows, QStringList& names,
                                 qint64& totalBytes) const {
    rows.clear(); names.clear(); totalBytes = 0;
    int unsafe = 0;
    const bool strictLinks = format == QStringLiteral("7z") && strictSevenZipLinks(output);
    // linkTargetKnown=false only for a 7z symbolic link whose target
    // the listing does not show: not counted unsafe here, because
    // the extract probe reads and checks the real target before
    // anything is written (and refuses if it cannot).
    auto addRow = [&](const QString& name, qint64 size, bool folder,
                      bool link, const QString& linkTarget, QChar type,
                      bool encrypted = false,
                      bool linkTargetKnown = true,
                      bool hardLink = false,
                      bool forceDivergent = false) {
        if (name.isEmpty()) return;
        const bool rootRelative = hardLink;
        const bool sevenZipLink = link && !hardLink
            && format == QStringLiteral("7z");
        // Only regular files, folders and links may extract:
        // device/fifo/socket (c/b/p/s, tar's '?' for a type it
        // cannot name) refuse in every format that reports one.
        // Divergent names (control characters the tool
        // strips/escapes, trailing space/dot it trims)
        // would be written under a different name than the
        // one judged here and scoped by the monitor /
        // cleanup / strip — refuse them like unsafe paths.
        // A divergent link target is judged on the wrong
        // spelling the same way.
        // forceDivergent: the raw listing line ended in
        // whitespace the regex/trim already ate, so the
        // parsed name alone no longer shows the trailing
        // space the tool will write.
        const bool divergent = forceDivergent
            || divergentEntryName(name, format)
            || (link && linkTargetKnown
                && divergentEntryName(linkTarget, format));
        bool bad = pathUnsafe(name) || divergent
            || (type != QLatin1Char('-') && type != QLatin1Char('d')
                && type != QLatin1Char('l')
                && type != QLatin1Char('h'))
            || (link && linkTargetKnown
                && (sevenZipLink
                        ? sevenZipLinkUnsafe(name, linkTarget, strictLinks)
                        : linkTargetUnsafe(name, linkTarget,
                                           rootRelative)));
        if (bad) ++unsafe;
        if (!folder) totalBytes += size;
        names << name;
        rows << QVariantMap{
            {QStringLiteral("name"), name},
            {QStringLiteral("kind"), kindOf(name, folder, link)},
            {QStringLiteral("size"), size},
            {QStringLiteral("sizeText"), folder ? QStringLiteral("—")
                                                : formatBytes(size)},
            {QStringLiteral("folder"), folder},
            {QStringLiteral("link"), link},
            {QStringLiteral("hardLink"), hardLink},
            {QStringLiteral("linkRootRelative"), rootRelative},
            {QStringLiteral("sevenZipLink"), sevenZipLink},
            {QStringLiteral("strictLinks"), strictLinks},
            {QStringLiteral("linkTarget"), linkTarget},
            {QStringLiteral("encrypted"), encrypted},
            {QStringLiteral("divergent"), divergent},
            {QStringLiteral("unsafe"), bad}};
    };
    const QStringList lines = output.split(QLatin1Char('\n'));
    if (format == QStringLiteral("zip")) {
        // "  Length  Date  Time  Name" rows; name may contain spaces.
        static const QRegularExpression re(QStringLiteral(
            "^\\s*(\\d+)\\s+\\d{4}-\\d{2}-\\d{2}\\s+\\d{2}:\\d{2}\\s+(.*\\S)\\s*$"));
        for (const QString& line : lines) {
            auto m = re.match(line);
            if (!m.hasMatch()) continue;
            QString name = m.captured(2);
            addRow(name, m.captured(1).toLongLong(),
                   name.endsWith(QLatin1Char('/')), false, QString(),
                   QLatin1Char('-'), false, true, false,
                   line.endsWith(QLatin1Char(' '))
                       || line.endsWith(QLatin1Char('\t')));
        }
    } else if (format == QStringLiteral("tar")) {
        // "-rw-r--r-- owner/group  size  date time  name[ -> target]"
        static const QRegularExpression re(QStringLiteral(
            "^(\\S+)\\s+\\S+\\s+(\\d+)\\s+\\d{4}-\\d{2}-\\d{2}\\s+\\d{2}:\\d{2}(?::\\d{2})?\\s+(.*\\S)\\s*$"));
        for (const QString& line : lines) {
            auto m = re.match(line);
            if (!m.hasMatch()) continue;
            QString mode = m.captured(1);
            QString name = m.captured(3), target;
            int arrow = name.indexOf(QStringLiteral(" -> "));
            int hard = name.indexOf(QStringLiteral(" link to "));
            if (arrow > 0) { target = name.mid(arrow + 4); name = name.left(arrow); }
            else if (hard > 0) { target = name.mid(hard + 9); name = name.left(hard); }
            QChar type = mode.isEmpty() ? QLatin1Char('-') : mode.at(0);
            addRow(name, m.captured(2).toLongLong(),
                   type == QLatin1Char('d') || name.endsWith(QLatin1Char('/')),
                   type == QLatin1Char('l') || type == QLatin1Char('h'),
                   target, type, false, true,
                   type == QLatin1Char('h'),
                   line.endsWith(QLatin1Char(' '))
                       || line.endsWith(QLatin1Char('\t')));
        }
    } else {
        // 7z -slt: blocks of "Key = Value"; the first block (before the
        // "----------" separator) describes the archive itself.
        bool pastHeader = false;
        QString name, attrs, symTarget, hardTarget;
        qint64 size = 0;
        bool folder = false, encrypted = false;
        bool symSeen = false, hardSeen = false;
        bool rawDivergent = false;
        auto flush = [&] {
            // Some 7z builds omit "Folder = +"; the Attributes field
            // still says it ("D drwxr-xr-x" vs "A -rw-r--r--").
            bool isFolder = folder || attrs.startsWith(QLatin1Char('D'))
                || attrs.contains(QStringLiteral(" d"));
            // Newer 7z builds name the target in the listing
            // ("Symbolic Link = …" / "Hard Link = …"); when they
            // don't, the target is unknown here and the extract
            // probe reads it from the entry itself before writing.
            const bool link = attrsSayLink(attrs) || symSeen || hardSeen;
            const bool targetKnown = symSeen || hardSeen;
            if (!name.isEmpty())
                addRow(name, size, isFolder, link,
                       symSeen ? symTarget : hardTarget,
                       attrsTypeChar(attrs), encrypted, targetKnown,
                       hardSeen && !symSeen, rawDivergent);
            name.clear(); attrs.clear(); symTarget.clear();
            hardTarget.clear(); size = 0; folder = false;
            encrypted = false; symSeen = false; hardSeen = false;
            rawDivergent = false;
        };
        for (const QString& raw : lines) {
            QString line = raw.trimmed();
            if (line.startsWith(QStringLiteral("----------"))) {
                pastHeader = true; continue;
            }
            if (!pastHeader) continue;
            if (line.isEmpty()) { flush(); continue; }
            int eq = line.indexOf(QStringLiteral(" = "));
            if (eq < 0) continue;
            QString key = line.left(eq), value = line.mid(eq + 3);
            const bool rawTrailingWs =
                raw.endsWith(QLatin1Char(' '))
                || raw.endsWith(QLatin1Char('\t'));
            if (key == QStringLiteral("Path")) {
                flush(); name = value;
                rawDivergent = rawTrailingWs;
            }
            else if (key == QStringLiteral("Size")) size = value.toLongLong();
            else if (key == QStringLiteral("Folder"))
                folder = value == QStringLiteral("+");
            else if (key == QStringLiteral("Attributes")) attrs = value;
            else if (key == QStringLiteral("Symbolic Link")) {
                symSeen = true; symTarget = value;
                rawDivergent = rawDivergent || rawTrailingWs;
            } else if (key == QStringLiteral("Hard Link")) {
                hardSeen = true; hardTarget = value;
                rawDivergent = rawDivergent || rawTrailingWs;
            } else if (key == QStringLiteral("Encrypted"))
                encrypted = value == QStringLiteral("+");
        }
        flush();
    }
    return unsafe;
}
QString ArchiveBackend::unsafeReason(const QVariantList& rows) const {
    QStringList linkNames;
    for (const QVariant& v : rows) {
        QVariantMap row = v.toMap();
        QString name = row.value(QStringLiteral("name")).toString();
        if (row.value(QStringLiteral("unsafe")).toBool()) {
            const QString target =
                row.value(QStringLiteral("linkTarget")).toString();
            if (row.value(QStringLiteral("link")).toBool()
                    && !target.isEmpty()) {
                if (linkTargetUnsafe(
                        name, target,
                        row.value(QStringLiteral("hardLink")).toBool()))
                    return QStringLiteral("symbolic link '%1' points outside the destination ('%2')")
                        .arg(name, target);
                if (row.value(QStringLiteral("sevenZipLink")).toBool()
                        && sevenZipLinkDepthRefused(
                            target, row.value(QStringLiteral("strictLinks"), true).toBool()))
                    return QStringLiteral("symbolic link '%1' target '%2' is a path 7z refuses to extract")
                        .arg(name, target);
            }
            if (row.value(QStringLiteral("divergent")).toBool())
                return QStringLiteral("entry '%1' has a name with control characters or trailing spaces/dots, which extraction would write under a different name than the one checked").arg(name);
            return QStringLiteral("archive contains unsafe path '%1'").arg(name);
        }
        if (row.value(QStringLiteral("link")).toBool())
            linkNames << name;
    }
    // An entry written through a link entry can escape the
    // destination (or overwrite a file the conflict check
    // judged under a different name) even when every name
    // looks clean on its own. Compare normalised paths: the
    // tool writes "./a/evil", "a/./evil" and "a//evil" all
    // through a link stored as "a" (or "./a"), and a raw
    // prefix check misses every one of those spellings.
    QStringList normalisedLinks;
    for (const QString& link : linkNames) {
        const QString n = normalisedEntryPath(link);
        if (!n.isEmpty() && !normalisedLinks.contains(n))
            normalisedLinks << n;
    }
    for (const QVariant& v : rows) {
        const QString name =
            v.toMap().value(QStringLiteral("name")).toString();
        const QString normalised = normalisedEntryPath(name);
        for (const QString& link : normalisedLinks)
            if (normalised.startsWith(link + QLatin1Char('/')))
                return QStringLiteral("entry '%1' writes through link '%2'")
                    .arg(name, link);
    }
    return QString();
}
void ArchiveBackend::runJob(Job job, const QString& exe,
                            const QStringList& args, const QString& what,
                            const QString& successStatus,
                            const QString& workingDirectory,
                            const QString& stdinData) {
    if (m_busy) {
        setStatus(QStringLiteral("Busy: %1 is still running.").arg(m_job), true);
        emit changed(); return;
    }
    m_jobKind = job; m_job = what; m_success = successStatus;
    m_busy = true; m_cancelled = false;
    m_outBuffer.clear(); m_errBuffer.clear();
    m_progressLines = 0; m_progressPercent = -1;
    setStatus(what + QStringLiteral("…"), false);
    emit changed();
    // No stdin by default: a password prompt must fail fast with the
    // tool's message, never hang. With a password, it goes to the
    // tool's stdin pipe (7z reads it from there) — never argv, so it
    // cannot leak through a process listing.
    m_jobHadPassword = !stdinData.isEmpty();
    if (stdinData.isEmpty())
        m_proc.setStandardInputFile(QProcess::nullDevice());
    else
        m_proc.setStandardInputFile(QString());
    // Empty resets to this process's directory (QProcess semantics), so
    // a create job's folder never leaks into a later list/extract job.
    m_proc.setWorkingDirectory(workingDirectory);
    m_proc.setProcessEnvironment(scrubbedEnvironment(exe));
    m_proc.start(exe, args);
    if (!stdinData.isEmpty()) {
        m_proc.write(stdinData.toUtf8());
        m_proc.closeWriteChannel();
    }
}
void ArchiveBackend::cancel() {
    if (m_probing) {
        // Kill the probe stage; finishProbeStage reports the cancel
        // and nothing was written (the extract never started).
        m_probeCancelled = true;
        setStatus(QStringLiteral("Cancelling the extract check for %1…")
                      .arg(QFileInfo(m_probePath).fileName()), false);
        emit changed();
        if (m_probeProc.state() == QProcess::NotRunning)
            finishProbeStage(m_probeGeneration, -1,
                             QProcess::CrashExit);
        else
            m_probeProc.kill();
        return;
    }
    if (!m_busy) return;
    m_cancelled = true;
    m_proc.kill();
}
void ArchiveBackend::list(const QString& path) {
    if (m_busy) { // incl. a running extract probe: leave it undisturbed
        setStatus(QStringLiteral("Busy: %1 is still running.").arg(m_job), true);
        emit changed(); return;
    }
    clearConflict(); // a paused extract belongs to the previous archive
    clearPasswordPause();
    QString full = expand(path);
    QString exe; QStringList la, ea;
    if (!QFileInfo(full).isFile()) {
        clearListing();
        setStatus(QStringLiteral("No such file: ") + full, true);
        emit changed(); return;
    }
    if (!toolFor(full, exe, la, ea, QString())) {
        clearListing();
        setStatus(QStringLiteral("No archive tool installed for this format (need unzip, tar or 7z). Nothing listed."), true);
        emit changed(); return;
    }
    m_pendingArchive = full;
    m_jobArchivePath = full;
    runJob(Job::List, exe, la,
           QStringLiteral("Listing %1").arg(QFileInfo(full).fileName()),
           QString(), QString(),
           m_passwords.contains(full)
               ? passwordStdin(m_passwords.value(full)) : QString());
}
QString ArchiveBackend::extractDestination(const QString& path,
                                           bool intoNewFolder) const {
    QString full = expand(path);
    QString dest = QFileInfo(full).absolutePath();
    if (!intoNewFolder) return dest;
    QString base = QFileInfo(full).completeBaseName();
    if (base.endsWith(QStringLiteral(".tar"), Qt::CaseInsensitive))
        base.chop(4);
    dest += QLatin1Char('/') + base;
    // A dangling symlink at the candidate name is taken too:
    // QFileInfo::exists follows it and says free, then mkpath
    // / the tool would write through wherever it points.
    const auto taken = [](const QString& p) {
        const QFileInfo fi(p);
        return fi.exists() || fi.isSymbolicLink();
    };
    for (int n = 2; taken(dest); ++n)
        dest = QFileInfo(full).absolutePath() + QLatin1Char('/') + base
             + QStringLiteral(" ") + QString::number(n);
    return dest;
}
bool ArchiveBackend::destinationExists(const QString& path) const {
    QString full = expand(path);
    return !full.isEmpty() && QFileInfo::exists(full);
}
void ArchiveBackend::extract(const QString& path, bool intoNewFolder) {
    extractImpl(path, intoNewFolder, QStringList());
}
void ArchiveBackend::extractEntry(const QString& path,
                                  const QString& entryName,
                                  bool intoNewFolder) {
    extractEntries(path, QStringList{entryName}, intoNewFolder);
}
void ArchiveBackend::extractEntries(const QString& path,
                                    const QStringList& entryNames,
                                    bool intoNewFolder) {
    // Dedupe (a folder and its child may both be selected; the
    // probe unions their rows) and refuse an empty pick by name.
    QStringList selection;
    for (const QString& name : entryNames)
        if (!name.isEmpty() && !selection.contains(name))
            selection << name;
    if (selection.isEmpty()) {
        setStatus(QStringLiteral("Select an item in the list first — nothing extracted."), true);
        emit changed(); return;
    }
    extractImpl(path, intoNewFolder, selection);
}
void ArchiveBackend::extractImpl(const QString& path,
                                 bool intoNewFolder,
                                 const QStringList& selection) {
    if (m_busy) { // incl. a running probe: leave it undisturbed
        setStatus(QStringLiteral("Busy: %1 is still running.").arg(m_job), true);
        emit changed(); return;
    }
    clearConflict(); // superseded by this extract's own conflict check
    clearPasswordPause();
    QString full = expand(path);
    QString exe; QStringList la, ea;
    if (!QFileInfo(full).isFile()) {
        setStatus(QStringLiteral("No such file: ") + full, true);
        emit changed(); return;
    }
    QString dest = extractDestination(full, intoNewFolder);
    if (!toolFor(full, exe, la, ea, dest)) {
        setStatus(QStringLiteral("No archive tool installed for this format. Nothing extracted."), true);
        emit changed(); return;
    }
    // Safety: inspect every entry before letting any tool write
    // files. The probe runs as a child process off the UI thread
    // (busy/probing set, Cancel kills it); finishProbeStage /
    // finishProbeChecks then apply exactly the refusals and pauses
    // the old blocking probe did. Nothing is written meanwhile.
    m_probePath = full;
    m_probeSelection = selection;
    m_probeDest = dest;
    m_probeExe = exe;
    m_probeIntoNewFolder = intoNewFolder;
    m_probeHavePassword = m_passwords.contains(full);
    m_probeCancelled = false;
    m_probeTimedOut = false;
    m_probeRows.clear();
    m_probeLinkNames.clear();
    m_probeLinkIndex = 0;
    m_probing = true;
    m_busy = true;
    m_job = QStringLiteral("Checking %1").arg(QFileInfo(full).fileName());
    m_progressLines = 0;
    m_progressPercent = -1; // a listing has no honest percent
    setStatus(QStringLiteral("Checking %1 before extracting — nothing written yet…")
                  .arg(QFileInfo(full).fileName()), false);
    emit changed();
    startProbeStage(ProbeStage::List, exe, la,
                    m_probeHavePassword
                        ? passwordStdin(m_passwords.value(full))
                        : QString());
}
void ArchiveBackend::startProbeStage(ProbeStage stage, const QString& exe,
                                     const QStringList& args,
                                     const QString& stdinData) {
    m_probeStage = stage;
    m_probeOut.clear();
    m_probeErr.clear();
    m_probeTimedOut = false;
    const int generation = ++m_probeGeneration;
    // Per-stage wiring: only this stage's finished / failed-to-start
    // may advance the probe (a killed stage's late signal is stale).
    disconnect(&m_probeProc, &QProcess::finished, this, nullptr);
    disconnect(&m_probeProc, &QProcess::errorOccurred, this, nullptr);
    connect(&m_probeProc, &QProcess::finished, this,
            [this, generation](int code, QProcess::ExitStatus es) {
        finishProbeStage(generation, code, es);
    });
    connect(&m_probeProc, &QProcess::errorOccurred, this,
            [this, generation](QProcess::ProcessError e) {
        // FailedToStart emits no finished; report it as this stage
        // failing so the probe ends (or, for the zip sub-checks,
        // proceeds) instead of hanging until the timeout.
        if (e == QProcess::FailedToStart)
            finishProbeStage(generation, -1, QProcess::CrashExit,
                             m_probeProc.errorString());
    });
    // No stdin by default: a password prompt must fail fast with the
    // tool's message, never hang. With a password, it goes to the
    // tool's stdin pipe — never argv, so it cannot leak through a
    // process listing.
    if (stdinData.isEmpty())
        m_probeProc.setStandardInputFile(QProcess::nullDevice());
    else
        m_probeProc.setStandardInputFile(QString());
    m_probeProc.setWorkingDirectory(QString());
    m_probeProc.setProcessEnvironment(scrubbedEnvironment(exe));
    m_probeTimer.start();
    m_probeProc.start(exe, args);
    if (!stdinData.isEmpty()) {
        m_probeProc.write(stdinData.toUtf8());
        m_probeProc.closeWriteChannel();
    }
}
void ArchiveBackend::endProbe() {
    m_probeTimer.stop();
    ++m_probeGeneration; // invalidate any late stage signal
    m_probing = false;
    m_busy = false;
    m_probeStage = ProbeStage::None;
    m_probeCancelled = false;
    m_probeTimedOut = false;
    m_probePath.clear();
    m_probeSelection.clear();
    m_probeDest.clear();
    m_probeExe.clear();
    m_probeOut.clear();
    m_probeErr.clear();
    m_probeRows.clear();
    m_probeLinkNames.clear();
    m_probeLinkIndex = 0;
}
void ArchiveBackend::startSevenZipLinkStage() {
    const QString name = m_probeLinkNames.at(m_probeLinkIndex);
    setStatus(QStringLiteral("Checking symbolic link '%1' in %2 before extracting — nothing written yet…")
                  .arg(name, QFileInfo(m_probePath).fileName()), false);
    emit changed();
    // The target is the link entry's content. -spd turns wildcard
    // matching off so a name like "link*star" reads only itself,
    // and "--" keeps a dash-named link from becoming a switch.
    startProbeStage(ProbeStage::SevenZipLink, m_probeExe,
                    {QStringLiteral("e"), QStringLiteral("-so"),
                     QStringLiteral("-spd"), m_probePath,
                     QStringLiteral("--"), name},
                    m_probeHavePassword
                        ? passwordStdin(m_passwords.value(m_probePath))
                        : QString());
}
void ArchiveBackend::finishProbeStage(int generation, int code,
                                      QProcess::ExitStatus exitStatus,
                                      const QString& startError) {
    if (!m_probing || generation != m_probeGeneration) return;
    m_probeTimer.stop();
    m_probeOut += m_probeProc.readAllStandardOutput();
    m_probeErr += m_probeProc.readAllStandardError();
    const ProbeStage stage = m_probeStage;
    const QStringList selection = m_probeSelection;
    const QString full = m_probePath;
    const bool intoNewFolder = m_probeIntoNewFolder;
    const bool havePassword = m_probeHavePassword;
    const bool ok = exitStatus == QProcess::NormalExit && code == 0;
    if (m_probeCancelled) {
        endProbe();
        setStatus(QStringLiteral("Extract check for %1 cancelled — nothing was written.")
                      .arg(QFileInfo(full).fileName()), false);
        emit changed(); return;
    }
    if (stage == ProbeStage::List) {
        if (m_probeTimedOut) {
            endProbe();
            setStatus(QStringLiteral("Listing timed out; nothing extracted."), true);
            emit changed(); return;
        }
        if (!ok) {
            const QString err = QString::fromUtf8(m_probeErr).trimmed();
            const QString out = QString::fromUtf8(m_probeOut);
            endProbe();
            if (passwordFailure(out + err)) {
                // Header-encrypted (or wrong stored password): pause
                // before anything is written.
                m_passwords.remove(full);
                askPassword(PwAction::Extract, full, intoNewFolder,
                            havePassword, selection);
                emit changed(); return;
            }
            if (!startError.isEmpty())
                setStatus(QStringLiteral("Could not list archive: %1; nothing extracted.")
                              .arg(startError), true);
            else
                setStatus(QStringLiteral("Could not list archive (exit %1)%2; nothing extracted.")
                              .arg(code)
                              .arg(err.isEmpty() ? QString()
                                   : QStringLiteral(": ") + err.left(300)), true);
            emit changed(); return;
        }
        QStringList names; qint64 total = 0;
        parseListing(formatOf(full), QString::fromUtf8(m_probeOut),
                     m_probeRows, names, total);
        m_probeRawRows = m_probeRows.size();
        if (!m_probeSelection.isEmpty()) {
            // Scope every later check (links, encryption,
            // conflicts, strip) to what would be written: each
            // selected entry, plus everything under it when it
            // is a folder (overlapping selections union, each
            // row kept once). Unsafe unselected siblings stay
            // in the archive; an unsafe selected entry is in
            // the kept rows and refuses by name downstream.
            QStringList roots;
            for (const QString& name : m_probeSelection)
                roots << cleanEntryName(name);
            QSet<QString> matched;
            QVariantList kept;
            for (const QVariant& rv : m_probeRows) {
                const QString name = rv.toMap()
                    .value(QStringLiteral("name")).toString();
                const QString clean = cleanEntryName(name);
                bool keep = false;
                for (const QString& root : roots)
                    if (clean == root
                            || name.startsWith(root
                                               + QLatin1Char('/'))) {
                        keep = true;
                        matched.insert(root);
                    }
                if (keep) kept << rv;
            }
            for (const QString& root : roots)
                if (!matched.contains(root)) {
                    endProbe();
                    setStatus(QStringLiteral("Refused: '%1' is not in %2 — nothing extracted.")
                                  .arg(root,
                                       QFileInfo(full).fileName()),
                              true);
                    emit changed(); return;
                }
            m_probeRows = kept;
        }
        if (m_probeRows.isEmpty()) {
            endProbe();
            setStatus(QStringLiteral("Archive listing came back empty; nothing extracted."), true);
            emit changed(); return;
        }
        // Zip listings do not show link targets, so a zip containing
        // any symlink entry is refused outright rather than trusted.
        if (formatOf(full) == QStringLiteral("zip")) {
            startProbeStage(ProbeStage::ZipLinks, m_probeExe,
                            {QStringLiteral("-Z"), QStringLiteral("-l"),
                             full});
            return;
        }
        if (formatOf(full) == QStringLiteral("7z")) {
            // A 7z listing flags a symbolic link but (on most
            // builds) not its target, so read each target from the
            // entry itself and check it before anything is written.
            // A link whose target cannot be read unambiguously —
            // duplicate entry name, empty or over-long target — is
            // refused rather than trusted. Encrypted entries with
            // no stored password pause first (finishProbeChecks);
            // the re-probe after submit then verifies the links
            // with the password on stdin.
            QSet<QString> seen, duplicated;
            bool anyEncrypted = false;
            for (const QVariant& rv : m_probeRows) {
                const QVariantMap row = rv.toMap();
                const QString name =
                    row.value(QStringLiteral("name")).toString();
                if (seen.contains(name)) duplicated.insert(name);
                seen.insert(name);
                if (row.value(QStringLiteral("encrypted")).toBool())
                    anyEncrypted = true;
            }
            QStringList linkNames;
            QString unverifiable;
            for (const QVariant& rv : m_probeRows) {
                const QVariantMap row = rv.toMap();
                if (!row.value(QStringLiteral("link")).toBool()
                        || !row.value(QStringLiteral("linkTarget"))
                                .toString().isEmpty())
                    continue; // not a link, or target already checked
                const QString name =
                    row.value(QStringLiteral("name")).toString();
                const qint64 size =
                    row.value(QStringLiteral("size")).toLongLong();
                if (duplicated.contains(name))
                    unverifiable = QStringLiteral("symbolic link '%1' appears more than once, so its target cannot be verified").arg(name);
                else if (size <= 0 || size > 4096)
                    unverifiable = QStringLiteral("symbolic link '%1' has an empty or over-long target that cannot be verified").arg(name);
                else
                    linkNames << name;
            }
            if (!unverifiable.isEmpty()) {
                endProbe();
                setStatus(QStringLiteral("Refused: %1. Nothing extracted.")
                              .arg(unverifiable), true);
                emit changed(); return;
            }
            if (!linkNames.isEmpty()
                    && (havePassword || !anyEncrypted)) {
                m_probeLinkNames = linkNames;
                m_probeLinkIndex = 0;
                startSevenZipLinkStage();
                return;
            }
        }
        finishProbeChecks();
        return;
    }
    if (stage == ProbeStage::ZipLinks) {
        // The zip listing shows no link targets, so this typed
        // listing is the only proof the archive is link-free:
        // a failed/timed-out sub-check is unverifiable and
        // refuses (the Files rule), never proceeds on trust.
        if (!ok || m_probeTimedOut) {
            endProbe();
            setStatus(QStringLiteral("Refused: %1 could not be verified for link entries before extracting. Nothing extracted.")
                          .arg(QFileInfo(full).fileName()), true);
            emit changed(); return;
        }
        {
            // "lrwxrwxrwx  2.0 unx  4 b-  4 stor 80-Jan-01
            // 00:00 name" -- type char first, name after the
            // date/time columns. Only entries this extract
            // would write (the scoped probe rows) can refuse;
            // an unparseable name refuses conservatively.
            static const QRegularExpression zline(QStringLiteral(
                "^([bcdlps?-])[rwxStTs-]{9}\\s+\\S+\\s+\\S+\\s+\\d+\\s+\\S+\\s+\\d+\\s+\\S+\\s+\\S+\\s+\\S+\\s+(.*\\S)\\s*$"));
            QSet<QString> scoped;
            for (const QVariant& rv : m_probeRows)
                scoped.insert(normalisedEntryPath(rv.toMap()
                    .value(QStringLiteral("name")).toString()));
            const QStringList zlines = QString::fromUtf8(m_probeOut)
                                           .split(QLatin1Char('\n'));
            int parsedEntries = 0;
            for (const QString& line : zlines) {
                const auto m = zline.match(line);
                if (!m.hasMatch()) continue;
                ++parsedEntries;
                const QChar type = m.captured(1).at(0);
                if (type == QLatin1Char('-')
                        || type == QLatin1Char('d')
                        || type == QLatin1Char('?'))
                    continue;
                // Whole-archive extract writes every record
                // the tool scans, listed or not (an EOCD count
                // lie hides a record from a count-trusting
                // listing, never from the extractor): any
                // link/special record refuses. A selection
                // names its members, so only a selected name
                // can refuse there.
                if (!m_probeSelection.isEmpty()
                        && !scoped.contains(
                            normalisedEntryPath(m.captured(2))))
                    continue;
                endProbe();
                setStatus(type == QLatin1Char('l')
                    ? QStringLiteral("Refused: archive contains a symbolic link entry, whose target cannot be verified from a zip listing. Nothing extracted.")
                    : QStringLiteral("Refused: archive contains a special file entry ('%1'), which Archive will not extract. Nothing extracted.")
                          .arg(m.captured(2)), true);
                emit changed(); return;
            }
            // The typed listing and the plain listing must
            // agree on how many records exist; divergence
            // (count lie, newline-bearing names) is
            // unverifiable and refuses.
            if (parsedEntries != m_probeRawRows) {
                endProbe();
                setStatus(QStringLiteral("Refused: %1 could not be verified for link entries before extracting. Nothing extracted.")
                              .arg(QFileInfo(full).fileName()), true);
                emit changed(); return;
            }
        }
        if (!havePassword) {
            // Zip listings hide encryption; zipinfo -v states it
            // ("file security status: encrypted"). Pause for the
            // password before the conflict check / any writing.
            startProbeStage(ProbeStage::ZipEncryption, m_probeExe,
                            {QStringLiteral("-Z"), QStringLiteral("-v"),
                             full});
            return;
        }
        finishProbeChecks();
        return;
    }
    if (stage == ProbeStage::SevenZipLink) {
        // Unlike the zip sub-checks, a failed target read refuses:
        // an unverified link is exactly what this stage exists to
        // stop, so there is no proceed-on-failure here.
        const QString name = m_probeLinkNames.value(m_probeLinkIndex);
        if (m_probeTimedOut) {
            endProbe();
            setStatus(QStringLiteral("Refused: checking symbolic link '%1' timed out, so its target could not be verified. Nothing extracted.")
                          .arg(name), true);
            emit changed(); return;
        }
        if (!ok) {
            const QString err = QString::fromUtf8(m_probeErr).trimmed();
            const QString out = QString::fromUtf8(m_probeOut);
            endProbe();
            if (passwordFailure(out + err)) {
                // Non-header encryption with a wrong stored
                // password surfaces here first: pause and retry
                // the whole probe, nothing written.
                m_passwords.remove(full);
                askPassword(PwAction::Extract, full, intoNewFolder,
                            havePassword, selection);
                emit changed(); return;
            }
            QString detail = !startError.isEmpty()
                ? QStringLiteral(": ") + startError
                : err.isEmpty() ? QString()
                                : QStringLiteral(": ") + err.left(300);
            setStatus(QStringLiteral("Refused: symbolic link '%1' could not be verified (exit %2)%3. Nothing extracted.")
                          .arg(name).arg(code).arg(detail), true);
            emit changed(); return;
        }
        for (int i = 0; i < m_probeRows.size(); ++i) {
            QVariantMap row = m_probeRows.at(i).toMap();
            if (row.value(QStringLiteral("name")).toString() != name
                    || !row.value(QStringLiteral("link")).toBool())
                continue;
            const qint64 expected =
                row.value(QStringLiteral("size")).toLongLong();
            if (m_probeOut.size() != expected
                    || m_probeOut.contains('\0')) {
                endProbe();
                setStatus(QStringLiteral("Refused: symbolic link '%1' target could not be verified (read %2 of %3 bytes). Nothing extracted.")
                              .arg(name).arg(m_probeOut.size())
                              .arg(expected), true);
                emit changed(); return;
            }
            const QString target = QString::fromUtf8(m_probeOut);
            row[QStringLiteral("linkTarget")] = target;
            row[QStringLiteral("divergent")] =
                divergentEntryName(name, QStringLiteral("7z"))
                || divergentEntryName(target,
                                      QStringLiteral("7z"));
            row[QStringLiteral("unsafe")] =
                pathUnsafe(name)
                || row.value(QStringLiteral("divergent")).toBool()
                || (row.value(QStringLiteral("hardLink")).toBool()
                        ? linkTargetUnsafe(name, target, true)
                        : sevenZipLinkUnsafe(
                            name, target, row.value(QStringLiteral("strictLinks"), true).toBool()));
            m_probeRows[i] = row;
            break;
        }
        ++m_probeLinkIndex;
        if (m_probeLinkIndex < m_probeLinkNames.size()) {
            startSevenZipLinkStage();
            return;
        }
        finishProbeChecks();
        return;
    }
    // ZipEncryption: same proceed-on-failure rule as ZipLinks.
    if (ok && !m_probeTimedOut) {
        const QString vout = QString::fromUtf8(m_probeOut).toLower();
        // "file security status: encrypted" — but plain entries say
        // "not encrypted", which also contains the substring;
        // exclude those lines first.
        bool zipEncrypted = false;
        for (const QString& line : vout.split(QLatin1Char('\n')))
            if (line.contains(QStringLiteral("file security status:"))
                    && line.contains(QStringLiteral("encrypted"))
                    && !line.contains(QStringLiteral("not encrypted")))
                zipEncrypted = true;
        if (zipEncrypted) {
            endProbe();
            m_archiveEncrypted = true;
            askPassword(PwAction::Extract, full, intoNewFolder,
                        false, selection);
            emit changed(); return;
        }
    }
    finishProbeChecks();
}
void ArchiveBackend::finishProbeChecks() {
    const QString full = m_probePath;
    QString dest = m_probeDest;
    const bool intoNewFolder = m_probeIntoNewFolder;
    const bool havePassword = m_probeHavePassword;
    const QStringList selection = m_probeSelection;
    const QVariantList rows = m_probeRows;
    endProbe(); // busy/probing off before any pause or extract job
    // The fresh folder was resolved before the probe; if it appeared
    // while probing, take the next free suffix instead of merging
    // into a folder the conflict check never saw.
    if (intoNewFolder && QFileInfo::exists(dest))
        dest = extractDestination(full, true);
    // 7z with unencrypted headers lists fine but flags its entries.
    if (!havePassword) {
        for (const QVariant& rv : rows)
            if (rv.toMap().value(QStringLiteral("encrypted")).toBool()) {
                m_archiveEncrypted = true;
                askPassword(PwAction::Extract, full, intoNewFolder,
                            false, selection);
                emit changed(); return;
            }
    }
    QString reason = unsafeReason(rows);
    if (!reason.isEmpty()) {
        setStatus(QStringLiteral("Refused: %1. Nothing extracted.").arg(reason), true);
        emit changed(); return;
    }
    // Zip-bomb pre-check on the declared scoped totals (the
    // runtime monitor re-judges the actual bytes, because
    // declared sizes can lie). Before the conflict pause: a
    // bomb is refused, never offered Replace/Skip.
    const QString bomb = bombRefusal(rows, full, dest);
    if (!bomb.isEmpty()) {
        setStatus(bomb, true);
        emit changed(); return;
    }
    // A pre-existing symlink where an entry's parent folder
    // must go redirects the write outside the
    // destination just as surely as a link entry does -- and
    // Replace cannot fix it, the tool still writes through
    // it. Refuse outright, naming the entry; the user can
    // remove the link and extract again. A folder entry whose
    // own name is a pre-existing symlink merges into the
    // link's target the same way.
    for (const QVariant& rv : rows) {
        const QVariantMap row = rv.toMap();
        const QString name =
            row.value(QStringLiteral("name")).toString();
        const QStringList parts =
            normalisedEntryPath(name).split(QLatin1Char('/'),
                                           Qt::SkipEmptyParts);
        QString cur = dest;
        QString blocked;
        for (int i = 0; i + 1 < parts.size(); ++i) {
            cur += QLatin1Char('/') + parts.at(i);
            struct stat st {};
            // Only a symlink redirects; a plain-file ancestor
            // cannot be written through and stays a conflict
            // the user can Skip past.
            if (::lstat(QFile::encodeName(cur).constData(), &st)
                    == 0
                && S_ISLNK(st.st_mode))
                blocked = parts.mid(0, i + 1).join(QLatin1Char('/'));
        }
        if (blocked.isEmpty()
                && row.value(QStringLiteral("folder")).toBool()
                && !parts.isEmpty()) {
            struct stat st {};
            const QString self = dest + QLatin1Char('/')
                + parts.join(QLatin1Char('/'));
            if (::lstat(QFile::encodeName(self).constData(), &st)
                    == 0
                && S_ISLNK(st.st_mode))
                blocked = parts.join(QLatin1Char('/'));
        }
        if (!blocked.isEmpty()) {
            setStatus(QStringLiteral("Refused: '%1' already exists in %2 and is not a real folder, so extracting '%3' would write through it. Nothing extracted.")
                          .arg(blocked, dest, name), true);
            emit changed(); return;
        }
    }
    // Never overwrite silently: if entries already exist in the
    // destination, pause with the real list and write nothing until
    // the user chooses Replace, Skip Existing or Cancel. (A fresh
    // new-folder destination has no conflicts, so it never pauses.)
    QStringList conflicts = conflictsIn(rows, dest);
    if (!conflicts.isEmpty()) {
        m_extractConflicts = conflicts;
        m_pendingRows = rows;
        m_pendingExtractPath = full;
        m_pendingDest = dest;
        m_pendingEntryCount = rows.size();
        m_pendingIntoNewFolder = intoNewFolder;
        m_pendingSelection = selection;
        m_conflictPending = true;
        setStatus(QStringLiteral("%1 item(s) already exist in %2 — choose Replace, Skip Existing or Cancel. Nothing extracted yet.")
                      .arg(conflicts.size()).arg(dest), false);
        emit changed(); return;
    }
    QStringList exactNames;
    for (const QVariant& rv : rows)
        exactNames << rv.toMap()
                          .value(QStringLiteral("name")).toString();
    startExtract(full, dest, intoNewFolder, rows.size(), false, 0,
                 rowNames(rows), {}, selection, exactNames);
}
void ArchiveBackend::addSources(const QStringList& paths) {
    int added = 0;
    for (const QString& p : paths) {
        QString full = expand(p);
        if (full.isEmpty() || !QFileInfo::exists(full)) continue;
        if (!m_sourcePaths.contains(full)) { m_sourcePaths << full; ++added; }
    }
    rebuildSourceRows();
    if (added > 0)
        setStatus(QStringLiteral("%1 item(s) ready to archive.").arg(m_sourcePaths.size()), false);
    else
        setStatus(QStringLiteral("Nothing added — those paths do not exist or are already in the list."), true);
    emit changed();
}
void ArchiveBackend::removeSource(int index) {
    if (index < 0 || index >= m_sourcePaths.size()) return;
    m_sourcePaths.removeAt(index);
    rebuildSourceRows();
    emit changed();
}
void ArchiveBackend::clearSources() {
    m_sourcePaths.clear();
    rebuildSourceRows();
    emit changed();
}
void ArchiveBackend::rebuildSourceRows() {
    m_sourceRows.clear();
    qint64 total = 0;
    for (const QString& p : m_sourcePaths) {
        QFileInfo info(p);
        qint64 size = info.isDir() ? 0 : info.size();
        bool partial = false;
        if (info.isDir()) {
            QDirIterator it(p, QDir::Files | QDir::NoSymLinks,
                            QDirIterator::Subdirectories);
            int count = 0;
            while (it.hasNext()) {
                it.next();
                size += it.fileInfo().size();
                if (++count > 50000) { partial = true; break; }
            }
        }
        total += size;
        m_sourceRows << QVariantMap{
            {QStringLiteral("name"), info.fileName().isEmpty() ? p : info.fileName()},
            {QStringLiteral("path"), p},
            {QStringLiteral("kind"), info.isDir() ? QStringLiteral("Folder")
                                                  : kindOf(p, false, false)},
            {QStringLiteral("sizeText"), (partial ? QStringLiteral("≥ ") : QString())
                                         + formatBytes(size)}};
    }
    m_sourcesTotalText = formatBytes(total);
}
void ArchiveBackend::createFromSources(const QString& archivePath,
                                       const QString& password) {
    create(archivePath, m_sourcePaths, password);
}
void ArchiveBackend::create(const QString& archivePath,
                            const QStringList& sources,
                            const QString& password) {
    if (m_busy) { // incl. a running extract probe: leave it undisturbed
        setStatus(QStringLiteral("Busy: %1 is still running.").arg(m_job), true);
        emit changed(); return;
    }
    clearConflict();
    clearPasswordPause();
    QString dest = expand(archivePath);
    if (dest.isEmpty()) {
        setStatus(QStringLiteral("Give the new archive a name first."), true);
        emit changed(); return;
    }
    const bool encrypt = !password.isEmpty();
    if (encrypt && (password.contains(QLatin1Char('\n'))
                    || password.contains(QLatin1Char('\r')))) {
        // The password is fed on stdin line-wise; a newline in it
        // would silently truncate what 7z receives.
        setStatus(QStringLiteral("Refused: the password cannot contain a line break. Nothing created."), true);
        emit changed(); return;
    }
    if (QFileInfo::exists(dest)) {
        setStatus(QStringLiteral("Refused: %1 already exists — pick a new name (create never overwrites).").arg(dest), true);
        emit changed(); return;
    }
    // Absolute + cleaned: create may run the tool from the sources'
    // common folder, so a relative destination would land in the
    // wrong place, and "a/../b" must not dodge the checks below.
    dest = QDir::cleanPath(QFileInfo(dest).absoluteFilePath());
    QStringList clean;
    for (const QString& s : sources) {
        QString p = expand(s);
        if (p.isEmpty()) continue;
        p = QDir::cleanPath(QFileInfo(p).absoluteFilePath());
        if (!QFileInfo::exists(p)) {
            setStatus(QStringLiteral("No such file or folder: %1 — nothing created.").arg(p), true);
            emit changed(); return;
        }
        if (p == QStringLiteral("/")) {
            setStatus(QStringLiteral("Refused: the whole filesystem cannot be archived from here. Pick a folder inside it."), true);
            emit changed(); return;
        }
        // An archive inside a folder being archived would try to
        // contain itself (zip/7z fail mid-write, tar complains the
        // file changed while reading). Refuse before writing.
        if (dest == p || dest.startsWith(p + QLatin1Char('/'))) {
            setStatus(QStringLiteral("Refused: %1 is inside %2, which is being archived — the archive would contain itself. Pick a destination outside it.")
                          .arg(QFileInfo(dest).fileName(), p), true);
            emit changed(); return;
        }
        if (!clean.contains(p)) clean.append(p);
    }
    {
        QSet<QString> topNames;
        for (const QString& p : clean) {
            QString top = QFileInfo(p).fileName();
            if (topNames.contains(top)) {
                setStatus(QStringLiteral("Refused: two items named \u201c%1\u201d would collide inside the archive. Rename one first.").arg(top), true);
                emit changed(); return;
            }
            topNames.insert(top);
        }
    }
    if (clean.isEmpty()) {
        setStatus(QStringLiteral("Add at least one file or folder to archive — drop them onto the window."), true);
        emit changed(); return;
    }
    if (!QDir().mkpath(QFileInfo(dest).absolutePath())) {
        setStatus(QStringLiteral("Could not create folder %1.").arg(QFileInfo(dest).absolutePath()), true);
        emit changed(); return;
    }
    QString lower = dest.toLower(), exe, toolName, workDir;
    QStringList args;
    if (lower.endsWith(QStringLiteral(".zip"))
        || lower.endsWith(QStringLiteral(".7z"))) {
        // zip/7z have no -C: run from the sources' common parent
        // folder and pass paths relative to it, so entries are
        // "name" / "sub/name", never "/home/you/…". The destination
        // stays absolute, so it lands where the user asked.
        QStringList parents;
        for (const QString& p : clean)
            parents << QFileInfo(p).absolutePath();
        workDir = commonAncestor(parents);
        QStringList relative;
        for (const QString& p : clean)
            relative << QDir(workDir).relativeFilePath(p);
        if (encrypt) {
            // Both encrypted flavours go through 7z so the password
            // can travel on stdin ("-p" alone makes 7z prompt for
            // it) — never on argv, where a process listing would
            // show it. Zip gets AES-256 (entry names stay visible,
            // as zip requires); 7z also encrypts its headers.
            toolName = QStringLiteral("7z");
            args = {QStringLiteral("a"), QStringLiteral("-bsp1")};
            if (lower.endsWith(QStringLiteral(".zip")))
                args += {QStringLiteral("-tzip"),
                         QStringLiteral("-mem=AES256")};
            else
                args += QStringLiteral("-mhe=on");
            args += {QStringLiteral("-p"), dest};
        } else if (lower.endsWith(QStringLiteral(".zip"))) {
            toolName = QStringLiteral("zip");
            args = {QStringLiteral("-r"), dest};
        } else {
            toolName = QStringLiteral("7z");
            args = {QStringLiteral("a"), QStringLiteral("-bsp1"), dest};
        }
        exe = trustedExe(toolName);
        // "--" so a source named "-notes.txt" is a path, not a switch.
        args << QStringLiteral("--");
        args += relative;
    } else if (lower.endsWith(QStringLiteral(".tar")) || lower.endsWith(QStringLiteral(".tar.gz"))
               || lower.endsWith(QStringLiteral(".tgz")) || lower.endsWith(QStringLiteral(".tar.xz"))
               || lower.endsWith(QStringLiteral(".tar.bz2"))
               || lower.endsWith(QStringLiteral(".tar.zst"))
               || lower.endsWith(QStringLiteral(".tzst"))
               || lower.endsWith(QStringLiteral(".tar.lz4"))
               || lower.endsWith(QStringLiteral(".tlz4"))
               || lower.endsWith(QStringLiteral(".tar.lzma"))) {
        if (encrypt) {
            setStatus(QStringLiteral("Refused: tar archives cannot be password-protected here — choose Zip or 7z, or clear the password. Nothing created."), true);
            emit changed(); return;
        }
        toolName = QStringLiteral("tar");
        exe = trustedExe(toolName);
        // zstd and lzma auto-detect on read. LZ4 requires the
        // same filter in both directions. A tar (or filter program)
        // without the compressor fails the create job with
        // tar's own error in the status, nothing half-written
        // kept.
        const QString filter =
            lower.endsWith(QStringLiteral(".tar.zst"))
                    || lower.endsWith(QStringLiteral(".tzst"))
                ? QStringLiteral("--zstd")
            : isLz4Tar(lower) ? lz4Filter
            : lower.endsWith(QStringLiteral(".tar.lzma"))
                ? QStringLiteral("--lzma")
                : QString();
        QString flag = lower.endsWith(QStringLiteral(".tar"))
                           || !filter.isEmpty()
            ? QStringLiteral("-cvf")
            : lower.endsWith(QStringLiteral(".tar.xz")) ? QStringLiteral("-cvJf")
            : lower.endsWith(QStringLiteral(".tar.bz2")) ? QStringLiteral("-cvjf")
            : QStringLiteral("-cvzf");
        args = !filter.isEmpty()
            ? QStringList{filter, flag, dest}
            : QStringList{flag, dest};
        // Store each source relative to its own parent so archives don't
        // embed absolute home paths. A leading "./" keeps a source
        // named "-notes.txt" from parsing as a tar option ("--" would
        // break the following -C groups).
        for (const QString& p : clean) {
            QString name = QFileInfo(p).fileName();
            if (name.startsWith(QLatin1Char('-')))
                name.prepend(QStringLiteral("./"));
            args += {QStringLiteral("-C"), QFileInfo(p).absolutePath(), name};
        }
    } else {
        setStatus(QStringLiteral("Unknown extension — use .zip, .tar, .tar.gz, .tar.xz, .tar.bz2, .tar.zst, .tar.lz4, .tar.lzma or .7z. Nothing created."), true);
        emit changed(); return;
    }
    if (exe.isEmpty()) {
        setStatus(QStringLiteral("%1 is not installed, so nothing was created.").arg(toolName), true);
        emit changed(); return;
    }
    m_partialPath = dest;
    // Remembered for this session only (never persisted), so the
    // listing that follows a successful create — and a later
    // extract — does not re-ask. Forgotten if the create fails or
    // is cancelled (finished handler), since no archive exists then.
    if (encrypt) m_passwords.insert(dest, password);
    runJob(Job::Create, exe, args,
           QStringLiteral("Creating %1").arg(QFileInfo(dest).fileName()),
           QStringLiteral("Created %1 from %2 item(s)%3.")
               .arg(dest).arg(clean.size())
               .arg(encrypt ? QStringLiteral(", password-protected")
                            : QString()),
           workDir,
           encrypt ? passwordStdin(password) : QString());
    if (!m_busy) { // refused because another job runs
        m_partialPath.clear();
        if (encrypt) m_passwords.remove(dest);
    }
}

void ArchiveBackend::verify(const QString& path) {
    if (m_busy) { // incl. a running extract probe: leave it undisturbed
        setStatus(QStringLiteral("Busy: %1 is still running.").arg(m_job), true);
        emit changed(); return;
    }
    clearConflict();
    clearPasswordPause();
    QString full = expand(path);
    if (!QFileInfo(full).isFile()) {
        setStatus(QStringLiteral("No such file: ") + full, true);
        emit changed(); return;
    }
    QString format = formatOf(full), exe;
    QStringList args;
    const bool havePassword = m_passwords.contains(full);
    if (havePassword && format != QStringLiteral("tar")) {
        // Password on stdin via 7z (also for zip — never unzip -P).
        exe = trustedExe(QStringLiteral("7z"));
        args = {QStringLiteral("t"), QStringLiteral("-bsp1"), full};
        if (exe.isEmpty()) {
            setStatus(QStringLiteral("7z is needed to verify a password-protected archive without exposing the password. Nothing verified."), true);
            emit changed(); return;
        }
    } else if (format == QStringLiteral("zip")) {
        exe = trustedExe(QStringLiteral("unzip"));
        args = {QStringLiteral("-t"), full};
    } else if (format == QStringLiteral("tar")) {
        exe = trustedExe(QStringLiteral("tar"));
        // Read every member through the decompressor without writing:
        // a truncated/corrupt stream fails here, before extract.
        args = {QStringLiteral("-xOf"), full};
        if (isLz4Tar(full)) args.prepend(lz4Filter);
    } else {
        exe = trustedExe(QStringLiteral("7z"));
        args = {QStringLiteral("t"), QStringLiteral("-bsp1"), full};
    }
    if (exe.isEmpty()) {
        setStatus(QStringLiteral("No archive tool installed for this format (need unzip, tar or 7z). Nothing verified."), true);
        emit changed(); return;
    }
    m_pendingArchive = full;
    m_jobArchivePath = full;
    runJob(Job::Verify, exe, args,
           QStringLiteral("Verifying %1").arg(QFileInfo(full).fileName()),
           QStringLiteral("%1 passed its integrity test.")
               .arg(QFileInfo(full).fileName()),
           QString(),
           havePassword ? passwordStdin(m_passwords.value(full))
                        : QString());
}
