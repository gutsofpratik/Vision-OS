// Harness for Files context-menu construction
// (src/contextmenu.*). Dec 23, 2026 rule: an inapplicable
// action is REMOVED from the menu, never faded/disabled.
// Exact item sets per file type are asserted, so an image
// gaining Browse Archive / Extract Here / Put Back (or an
// archive losing them) fails here.
#include "contextmenu.h"
#include <QCoreApplication>
#include <cstdio>

static int checks = 0, failures = 0;
using FileContextMenu::BackgroundContext;
using FileContextMenu::Context;

static void expectIds(const char* what, const QStringList& got,
                      const QStringList& want) {
    ++checks;
    if (got != want) {
        ++failures;
        std::printf("FAIL %s:\n  got  [%s]\n  want [%s]\n", what,
                    qPrintable(got.join(QStringLiteral(","))),
                    qPrintable(want.join(QStringLiteral(","))));
    }
}
static void expectHas(const char* what, const QStringList& ids,
                      const char* id, bool want) {
    ++checks;
    if (ids.contains(QString::fromLatin1(id)) != want) {
        ++failures;
        std::printf("FAIL %s: %s %s in [%s]\n", what, id,
                    want ? "missing" : "present",
                    qPrintable(ids.join(QStringLiteral(","))));
    }
}
static void expectCat(const char* what, const Context& ctx,
                      const char* want) {
    ++checks;
    const QString got = FileContextMenu::categoryFor(ctx);
    if (got != QString::fromLatin1(want)) {
        ++failures;
        std::printf("FAIL %s category: got %s want %s\n", what,
                    qPrintable(got), want);
    }
}
static void expectClean(const char* what,
                        const QStringList& ids) {
    // No leading/trailing/doubled separators, no duplicates
    // (separators excepted), never empty for a real menu.
    ++checks;
    bool ok = !ids.isEmpty()
        && ids.first() != QStringLiteral("separator")
        && ids.last() != QStringLiteral("separator");
    QStringList seen;
    for (int i = 0; i < ids.size(); ++i) {
        if (ids.at(i) == QStringLiteral("separator")) {
            if (i > 0
                && ids.at(i - 1) == QStringLiteral("separator"))
                ok = false;
        } else if (seen.contains(ids.at(i))) {
            ok = false;
        } else {
            seen.append(ids.at(i));
        }
    }
    if (!ok) {
        ++failures;
        std::printf("FAIL %s not clean: [%s]\n", what,
                    qPrintable(ids.join(QStringLiteral(","))));
    }
}

static Context single(const char* kind) {
    Context c;
    c.selectionCount = 1;
    c.kind = QString::fromLatin1(kind);
    c.regularFile = true;
    return c;
}
// The shared single-file set (document/audio/video/executable/
// unknown/archive-without-backend all land here).
static QStringList commonFile() {
    return {QStringLiteral("open"), QStringLiteral("openwith"),
            QStringLiteral("quicklook"),
            QStringLiteral("separator"),
            QStringLiteral("duplicate"), QStringLiteral("copy"),
            QStringLiteral("cut"), QStringLiteral("rename"),
            QStringLiteral("separator"), QStringLiteral("info"),
            QStringLiteral("separator"),
            QStringLiteral("compress"), QStringLiteral("alias"),
            QStringLiteral("copypath"),
            QStringLiteral("checksum"),
            QStringLiteral("separator"), QStringLiteral("trash")};
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QString sep = QStringLiteral("separator");

    // ---- Image (the Dec 23 order) ----
    Context img = single("Image");
    img.isImage = true;
    img.wallpaperEligible = true; // jpg/png/webp/bmp
    const QStringList imgIds = FileContextMenu::itemIds(img);
    expectCat("image", img, "image");
    expectIds("image menu", imgIds,
              {QStringLiteral("open"),
               QStringLiteral("openwith"),
               QStringLiteral("quicklook"),
               QStringLiteral("wallpaper"), sep,
               QStringLiteral("duplicate"),
               QStringLiteral("copy"), QStringLiteral("cut"),
               QStringLiteral("rename"), sep,
               QStringLiteral("info"), sep,
               QStringLiteral("compress"),
               QStringLiteral("alias"),
               QStringLiteral("copypath"),
               QStringLiteral("checksum"), sep,
               QStringLiteral("trash")});
    expectHas("image", imgIds, "open", true);
    expectHas("image", imgIds, "openwith", true);
    expectHas("image", imgIds, "wallpaper", true);
    expectHas("image", imgIds, "info", true);
    expectHas("image", imgIds, "rename", true);
    expectHas("image", imgIds, "trash", true);
    // The named removals: no archive verbs, no trash-only or
    // hidden-files items on an image.
    expectHas("image", imgIds, "browsearchive", false);
    expectHas("image", imgIds, "extract", false);
    expectHas("image", imgIds, "putback", false);
    expectHas("image", imgIds, "hidden", false);
    expectHas("image", imgIds, "batchrename", false);
    expectClean("image", imgIds);

    // Image the wallpaper backend cannot use (gif/svg/heic):
    // Set as Wallpaper removed, everything else stays.
    Context gif = img;
    gif.wallpaperEligible = false;
    const QStringList gifIds = FileContextMenu::itemIds(gif);
    expectIds("gif menu", gifIds, commonFile());
    expectHas("gif", gifIds, "wallpaper", false);
    expectHas("gif", gifIds, "browsearchive", false);
    expectHas("gif", gifIds, "extract", false);

    // ---- Archive ----
    Context zip = single("Archive");
    zip.browsableArchive = true; // zip/tar family
    const QStringList zipIds = FileContextMenu::itemIds(zip);
    expectCat("zip", zip, "archive");
    expectIds("zip menu", zipIds,
              {QStringLiteral("open"),
               QStringLiteral("openwith"),
               QStringLiteral("quicklook"), sep,
               QStringLiteral("duplicate"),
               QStringLiteral("copy"), QStringLiteral("cut"),
               QStringLiteral("rename"), sep,
               QStringLiteral("info"), sep,
               QStringLiteral("browsearchive"),
               QStringLiteral("extract"),
               QStringLiteral("compress"),
               QStringLiteral("alias"),
               QStringLiteral("copypath"),
               QStringLiteral("checksum"), sep,
               QStringLiteral("trash")});
    expectHas("zip", zipIds, "browsearchive", true);
    expectHas("zip", zipIds, "extract", true);
    expectHas("zip", zipIds, "wallpaper", false);
    expectClean("zip", zipIds);
    // .7z/.rar: kind Archive, no browse/extract backend --
    // those verbs are removed rather than broken/faded.
    Context seven = single("Archive");
    const QStringList sevenIds = FileContextMenu::itemIds(seven);
    expectCat("7z", seven, "archive");
    expectIds("7z menu", sevenIds, commonFile());
    expectHas("7z", sevenIds, "browsearchive", false);
    expectHas("7z", sevenIds, "extract", false);

    // ---- Folder ----
    Context dir = single("Folder");
    dir.isDir = true;
    dir.regularFile = false;
    const QStringList dirIds = FileContextMenu::itemIds(dir);
    expectCat("folder", dir, "folder");
    expectIds("folder menu", dirIds,
              {QStringLiteral("open"),
               QStringLiteral("openwith"),
               QStringLiteral("quicklook"), sep,
               QStringLiteral("duplicate"),
               QStringLiteral("copy"), QStringLiteral("cut"),
               QStringLiteral("rename"), sep,
               QStringLiteral("info"),
               QStringLiteral("terminal"), sep,
               QStringLiteral("compress"),
               QStringLiteral("alias"),
               QStringLiteral("copypath"), sep,
               QStringLiteral("trash")});
    expectHas("folder", dirIds, "terminal", true);
    expectHas("folder", dirIds, "checksum", false);
    expectHas("folder", dirIds, "wallpaper", false);
    expectHas("folder", dirIds, "browsearchive", false);
    expectHas("folder", dirIds, "extract", false);
    expectClean("folder", dirIds);
    // A folder NAMED like an archive is still a folder.
    Context zipDir = dir;
    zipDir.browsableArchive = false; // model gates on regular
    expectHas("folder.zip", FileContextMenu::itemIds(zipDir),
              "extract", false);

    // ---- Document / audio / video / executable / unknown ----
    const struct { const char* kind; const char* cat; } kinds[] = {
        {"Document", "document"}, {"PDF Document", "document"},
        {"Text", "document"},     {"Code", "document"},
        {"Spreadsheet", "document"},
        {"Presentation", "document"}, {"Book", "document"},
        {"Audio", "audio"},       {"Video", "video"},
        {"Application", "executable"},
        {"XYZ File", "unknown"},  {"File", "unknown"},
        {"Disk Image", "unknown"}};
    for (const auto& k : kinds) {
        Context c = single(k.kind);
        if (QString::fromLatin1(k.cat)
            == QStringLiteral("executable"))
            c.executable = true;
        const QStringList ids = FileContextMenu::itemIds(c);
        expectCat(k.kind, c, k.cat);
        expectIds(k.kind, ids, commonFile());
        expectHas(k.kind, ids, "wallpaper", false);
        expectHas(k.kind, ids, "browsearchive", false);
        expectHas(k.kind, ids, "extract", false);
        expectHas(k.kind, ids, "putback", false);
        expectClean(k.kind, ids);
    }
    // Executable bit on an unknown kind still classifies.
    Context exe = single("File");
    exe.executable = true;
    expectCat("exec-bit", exe, "executable");
    expectIds("exec-bit menu", FileContextMenu::itemIds(exe),
              commonFile());

    // ---- Special file / broken alias ----
    Context fifo = single("File");
    fifo.regularFile = false;
    const QStringList fifoIds = FileContextMenu::itemIds(fifo);
    expectIds("special menu", fifoIds,
              {QStringLiteral("copy"), QStringLiteral("cut"),
               QStringLiteral("rename"), sep,
               QStringLiteral("info"), sep,
               QStringLiteral("alias"),
               QStringLiteral("copypath"), sep,
               QStringLiteral("trash")});
    expectHas("special", fifoIds, "open", false);
    expectHas("special", fifoIds, "quicklook", false);
    expectHas("special", fifoIds, "checksum", false);
    expectHas("special", fifoIds, "compress", false);
    expectClean("special", fifoIds);

    // ---- Inside a read-only archive ----
    Context inImg = img;
    inImg.inArchive = true;
    const QStringList inImgIds = FileContextMenu::itemIds(inImg);
    expectIds("archive image menu", inImgIds,
              {QStringLiteral("open"),
               QStringLiteral("openwith"),
               QStringLiteral("quicklook"),
               QStringLiteral("wallpaper"), sep,
               QStringLiteral("copy"), sep,
               QStringLiteral("info")});
    expectHas("archive image", inImgIds, "rename", false);
    expectHas("archive image", inImgIds, "cut", false);
    expectHas("archive image", inImgIds, "trash", false);
    expectHas("archive image", inImgIds, "copypath", false);
    expectHas("archive image", inImgIds, "checksum", false);
    expectClean("archive image", inImgIds);

    Context inDir = dir;
    inDir.inArchive = true;
    expectIds("archive folder menu",
              FileContextMenu::itemIds(inDir),
              {QStringLiteral("open"), sep,
               QStringLiteral("info")});

    Context inZip = zip;
    inZip.inArchive = true; // nested archive
    const QStringList inZipIds = FileContextMenu::itemIds(inZip);
    expectIds("nested archive menu", inZipIds,
              {QStringLiteral("open"),
               QStringLiteral("openwith"),
               QStringLiteral("quicklook"), sep,
               QStringLiteral("copy"), sep,
               QStringLiteral("info"), sep,
               QStringLiteral("browsearchive"),
               QStringLiteral("extract")});
    expectHas("nested archive", inZipIds, "wallpaper", false);

    Context inLink = fifo;
    inLink.inArchive = true;
    inLink.kind = QStringLiteral("Alias");
    expectIds("archive link menu",
              FileContextMenu::itemIds(inLink),
              {QStringLiteral("info")});

    // ---- In Trash ----
    Context trashImg = img;
    trashImg.inTrash = true;
    const QStringList trashImgIds =
        FileContextMenu::itemIds(trashImg);
    expectIds("trash image menu", trashImgIds,
              {QStringLiteral("open"),
               QStringLiteral("openwith"),
               QStringLiteral("quicklook"),
               QStringLiteral("wallpaper"), sep,
               QStringLiteral("copy"), sep,
               QStringLiteral("info"), sep,
               QStringLiteral("copypath"),
               QStringLiteral("checksum"), sep,
               QStringLiteral("putback")});
    expectHas("trash image", trashImgIds, "trash", false);
    expectHas("trash image", trashImgIds, "rename", false);
    expectHas("trash image", trashImgIds, "cut", false);
    expectHas("trash image", trashImgIds, "duplicate", false);
    expectClean("trash image", trashImgIds);

    Context trashZip = zip;
    trashZip.inTrash = true;
    const QStringList trashZipIds =
        FileContextMenu::itemIds(trashZip);
    expectHas("trash zip", trashZipIds, "browsearchive", true);
    expectHas("trash zip", trashZipIds, "extract", false);
    expectHas("trash zip", trashZipIds, "putback", true);

    // ---- Multi-selection ----
    Context multi;
    multi.selectionCount = 3;
    const QStringList multiIds = FileContextMenu::itemIds(multi);
    expectIds("multi menu", multiIds,
              {QStringLiteral("openwith"), sep,
               QStringLiteral("duplicate"),
               QStringLiteral("copy"), QStringLiteral("cut"),
               sep, QStringLiteral("compress"),
               QStringLiteral("alias"),
               QStringLiteral("copypath"),
               QStringLiteral("batchrename"), sep,
               QStringLiteral("trash")});
    expectHas("multi", multiIds, "open", false);
    expectHas("multi", multiIds, "wallpaper", false);
    expectHas("multi", multiIds, "rename", false);
    expectHas("multi", multiIds, "info", false);
    expectHas("multi", multiIds, "checksum", false);
    expectHas("multi", multiIds, "browsearchive", false);
    expectHas("multi", multiIds, "extract", false);
    expectClean("multi", multiIds);

    Context multiArch = multi;
    multiArch.inArchive = true;
    expectIds("multi archive menu",
              FileContextMenu::itemIds(multiArch),
              {QStringLiteral("openwith"), sep,
               QStringLiteral("copy")});
    multiArch.allCopyable = false; // a folder is selected
    expectIds("multi archive folder menu",
              FileContextMenu::itemIds(multiArch),
              {QStringLiteral("openwith")});

    Context multiTrash = multi;
    multiTrash.inTrash = true;
    expectIds("multi trash menu",
              FileContextMenu::itemIds(multiTrash),
              {QStringLiteral("openwith"), sep,
               QStringLiteral("copy"),
               QStringLiteral("copypath"), sep,
               QStringLiteral("putback")});

    // No selection: no menu items at all.
    expectIds("empty selection",
              FileContextMenu::itemIds(Context{}), {});

    // ---- Protected system folder (Dec 26) ----
    Context sysDir = dir;
    sysDir.protectedPath = true;
    const QStringList sysIds = FileContextMenu::itemIds(sysDir);
    expectIds("system folder menu", sysIds,
              {QStringLiteral("open"),
               QStringLiteral("openwith"),
               QStringLiteral("quicklook"), sep,
               QStringLiteral("duplicate"),
               QStringLiteral("copy"), sep,
               QStringLiteral("info"),
               QStringLiteral("terminal"), sep,
               QStringLiteral("compress"),
               QStringLiteral("alias"),
               QStringLiteral("copypath")});
    expectHas("system folder", sysIds, "trash", false);
    expectHas("system folder", sysIds, "rename", false);
    expectHas("system folder", sysIds, "cut", false);
    expectHas("system folder", sysIds, "info", true);
    expectClean("system folder", sysIds);

    Context multiProt = multi;
    multiProt.anyProtected = true;
    const QStringList multiProtIds =
        FileContextMenu::itemIds(multiProt);
    expectIds("multi protected menu", multiProtIds,
              {QStringLiteral("openwith"), sep,
               QStringLiteral("duplicate"),
               QStringLiteral("copy"), sep,
               QStringLiteral("compress"),
               QStringLiteral("alias"),
               QStringLiteral("copypath")});
    expectHas("multi protected", multiProtIds, "trash", false);
    expectHas("multi protected", multiProtIds, "cut", false);
    expectHas("multi protected", multiProtIds,
              "batchrename", false);
    expectClean("multi protected", multiProtIds);

    // Install… (install-safety lane flag) sits next to Open.
    Context appCtx = single("Application");
    appCtx.executable = true;
    appCtx.installable = true;
    expectHas("installable", FileContextMenu::itemIds(appCtx),
              "install", true);
    appCtx.inTrash = true;
    expectHas("installable in trash",
              FileContextMenu::itemIds(appCtx), "install", false);

    // ---- Background menu (Dec 26: slim right-click) ----
    BackgroundContext bg;
    bg.itemCount = 5;
    bg.tabCount = 1;
    bg.canCreate = true;
    const QStringList bgIds =
        FileContextMenu::backgroundItemIds(bg);
    expectIds("background menu", bgIds,
              {QStringLiteral("newfolder"),
               QStringLiteral("new"), sep,
               QStringLiteral("sort"),
               QStringLiteral("inspector"), sep,
               QStringLiteral("terminal")});
    // Removed to the three-dot menu / tab bar, not duplicated.
    for (const char* gone : {"newtab", "selectall", "hidden",
                             "recursive", "dual", "goto",
                             "savesearch", "findtags"})
        expectHas("background", bgIds, gone, false);
    expectHas("background", bgIds, "paste", false);
    expectHas("background", bgIds, "undo", false);
    expectHas("background", bgIds, "closetab", false);
    expectHas("background", bgIds, "emptytrash", false);
    expectClean("background", bgIds);

    BackgroundContext bgFull = bg;
    bgFull.tabCount = 2;
    bgFull.clipboardHasFiles = true;
    bgFull.canUndo = true;
    bgFull.saveSearchApplicable = true;
    const QStringList bgFullIds =
        FileContextMenu::backgroundItemIds(bgFull);
    expectIds("background full menu", bgFullIds,
              {QStringLiteral("newfolder"),
               QStringLiteral("new"),
               QStringLiteral("paste"), sep,
               QStringLiteral("sort"),
               QStringLiteral("inspector"), sep,
               QStringLiteral("terminal"),
               QStringLiteral("undo"),
               QStringLiteral("closetab")});
    expectHas("background full", bgFullIds, "savesearch",
              false);
    expectClean("background full", bgFullIds);

    // Read-only / archive / special view: no creation verbs.
    BackgroundContext bgArch = bgFull;
    bgArch.inArchive = true;
    bgArch.canCreate = false;
    expectIds("background archive menu",
              FileContextMenu::backgroundItemIds(bgArch),
              {QStringLiteral("sort"),
               QStringLiteral("inspector"), sep,
               QStringLiteral("undo"),
               QStringLiteral("closetab")});

    BackgroundContext bgTrash = bg;
    bgTrash.inTrash = true;
    bgTrash.canCreate = false;
    expectIds("background trash menu",
              FileContextMenu::backgroundItemIds(bgTrash),
              {QStringLiteral("sort"),
               QStringLiteral("inspector"), sep,
               QStringLiteral("emptytrash")});
    bgTrash.itemCount = 0;
    expectIds("background empty trash menu",
              FileContextMenu::backgroundItemIds(bgTrash),
              {QStringLiteral("sort"),
               QStringLiteral("inspector")});

    // ---- Three-dot More menu owns the removed items ----
    BackgroundContext more = bgFull;
    const QStringList moreIds =
        FileContextMenu::moreItemIds(more);
    expectIds("more menu", moreIds,
              {QStringLiteral("selectall"),
               QStringLiteral("hidden"),
               QStringLiteral("recursive"), sep,
               QStringLiteral("dual"), QStringLiteral("goto"),
               QStringLiteral("savesearch"),
               QStringLiteral("findtags")});
    expectClean("more", moreIds);
    more.tagScanRunning = true;
    expectHas("more scanning",
              FileContextMenu::moreItemIds(more),
              "findtags", false);
    more.saveSearchApplicable = false;
    expectHas("more no save search",
              FileContextMenu::moreItemIds(more),
              "savesearch", false);
    // No overlap between right-click and three-dot menus.
    ++checks;
    for (const QString& id : bgFullIds)
        if (id != sep && moreIds.contains(id)) {
            ++failures;
            std::printf("FAIL menu overlap: %s in both\n",
                        qPrintable(id));
            break;
        }

    std::printf("%s (%d/%d checks)\n",
                failures == 0 ? "ALL PASS" : "FAILURES",
                checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
