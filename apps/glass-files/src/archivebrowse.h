#pragma once
#include <QDateTime>
#include <QList>
#include <QString>

// Read-only browsing of archives as folders (Finder grammar:
// double-click an archive and walk inside it; nothing is
// extracted until a single entry is previewed/opened/copied
// out, and then only that entry, to a temp copy).
//
// Formats: .zip and the tar family (.tar, .tar.gz/.tgz,
// .tar.bz2/.tbz2, .tar.xz/.txz, .tar.zst). Zip listings are
// parsed from the central directory in-process (fast, no tool,
// and the encrypted flag is visible); tar listings and every
// single-entry extraction go through bsdtar/tar/unzip with an
// argument list, never a shell, so entry names cannot inject
// options or commands. Entry paths are virtual: they are
// normalised, absolute and ".." entries are refused, and no
// entry is ever written to disk under its archive name.
namespace ArchiveBrowse {

enum class Kind { NotArchive, Zip, Tar };

Kind kindForName(const QString& name);
bool isArchiveName(const QString& name);

struct Entry {
    QString path;    // normalised inner path, no leading "./",
                     // no trailing "/" (also for folders)
    QString rawPath; // name exactly as stored (tar extraction
                     // matches member names verbatim, "./" and
                     // all; zip patterns match the stored name)
    bool isDir = false;
    bool isSymlink = false;
    bool isHardlink = false; // tar only; listed, never opened/extracted
    bool isSpecial = false; // device/fifo/socket: listed, never opened
    bool encrypted = false; // zip only; listing still works
    bool implicit = false;  // folder synthesised from a child path
    qint64 size = 0;        // uncompressed; 0 for folders
    qint64 compressedSize = -1; // zip central directory; -1 unknown (tar)
    int mode = 0;           // unix mode bits when the archive has them
    QDateTime modified;     // invalid when the archive does not say
    QString linkTarget;     // symlink/hardlink target as stored
};

struct Listing {
    bool ok = false;
    QString error;       // exact reason when !ok
    QList<Entry> entries; // deduped (last wins), implicit folders added
    bool truncated = false; // entry cap hit: listing is a floor
    int skipped = 0;     // unsafe/unparseable entries refused
    // Any stored entry (before last-wins dedupe, so a link
    // overwritten by a later same-name file still counts) is a
    // symlink, hardlink or special file. Whole-archive
    // extraction refuses on this: a link entry can redirect a
    // later entry's write outside the destination folder.
    bool hasLinkOrSpecial = false;
    // Raw stored-entry totals for zip-bomb limits, judged
    // BEFORE dedupe: an archive of 10,000 same-name entries
    // extracts 10,000 times, however innocent the deduped
    // listing looks. Implicit folders are not stored entries
    // and are not counted. Totals saturate instead of wrapping.
    qint64 rawEntryCount = 0;
    qint64 totalUncompressed = 0; // sum of raw regular-file sizes
    qint64 maxEntrySize = 0;
    qint64 totalCompressed = -1; // zip only; -1 unknown (tar)
};

// Cap keeps a hostile or merely huge archive from hanging the
// window; callers surface `truncated` instead of pretending the
// listing is complete.
Listing listArchive(const QString& archivePath, int cap = 20000);

// Same zip listing for zip-container documents whose names are
// not .zip (OOXML/ODF/EPUB: .docx/.xlsx/.pptx/.odt/.epub).
// Explicit, so Files browsing semantics (isArchiveName) are
// unchanged -- a .docx double-click still opens the document,
// never a folder of XML parts.
Listing listZipArchive(const QString& archivePath, int cap = 20000);

struct Extracted {
    bool ok = false;
    QString error;
    QByteArray data;
    bool truncated = false; // data stopped at maxBytes (preview head)
};

// Extract one entry's bytes to memory, capped. Refuses folders,
// symlinks, hardlinks, special files, encrypted entries and
// unsafe paths.
// The caller decides where (whether) the bytes land on disk, so
// zip-slip has nowhere to go.
Extracted extractEntry(const QString& archivePath, const Entry& entry,
                       qint64 maxBytes);

// Normalise a stored entry name to a browsable inner path.
// Returns "" for entries that must be refused (absolute, ".."
// components, empty). Exposed for tests.
QString normaliseEntryPath(const QString& raw, bool* wasDir = nullptr);

} // namespace ArchiveBrowse
