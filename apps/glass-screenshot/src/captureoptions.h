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
};

// Save-location catalog in menu order (macOS Options lists Desktop
// first; Pictures leads here because it is this app's long-standing
// default and where existing captures already live).
QStringList locationKeys();                 // pictures desktop documents downloads
QString locationLabel(const QString& key);  // "Pictures" … ("" if unknown)
bool isKnownLocation(const QString& key);
// Unknown/corrupt stored keys fall back to the default, never to a
// made-up folder.
QString sanitizeLocation(const QString& key);
// Absolute folder for a key under `home` (sanitizes first).
QString locationDir(const QString& key, const QString& home);

// QSettings keys: capture/saveLocation, capture/includePointer,
// capture/copyAfter. load() sanitizes; save() writes all three.
Options load(QSettings& settings);
void save(QSettings& settings, const Options& options);

// spectacle argument list for one capture. Empty list = unknown
// mode (caller reports it, nothing runs). Delay is clamped to
// 0..60 s and converted to milliseconds (spectacle's -d unit);
// --pointer is the long form (the short flag differed across
// spectacle releases: -i in old builds, -p in current ones).
QStringList captureArgs(const QString& mode, int delaySeconds,
                        bool includePointer, const QString& outputFile);
QString modeLabel(const QString& mode); // "full screen" … ("" if unknown)

// "Glass Screenshot <stamp>.png" inside dir, with " 2", " 3", …
// appended until the name is free. Never returns an existing file.
QString uniqueCapturePath(const QString& dir, const QString& stamp);

} // namespace shotoptions
