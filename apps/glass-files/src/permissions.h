#pragma once
#include <QString>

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

} // namespace FilePermissions
