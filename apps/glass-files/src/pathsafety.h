#pragma once
#include <QString>
#include <QStringList>

// Protected-path safety (Pratik, Dec 26, 2026): important and
// system folders must not be trashed, renamed, cut or moved
// from Files -- "/" , /usr, /etc, the home folder itself,
// Applications, and the Desktop/Documents/Downloads roots
// (etc). The context menu REMOVES those verbs for such a
// selection (src/contextmenu.*, Dec 23 removal rule, never a
// faded row), and this module is the backend half: every
// destructive FilesModel entry point refuses a protected
// path even if the UI is bypassed (keyboard shortcut, drag
// onto Trash, a stale menu, another pane).
//
// What is protected, exactly:
//   * "/" and every top-level folder (/usr, /etc, /home,
//     /opt, /var, ... -- a path whose parent is "/").
//   * The whole system subtree: anything under /usr, /etc,
//     /var, /boot, /dev, /proc, /sys, /run, /bin, /sbin,
//     /lib, /lib64, /opt, /srv, /root. (That covers
//     /usr/share/applications, the system Applications
//     folder.) Mounted volumes are the one exception:
//     /run/media/<user>/<vol>, /media/<user>/<vol> and
//     /mnt/<vol> are volume ROOTS (protected themselves),
//     but files on the volume are the user's and stay
//     trashable.
//   * The home folder itself and every ancestor of it.
//   * The user's own standard-folder ROOTS: Desktop,
//     Documents, Downloads, Pictures, Music, Movies,
//     ~/Applications, ~/.local, ~/.local/share,
//     ~/.local/share/applications, ~/.local/bin, ~/.config,
//     ~/.cache and the Trash folder (Trash, Trash/files,
//     Trash/info). Only the root itself: children of these
//     folders are ordinary user files (trashing
//     ~/Downloads/report.pdf or an app out of
//     ~/Applications is exactly how uninstall works).
//
// Symlinks: the lexical path and (for a non-link final
// component) the canonical path are both judged, so
// ~/link-to-etc/passwd cannot smuggle a system file past
// the check through a symlinked parent. A symlink itself is
// judged by its own path only: trashing/renaming/cutting a
// link acts on the link, never on its target, so an alias
// to ~/Documents in Downloads stays removable like Finder.
//
// Copying, duplicating, compressing, making an alias,
// Get Info and opening are NOT destructive and stay allowed
// for protected paths; only trash/rename/cut/move (and
// batch rename, drag-move, undo moving one away) refuse.
namespace PathSafety {

// The roots judged against. Production fills this from the
// real home/XDG locations (systemRoots()); tests inject a
// fake home so refusal cases never touch the real one.
struct Roots {
    QString home;
    QStringList userRoots; // exact-match protected roots
};

Roots systemRoots();

// True when `path` (absolute, or made absolute against the
// current folder) is a protected root/system path under
// `roots`. Empty/relative-without-anchor paths are not
// protected here; callers already refuse those elsewhere.
bool isProtected(const QString& path, const Roots& roots);
bool isProtected(const QString& path); // systemRoots()

// The protected subset of `paths`, in input order (for the
// honest error naming what was refused).
QStringList protectedAmong(const QStringList& paths,
                           const Roots& roots);
QStringList protectedAmong(const QStringList& paths);

} // namespace PathSafety
