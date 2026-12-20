// Post-extraction sweep for whole-archive extraction in
// Files, fd-relative throughout (security batch22 P2-5).
//
// The destination folder is created exclusively (mkdirat)
// and its dev:ino identity recorded before the extraction
// tool runs. Every sweep -- size monitor, sanitise, and the
// failure-path removal -- reopens the destination with
// O_NOFOLLOW, refuses on identity mismatch (destination
// renamed away and another folder, or a symlink, put in its
// place), and walks component by component with
// openat(O_NOFOLLOW) + fstatat(AT_SYMLINK_NOFOLLOW) on raw
// readdir names. A subfolder swapped for a symlink mid-sweep
// is therefore judged as the link itself and never
// descended into, chmodded through, or deleted through:
// pathname judge+chmod (the old QDirIterator walk) only
// guarded the final component and would act on the link
// target's children. This mirrors the Archive app's
// fd-relative openat walk (apps/glass-archive backend).
//
// Residual, stated plainly: the extraction tool itself is
// handed the destination pathname, so a same-uid process
// that swaps the destination during extraction can redirect
// the tool's own writes; the sweeps then refuse and the
// removal leaves the foreign tree alone rather than
// deleting through the swap. Closing that window would
// need the tool to write through a pinned fd, which
// bsdtar/unzip/tar do not offer.
#pragma once

#include <QByteArray>
#include <QFile>
#include <QFileInfo>
#include <QList>
#include <algorithm>
#include <QString>
#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/xattr.h>
#include <unistd.h>
#include <utility>

namespace ExtractSweep {

// Zip-bomb limits for whole-archive extraction. Declared
// sizes are judged before extracting, and the bytes actually
// landing are judged again while/after the tool runs,
// because declared sizes can lie in both headers at once.
// The ratio rule only bites once the payload is big enough
// to matter; the absolute caps and the destination's free
// space bound everything else.
struct Limits {
    qint64 maxEntries = 100000;
    qint64 maxTotalBytes = qint64(16) * 1024 * 1024 * 1024;
    qint64 maxFileBytes = qint64(8) * 1024 * 1024 * 1024;
    qint64 maxRatio = 100; // uncompressed : archive bytes
    qint64 ratioFloorBytes = qint64(64) * 1024 * 1024;
};

inline QString identityOf(const struct stat& st) {
    return QStringLiteral("%1:%2")
        .arg(qulonglong(st.st_dev))
        .arg(qulonglong(st.st_ino));
}

namespace detail {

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

constexpr int kMaxDepth = 512;

// Open the recorded destination itself: final component
// no-follow, then dev:ino compared against the identity
// recorded at creation. An empty recorded identity is
// unknown, never a pass. Parent components are followed
// (the user's own folder may legitimately be reached
// through a symlink); the identity pin is what proves the
// folder reached is the one this job created.
inline bool openDestination(const QString& dst,
                            const QString& identity, Fd& out) {
    if (identity.isEmpty()) { errno = EINVAL; return false; }
    Fd fd(::open(QFile::encodeName(dst).constData(),
                 O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
    if (fd.fd < 0) return false;
    struct stat st {};
    if (::fstat(fd.fd, &st) != 0 || identityOf(st) != identity) {
        errno = ESTALE;
        return false;
    }
    out = std::move(fd);
    return true;
}

// Open a folder by raw relative path from the destination
// fd, one component at a time with O_NOFOLLOW (empty path =
// the destination itself). -1 with errno set on failure; a
// component swapped for a symlink fails ELOOP here instead
// of being descended into.
inline int openDirRel(int destFd, const QByteArray& rel) {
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

// Open the parent folder of a raw relative path fd-relative
// (no component followed), returning it plus the leaf name.
inline bool openParentRel(int destFd, const QByteArray& rel,
                          Fd& parent, QByteArray& leaf) {
    const QList<QByteArray> parts = rel.split('/');
    if (destFd < 0 || parts.isEmpty()) {
        errno = EINVAL;
        return false;
    }
    for (const QByteArray& part : parts)
        if (part.isEmpty() || part == "." || part == "..") {
            errno = EINVAL;
            return false;
        }
    leaf = parts.last();
    if (parts.size() == 1) {
        Fd cur(::dup(destFd));
        if (cur.fd < 0) return false;
        parent = std::move(cur);
        return true;
    }
    QByteArray parentRel;
    for (int i = 0; i + 1 < parts.size(); ++i) {
        if (!parentRel.isEmpty()) parentRel += '/';
        parentRel += parts.at(i);
    }
    Fd cur(openDirRel(destFd, parentRel));
    if (cur.fd < 0) return false;
    parent = std::move(cur);
    return true;
}

// One directory level, listed from an already-open fd.
// Names stay raw bytes: a non-UTF-8 name is judged as
// itself, never as a mangled spelling whose stat fails and
// escapes the sweep. Returns false on a read error (errno
// preserved); entries that vanish between readdir and
// fstatat are reported with statOk=false so each sweep can
// decide whether a vanish is tolerable.
struct Listed {
    QByteArray name;
    struct stat st {};
    bool statOk = false;
    int statErrno = 0;
};
inline bool listDir(int dirFd, QList<Listed>& out) {
    Fd readFd(::dup(dirFd));
    if (readFd.fd < 0) return false;
    DIR* dir = ::fdopendir(readFd.fd);
    if (!dir) return false;
    readFd.fd = -1; // owned by dir now
    while (true) {
        errno = 0;
        const dirent* ent = ::readdir(dir);
        if (!ent) break;
        const QByteArray name(ent->d_name);
        if (name == "." || name == "..") continue;
        Listed item;
        item.name = name;
        item.statOk = ::fstatat(dirFd, ent->d_name, &item.st,
                                AT_SYMLINK_NOFOLLOW) == 0;
        item.statErrno = item.statOk ? 0 : errno;
        out.append(item);
    }
    const int readErr = errno;
    ::closedir(dir);
    if (readErr != 0) { errno = readErr; return false; }
    return true;
}

// chmod a leaf without following it, for the case opening
// it fails (a 04000 setuid file cannot be opened O_RDONLY
// by its owner, but its bits still have to go). fchmodat2
// with AT_SYMLINK_NOFOLLOW where the kernel has it; no
// pathname fallback -- following a swapped final symlink
// is exactly what this sweep must never do.
inline bool chmodLeafNoFollow(int parentFd,
                              const QByteArray& leaf,
                              mode_t mode) {
#ifdef SYS_fchmodat2
    if (::syscall(SYS_fchmodat2, parentFd, leaf.constData(),
                  mode, AT_SYMLINK_NOFOLLOW) == 0)
        return true;
#endif
    return false;
}

// Strip a restored security.capability xattr -- setuid by
// another name -- from an open fd. The probe first keeps
// absence honest on filesystems with no xattr support
// (ENODATA / EOPNOTSUPP = nothing can be stored there).
inline bool stripCapabilityFd(int fd) {
    if (::fgetxattr(fd, "security.capability", nullptr, 0) >= 0)
        return ::fremovexattr(fd, "security.capability") == 0
            || errno == ENODATA;
    return errno == ENODATA || errno == EOPNOTSUPP;
}

// The unopenable-leaf form: lgetxattr/lremovexattr through
// the pinned parent fd via /proc/self/fd, so no parent
// component is re-resolved by path and a final component
// swapped for a symlink is acted on as the link itself.
// Identity is checked before and after: a swap mid-removal
// counts as failed, never as stripped.
inline bool stripCapabilityLeaf(int parentFd,
                                const QByteArray& leaf,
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

// Strip setuid/setgid/sticky bits and any capability xattr
// from one judged regular file/folder, acting on the very
// inode that was judged: opened no-follow from its pinned
// parent and identity-compared, or -- when it cannot be
// opened -- via the no-follow leaf forms above with the
// identity re-checked. False when the bits/capability could
// not be removed or the leaf changed identity under us.
inline bool stripDangerousBits(int parentFd,
                               const QByteArray& leaf,
                               const struct stat& judged) {
    const mode_t mode = judged.st_mode & mode_t(07777)
        & ~mode_t(07000);
    const bool bits = (judged.st_mode & 07000) != 0;
    Fd leafFd(::openat(parentFd, leaf.constData(),
                       O_RDONLY | O_NOFOLLOW | O_NONBLOCK
                           | O_CLOEXEC));
    if (leafFd.fd >= 0) {
        struct stat fst {};
        if (::fstat(leafFd.fd, &fst) != 0
                || identityOf(fst) != identityOf(judged)
                || (!S_ISREG(fst.st_mode)
                    && !S_ISDIR(fst.st_mode)))
            return false;
        if (!stripCapabilityFd(leafFd.fd)) return false;
        return !bits || ::fchmod(leafFd.fd, mode) == 0;
    }
    if (!stripCapabilityLeaf(parentFd, leaf, judged))
        return false;
    if (!bits) return true;
    struct stat again {};
    return ::fstatat(parentFd, leaf.constData(), &again,
                     AT_SYMLINK_NOFOLLOW) == 0
        && identityOf(again) == identityOf(judged)
        && chmodLeafNoFollow(parentFd, leaf, mode);
}

inline QString displayPath(const QString& dst,
                           const QByteArray& rel) {
    return rel.isEmpty()
        ? dst
        : dst + QLatin1Char('/') + QFile::decodeName(rel);
}

} // namespace detail

// Create the extraction destination exclusively and record
// its identity. mkdirat refuses a name that already exists
// -- including a symlink planted between the caller's
// unique-name pick and creation, which a pathname mkpath
// would have happily extracted through. On EEXIST the
// caller picks the next unique name and retries; errno is
// preserved for that decision. The parent folder is opened
// following symlinks (the user's chosen location may be
// one); the created leaf is opened no-follow from it.
inline bool createFreshDir(const QString& dst,
                           QString* identity) {
    const QFileInfo fi(dst);
    detail::Fd parent(::open(
        QFile::encodeName(fi.absolutePath()).constData(),
        O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    if (parent.fd < 0) return false;
    const QByteArray leaf = QFile::encodeName(fi.fileName());
    if (leaf.isEmpty() || leaf == "." || leaf == "..") {
        errno = EINVAL;
        return false;
    }
    if (::mkdirat(parent.fd, leaf.constData(), 0777) != 0)
        return false;
    detail::Fd fd(::openat(parent.fd, leaf.constData(),
                           O_RDONLY | O_DIRECTORY | O_NOFOLLOW
                               | O_CLOEXEC));
    struct stat st {};
    if (fd.fd < 0 || ::fstat(fd.fd, &st) != 0
            || !S_ISDIR(st.st_mode)) {
        const int saved = errno;
        // We just created this name exclusively; removing
        // the empty folder we made cannot take anyone
        // else's entry (rmdir only succeeds empty, and a
        // swapped-in folder would have to be empty too --
        // still, only remove when the name still points at
        // a plain folder, never through a link).
        struct stat now {};
        if (::fstatat(parent.fd, leaf.constData(), &now,
                      AT_SYMLINK_NOFOLLOW) == 0
                && S_ISDIR(now.st_mode))
            ::unlinkat(parent.fd, leaf.constData(),
                       AT_REMOVEDIR);
        errno = saved ? saved : EIO;
        return false;
    }
    if (identity) *identity = identityOf(st);
    return true;
}

// Judge a (partial or finished) extracted tree against the
// limits by apparent size, fd-relative, never following a
// link. A symlink/special entry appearing mid-extraction
// trips it: the pre-check refused those, so one landing
// anyway means the archive diverged from its listing. A
// folder that cannot be opened (unreadable, or swapped for
// a link/file between listing and opening) trips it too --
// unjudgeable must never read as "small tree". Only an
// entry that vanished outright is tolerated; the final
// post-extraction scan and the sanitise sweep re-judge
// what is actually there.
inline bool withinLimits(const QString& dst,
                         const QString& identity,
                         const Limits& limits, QString* why) {
    const auto fail = [why](const char* reason) {
        if (why) *why = QString::fromLatin1(reason);
        return false;
    };
    detail::Fd destFd;
    if (!detail::openDestination(dst, identity, destFd))
        return fail("destination changed during extraction");
    qint64 total = 0, count = 0, visited = 0;
    // Total visited is budgeted as well as files counted:
    // implicit folders are not stored entries, but a tool
    // diverging into unbounded folder creation must trip
    // the monitor, not materialise an unbounded walk.
    const qint64 maxVisited = limits.maxEntries * 2 + 1024;
    struct Pending { QByteArray rel; int depth; };
    QList<Pending> stack{{QByteArray(), 0}};
    while (!stack.isEmpty()) {
        const Pending cur = stack.takeLast();
        detail::Fd dirFd(detail::openDirRel(destFd.fd, cur.rel));
        if (dirFd.fd < 0) {
            if (!cur.rel.isEmpty() && errno == ENOENT)
                continue; // vanished mid-scan; re-judged
            if (errno == ELOOP || errno == ENOTDIR)
                return fail("link or special entry");
            return fail("extracted tree could not be fully checked");
        }
        QList<detail::Listed> entries;
        if (!detail::listDir(dirFd.fd, entries))
            return fail("extracted tree could not be fully checked");
        for (const detail::Listed& item : entries) {
            if (++visited > maxVisited)
                return fail("too many entries");
            if (!item.statOk) {
                if (item.statErrno == ENOENT) continue;
                return fail("extracted tree could not be fully checked");
            }
            const struct stat& st = item.st;
            if (!S_ISREG(st.st_mode) && !S_ISDIR(st.st_mode))
                return fail("link or special entry");
            const int depth = cur.depth + 1;
            if (depth > detail::kMaxDepth)
                return fail("folder tree too deep");
            if (S_ISDIR(st.st_mode)) {
                stack.append({cur.rel.isEmpty()
                                  ? item.name
                                  : cur.rel + '/' + item.name,
                              depth});
                continue;
            }
            if (++count > limits.maxEntries)
                return fail("too many entries");
            if (st.st_size > limits.maxFileBytes)
                return fail("single file too large");
            total += st.st_size;
            if (total > limits.maxTotalBytes)
                return fail("extracted size limit");
        }
    }
    return true;
}

// Post-extraction sweep, defence in depth behind the
// link-entry pre-check: strip setuid/setgid/sticky bits and
// capability xattrs the tool may have restored, and refuse
// the tree if anything that is not a plain file/folder
// slipped through anyway -- a symlink, device, fifo, or a
// regular file with extra hard links (a hardlink entry
// pointing outside the destination). Fd-relative
// throughout, so a subfolder swapped for a symlink
// mid-sweep is refused as the link itself and its target
// is never chmodded. False + *bad set on refusal.
inline bool sanitise(const QString& dst,
                     const QString& identity, QString* bad) {
    detail::Fd destFd;
    if (!detail::openDestination(dst, identity, destFd)) {
        if (bad) *bad = dst;
        return false;
    }
    // The destination folder itself first.
    {
        struct stat st {};
        if (::fstat(destFd.fd, &st) != 0
                || !S_ISDIR(st.st_mode)
                || !detail::stripCapabilityFd(destFd.fd)
                || ((st.st_mode & 07000) != 0
                    && ::fchmod(destFd.fd,
                                st.st_mode & mode_t(07777)
                                    & ~mode_t(07000)) != 0)) {
            if (bad) *bad = dst;
            return false;
        }
    }
    struct Pending { QByteArray rel; int depth; };
    QList<Pending> stack{{QByteArray(), 0}};
    qint64 visited = 0;
    constexpr qint64 kMaxVisited = 2000000;
    while (!stack.isEmpty()) {
        const Pending cur = stack.takeLast();
        detail::Fd dirFd(detail::openDirRel(destFd.fd, cur.rel));
        if (dirFd.fd < 0) {
            // Swapped for a link/file, vanished, or
            // unreadable since its parent listed it: the
            // tree no longer matches what was judged, so
            // refuse rather than pass an unjudged subtree.
            if (bad) *bad = detail::displayPath(dst, cur.rel);
            return false;
        }
        QList<detail::Listed> entries;
        if (!detail::listDir(dirFd.fd, entries)) {
            if (bad) *bad = detail::displayPath(dst, cur.rel);
            return false;
        }
        for (const detail::Listed& item : entries) {
            const QByteArray rel = cur.rel.isEmpty()
                ? item.name : cur.rel + '/' + item.name;
            const auto refuse = [&] {
                if (bad) *bad = detail::displayPath(dst, rel);
                return false;
            };
            if (++visited > kMaxVisited) return refuse();
            if (!item.statOk) return refuse();
            const struct stat& st = item.st;
            if (!S_ISREG(st.st_mode) && !S_ISDIR(st.st_mode))
                return refuse();
            if (S_ISREG(st.st_mode) && st.st_nlink > 1)
                return refuse();
            if (cur.depth + 1 > detail::kMaxDepth)
                return refuse();
            if (!detail::stripDangerousBits(dirFd.fd, item.name,
                                            st))
                return refuse();
            if (S_ISDIR(st.st_mode))
                stack.append({rel, cur.depth + 1});
        }
    }
    return true;
}

// Remove the whole extracted tree after a refusal/failure,
// fd-relative and identity-pinned: only the folder this
// job created is emptied, a subfolder swapped for a
// symlink is unlinked as the link itself (its target is
// never descended into or deleted), and every entry's
// identity is re-checked against the collected one before
// unlinking so a swapped-in foreign file is kept, not
// deleted. Folders are widened to owner-rwx through their
// fd where needed so a read-only extracted folder can
// still be emptied. False when anything was kept -- the
// caller must say so instead of claiming removal.
inline bool removeTree(const QString& dst,
                       const QString& identity) {
    const QFileInfo fi(dst);
    detail::Fd parent(::open(
        QFile::encodeName(fi.absolutePath()).constData(),
        O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    if (parent.fd < 0) return false;
    const QByteArray leaf = QFile::encodeName(fi.fileName());
    struct stat rootSt {};
    if (::fstatat(parent.fd, leaf.constData(), &rootSt,
                  AT_SYMLINK_NOFOLLOW) != 0)
        return errno == ENOENT; // already gone: nothing kept
    if (!S_ISDIR(rootSt.st_mode)
            || identityOf(rootSt) != identity)
        return false; // swapped destination: not ours to delete
    detail::Fd destFd;
    if (!detail::openDestination(dst, identity, destFd))
        return false;

    struct Collected {
        QByteArray rel;
        QString identity;
        bool isDir;
        int depth;
    };
    QList<Collected> collected;
    struct Pending { QByteArray rel; int depth; };
    QList<Pending> stack{{QByteArray(), 0}};
    bool complete = true;
    while (!stack.isEmpty()) {
        const Pending cur = stack.takeLast();
        detail::Fd dirFd(detail::openDirRel(destFd.fd, cur.rel));
        if (dirFd.fd < 0) {
            // A folder swapped for a link/file since
            // collection listed it, or unreadable even
            // after widening below: its collected entry
            // will fail identity/rmdir and be kept.
            if (!cur.rel.isEmpty() && errno == ENOENT)
                continue;
            complete = false;
            continue;
        }
        // Emptying needs write+execute on the folder
        // itself; widen through the fd (verified tree).
        struct stat dirSt {};
        if (::fstat(dirFd.fd, &dirSt) == 0
                && (dirSt.st_mode & 0700) != 0700)
            ::fchmod(dirFd.fd,
                     (dirSt.st_mode & mode_t(07777)) | 0700);
        QList<detail::Listed> entries;
        if (!detail::listDir(dirFd.fd, entries)) {
            complete = false;
            continue;
        }
        for (const detail::Listed& item : entries) {
            const QByteArray rel = cur.rel.isEmpty()
                ? item.name : cur.rel + '/' + item.name;
            if (!item.statOk) {
                if (item.statErrno != ENOENT) complete = false;
                continue;
            }
            if (collected.size() >= 2000000) {
                complete = false;
                continue;
            }
            const bool isDir = S_ISDIR(item.st.st_mode);
            collected.append({rel, identityOf(item.st), isDir,
                              cur.depth + 1});
            if (isDir) {
                if (cur.depth + 1 > detail::kMaxDepth) {
                    complete = false;
                    continue;
                }
                // A folder without owner read/execute
                // cannot be opened to list its children;
                // widen it no-follow from its pinned
                // parent first (identity re-checked).
                if ((item.st.st_mode & 0500) != 0500) {
                    struct stat again {};
                    if (::fstatat(dirFd.fd, item.name.constData(),
                                  &again, AT_SYMLINK_NOFOLLOW)
                                == 0
                            && identityOf(again)
                                   == identityOf(item.st))
                        detail::chmodLeafNoFollow(
                            dirFd.fd, item.name,
                            (item.st.st_mode & mode_t(07777))
                                | 0700);
                }
                stack.append({rel, cur.depth + 1});
            }
        }
    }
    // Deepest first; identity re-checked at unlink time.
    std::sort(collected.begin(), collected.end(),
              [](const Collected& a, const Collected& b) {
                  return a.depth > b.depth;
              });
    for (const Collected& entry : collected) {
        detail::Fd entryParent;
        QByteArray entryLeaf;
        if (!detail::openParentRel(destFd.fd, entry.rel,
                                   entryParent, entryLeaf)) {
            complete = false;
            continue;
        }
        struct stat now {};
        if (::fstatat(entryParent.fd, entryLeaf.constData(),
                      &now, AT_SYMLINK_NOFOLLOW) != 0) {
            if (errno != ENOENT) complete = false;
            continue; // already gone
        }
        if (identityOf(now) != entry.identity
                || S_ISDIR(now.st_mode) != entry.isDir) {
            complete = false; // swapped: keep the foreign entry
            continue;
        }
        if (::unlinkat(entryParent.fd, entryLeaf.constData(),
                       entry.isDir ? AT_REMOVEDIR : 0) != 0
                && errno != ENOENT)
            complete = false;
    }
    // The destination folder itself, identity re-checked
    // at the name as well as on the opened fd above.
    struct stat now {};
    if (::fstatat(parent.fd, leaf.constData(), &now,
                  AT_SYMLINK_NOFOLLOW) != 0)
        return complete && errno == ENOENT;
    if (!S_ISDIR(now.st_mode) || identityOf(now) != identity)
        return false;
    if (::unlinkat(parent.fd, leaf.constData(), AT_REMOVEDIR)
            != 0)
        return false;
    return complete;
}

} // namespace ExtractSweep
