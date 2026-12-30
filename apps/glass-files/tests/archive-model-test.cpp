// Integration harness: FilesModel archives-as-folders end to
// end — double-click walks in, breadcrumbs name the archive,
// Back/Up walk out, search filters inside, Quick Look text and
// image temp copies work, and every mutating verb refuses
// read-only. Runs against a throwaway HOME/XDG (run script).
#include "filesmodel.h"
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QMimeData>
#include <QUrl>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtEndian>
#include <cerrno>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    ++checks;
    if (!ok) { ++failures; std::printf("FAIL: %s\n", what); }
}
static quint32 crc32Of(const QByteArray& data) {
    static quint32 table[256];
    static bool ready = false;
    if (!ready) {
        for (quint32 i = 0; i < 256; ++i) {
            quint32 c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        ready = true;
    }
    quint32 crc = 0xFFFFFFFFu;
    for (char ch : data)
        crc = table[(crc ^ uchar(ch)) & 0xFF] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
}
struct ZipFixture {
    QString name;
    QByteArray data;
    quint32 extAttrs = 0; // unix mode << 16 when set
    bool deflate = false; // store raw-deflated (method 8)
};
static bool writeZip(const QString& path,
                     const QList<ZipFixture>& entries) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    auto w16 = [&](quint16 v) { char b[2]; qToLittleEndian(v, b); f.write(b, 2); };
    auto w32 = [&](quint32 v) { char b[4]; qToLittleEndian(v, b); f.write(b, 4); };
    struct Central { ZipFixture e; quint32 crc; quint32 offset;
                     quint32 storedSize; };
    QList<Central> centrals;
    for (const auto& e : entries) {
        const QByteArray name = e.name.toUtf8();
        const quint32 crc = crc32Of(e.data);
        // qCompress: 4-byte length + zlib stream; raw deflate
        // is the stream minus its 2-byte header/4-byte Adler.
        const QByteArray stored = e.deflate
            ? qCompress(e.data, 9).mid(6).chopped(4)
            : e.data;
        centrals.append({e, crc, quint32(f.pos()),
                         quint32(stored.size())});
        w32(0x04034b50); w16(20); w16(0x0800);
        w16(e.deflate ? 8 : 0);
        w16(0); w16(0x21);
        w32(crc); w32(quint32(stored.size()));
        w32(quint32(e.data.size()));
        w16(quint16(name.size())); w16(0);
        f.write(name); f.write(stored);
    }
    const quint32 cdStart = quint32(f.pos());
    for (const Central& c : centrals) {
        const QByteArray name = c.e.name.toUtf8();
        w32(0x02014b50); w16((3 << 8) | 20); w16(20); w16(0x0800);
        w16(c.e.deflate ? 8 : 0); w16(0); w16(0x21);
        w32(c.crc); w32(c.storedSize);
        w32(quint32(c.e.data.size()));
        w16(quint16(name.size())); w16(0); w16(0); w16(0); w16(0);
        w32(c.e.extAttrs); w32(c.offset);
        f.write(name);
    }
    const quint32 cdSize = quint32(f.pos()) - cdStart;
    w32(0x06054b50); w16(0); w16(0);
    w16(quint16(centrals.size())); w16(quint16(centrals.size()));
    w32(cdSize); w32(cdStart); w16(0);
    return true;
}
// Patch every local+central uncompressed-size field (crafted
// declared sizes for the zip-bomb cases).
static bool patchDeclaredSizes(const QString& path, quint32 size) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    QByteArray bytes = f.readAll();
    f.close();
    for (qsizetype i = 0; i + 4 <= bytes.size(); ++i) {
        const bool local = bytes.mid(i, 4) == QByteArray("PK\x03\x04", 4);
        const bool central = bytes.mid(i, 4) == QByteArray("PK\x01\x02", 4);
        if (!local && !central) continue;
        const qsizetype at = i + (local ? 22 : 24);
        if (at + 4 <= bytes.size())
            qToLittleEndian(size, bytes.data() + at);
    }
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    return f.write(bytes) == bytes.size();
}
static QStringList names(FilesModel& m) {
    QStringList out;
    for (int i = 0; i < m.rowCount(); ++i)
        out.append(m.data(m.index(i), FilesModel::NameRole).toString());
    out.sort();
    return out;
}
static int rowOf(FilesModel& m, const QString& name) {
    for (int i = 0; i < m.rowCount(); ++i)
        if (m.data(m.index(i), FilesModel::NameRole).toString() == name)
            return i;
    return -1;
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("no temp dir\n"); return 1; }
    const QDir root(tmp.path());
    root.mkpath("home");
    const QString zip = root.filePath("home/sample.zip");
    check(writeZip(zip, {
        {"docs/readme.txt", "hello archive"},
        {"docs/deep/nested.txt", "nested"},
        {"pic.png", QByteArray("\x89PNG\r\n\x1a\n", 8)},
        {".hidden.txt", "hidden"},
    }), "write zip fixture");
    QFile plain(root.filePath("home/plain.txt"));
    plain.open(QIODevice::WriteOnly); plain.write("plain"); plain.close();

    FilesModel model;
    QString lastError, lastNotice;
    QObject::connect(&model, &FilesModel::error,
                     [&](const QString& e) { lastError = e; });
    QObject::connect(&model, &FilesModel::notice,
                     [&](const QString& e) { lastNotice = e; });
    model.navigate(root.filePath("home"));
    check(names(model) == QStringList{"plain.txt", "sample.zip"},
          "folder listing");

    // Double-click the archive: browse inside, nothing extracted.
    model.openIndex(rowOf(model, "sample.zip"));
    check(model.inArchive() && model.archiveName() == "sample.zip",
          "archive opens as folder");
    check(model.path() == zip, "path is the archive");
    check(names(model) == QStringList{"docs", "pic.png"},
          "root entries (hidden excluded, implicit folder)");
    const int docsRow = rowOf(model, "docs");
    check(model.data(model.index(docsRow), FilesModel::IsDirRole).toBool(),
          "implicit folder is a folder row");
    check(model.pathParts().contains("sample.zip"),
          "breadcrumb names the archive");
    check(!QFileInfo(root.filePath("home/sample")).exists(),
          "browsing extracted nothing");

    // Walk deeper, then Back / Up / Forward.
    model.openIndex(docsRow);
    check(model.path() == zip + "/docs", "inner folder path");
    check(names(model) == QStringList{"deep", "readme.txt"},
          "inner entries");
    check(model.pathParts().last() == zip + "/docs",
          "breadcrumb ends at inner folder");
    model.goBack();
    check(model.path() == zip, "Back returns to archive root");
    model.goForward();
    check(model.path() == zip + "/docs", "Forward re-enters");
    model.goUp();
    check(model.path() == zip, "Up to archive root");
    model.goUp();
    check(!model.inArchive()
              && model.path() == root.filePath("home"),
          "Up leaves the archive");
    model.goBack();
    check(model.path() == zip, "Back re-enters archive");

    // Search inside: current level, then recursive.
    model.setFilter("readme");
    check(model.rowCount() == 0, "filter is per-level by default");
    model.setSearchRecursive(true);
    check(names(model) == QStringList{"readme.txt"},
          "recursive search finds nested entry");
    model.setSearchRecursive(false);
    model.setFilter("");

    // Quick Look routes: text head + image temp copy.
    model.navigate(zip + "/docs");
    const int readmeRow = rowOf(model, "readme.txt");
    const QVariantMap info = model.infoMap(readmeRow);
    check(info.value("inArchiveEntry").toBool()
              && !info.value("writable").toBool()
              && !info.value("canEditPermissions").toBool(),
          "inspector marks entry read-only");
    check(model.previewText(info.value("path").toString())
              == "hello archive",
          "Quick Look text from inside archive");
    model.navigate(zip);
    const int picRow = rowOf(model, "pic.png");
    const QString picUrl = model.fileUrl(
        model.data(model.index(picRow), FilesModel::PathRole).toString());
    check(picUrl.startsWith("file://")
              && QFileInfo(QUrl(picUrl).toLocalFile()).isFile(),
          "Quick Look image extracts a temp copy");

    // Read-only verbs refuse exactly and change nothing.
    model.navigate(zip + "/docs");
    const int r = rowOf(model, "readme.txt");
    const QString entryPath =
        model.data(model.index(r), FilesModel::PathRole).toString();
    lastError.clear();
    check(!model.renameIndex(r, "renamed.txt")
              && lastError.contains("read-only"), "rename refused");
    check(!model.trashIndex(r), "trash refused");
    check(!model.createFolder("new"), "new folder refused");
    check(!model.pasteHere(), "paste refused");
    check(!model.duplicateIndex(r), "duplicate refused");
    check(!model.trashPaths({entryPath}), "batch trash refused");
    check(!model.batchRename({entryPath}, "x", 1),
          "batch rename refused");
    check(!model.makeAlias({entryPath}), "alias refused");
    check(!model.compressPaths({entryPath}), "compress refused");
    check(!model.setTagsForRow(r, {"Red"}), "tagging refused");
    check(!model.setPermissionForRow(r, "owner", "write", false),
          "permissions refused");
    check(model.dropActionFor({root.filePath("home/plain.txt")},
                              model.path(), false, false).isEmpty(),
          "drop into archive refused");
    check(names(model) == QStringList{"deep", "readme.txt"},
          "entries unchanged after refusals");

    // Copy-out works (temp copy on the clipboard); cut refuses.
    model.copyPaths({entryPath}, false);
    const QMimeData* md = QGuiApplication::clipboard()->mimeData();
    check(md && md->hasUrls() && md->urls().size() == 1
              && QFileInfo(md->urls().first().toLocalFile()).isFile(),
          "copy-out puts a real temp file on the clipboard");
    lastError.clear();
    model.copyPaths({entryPath}, true);
    check(lastError.contains("not cut"), "cut refused exactly");

    // Columns entries for a synthetic folder.
    const QVariantList cols = model.entriesFor(zip + "/docs");
    check(cols.size() == 2, "column entries inside archive");

    // Corrupt archive: error, current view untouched.
    const QString corrupt = root.filePath("home/corrupt.zip");
    QFile cf(corrupt);
    cf.open(QIODevice::WriteOnly);
    cf.write(QByteArray(200, 'z'));
    cf.close();
    model.navigate(root.filePath("home"));
    lastError.clear();
    model.openPath(corrupt);
    check(!model.inArchive()
              && lastError.contains("not a readable zip"),
          "corrupt archive errors, stays in folder");

    // Tar.gz through the same model route (when tar exists).
    const QString tar = QStandardPaths::findExecutable("tar");
    if (!tar.isEmpty()) {
        root.mkpath("tree/sub");
        QFile a(root.filePath("tree/sub/a.txt"));
        a.open(QIODevice::WriteOnly); a.write("tar hello"); a.close();
        const QString tgz = root.filePath("home/sample.tar.gz");
        QProcess proc;
        proc.start(tar, {"-czf", tgz, "-C", root.filePath("tree"),
                         "."});
        check(proc.waitForFinished(10000) && proc.exitCode() == 0,
              "tar fixture");
        model.navigate(tgz);
        check(model.inArchive()
                  && names(model) == QStringList{"sub"},
              "tar.gz browses as folder");
        model.openIndex(rowOf(model, "sub"));
        check(names(model) == QStringList{"a.txt"},
              "tar inner entries");
        check(model.previewText(tgz + "/sub/a.txt") == "tar hello",
              "tar Quick Look text");
        model.goUp();
        model.goUp();
        check(!model.inArchive(), "tar Up leaves archive");
    } else {
        std::printf("SKIP: no tar binary\n");
    }

    // Nested archive: browses from a temp extraction, Back
    // returns into the outer archive.
    const QString innerZip = root.filePath("inner.zip");
    check(writeZip(innerZip, {{"deep.txt", "from inner"}}),
          "inner zip fixture");
    QFile innerFile(innerZip);
    innerFile.open(QIODevice::ReadOnly);
    const QByteArray innerBytes = innerFile.readAll();
    innerFile.close();
    const QString outerZip = root.filePath("home/outer.zip");
    check(writeZip(outerZip, {{"inner.zip", innerBytes},
                              {"note.txt", "outer"}}),
          "outer zip fixture");
    model.navigate(outerZip);
    check(model.inArchive() && rowOf(model, "inner.zip") >= 0,
          "outer archive lists nested zip");
    model.openIndex(rowOf(model, "inner.zip"));
    check(model.inArchive()
              && names(model) == QStringList{"deep.txt"},
          "nested archive browses");
    check(model.pathParts().contains("inner.zip")
              && model.pathParts().contains("outer.zip"),
          "nested breadcrumbs name both archives");
    check(model.previewText(model.path() + "/deep.txt")
              == "from inner",
          "nested Quick Look text");
    model.goBack();
    check(model.path() == outerZip, "Back returns to outer archive");
    // Extract Here on the nested archive lands beside the outer.
    check(model.extractPath(outerZip + "/inner.zip"),
          "nested extract ok");
    check(QFileInfo(root.filePath("home/inner/deep.txt")).isFile(),
          "nested extract landed beside outer archive");

    // Extraction security: link entries refuse the whole
    // archive before anything is written; setuid bits are
    // stripped; a listing past the 64K pipe buffer drains.
    {
        const QString linkZip = root.filePath("home/link.zip");
        check(writeZip(linkZip, {
            {"ok.txt", "fine"},
            {"alias", "ok.txt", quint32(0120777) << 16},
        }), "symlink zip fixture");
        check(!model.extractPath(linkZip),
              "zip symlink entry refuses extraction");
        check(!QFileInfo(root.filePath("home/link")).exists(),
              "refused zip extraction wrote nothing");
    }
    if (!tar.isEmpty()) {
        // Symlink entry + file entry through it: the write
        // would land in outside/ if extraction ran.
        root.mkpath("outside");
        root.mkpath("evil");
        QFile sentinel(root.filePath("outside/planted.txt"));
        sentinel.open(QIODevice::WriteOnly);
        sentinel.write("sentinel"); sentinel.close();
        QFile::link(root.filePath("outside"),
                    root.filePath("evil/link"));
        const QString evilTar = root.filePath("home/evil.tar");
        QProcess ep;
        ep.start(tar, {"-cf", evilTar, "-C", root.filePath("evil"),
                       "link", "link/planted.txt"});
        check(ep.waitForFinished(10000) && ep.exitCode() == 0,
              "evil tar fixture");
        check(!model.extractPath(evilTar),
              "tar symlink entry refuses extraction");
        QFile after(root.filePath("outside/planted.txt"));
        after.open(QIODevice::ReadOnly);
        check(after.readAll() == "sentinel",
              "outside file untouched by refused extraction");
        check(!QFileInfo(root.filePath("home/evil")).exists(),
              "refused tar extraction wrote nothing");
        // Hardlink entry refuses too.
        root.mkpath("hardtree");
        QFile ho(root.filePath("hardtree/orig.txt"));
        ho.open(QIODevice::WriteOnly); ho.write("orig"); ho.close();
        ::link(QFile::encodeName(root.filePath("hardtree/orig.txt"))
                   .constData(),
               QFile::encodeName(root.filePath("hardtree/hard.txt"))
                   .constData());
        const QString hardTar = root.filePath("home/hard.tar");
        QProcess hp2;
        hp2.start(tar, {"-cf", hardTar, "-C",
                        root.filePath("hardtree"), "."});
        check(hp2.waitForFinished(10000) && hp2.exitCode() == 0,
              "hardlink tar fixture");
        check(!model.extractPath(hardTar),
              "tar hardlink entry refuses extraction");
        // Setuid file extracts with the bit stripped.
        root.mkpath("suidtree");
        const QString suidFile = root.filePath("suidtree/tool");
        QFile sf(suidFile);
        sf.open(QIODevice::WriteOnly); sf.write("#!/bin/sh\n");
        sf.close();
        ::chmod(QFile::encodeName(suidFile).constData(), 04755);
        const QString suidTar = root.filePath("home/suid.tar");
        QProcess sp;
        sp.start(tar, {"-cf", suidTar, "-C",
                       root.filePath("suidtree"), "."});
        check(sp.waitForFinished(10000) && sp.exitCode() == 0,
              "setuid tar fixture");
        check(model.extractPath(suidTar), "setuid tar extracts");
        struct stat st {};
        const QString landed = root.filePath("home/suid/tool");
        check(::stat(QFile::encodeName(landed).constData(), &st) == 0
                  && (st.st_mode & 07000) == 0,
              "extracted setuid bit stripped");
    }
    {
        // 4000 entries: the name listing alone is >64K, so
        // extraction only completes if the pipe is drained
        // while the tool runs.
        QList<ZipFixture> many;
        for (int i = 0; i < 4000; ++i)
            many.append({QStringLiteral("dir/file-%1.txt")
                             .arg(i, 4, 10, QLatin1Char('0')),
                         "x"});
        const QString manyZip = root.filePath("home/many.zip");
        check(writeZip(manyZip, many), "many-entry zip fixture");
        check(model.extractPath(manyZip),
              "many-entry extraction drains listing pipe");
        check(QDir(root.filePath("home/many/dir"))
                  .entryList(QDir::Files).size() == 4000,
              "all many-entry files extracted");
    }

    // Zip-bomb + header-lie extraction security.
    {
        root.mkpath("outside");
        // EOCD count lies (says 1, directory holds 3): the
        // symlink record must still be judged and refused.
        const QString countLie = root.filePath("home/countlie.zip");
        check(writeZip(countLie, {
            {"ok.txt", "fine"},
            {"alias", root.filePath("outside").toUtf8(),
             quint32(0120777) << 16},
            {"alias/pwned.txt", "PWN"},
        }), "count-lie zip fixture");
        {
            QFile f(countLie);
            f.open(QIODevice::ReadWrite);
            QByteArray bytes = f.readAll();
            const qsizetype eocd = bytes.size() - 22;
            qToLittleEndian(quint16(1), bytes.data() + eocd + 8);
            qToLittleEndian(quint16(1), bytes.data() + eocd + 10);
            f.seek(0); f.write(bytes); f.close();
        }
        check(!model.extractPath(countLie),
              "count-lie symlink zip refuses extraction");
        check(!QFileInfo(root.filePath("home/countlie")).exists()
                  && !QFileInfo(root.filePath(
                         "outside/pwned.txt")).exists(),
              "count-lie extraction wrote nothing anywhere");
        // Declared-total bomb via duplicate names: the deduped
        // listing shows one file, extraction would write five.
        const QString dupBomb = root.filePath("home/dupbomb.zip");
        QList<ZipFixture> dups;
        for (int i = 0; i < 5; ++i)
            dups.append(ZipFixture{"same.bin", "x"});
        check(writeZip(dupBomb, dups)
                  && patchDeclaredSizes(dupBomb, 0xF0000000u),
              "duplicate bomb fixture");
        lastError.clear();
        check(!model.extractPath(dupBomb)
                  && lastError.contains("zip-bomb"),
              "duplicate-name declared bomb refuses");
        check(!QFileInfo(root.filePath("home/dupbomb")).exists(),
              "declared bomb wrote nothing");
        // Ratio bomb: 100 MiB declared from a tiny archive.
        const QString ratioBomb = root.filePath("home/ratiobomb.zip");
        check(writeZip(ratioBomb, {{"big.bin", "x"}})
                  && patchDeclaredSizes(ratioBomb, 100u * 1024 * 1024),
              "ratio bomb fixture");
        check(!model.extractPath(ratioBomb),
              "ratio bomb refuses extraction");
        check(!QFileInfo(root.filePath("home/ratiobomb")).exists(),
              "ratio bomb wrote nothing");
        // Size lie in both headers (declared 10, actual 5 MiB):
        // the runtime/post scan must refuse and remove the tree.
        // The env hook only lowers the cap for this case.
        const QString sizeLie = root.filePath("home/sizelie.zip");
        check(writeZip(sizeLie,
                       {{"big.bin", QByteArray(5 * 1024 * 1024, '\0'),
                         0, true}})
                  && patchDeclaredSizes(sizeLie, 10),
              "size-lie zip fixture");
        qputenv("GLASS_FILES_TEST_HARNESS", "1");
        qputenv("GLASS_FILES_EXTRACT_MAX_TOTAL_BYTES", "1048576");
        check(!model.extractPath(sizeLie),
              "size-lie extraction refused by size monitor");
        qunsetenv("GLASS_FILES_EXTRACT_MAX_TOTAL_BYTES");
        qunsetenv("GLASS_FILES_TEST_HARNESS");
        check(!QFileInfo(root.filePath("home/sizelie")).exists(),
              "size-lie partial tree removed");
        // Leaked limit hook without harness opt-in is ignored
        // (security batch536): a session env carrying
        // GLASS_FILES_EXTRACT_MAX_TOTAL_BYTES=1 must not break
        // production extraction of a small archive.
        const QString leakedCap =
            root.filePath("home/leakedcap.zip");
        check(writeZip(leakedCap, {{"a.txt", "hello"}}),
              "leaked-cap fixture");
        qunsetenv("GLASS_FILES_TEST_HARNESS");
        qputenv("GLASS_FILES_EXTRACT_MAX_TOTAL_BYTES", "1");
        const bool leakedOk = model.extractPath(leakedCap);
        qunsetenv("GLASS_FILES_EXTRACT_MAX_TOTAL_BYTES");
        check(leakedOk
                  && QFileInfo(root.filePath(
                         "home/leakedcap/a.txt")).exists(),
              "no-harness leaked cap ignored, extract ok");
        // Failed extraction (bad CRC) leaves no partial tree.
        const QString badCrc = root.filePath("home/badcrc.zip");
        check(writeZip(badCrc, {{"a.txt", "hello"}}),
              "bad-crc zip fixture");
        {
            QFile f(badCrc);
            f.open(QIODevice::ReadWrite);
            QByteArray bytes = f.readAll();
            qToLittleEndian(quint32(0xDEADBEEF), bytes.data() + 14);
            const qsizetype central =
                bytes.indexOf(QByteArray("PK\x01\x02", 4));
            qToLittleEndian(quint32(0xDEADBEEF),
                            bytes.data() + central + 16);
            f.seek(0); f.write(bytes); f.close();
        }
        check(!model.extractPath(badCrc),
              "bad-crc extraction fails");
        check(!QFileInfo(root.filePath("home/badcrc")).exists(),
              "failed extraction left no partial tree");
        // Slip entries refuse; setuid zip extracts stripped.
        const QString slip = root.filePath("home/slip.zip");
        check(writeZip(slip, {{"../outside/pwned.txt", "PWN"},
                              {"/tmp/pwned.txt", "PWN"}}),
              "slip zip fixture");
        check(!model.extractPath(slip)
                  && !QFileInfo(root.filePath(
                         "outside/pwned.txt")).exists(),
              "zip-slip entries refuse extraction");
        const QString suidZip = root.filePath("home/suidzip.zip");
        check(writeZip(suidZip, {{"tool", "#!/bin/sh\n",
                                  quint32(0104755) << 16}}),
              "setuid zip fixture");
        check(model.extractPath(suidZip), "setuid zip extracts");
        struct stat st {};
        check(::stat(QFile::encodeName(
                         root.filePath("home/suidzip/tool"))
                         .constData(), &st) == 0
                  && (st.st_mode & 07000) == 0,
              "zip setuid bit stripped");
    }


    // Same race end to end: a fake extraction tool (first on
    // PATH) swaps a subfolder / the destination itself for a
    // symlink to outside while "extracting". Extraction must
    // refuse and the outside setuid file must be untouched.
    {
        root.mkpath("fakebin");
        root.mkpath("swap-outside");
        const QString evil = root.filePath("swap-outside/evil");
        QFile ef(evil);
        ef.open(QIODevice::WriteOnly); ef.write("#!/bin/sh\n");
        ef.close();
        ::chmod(QFile::encodeName(evil).constData(), 04755);
        QFile script(root.filePath("fakebin/bsdtar"));
        script.open(QIODevice::WriteOnly);
        script.write(
            "#!/bin/sh\n"
            "if [ \"$1\" = \"-tf\" ]; then echo ok.txt; exit 0; fi\n"
            "dst=\"\"\n"
            "while [ $# -gt 0 ]; do\n"
            "  if [ \"$1\" = \"-C\" ]; then dst=\"$2\"; fi\n"
            "  shift\n"
            "done\n"
            "if [ \"$GLASS_TEST_SWAP\" = \"dst\" ]; then\n"
            "  mv \"$dst\" \"$dst-moved\"\n"
            "  ln -s \"$GLASS_TEST_OUTSIDE\" \"$dst\"\n"
            "else\n"
            "  ln -s \"$GLASS_TEST_OUTSIDE\" \"$dst/sub\"\n"
            "  printf x > \"$dst/ok.txt\"\n"
            "fi\n"
            "exit 0\n");
        script.close();
        ::chmod(QFile::encodeName(script.fileName()).constData(),
                0755);
        const QByteArray oldPath = qgetenv("PATH");
        qputenv("GLASS_TEST_OUTSIDE",
                root.filePath("swap-outside").toUtf8());
        qputenv("PATH", (root.filePath("fakebin")
                         + QLatin1Char(':')
                         + QString::fromUtf8(oldPath)).toUtf8());
        // Temp fake tool only under explicit harness opt-in
        // (security batch42: PATH shadows never run otherwise).
        qputenv("GLASS_FILES_TEST_HARNESS", "1");

        const QString swapZip = root.filePath("home/swap.zip");
        check(writeZip(swapZip, {{"ok.txt", "fine"}}),
              "swap zip fixture");
        qputenv("GLASS_TEST_SWAP", "sub");
        lastError.clear();
        check(!model.extractPath(swapZip),
              "tool-swapped subfolder refuses extraction");
        struct stat st {};
        check(::stat(QFile::encodeName(evil).constData(), &st)
                      == 0
                  && (st.st_mode & 07777) == 04755
                  && !QFileInfo(root.filePath("home/swap"))
                          .exists(),
              "outside untouched, swapped tree removed");

        const QString swapDstZip =
            root.filePath("home/swapdst.zip");
        check(writeZip(swapDstZip, {{"ok.txt", "fine"}}),
              "destination-swap zip fixture");
        qputenv("GLASS_TEST_SWAP", "dst");
        lastError.clear();
        check(!model.extractPath(swapDstZip)
                  && lastError.contains(
                         "could not be fully removed"),
              "tool-swapped destination refuses, kept honestly");
        check(::stat(QFile::encodeName(evil).constData(), &st)
                      == 0
                  && (st.st_mode & 07777) == 04755,
              "outside untouched after destination swap");
        qputenv("PATH", oldPath);
        qunsetenv("GLASS_FILES_TEST_HARNESS");
        qunsetenv("GLASS_TEST_SWAP");
        qunsetenv("GLASS_TEST_OUTSIDE");
        QFile::remove(root.filePath("home/swapdst"));
        QDir(root.filePath("home/swapdst-moved"))
            .removeRecursively();
    }

    std::printf("%s: %d/%d checks passed\n",
                failures ? "FAIL" : "PASS", checks - failures, checks);
    return failures ? 1 : 0;
}
