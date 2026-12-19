#pragma once
#include <QSet>
#include <QString>
#include <QStringList>

// Icon-theme mimetype artwork: which freedesktop icon names to
// try for a file, in order, before falling back to the drawn
// FileIcon. Pure logic (no theme lookup here) so the candidate
// rules are unit-testable; FilesModel resolves the first
// candidate the installed theme actually has
// (QIcon::hasThemeIcon) and the mimeicon image provider renders
// it. No candidate in the theme -> empty URL -> drawn icon,
// never a broken-image tile.
namespace MimeIcon {

// Candidate icon names for `mime` (e.g. "application/pdf").
// isDir wins over the mime ("folder" first). Order: the exact
// freedesktop name ("/" -> "-", dots in the subtype kept, as
// themes ship them), a dots-to-dashes variant, well-known
// aliases (archives -> package-x-generic, office documents ->
// x-office-*), then the type generic (image-x-generic &c).
// Unknown/empty mime yields only application-octet-stream.
QStringList candidates(const QString& mime, bool isDir);

// First candidate present in `available`, "" when none is.
QString resolve(const QStringList& candidates,
                const QSet<QString>& available);

} // namespace MimeIcon
