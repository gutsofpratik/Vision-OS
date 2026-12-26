#pragma once
#include <QString>
#include <QStringList>

// Files right-click menu construction (Pratik, Dec 23, 2026):
// the menu for an item shows ONLY the actions that apply to
// that item. An inapplicable action is REMOVED from the model
// entirely -- never present-but-faded/disabled-grey (that
// disabled-fade grammar belongs to the top menu bar, not to
// context menus). An image therefore never shows Browse
// Archive / Extract Here / Put Back / Show Hidden Files, an
// archive keeps Browse Archive + Extract Here, a folder gets
// no Checksum, a read-only archive entry gets no Rename/Cut/
// Move to Trash, and so on.
//
// This module is the pure decision layer: FilesModel fills a
// Context from the real selection (kind, image/archive/
// wallpaper eligibility, archive/trash location) and QML maps
// the returned ids to labels/submenus. "separator" entries are
// part of the returned list; leading/trailing/doubled
// separators are never emitted. Unit-tested per file type in
// tests/contextmenu-test.cpp (exact item sets).
namespace FileContextMenu {

struct Context {
    int selectionCount = 0;
    bool inArchive = false; // selection = read-only archive entries
    bool inTrash = false;
    // Single-selection facts (ignored when selectionCount != 1,
    // except allCopyable which gates multi Copy out of an
    // archive: folders inside an archive cannot be copied out).
    QString kind; // FileKind word, e.g. "Image", "Archive"
    bool isDir = false;
    bool isImage = false;
    // .zip / tar family the browse+extract backend really
    // handles (ArchiveBrowse::isArchiveName). A .7z/.rar is
    // kind "Archive" but NOT browsable here, so it must not
    // offer Browse Archive / Extract Here it cannot perform.
    bool browsableArchive = false;
    // Image the wallpaper backend can really use: the same
    // formats Settings' Wallpaper picker accepts
    // (jpg/jpeg/png/webp/bmp). A gif/svg/heic image gets no
    // Set as Wallpaper item rather than a broken one.
    bool wallpaperEligible = false;
    bool executable = false;
    // Protected root/system path (install-safety lane's
    // src/pathsafety.*): home itself, /, /usr, the
    // Desktop/Documents/Downloads roots, Applications, ...
    // Move to Trash / Rename / Cut are REMOVED for it
    // (Dec 26 rule), never faded; copy, duplicate, compress,
    // alias, Get Info and Open stay, none of those destroy
    // the folder. anyProtected is the multi-selection form:
    // one protected item removes Cut / Rename Items / Move
    // to Trash for the batch. Field names/semantics match
    // the install-safety patch exactly so the two merge
    // without a menu-logic fork.
    bool protectedPath = false;
    bool anyProtected = false;
    // Downloaded app bundle/image (install-safety lane's
    // src/appinstall.*): the menu carries Install… next to
    // Open. Emitted here, detected there; until that lane
    // lands the flag stays false and no row appears.
    bool installable = false;
    // Protected root/system path (src/pathsafety.*): home
    // itself, /, /usr, the Desktop/Documents/Downloads
    // roots, Applications, ... Move to Trash / Rename / Cut
    // are REMOVED for it (Dec 26 rule), never faded; copy,
    // duplicate, compress, alias, Get Info and Open stay,
    // none of those destroy the folder. anyProtected is the
    // multi-selection form: one protected item removes
    // Cut / Rename Items / Move to Trash for the batch.
    bool protectedPath = false;
    bool anyProtected = false;
    // Downloaded app bundle/image (src/appinstall.*): the
    // menu carries Install… next to Open, opening the same
    // drag-to-Applications sheet a double-click opens.
    bool installable = false;
    bool regularFile = false; // false: folder/special/broken link
    bool allCopyable = true;
};

// "image" | "archive" | "folder" | "document" | "audio" |
// "video" | "executable" | "unknown" for a single selection.
QString categoryFor(const Context& ctx);

// Ordered menu ids for the selection (see Main.qml for the
// label/submenu each id renders as). Empty for no selection.
QStringList itemIds(const Context& ctx);

struct BackgroundContext {
    bool inArchive = false;
    bool inTrash = false;
    int itemCount = 0;
    int tabCount = 1;
    bool clipboardHasFiles = false;
    bool canUndo = false;
    bool saveSearchApplicable = false;
    bool tagScanRunning = false;
    // A real, writable folder is open (not an archive, the
    // Trash, Recents/a saved search/a tag view, or a
    // read-only system folder): New Folder, + New, Paste
    // and Open Terminal Here can really act here. Where
    // they cannot, they are removed, not faded.
    bool canCreate = false;
};

// Ordered menu ids for a right-click on empty pane space
// (Pratik, Dec 26, 2026): New Folder, + New (Folder / Text
// File / Markdown File / HTML File submenu), Paste, Sort By,
// Show View Options, Open Terminal Here, Undo, Close Tab,
// Empty Trash -- only the ones that apply here. Open in New
// Tab, Select All, Show Hidden Files, Search Subfolders,
// Show Second Pane, Go to Folder, Save Search and Find Tags
// are NOT here: the three-dot More menu owns them (below),
// no duplication between the two menus.
QStringList backgroundItemIds(const BackgroundContext& ctx);

// Ordered menu ids for the toolbar three-dot More menu: the
// pane-level toggles/navigation the right-click menu no
// longer duplicates. Same removal rule (no Save Search
// where it cannot apply, no Find Tags while a scan runs).
QStringList moreItemIds(const BackgroundContext& ctx);

} // namespace FileContextMenu
