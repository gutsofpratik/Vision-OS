#pragma once
#include <QString>

// Downloaded-app install (Pratik, Dec 26, 2026): opening a
// downloaded app bundle/image in Files shows the macOS
// DMG-style sheet -- app icon, arrow, Applications folder --
// and dragging (or clicking Install) installs it. This
// module is the backend: recognise a candidate, install it,
// register it where the Launcher really looks.
//
// Candidates ("jo hai wahi kro" -- only shapes the existing
// backends can really run/register):
//   * a *.AppImage file (the Store's Linux lane runs these
//     through the AppImage/FUSE route; kind "Application").
//   * a *.app bundle folder carrying a Linux executable:
//     AppRun at the bundle root, or Contents/MacOS/<name>
//     that is really ELF. A Mach-O-only .app is NOT a
//     candidate: the Store verdict for those is Darling
//     CLI-only, so offering a drag-to-install that can
//     never launch would be a fake. It keeps opening as a
//     folder, exactly as before.
//   * a .zip/.tar-family archive (the formats ArchiveBrowse
//     really lists) containing one top-level *.AppImage or
//     *.app (optionally inside one wrapping folder) -- the
//     usual download shape. An archive with no app inside
//     is not a candidate and keeps browsing as a folder.
//   * a real .dmg is not a candidate: no DMG mounting
//     backend exists, and this flow must not pretend one.
//
// Install target: the payload lands in ~/Applications
// (<Name>.AppImage / <Name>.app, macOS grammar) and the
// registration is a .desktop entry in
// ~/.local/share/applications -- one of the directories
// the shell Launcher's AppsModel scans
// (QStandardPaths::ApplicationsLocation), so the app
// appears in the Launcher/Spotlight with no new registry.
// A bundle icon found inside the payload (png/svg) is
// copied to ~/.local/share/icons/hicolor/256x256/apps and
// referenced by absolute path; with no icon artwork the
// entry names the theme's executable icon, never a broken
// path. Nothing is ever executed during inspect/install:
// an AppImage is never run to extract its icon.
//
// Installing over an existing same-name app replaces it
// (the sheet says so before the drag): payload is staged
// beside the destination and renamed into place, the
// desktop entry is written last via temp+rename, and a
// failure leaves the previous install untouched.
namespace AppInstall {

struct Candidate {
    bool ok = false;
    QString sourcePath; // the file/folder/archive opened
    QString appName;    // display name, e.g. "Foo"
    // "appimage" | "appdir" | "archive-appimage" |
    // "archive-appdir"
    QString kind;
    QString innerPath;  // archive kinds: entry prefix inside
    QString execRel;    // appdir kinds: executable, bundle-rel
    QString iconRel;    // appdir kinds: icon file, bundle-rel
    QString error;      // why not, when a near-miss (Mach-O)
};

struct Roots {
    QString applicationsDir; // payload: ~/Applications
    QString desktopDir;      // ~/.local/share/applications
    QString iconDir;         // ~/.local/share/icons/...
};

Roots systemRoots();

// Cheap recognition for menus: AppImage/.app only, no
// archive listing (a right-click must not list a tarball).
Candidate inspectShallow(const QString& path);
// Full recognition for open: also looks inside archives.
Candidate inspect(const QString& path);

// True when the candidate already sits in the install
// destination (opening it should launch, not reinstall),
// and when a same-name app is already installed.
bool isInstalledLocation(const Candidate& c, const Roots& roots);
bool alreadyInstalled(const Candidate& c, const Roots& roots);
QString installedPathFor(const Candidate& c, const Roots& roots);

// Executable to launch for an installed candidate
// ("" when it cannot be determined).
QString launchPathFor(const Candidate& c, const Roots& roots);

struct Result {
    bool ok = false;
    QString error;
    QString installedPath;
    QString desktopPath;
    bool replaced = false;
};

Result install(const Candidate& c, const Roots& roots);
Result install(const Candidate& c); // systemRoots()

// Desktop-entry file name for an app name (slug.desktop),
// exposed for tests.
QString desktopFileName(const QString& appName);

} // namespace AppInstall
