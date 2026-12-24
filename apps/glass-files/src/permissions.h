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
// three mode classes. Pure parsing/serialising of the kernel
// xattr format (little-endian header + 8-byte entries) plus the
// edit transforms; filesmodel does the getxattr/setxattr and
// resolves uid/gid names. Both the access ACL and a folder's
// default ACL (inherited by new items) are editable; in the
// default ACL the owner/everyone entries are editable too,
// because no mode row owns them there.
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
// outside 0–7, or structurally broken: missing/duplicated
// owner/group/everyone, mask without a named entry or a named
// entry without a mask, duplicate named ids) is valid=false
// with no entries — never guessed, never shown as editable.
Acl parsePosixAcl(const QByteArray& xattr);
// "rwx" / "r-x" / "---" for one entry's 0–7 perms.
QString aclPerms(int perms);
// "Named user alice", "Mask", "Everyone", … (name is the
// resolved uid/gid name, or the number when unresolved).
QString aclEntryLabel(const AclEntry& entry, const QString& name);

// --- ACL editing (pure transforms; invalid input or an invalid
// request returns valid=false and nothing is written) ---
// The base ACL a mode implies (owner/group/everyone, no mask) —
// the starting point when an item has no ACL xattr yet.
Acl aclFromMode(int mode);
// Canonical kernel xattr bytes (owner, named users by id, group,
// named groups by id, mask, everyone). Empty when the ACL is
// structurally invalid: not exactly one owner/group/everyone,
// more than one mask, a mask with no named entry (or a named
// entry with no mask), duplicate named ids, perms outside 0–7.
QByteArray serializePosixAcl(const Acl& acl);
// Perms of one entry ("named-user"/"named-group" by id, "group"
// and "mask" ignore id), or -1 when absent.
int aclEntryPerms(const Acl& acl, const QString& tag, quint32 id);
// Add a named user/group (adding an existing one updates its
// perms), change one entry's perms, or remove a named entry.
// Owner/everyone are refused here — the mode rows own them.
// Mask rule (setfacl's default): adding/changing a named or
// owning-group entry recalculates the mask as the union of the
// owning-group and named perms, so a grant takes effect instead
// of being silently capped; changing the mask itself sets it
// exactly (an intentional cap). Removing the last named entry
// removes the mask, leaving the base ACL (the kernel then drops
// the xattr and the group mode bits are the owning group's).
Acl withAddedAclEntry(const Acl& acl, const QString& tag,
                      quint32 id, int perms);
// baseEntries=true (folder default ACL) also allows changing
// the owner/everyone entries; the access ACL refuses them
// because the mode rows own those bits.
Acl withAclEntryPerms(const Acl& acl, const QString& tag,
                      quint32 id, int perms,
                      bool baseEntries = false);
Acl withoutAclEntry(const Acl& acl, const QString& tag,
                    quint32 id);

// --- Apply to enclosed items (Finder grammar, pure rules) ---
// filesmodel walks the tree and writes the xattrs; these own
// the per-item decisions so they cannot drift from the tests:
// aliases are never followed or rewritten (their ACL belongs
// to the target), items the user does not own are skipped
// (root owns everything), everything else takes the folder's
// access ACL.
enum class EnclosedDecision { Apply, SkipSymlink, SkipNotOwned };
EnclosedDecision enclosedDecision(bool isSymlink,
                                  quint32 ownerId, quint32 euid);
// The access ACL one enclosed item receives. Folders and
// already-executable files take the folder's ACL exactly;
// a plain file never gains Execute from the folder (setfacl's
// capital-X rule) — every entry's execute bit is cleared, so
// applying a 755 folder does not make documents programs.
// Invalid source ACL: invalid result, nothing is written.
Acl enclosedAccessAcl(const Acl& source, bool isDir,
                      int itemMode);
struct EnclosedCounts {
    int applied = 0;
    int folders = 0; // of the applied
    int files = 0;   // of the applied
    int skippedSymlinks = 0;
    int skippedNotOwned = 0;
    int failed = 0;
};
// "Applying to enclosed items… 12 of 40" while the walk runs.
QString enclosedProgressText(int done, int total);
// Final status: always states what landed and what was left
// alone, so a partial apply never reads like a complete one.
QString enclosedSummaryText(const QString& folderName,
                            const EnclosedCounts& counts);

} // namespace FilePermissions
