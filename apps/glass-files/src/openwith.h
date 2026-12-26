#pragma once
#include <QString>
#include <QStringList>
#include <QList>
// "Open With" engine: real XDG desktop-entry discovery and
// mimeapps.list defaults (freedesktop Desktop Entry + MIME Apps
// specs), no seeded app list. Apps are found in
// $XDG_DATA_HOME/applications then each $XDG_DATA_DIRS/applications
// (first desktop id wins, Hidden=true shadows), filtered by
// Type/OnlyShowIn/NotShowIn/TryExec, and matched against
// the file's MIME type, its parent types, and type/* declarations.
// The default comes from mimeapps.list ([Default Applications],
// then [Added Associations] order); choosing "always" writes the
// user's $XDG_CONFIG_HOME/mimeapps.list, preserving everything
// already in it. Exec lines are expanded per spec field codes
// (%f/%F/%u/%U/%i/%c/%k/%%, deprecated codes dropped).
namespace OpenWith {

struct App {
    QString id;          // desktop id, e.g. "org.glassos.Text.desktop"
    QString name;        // localised Name
    QString comment;     // localised Comment (may be empty)
    QString icon;        // Icon key (name or path, may be empty)
    QString exec;        // raw Exec line
    QString desktopPath; // .desktop file it came from
    QString workingDir;  // Path key (may be empty)
    QString url;         // URL key (Type=Link only, may be empty)
    QStringList mimeTypes;
    bool terminal = false;
    bool isDefault = false;
    // NoDisplay=true: a system handler (e.g. the Preview
    // document viewer), never an app-list entry. It stays a
    // valid MIME handler/default and appears in Open With
    // recommendations, but allApps() excludes it so app
    // choosers/Launcher-style lists never show it.
    bool noDisplay = false;
};

// Search roots, injectable so the harness runs against fixtures
// instead of the host's installed applications.
struct Roots {
    QStringList dataDirs;   // XDG_DATA_HOME first, then XDG_DATA_DIRS
    QString configHome;     // XDG_CONFIG_HOME
    QStringList configDirs; // XDG_CONFIG_DIRS
};
Roots systemRoots();

// Every listable application (unfiltered by MIME, NoDisplay
// handlers excluded), name-sorted. Cached against the
// applications dirs' mtimes.
QList<App> allApps(const Roots& roots = systemRoots());

// Applications that declare `mime`, a parent in `chain`
// (chain[0] is the mime itself), or a matching type/* wildcard.
// Default first, then [Added Associations] order, then name.
// [Removed Associations] entries are excluded.
QList<App> appsFor(const QString& mime, const QStringList& chain,
                   const Roots& roots = systemRoots());

// One app by desktop id, or an App with empty id when absent.
App findApp(const QString& id, const Roots& roots = systemRoots());

// Parse one .desktop file the user is looking at (Files browsing
// /usr/share/applications, a launcher on the Desktop). Unlike the
// scan above this is lenient: NoDisplay/Hidden/OnlyShowIn/TryExec
// do not hide an entry the user explicitly opened, and Type=Link
// entries come back with url set instead of exec. Returns an App
// with empty name when the file is not a usable desktop entry.
App appForDesktopFile(const QString& path);

// Security batch1055: may this .desktop file present as its app
// (Name/Icon) and run on open? Only when trusted: marked
// executable by the user, or installed under an XDG
// applications dir (packages ship those 0644). A downloaded
// launcher in Downloads/Desktop is neither, so it must show
// its real filename and never run its Exec/URL on open.
bool desktopFileTrusted(const QString& path,
                        const Roots& roots = systemRoots());

// True when one invocation takes every file (%F/%U, or no file
// code at all, in which case files are appended). False for
// %f/%u: launch once per file.
bool execIsMulti(const App& app);

// Expand an Exec line into argv for one invocation. With %f/%u
// only files.first() is used; callers loop for the rest.
QStringList expandExec(const App& app, const QStringList& files);

// Make `appId` the default for `mime` in the user's mimeapps.list
// (also recorded under [Added Associations], like xdg-mime).
// Existing sections/keys are preserved verbatim. On failure
// returns false and, when given, fills *error with the OS reason.
bool setDefault(const QString& mime, const QString& appId,
                const Roots& roots, QString* error = nullptr);

} // namespace OpenWith
