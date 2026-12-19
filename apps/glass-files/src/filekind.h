#pragma once
#include <QString>

// Finder "Kind" words + the category FileIcon draws its band
// from. Pure name/suffix logic (no content sniffing, no MIME
// database on the sort-comparator path): well-known filenames
// (Makefile, Dockerfile, LICENSE…) and a broad suffix table
// cover the kinds people actually keep; anything else is
// "<EXT> File", or "File" with no suffix. Icon-theme mimetype
// artwork is a shell-resolver concern; this is the drawn-icon
// category until that lands.
namespace FileKind {

// isDir wins ("Folder"). name is the file name only.
QString kindFor(const QString& name, const QString& suffix,
                bool isDir);

} // namespace FileKind
