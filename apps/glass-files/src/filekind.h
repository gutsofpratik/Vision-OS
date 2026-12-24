#pragma once
#include <QString>

// Finder "Kind" words + the category FileIcon draws its band
// from. Pure name/suffix logic (no MIME database on the
// sort-comparator path; content identification for names that
// say nothing lives in src/contentsniff.*): well-known filenames
// (Makefile, Dockerfile, LICENSE…) and a broad suffix table
// cover the kinds people actually keep; an unknown suffix is
// "<EXT> File" when it looks like an extension (short,
// letters/digits/+/-/_), else plain "File". This is the Kind
// word + drawn-icon category; icon-theme mimetype artwork
// (src/mimeicon.*) is preferred where the theme has it, with
// this drawn category as the fallback.
namespace FileKind {

// isDir wins ("Folder"). name is the file name only.
QString kindFor(const QString& name, const QString& suffix,
                bool isDir);

} // namespace FileKind
