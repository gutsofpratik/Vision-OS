#include "contextmenu.h"
#include <QSet>

namespace FileContextMenu {
namespace {

// Accumulates ids, collapsing separators: never leading,
// trailing or doubled, whatever the conditional adds did.
struct Builder {
    QStringList ids;
    void add(const char* id) { ids.append(QString::fromLatin1(id)); }
    void addIf(bool cond, const char* id) { if (cond) add(id); }
    void sep() {
        if (!ids.isEmpty()
            && ids.last() != QStringLiteral("separator"))
            add("separator");
    }
    QStringList done() {
        while (!ids.isEmpty()
               && ids.last() == QStringLiteral("separator"))
            ids.removeLast();
        return ids;
    }
};

bool isDocumentKind(const QString& kind) {
    static const QSet<QString> kDoc = {
        QStringLiteral("Document"), QStringLiteral("PDF Document"),
        QStringLiteral("Text"), QStringLiteral("Code"),
        QStringLiteral("Spreadsheet"),
        QStringLiteral("Presentation"), QStringLiteral("Book"),
        QStringLiteral("Design"), QStringLiteral("Font")};
    return kDoc.contains(kind);
}

} // namespace

QString categoryFor(const Context& ctx) {
    if (ctx.isDir) return QStringLiteral("folder");
    if (ctx.isImage || ctx.kind == QStringLiteral("Image"))
        return QStringLiteral("image");
    if (ctx.browsableArchive
        || ctx.kind == QStringLiteral("Archive"))
        return QStringLiteral("archive");
    if (ctx.kind == QStringLiteral("Audio"))
        return QStringLiteral("audio");
    if (ctx.kind == QStringLiteral("Video"))
        return QStringLiteral("video");
    if (ctx.executable
        || ctx.kind == QStringLiteral("Application"))
        return QStringLiteral("executable");
    if (isDocumentKind(ctx.kind))
        return QStringLiteral("document");
    return QStringLiteral("unknown");
}

QStringList itemIds(const Context& ctx) {
    Builder b;
    if (ctx.selectionCount <= 0) return {};

    if (ctx.selectionCount > 1) {
        // Batch menu: only verbs that really act on the whole
        // selection. Single-item verbs (Open, Quick Look,
        // Rename, Get Info, Checksum, Set as Wallpaper,
        // Browse/Extract) are removed, not faded.
        b.add("openwith");
        b.sep();
        if (ctx.inArchive) {
            // Read-only: copy out (files only) is the one
            // mutating-looking verb that is real.
            b.addIf(ctx.allCopyable, "copy");
            return b.done();
        }
        if (ctx.inTrash) {
            b.add("copy");
            b.add("copypath");
            b.sep();
            b.add("putback");
            return b.done();
        }
        b.add("duplicate");
        b.add("copy");
        // One protected root in the batch removes the
        // destructive batch verbs entirely (pathsafety).
        b.addIf(!ctx.anyProtected, "cut");
        b.sep();
        b.add("compress");
        b.add("alias");
        b.add("copypath");
        b.addIf(!ctx.anyProtected, "batchrename");
        if (!ctx.anyProtected) {
            b.sep();
            b.add("trash");
        }
        return b.done();
    }

    // Single selection.
    const bool special = !ctx.isDir && !ctx.regularFile;

    if (ctx.inArchive) {
        // Read-only entry: open/preview/copy-out only. No
        // Duplicate/Cut/Rename/Compress/Alias/Checksum/
        // Copy Path (the path is synthetic)/Move to Trash.
        if (ctx.isDir) {
            b.add("open"); // walk deeper into the archive
            b.sep();
            b.add("info");
            return b.done();
        }
        if (special) {
            // Symlink/hardlink/device entry: listed, never
            // opened or copied out (backend refuses both).
            b.add("info");
            return b.done();
        }
        b.add("open");
        b.add("openwith");
        b.add("quicklook");
        b.addIf(ctx.wallpaperEligible, "wallpaper");
        b.sep();
        b.add("copy");
        b.sep();
        b.add("info");
        if (ctx.browsableArchive) {
            b.sep();
            b.add("browsearchive");
            b.add("extract");
        }
        return b.done();
    }

    if (special) {
        // FIFO/device/socket/broken alias: opening or
        // previewing it can block forever, checksum/compress
        // have nothing to read. Name/path verbs stay real.
        b.add("copy");
        b.addIf(!ctx.inTrash && !ctx.protectedPath, "cut");
        b.addIf(!ctx.inTrash && !ctx.protectedPath, "rename");
        b.sep();
        b.add("info");
        b.sep();
        b.addIf(!ctx.inTrash, "alias");
        b.add("copypath");
        if (ctx.inTrash || !ctx.protectedPath) {
            b.sep();
            b.add(ctx.inTrash ? "putback" : "trash");
        }
        return b.done();
    }

    b.add("open");
    b.addIf(ctx.installable && !ctx.inTrash, "install");
    b.add("openwith");
    b.add("quicklook");
    // Set as Wallpaper: images only, and only formats the
    // wallpaper backend accepts (see Context).
    b.addIf(ctx.wallpaperEligible, "wallpaper");
    b.sep();
    if (!ctx.inTrash) {
        b.add("duplicate");
        b.add("copy");
        // Protected root: Cut/Rename removed, not faded.
        b.addIf(!ctx.protectedPath, "cut");
        b.addIf(!ctx.protectedPath, "rename");
    } else {
        // In Trash the mutating verbs would act inside the
        // trash folder; Put Back (below) is the real verb.
        b.add("copy");
    }
    b.sep();
    b.add("info");
    // A folder can be opened in Terminal directly (the
    // background menu's Open Terminal Here covers the open
    // folder; this covers the right-clicked one). Files do
    // not get it -- there is no folder to open.
    b.addIf(ctx.isDir && !ctx.inTrash, "terminal");
    b.sep();
    // Archive verbs: browsable archives only -- an image,
    // document, folder etc. never sees them.
    b.addIf(ctx.browsableArchive, "browsearchive");
    b.addIf(ctx.browsableArchive && !ctx.inTrash, "extract");
    b.addIf(!ctx.inTrash, "compress");
    b.addIf(!ctx.inTrash, "alias");
    b.add("copypath");
    // Checksum reads file bytes: regular files only, never
    // folders.
    b.addIf(ctx.regularFile, "checksum");
    // Protected root: no Move to Trash row at all.
    if (ctx.inTrash || !ctx.protectedPath) {
        b.sep();
        b.add(ctx.inTrash ? "putback" : "trash");
    }
    return b.done();
}

QStringList backgroundItemIds(const BackgroundContext& ctx) {
    Builder b;
    // Creation first (Finder grammar): New Folder stays its
    // own row, + New carries Folder/Text/Markdown/HTML.
    b.addIf(ctx.canCreate, "newfolder");
    b.addIf(ctx.canCreate, "new");
    b.addIf(ctx.canCreate && ctx.clipboardHasFiles, "paste");
    b.sep();
    b.add("sort");
    b.add("inspector");
    b.sep();
    b.addIf(ctx.canCreate, "terminal");
    b.addIf(ctx.canUndo, "undo");
    b.addIf(ctx.tabCount > 1, "closetab");
    b.addIf(ctx.inTrash && ctx.itemCount > 0, "emptytrash");
    return b.done();
}

QStringList moreItemIds(const BackgroundContext& ctx) {
    Builder b;
    b.add("selectall");
    b.add("hidden");
    b.add("recursive");
    b.sep();
    b.add("dual");
    b.add("goto");
    b.addIf(ctx.saveSearchApplicable, "savesearch");
    // While a tag scan runs, Find Tags cannot start another;
    // the item is removed until it can (no faded status row).
    b.addIf(!ctx.tagScanRunning, "findtags");
    return b.done();
}

} // namespace FileContextMenu
