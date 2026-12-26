#pragma once
#include <QDir>
#include <QFileInfo>
#include <QString>
#include <QStringList>
#include <QUrl>

// Names a requesting app hands the file-chooser portal are
// untrusted input (security batch431): a sandboxed app reaches
// this backend through xdg-desktop-portal, and the URIs we
// return are what the document portal grants it access to.
// QFileInfo(...).fileName() alone is not a sanitiser -- it
// returns ".." and "." unchanged, so a SaveFiles name of ".."
// turned the folder the user picked into a grant on its parent
// (and "." into a grant on the folder itself), while a
// SaveFile current_name of "../../.config/autostart/x.desktop"
// was prefilled verbatim and joined onto the picked folder.
// Every app-supplied name therefore reduces to one plain file
// name here, or is refused.
namespace portalnames {

// Bounds for app-supplied lists/labels: a picker request has
// no business carrying thousands of names, filters or a
// megabyte title into the shell-facing dialog.
inline constexpr int kMaxSaveNames = 256;

// Request.Close is sender-bound (security batch676): the
// handle path is caller-named and the registered request
// objects are enumerable by any session-bus process, so
// knowing/guessing a handle must not let a foreign process
// cancel another app's picker (the user would see their
// Open/Save dialog vanish, and the requesting app a cancel
// it never asked for). Only the unique connection that
// opened the request -- xdg-desktop-portal, which also
// sends Close -- may close it. Empty on either side (no
// bus caller, ownerless record) never closes.
inline bool closeAllowed(const QString& ownerSender,
                         const QString& callerSender) {
    return !ownerSender.isEmpty() && ownerSender == callerSender;
}
inline constexpr int kMaxFilters = 256;
inline constexpr int kMaxQueuedRequests = 32;
inline constexpr int kMaxLabelChars = 512;
// Accept-button labels are short verbs ("Save", "Choose");
// a 512-char app label would grow the pill over the sheet
// (batch644 F10), so the button text is bounded tighter.
inline constexpr int kMaxAcceptLabelChars = 64;
// NAME_MAX on the filesystems we save to.
inline constexpr int kMaxNameBytes = 255;

// One plain file name from an app-supplied name or path, or
// empty when there is none: directory parts are dropped
// ("a/b.txt" -> "b.txt", "../../x.desktop" -> "x.desktop")
// and the traversal names "." / ".." (including spellings
// like "a/../.." whose fileName() is "..") are refused, as
// are empty, NUL-bearing and over-long names.
inline QString plainFileName(const QString& raw) {
    const QString name = QFileInfo(raw).fileName();
    if (name.isEmpty() || name == QStringLiteral(".")
        || name == QStringLiteral(".."))
        return QString();
    if (name.contains(QLatin1Char('/'))
        || name.contains(QChar('\0'))
        || name.toUtf8().size() > kMaxNameBytes)
        return QString();
    return name;
}

// SaveFiles result URIs: each requested name re-validated and
// placed directly inside the folder the user picked. Invalid
// names are dropped, never resolved against the parent.
inline QStringList saveFileUris(const QString& folder,
                                const QStringList& names) {
    QStringList uris;
    const QDir dir(folder);
    for (const QString& raw : names) {
        const QString name = plainFileName(raw);
        if (name.isEmpty()) continue;
        const QString uri =
            QUrl::fromLocalFile(dir.filePath(name)).toString();
        if (!uris.contains(uri)) uris << uri;
        if (uris.size() >= kMaxSaveNames) break;
    }
    return uris;
}

// Save-mode target for a user-typed name (batch644 F3): the
// name must already be one plain file name -- unlike an
// app-supplied current_name it is NOT reduced, because typing
// "../../x" or "sub/dir/file" must be refused in the picker,
// never silently landed somewhere other than the folder shown.
// Returns the joined path, or empty when refused.
inline QString saveTarget(const QString& folder, const QString& rawName) {
    const QString name = rawName.trimmed();
    if (name.isEmpty() || name.contains(QLatin1Char('/'))
        || plainFileName(name) != name)
        return QString();
    return QDir(folder).filePath(name);
}

// Caller authentication (security batch681): the impl
// interface is a private contract between xdg-desktop-portal
// (the frontend, owner of org.freedesktop.portal.Desktop) and
// this backend -- the frontend is what authenticates the
// requesting app, applies portal policy and turns our URIs
// into document-portal grants. OpenFile/SaveFile/SaveFiles
// previously accepted any session-bus caller, so any local
// process could pop the trusted Vision picker directly with a
// spoofed title/accept label (no requesting-app identity is
// shown) and collect the path the user picked, bypassing the
// frontend entirely. Only the frontend's own unique connection
// may drive the picker; a well-known name is not a connection
// identity and empty either side is refused.
inline bool callerIsPortalFrontend(const QString& sender,
                                   const QString& frontendOwner) {
    return sender.startsWith(QLatin1Char(':'))
        && frontendOwner.startsWith(QLatin1Char(':'))
        && sender == frontendOwner;
}

// App-supplied dialog text, bounded for display.
inline QString boundedLabel(const QString& raw) {
    return raw.left(kMaxLabelChars);
}

} // namespace portalnames
