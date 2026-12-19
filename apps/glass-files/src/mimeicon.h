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

// Candidate icon-theme names for an application's desktop-entry
// Icon key, for the Open With chooser. The key is a theme name
// (spec: no extension, but real entries carry ".png"/".svg" or a
// path anyway), an absolute path (handled by the caller, which
// stats it; here only its basename stem survives as a theme
// fallback for when the file is gone), or empty. Order: the
// name as written, lowercased (themes are case-sensitive and
// entries are not always careful), spaces folded to dashes,
// then the desktop id stem ("org.glassos.Files.desktop" ->
// "org.glassos.Files", the reverse-DNS name themes ship) and
// its lowercase, then the generic executable artwork. Names
// with characters no icon theme uses are dropped rather than
// handed to the image provider. Empty result only when even
// the generic is dropped, which cannot happen today; the
// caller still treats "" resolution as drawn-fallback.
QStringList appCandidates(const QString& iconKey,
                          const QString& desktopId);

} // namespace MimeIcon
