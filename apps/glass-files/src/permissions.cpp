#include "permissions.h"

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
    if (mask >= 0)
        for (AclEntry& e : acl.entries)
            if (e.tag == QStringLiteral("named-user")
                || e.tag == QStringLiteral("named-group")
                || e.tag == QStringLiteral("group")) {
                e.effective = e.perms & mask;
                e.hasEffective = true;
            }
    acl.valid = true;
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
        return QStringLiteral("Group");
    if (entry.tag == QStringLiteral("named-group"))
        return QStringLiteral("Named group %1").arg(name);
    if (entry.tag == QStringLiteral("mask"))
        return QStringLiteral("Mask");
    return QStringLiteral("Everyone");
}

} // namespace FilePermissions
