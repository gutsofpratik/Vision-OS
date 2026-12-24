#pragma once
#include <QDirIterator>
#include <QFileInfo>
#include <QList>
#include <QString>
#include <algorithm>
#include <sys/stat.h>

// Backend batch483: Camera's recent-photos strip scan.
// refresh() runs on the GUI thread in the constructor, on
// camera hotplug and after capture/trash. It used to
// entryInfoList-load and sort EVERY matching file in
// ~/Pictures before capping the strip at 24, so a flooded
// Pictures folder froze Camera on open. Cap both the entries
// scanned and the candidates kept, and report truncation
// honestly instead of silently showing a possibly-incomplete
// strip. Pure QtCore so the rules are harness-testable
// without QtMultimedia (poster.h precedent).
namespace RecentPhotos {

constexpr int kStripSize = 24;
constexpr int kMaxCandidates = 10000;
constexpr int kMaxScannedEntries = 50000;
constexpr int kMaxNameChars = 512;
inline const QString kScanNote = QStringLiteral(
    "Your Pictures folder holds more photos and videos than "
    "Camera can scan at once — some recent captures "
    "may be missing.");

// QDir::Files lists a symlink whatever it points at (and a
// FIFO itself), so a link to a FIFO named *.jpg was listed
// as a recent photo; QImageReader, the thumbnail Image and
// the open path then opened the FIFO and hung. Judge the
// real file type with stat (following symlinks, so a link
// to a regular capture still lists; trash still removes
// the link itself, never the target).
inline bool isRegularFile(const QString& path) {
    struct stat st {};
    return ::stat(path.toUtf8().constData(), &st) == 0
        && S_ISREG(st.st_mode);
}

// A filename is attacker-controlled display text: bidi
// overrides and control characters in it spoof the strip,
// accessible and viewer names. Strip them for display only;
// the path stays byte-exact so open/trash target the real
// file.
inline QString cleanName(const QFileInfo& info) {
    const QString raw = info.fileName();
    QString out;
    out.reserve(raw.size());
    for (const QChar c : raw) {
        const QChar::Category cat = c.category();
        if (cat == QChar::Other_Control
            || cat == QChar::Other_Format
            || cat == QChar::Separator_Line
            || cat == QChar::Separator_Paragraph)
            continue;
        out.append(c);
        if (out.size() >= kMaxNameChars) break;
    }
    out = out.trimmed();
    return out.isEmpty() ? QStringLiteral("Photo") : out;
}

struct Scan {
    QList<QFileInfo> files; // newest first, strip-sized
    bool truncated = false;
};

inline Scan scan(const QString& dirPath) {
    QList<QFileInfo> found;
    int scanned = 0;
    bool truncated = false;
    QDirIterator it(dirPath,
                    {QStringLiteral("*.jpg"),
                     QStringLiteral("*.jpeg"),
                     QStringLiteral("*.png"),
                     QStringLiteral("*.webp"),
                     QStringLiteral("*.mp4"),
                     QStringLiteral("*.mov"),
                     QStringLiteral("*.mkv"),
                     QStringLiteral("*.webm"),
                     QStringLiteral("*.m4v")},
                    QDir::Files);
    while (it.hasNext()) {
        if (++scanned > kMaxScannedEntries
            || found.size() >= kMaxCandidates) {
            truncated = true;
            break;
        }
        QFileInfo info(it.next());
        if (!isRegularFile(info.absoluteFilePath())) continue;
        found << info;
    }
    // Newest first, as QDir::Time listed them before.
    std::sort(found.begin(), found.end(),
              [](const QFileInfo& a, const QFileInfo& b) {
                  if (a.lastModified() != b.lastModified())
                      return a.lastModified() > b.lastModified();
                  return a.fileName() < b.fileName();
              });
    if (found.size() > kStripSize)
        found.resize(kStripSize);
    return {found, truncated};
}

} // namespace RecentPhotos
