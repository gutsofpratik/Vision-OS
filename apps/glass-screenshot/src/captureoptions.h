#pragma once
#include <QString>
#include <QStringList>
class QSettings;
// Capture Options core (macOS Screenshot "Options" grammar): where
// captures save, whether the mouse pointer is included, and whether
// the capture is copied to the clipboard afterwards. Pure logic +
// QSettings persistence, no QML/Gui dependency, so the harness in
// tests/ can exercise it headlessly. The backend owns the live
// values; this file owns the rules (catalog, sanitize, argument
// building, never-overwrite naming) so they cannot drift apart.
namespace shotoptions {

struct Options {
    QString saveLocation = QStringLiteral("pictures"); // catalog key
    bool includePointer = false;
    bool copyAfter = false;
    // User-chosen folder for saveLocation == "custom" (macOS
    // Options > Other Location…). Absolute, cleaned; "" = none.
    QString customDir;
    // Spectacle grammar (Pratik Dec 23: same options as the
    // Spectacle app, in our own design): include the window
    // titlebar/borders, wait for a click instead of a timer,
    // and include pop-up parents for window-under-cursor.
    // (After customDir: aggregate initialisers in tests rely on
    // the original field order.)
    bool includeDecorations = true;
    bool onClick = false;
    bool includePopupParents = true;
};

// Save-location catalog in menu order (macOS Options lists Desktop
// first; Pictures leads here because it is this app's long-standing
// default and where existing captures already live).
QStringList locationKeys();                 // pictures desktop documents downloads
QString locationLabel(const QString& key);  // "Pictures" … ("" if unknown)
bool isKnownLocation(const QString& key);   // catalog keys + "custom"
// Unknown/corrupt stored keys fall back to the default, never to a
// made-up folder. "custom" survives only with a usable customDir.
QString sanitizeLocation(const QString& key,
                         const QString& customDir = QString());
// Validate a user-chosen folder: "~/…" expands against `home`, the
// result must be an absolute, cleaned path that is not the root
// itself; anything else (relative, empty, file:// junk) is "".
QString sanitizeCustomDir(const QString& path, const QString& home);
// Absolute folder for a key under `home` (sanitizes first; the
// custom folder wins for key "custom").
QString locationDir(const QString& key, const QString& home,
                    const QString& customDir = QString());

// QSettings keys: capture/saveLocation, capture/includePointer,
// capture/copyAfter, capture/customDir, capture/includeDecorations,
// capture/onClick, capture/includePopupParents. load() sanitizes (a stored
// "custom" whose folder no longer validates heals to Pictures);
// save() writes all four, sanitized.
Options load(QSettings& settings);
void save(QSettings& settings, const Options& options);

// spectacle argument list for one capture. Empty list = unknown
// mode (caller reports it, nothing runs). Delay is clamped to
// 0..60 s and converted to milliseconds (spectacle's -d unit);
// --pointer is the long form (the short flag differed across
// spectacle releases: -i in old builds, -p in current ones).
QStringList captureArgs(const QString& mode, int delaySeconds,
                        bool includePointer, const QString& outputFile);
// Full Spectacle option set. Modes: full (-f), monitor (-m,
// current monitor), window (-a, active window), cursor (-u
// window under cursor, or -t transient-only when pop-up parents
// are excluded), region (-r). onClick adds -w and replaces the
// delay (spectacle: "Invalidates delay"). Excluding decorations
// adds -e for the window modes only.
QStringList captureArgs(const QString& mode, int delaySeconds,
                        bool includePointer, bool includeDecorations,
                        bool onClick, bool includePopupParents,
                        const QString& outputFile);
QString modeLabel(const QString& mode); // "full screen" … ("" if unknown)

// "Glass Screenshot <stamp>.png" inside dir, with " 2", " 3", …
// appended until the name is free. Never returns an existing file.
QString uniqueCapturePath(const QString& dir, const QString& stamp);

} // namespace shotoptions
