#pragma once
#include <QByteArray>
#include <QString>
#include <QVector>

// Sharing & Permissions (Finder Get Info grammar) over real POSIX
// mode bits. Pure logic, no I/O: filesmodel stats/chmods, this owns
// the bit rules — toggling one class/kind preserves every other bit
// (including setuid/setgid/sticky, which the UI shows but never
// silently clears), and summaries use Finder's words.
namespace FilePermissions {

// who: "owner" | "group" | "everyone"; kind: "read"|"write"|"execute".
// Unknown who/kind: has() is false, withBit() returns mode unchanged.
bool has(int mode, const QString& who, const QString& kind);
int withBit(int mode, const QString& who, const QString& kind, bool on);

// "Read & Write" / "Read only" / "Write only" / "No Access" for one
// class (execute is reported separately by the UI for folders).
QString accessLabel(int mode, const QString& who);

// "rwxr-xr-x" plus a trailing marker when special bits are set
// ("rwsr-xr-t" style, like ls). Mode is masked to 0o7777.
QString symbolic(int mode);
// "755" / "4755" — special digit only when nonzero.
QString octal(int mode);

// POSIX ACLs (system.posix_acl_access / _default xattrs): the
// named-user/group access Finder's Get Info lists beyond the
// three mode classes. Pure parsing of the kernel xattr format
// (little-endian header + 8-byte entries); filesmodel does the
// getxattr and resolves uid/gid names. Display is read-only —
// editing named entries is not offered yet, and the UI says so.
struct AclEntry {
    // "owner" | "named-user" | "group" | "named-group" |
    // "mask" | "everyone"
    QString tag;
    quint32 id = 0;      // uid/gid for named entries
    bool hasId = false;
    int perms = 0;       // 0–7 (r=4, w=2, x=1)
    // Named entries and the owning group are capped by the mask
    // when one exists; effective is perms & mask then.
    int effective = 0;
    bool hasEffective = false;
};
struct Acl {
    bool valid = false;    // well-formed xattr
    bool extended = false; // named entry or mask present
    QVector<AclEntry> entries;
};
// Malformed input (bad version, truncated, unknown tag, perms
// outside 0–7) is valid=false with no entries — never guessed.
Acl parsePosixAcl(const QByteArray& xattr);
// "rwx" / "r-x" / "---" for one entry's 0–7 perms.
QString aclPerms(int perms);
// "Named user alice", "Mask", "Everyone", … (name is the
// resolved uid/gid name, or the number when unresolved).
QString aclEntryLabel(const AclEntry& entry, const QString& name);

} // namespace FilePermissions
