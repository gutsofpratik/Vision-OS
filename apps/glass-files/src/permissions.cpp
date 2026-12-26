#include "permissions.h"
#include <algorithm>

namespace FilePermissions {
namespace {
int bitFor(const QString& who, const QString& kind) {
    const int shift = who == QStringLiteral("owner") ? 6
                    : who == QStringLiteral("group") ? 3
                    : who == QStringLiteral("everyone") ? 0 : -1;
    const int bit = kind == QStringLiteral("read") ? 4
                  : kind == QStringLiteral("write") ? 2
                  : kind == QStringLiteral("execute") ? 1 : 0;
    if (shift < 0 || bit == 0) return 0;
    return bit << shift;
}
} // namespace

bool has(int mode, const QString& who, const QString& kind) {
    const int bit = bitFor(who, kind);
    return bit != 0 && (mode & bit) != 0;
}

int withBit(int mode, const QString& who, const QString& kind, bool on) {
    const int bit = bitFor(who, kind);
    if (bit == 0) return mode;
    return on ? (mode | bit) : (mode & ~bit);
}

QString accessLabel(int mode, const QString& who) {
    const bool r = has(mode, who, QStringLiteral("read"));
    const bool w = has(mode, who, QStringLiteral("write"));
    if (r && w) return QStringLiteral("Read & Write");
    if (r) return QStringLiteral("Read only");
    if (w) return QStringLiteral("Write only");
    return QStringLiteral("No Access");
}

QString symbolic(int mode) {
    mode &= 07777;
    QString out;
    const char* kinds = "rwx";
    for (int cls = 0; cls < 3; ++cls) {
        const int shift = 6 - cls * 3;
        for (int k = 0; k < 3; ++k) {
            const int bit = (4 >> k) << shift;
            char c = (mode & bit) ? kinds[k] : '-';
            if (k == 2) { // execute slot carries the special bits
                const int special = cls == 0 ? 04000
                                  : cls == 1 ? 02000 : 01000;
                if (mode & special)
                    c = (mode & bit)
                        ? (cls == 2 ? 't' : 's')
                        : (cls == 2 ? 'T' : 'S');
            }
            out += QLatin1Char(c);
        }
    }
    return out;
}

QString octal(int mode) {
    mode &= 07777;
    return mode > 0777
        ? QString::number(mode, 8)
        : QStringLiteral("%1").arg(mode, 3, 8, QLatin1Char('0'));
}

namespace {
// Defined with the editing transforms below; the parser applies
// the same structural rules the kernel (posix_acl_valid) and
// serialize/edit enforce, so a structurally broken xattr is
// reported unreadable instead of shown as editable rows whose
// every edit then fails.
bool structureValid(const Acl& acl);
} // namespace

Acl parsePosixAcl(const QByteArray& xattr) {
    Acl acl;
    // struct posix_acl_xattr_header { __le32 a_version; } then
    // entries { __le16 e_tag; __le16 e_perm; __le32 e_id; }.
    if (xattr.size() < 4 || (xattr.size() - 4) % 8 != 0)
        return acl;
    const auto* p =
        reinterpret_cast<const unsigned char*>(xattr.constData());
    auto le16 = [&](int off) {
        return int(p[off]) | (int(p[off + 1]) << 8);
    };
    auto le32 = [&](int off) {
        return quint32(p[off]) | (quint32(p[off + 1]) << 8)
            | (quint32(p[off + 2]) << 16)
            | (quint32(p[off + 3]) << 24);
    };
    if (le32(0) != 2) return acl; // POSIX_ACL_XATTR_VERSION
    int mask = -1;
    for (int off = 4; off < xattr.size(); off += 8) {
        AclEntry e;
        e.perms = le16(off + 2);
        e.id = le32(off + 4);
        if (e.perms & ~7) return Acl();
        switch (le16(off)) {
        case 0x01: e.tag = QStringLiteral("owner"); break;
        case 0x02:
            e.tag = QStringLiteral("named-user");
            e.hasId = true; acl.extended = true; break;
        case 0x04: e.tag = QStringLiteral("group"); break;
        case 0x08:
            e.tag = QStringLiteral("named-group");
            e.hasId = true; acl.extended = true; break;
        case 0x10:
            e.tag = QStringLiteral("mask");
            mask = e.perms; acl.extended = true; break;
        case 0x20: e.tag = QStringLiteral("everyone"); break;
        default: return Acl(); // unknown tag: do not guess
        }
        acl.entries.append(e);
    }
    acl.valid = true;
    // Exactly one owner/group/everyone, at most one mask, mask
    // iff a named entry exists, no duplicate named ids.
    if (!structureValid(acl)) return Acl();
    if (mask >= 0)
        for (AclEntry& e : acl.entries)
            if (e.tag == QStringLiteral("named-user")
                || e.tag == QStringLiteral("named-group")
                || e.tag == QStringLiteral("group")) {
                e.effective = e.perms & mask;
                e.hasEffective = true;
            }
    return acl;
}

QString aclPerms(int perms) {
    QString out;
    out += (perms & 4) ? QLatin1Char('r') : QLatin1Char('-');
    out += (perms & 2) ? QLatin1Char('w') : QLatin1Char('-');
    out += (perms & 1) ? QLatin1Char('x') : QLatin1Char('-');
    return out;
}

QString aclEntryLabel(const AclEntry& entry, const QString& name) {
    if (entry.tag == QStringLiteral("owner"))
        return QStringLiteral("Owner");
    if (entry.tag == QStringLiteral("named-user"))
        return QStringLiteral("Named user %1").arg(name);
    if (entry.tag == QStringLiteral("group"))
        return QStringLiteral("Owning group");
    if (entry.tag == QStringLiteral("named-group"))
        return QStringLiteral("Named group %1").arg(name);
    if (entry.tag == QStringLiteral("mask"))
        return QStringLiteral("Mask");
    return QStringLiteral("Everyone");
}

namespace {
bool isNamed(const QString& tag) {
    return tag == QStringLiteral("named-user")
        || tag == QStringLiteral("named-group");
}
// Structural rules the kernel enforces (posix_acl_valid); an ACL
// that breaks them is never serialised or edited, only reported.
bool structureValid(const Acl& acl) {
    if (!acl.valid) return false;
    int owner = 0, group = 0, everyone = 0, mask = 0, named = 0;
    for (const AclEntry& e : acl.entries) {
        if (e.perms & ~7) return false;
        if (e.tag == QStringLiteral("owner")) ++owner;
        else if (e.tag == QStringLiteral("group")) ++group;
        else if (e.tag == QStringLiteral("everyone")) ++everyone;
        else if (e.tag == QStringLiteral("mask")) ++mask;
        else if (isNamed(e.tag)) {
            if (!e.hasId) return false;
            ++named;
            for (const AclEntry& other : acl.entries)
                if (&other != &e && other.tag == e.tag
                        && other.id == e.id)
                    return false; // duplicate named id
        } else return false;
    }
    return owner == 1 && group == 1 && everyone == 1
        && mask <= 1 && (named > 0) == (mask == 1);
}
// Recompute extended/effective after a transform, and apply the
// mask rule when recalcMask: mask = union of owning-group and
// named perms (created when the first named entry appears,
// removed with the last one).
Acl finalize(Acl acl, bool recalcMask) {
    int named = 0, groupPerms = 0, maskPerms = -1;
    for (const AclEntry& e : acl.entries) {
        if (isNamed(e.tag)) ++named;
        else if (e.tag == QStringLiteral("group"))
            groupPerms = e.perms;
        else if (e.tag == QStringLiteral("mask"))
            maskPerms = e.perms;
    }
    if (named == 0) {
        acl.entries.removeIf([](const AclEntry& e) {
            return e.tag == QStringLiteral("mask");
        });
        maskPerms = -1;
    } else if (recalcMask || maskPerms < 0) {
        int uni = groupPerms;
        for (const AclEntry& e : acl.entries)
            if (isNamed(e.tag)) uni |= e.perms;
        maskPerms = uni;
        bool found = false;
        for (AclEntry& e : acl.entries)
            if (e.tag == QStringLiteral("mask")) {
                e.perms = uni; found = true;
            }
        if (!found) {
            AclEntry m;
            m.tag = QStringLiteral("mask");
            m.perms = uni;
            acl.entries.append(m);
        }
    }
    acl.extended = named > 0;
    for (AclEntry& e : acl.entries) {
        e.hasEffective = maskPerms >= 0
            && (isNamed(e.tag)
                || e.tag == QStringLiteral("group"));
        e.effective = e.hasEffective ? (e.perms & maskPerms) : 0;
    }
    if (!structureValid(acl)) return Acl();
    acl.valid = true;
    return acl;
}
AclEntry* findEntry(Acl& acl, const QString& tag, quint32 id) {
    for (AclEntry& e : acl.entries)
        if (e.tag == tag && (!isNamed(tag) || e.id == id))
            return &e;
    return nullptr;
}
} // namespace

Acl aclFromMode(int mode) {
    Acl acl;
    acl.valid = true;
    const struct { const char* tag; int shift; } base[] = {
        {"owner", 6}, {"group", 3}, {"everyone", 0}};
    for (const auto& b : base) {
        AclEntry e;
        e.tag = QString::fromLatin1(b.tag);
        e.perms = (mode >> b.shift) & 7;
        acl.entries.append(e);
    }
    return acl;
}

QByteArray serializePosixAcl(const Acl& acl) {
    if (!structureValid(acl)) return QByteArray();
    // Canonical order the kernel expects entries sorted in.
    QVector<AclEntry> sorted = acl.entries;
    auto rank = [](const QString& tag) {
        if (tag == QStringLiteral("owner")) return 0;
        if (tag == QStringLiteral("named-user")) return 1;
        if (tag == QStringLiteral("group")) return 2;
        if (tag == QStringLiteral("named-group")) return 3;
        if (tag == QStringLiteral("mask")) return 4;
        return 5; // everyone
    };
    std::sort(sorted.begin(), sorted.end(),
              [&](const AclEntry& a, const AclEntry& b) {
                  if (rank(a.tag) != rank(b.tag))
                      return rank(a.tag) < rank(b.tag);
                  return a.id < b.id;
              });
    auto tagCode = [](const QString& tag) -> quint16 {
        if (tag == QStringLiteral("owner")) return 0x01;
        if (tag == QStringLiteral("named-user")) return 0x02;
        if (tag == QStringLiteral("group")) return 0x04;
        if (tag == QStringLiteral("named-group")) return 0x08;
        if (tag == QStringLiteral("mask")) return 0x10;
        return 0x20; // everyone
    };
    QByteArray out;
    auto put32 = [&](quint32 v) {
        for (int i = 0; i < 4; ++i)
            out.append(char((v >> (8 * i)) & 0xff));
    };
    auto put16 = [&](quint16 v) {
        out.append(char(v & 0xff));
        out.append(char((v >> 8) & 0xff));
    };
    put32(2); // POSIX_ACL_XATTR_VERSION
    for (const AclEntry& e : sorted) {
        put16(tagCode(e.tag));
        put16(quint16(e.perms));
        put32(e.hasId ? e.id : quint32(0xffffffff));
    }
    return out;
}

int aclEntryPerms(const Acl& acl, const QString& tag, quint32 id) {
    for (const AclEntry& e : acl.entries)
        if (e.tag == tag && (!isNamed(tag) || e.id == id))
            return e.perms;
    return -1;
}

Acl withAddedAclEntry(const Acl& acl, const QString& tag,
                      quint32 id, int perms) {
    if (!structureValid(acl) || !isNamed(tag) || (perms & ~7))
        return Acl();
    Acl out = acl;
    if (AclEntry* found = findEntry(out, tag, id)) {
        found->perms = perms; // already listed: update in place
    } else {
        AclEntry e;
        e.tag = tag; e.id = id; e.hasId = true; e.perms = perms;
        out.entries.append(e);
    }
    return finalize(out, true);
}

Acl withAclEntryPerms(const Acl& acl, const QString& tag,
                      quint32 id, int perms, bool baseEntries) {
    if (!structureValid(acl) || (perms & ~7)) return Acl();
    const bool mask = tag == QStringLiteral("mask");
    if (!mask && !isNamed(tag)
            && tag != QStringLiteral("group")
            && !(baseEntries
                 && (tag == QStringLiteral("owner")
                     || tag == QStringLiteral("everyone"))))
        return Acl(); // owner/everyone belong to the mode rows
    Acl out = acl;
    AclEntry* e = findEntry(out, tag, id);
    if (!e) return Acl();
    e->perms = perms;
    // A mask edit is an intentional cap: set it exactly. Any
    // other edit recalculates so the grant is not silently
    // capped by a stale mask.
    return finalize(out, !mask);
}

Acl withoutAclEntry(const Acl& acl, const QString& tag,
                    quint32 id) {
    if (!structureValid(acl) || !isNamed(tag)) return Acl();
    Acl out = acl;
    const int before = int(out.entries.size());
    out.entries.removeIf([&](const AclEntry& e) {
        return e.tag == tag && e.id == id;
    });
    if (out.entries.size() == before) return Acl(); // not listed
    return finalize(out, true);
}

EnclosedDecision enclosedDecision(bool isSymlink,
                                  quint32 ownerId, quint32 euid) {
    if (isSymlink) return EnclosedDecision::SkipSymlink;
    if (euid != 0 && ownerId != euid)
        return EnclosedDecision::SkipNotOwned;
    return EnclosedDecision::Apply;
}

Acl enclosedAccessAcl(const Acl& source, bool isDir,
                      int itemMode) {
    if (!structureValid(source)) return Acl();
    Acl out = source;
    if (!isDir && (itemMode & 0111) == 0)
        for (AclEntry& e : out.entries) e.perms &= ~1;
    // Keep a capping mask exactly as the folder has it (its
    // execute bit already cleared above for plain files);
    // finalize only recomputes extended/effective here.
    return finalize(out, false);
}

QString enclosedProgressText(int done, int total) {
    return QStringLiteral(
               "Applying to enclosed items… %1 of %2")
        .arg(qBound(0, done, qMax(total, 0)))
        .arg(qMax(total, 0));
}

QString enclosedSummaryText(const QString& folderName,
                            const EnclosedCounts& c) {
    const int seen = c.applied + c.skippedSymlinks
        + c.skippedNotOwned + c.failed;
    if (seen == 0)
        return QStringLiteral(
                   "“%1” has no enclosed items — nothing to apply.")
            .arg(folderName);
    QString out = QStringLiteral(
                      "Applied “%1” permissions to %2 enclosed "
                      "item(s) (%3 folder(s), %4 file(s))")
                      .arg(folderName)
                      .arg(c.applied)
                      .arg(c.folders)
                      .arg(c.files);
    QStringList left;
    if (c.skippedSymlinks > 0)
        left << QStringLiteral("%1 alias(es) skipped")
                    .arg(c.skippedSymlinks);
    if (c.skippedNotOwned > 0)
        left << QStringLiteral("%1 not owned by you, left alone")
                    .arg(c.skippedNotOwned);
    if (c.failed > 0)
        left << QStringLiteral("%1 failed").arg(c.failed);
    if (!left.isEmpty())
        out += QStringLiteral("; ") + left.join(QStringLiteral(", "));
    return out + QStringLiteral(".");
}

} // namespace FilePermissions
