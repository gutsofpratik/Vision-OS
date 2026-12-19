// Archive browsing harness: zip central-directory parsing
// (implicit folders, duplicates, unsafe/encrypted/symlink
// entries, corrupt files), tar listing via the system tar, and
// capped single-entry extraction with pattern-hostile names.
#include "archivebrowse.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtEndian>
#include <cstdio>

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
struct ZipEntry {
    QString name;
    QByteArray data;
    quint16 flags = 0x0800; // UTF-8 names
    quint32 extAttrs = 0;
    quint16 madeBy = (3 << 8) | 20; // unix creator
};
// Stored (uncompressed) zip, built by hand so the fixture does
// not depend on a zip tool being installed.
static bool writeZip(const QString& path,
                     const QList<ZipEntry>& entries) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    auto w16 = [&](quint16 v) {
        char b[2];
        qToLittleEndian(v, b);
        f.write(b, 2);
    };
    auto w32 = [&](quint32 v) {
        char b[4];
        qToLittleEndian(v, b);
        f.write(b, 4);
    };
    struct Central { ZipEntry e; quint32 crc; quint32 offset; };
    QList<Central> centrals;
    for (const ZipEntry& e : entries) {
        const QByteArray name = e.name.toUtf8();
        const quint32 crc = crc32Of(e.data);
        centrals.append({e, crc, quint32(f.pos())});
        w32(0x04034b50); w16(20); w16(e.flags); w16(0);
        w16(0); w16(0x21); // 1980-01-01
        w32(crc); w32(quint32(e.data.size()));
        w32(quint32(e.data.size()));
        w16(quint16(name.size())); w16(0);
        f.write(name);
        f.write(e.data);
    }
    const quint32 cdStart = quint32(f.pos());
    for (const Central& c : centrals) {
        const QByteArray name = c.e.name.toUtf8();
        w32(0x02014b50); w16(c.e.madeBy); w16(20); w16(c.e.flags);
        w16(0); w16(0); w16(0x21);
        w32(c.crc); w32(quint32(c.e.data.size()));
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
static const ArchiveBrowse::Entry* find(
        const ArchiveBrowse::Listing& listing, const QString& path) {
    for (const ArchiveBrowse::Entry& e : listing.entries)
        if (e.path == path) return &e;
    return nullptr;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("no temp dir\n"); return 1; }
    const QDir root(tmp.path());

    check(ArchiveBrowse::isArchiveName("a.ZIP"), "zip name");
    check(ArchiveBrowse::isArchiveName("a.tar.gz"), "tar.gz name");
    check(ArchiveBrowse::isArchiveName("a.tgz"), "tgz name");
    check(ArchiveBrowse::isArchiveName("a.tar.xz"), "tar.xz name");
    check(!ArchiveBrowse::isArchiveName("a.gz"), "bare gz refused");
    check(!ArchiveBrowse::isArchiveName("a.rar"), "rar not browsable");
    check(ArchiveBrowse::normaliseEntryPath("./a/b.txt") == "a/b.txt",
          "normalise ./");
    check(ArchiveBrowse::normaliseEntryPath("../evil").isEmpty(),
          "normalise .. refused");
    check(ArchiveBrowse::normaliseEntryPath("/etc/passwd").isEmpty(),
          "normalise absolute refused");
    check(ArchiveBrowse::normaliseEntryPath("a/../b").isEmpty(),
          "normalise inner .. refused");

    const QString zip = root.filePath("sample.zip");
    check(writeZip(zip, {
        {"docs/readme.txt", "hello archive"},
        {"docs/deep/nested.txt", "nested"},
        {"pic.png", QByteArray("\x89PNG", 4)},
        {"a[1]*.txt", "glob"},
        {"../evil.txt", "evil"},
        {"/abs.txt", "abs"},
        {"secret.txt", "shh", 0x0801, 0},       // encrypted flag
        {"link.txt", "docs/readme.txt", 0x0800,
         quint32(0120777) << 16},                // unix symlink
        {"dup.txt", "first"},
        {"dup.txt", "second"},
    }), "write zip fixture");
    const auto listing = ArchiveBrowse::listArchive(zip);
    check(listing.ok, "zip listing ok");
    check(find(listing, "docs") && find(listing, "docs")->isDir
              && find(listing, "docs")->implicit,
          "implicit folder synthesised");
    check(find(listing, "docs/deep") != nullptr, "deep implicit folder");
    check(find(listing, "docs/readme.txt")
              && find(listing, "docs/readme.txt")->size == 13,
          "entry size");
    check(find(listing, "evil.txt") == nullptr
              && find(listing, "abs.txt") == nullptr
              && listing.skipped == 2,
          "unsafe entries refused and counted");
    check(find(listing, "secret.txt")
              && find(listing, "secret.txt")->encrypted,
          "encrypted flag read");
    check(find(listing, "link.txt")
              && find(listing, "link.txt")->isSymlink,
          "symlink entry read");
    check(find(listing, "dup.txt")
              && find(listing, "dup.txt")->size == 6,
          "duplicate: last wins");

    const auto* readme = find(listing, "docs/readme.txt");
    const auto got = ArchiveBrowse::extractEntry(zip, *readme, 1024);
    check(got.ok && got.data == "hello archive", "extract entry");
    const auto capped = ArchiveBrowse::extractEntry(zip, *readme, 5);
    check(capped.ok && capped.truncated && capped.data == "hello",
          "extract capped head");
    const auto* glob = find(listing, "a[1]*.txt");
    const auto globGot = ArchiveBrowse::extractEntry(zip, *glob, 1024);
    check(globGot.ok && globGot.data == "glob",
          "pattern-hostile name extracts itself");
    const auto* secret = find(listing, "secret.txt");
    const auto secretGot =
        ArchiveBrowse::extractEntry(zip, *secret, 1024);
    check(!secretGot.ok
              && secretGot.error.contains("password-protected"),
          "encrypted entry refused exactly");
    const auto* link = find(listing, "link.txt");
    check(!ArchiveBrowse::extractEntry(zip, *link, 1024).ok,
          "symlink entry never followed");

    // Cap: listing stops and says so.
    const auto cappedList = ArchiveBrowse::listArchive(zip, 3);
    check(cappedList.ok && cappedList.truncated, "listing cap flagged");

    // Corrupt zip: honest error, no crash.
    const QString corrupt = root.filePath("corrupt.zip");
    QFile cf(corrupt);
    cf.open(QIODevice::WriteOnly);
    cf.write(QByteArray(200, 'z'));
    cf.close();
    const auto bad = ArchiveBrowse::listArchive(corrupt);
    check(!bad.ok && bad.error.contains("not a readable zip"),
          "corrupt zip error exact");
    check(!ArchiveBrowse::listArchive(root.filePath("gone.zip")).ok,
          "missing archive error");

    // Tar family via the system tar (the feature's own route).
    const QString tar = QStandardPaths::findExecutable("tar");
    if (tar.isEmpty()) {
        std::printf("SKIP: no tar binary for tar fixtures\n");
    } else {
        root.mkpath("tree/sub");
        QFile a(root.filePath("tree/sub/a.txt"));
        a.open(QIODevice::WriteOnly); a.write("tar hello"); a.close();
        QFile b(root.filePath("tree/top.txt"));
        b.open(QIODevice::WriteOnly); b.write("top"); b.close();
        QFile::link(root.filePath("tree/top.txt"),
                    root.filePath("tree/alias.txt"));
        const QString tgz = root.filePath("sample.tar.gz");
        QProcess proc;
        proc.start(tar, {"-czf", tgz, "-C", root.filePath("tree"),
                         "."});
        check(proc.waitForFinished(10000) && proc.exitCode() == 0,
              "tar fixture created");
        const auto tl = ArchiveBrowse::listArchive(tgz);
        check(tl.ok, "tar.gz listing ok");
        check(find(tl, "sub") && find(tl, "sub")->isDir,
              "tar folder entry");
        const auto* ta = find(tl, "sub/a.txt");
        check(ta && ta->size == 9 && ta->modified.isValid(),
              "tar entry size+date");
        check(find(tl, "alias.txt")
                  && find(tl, "alias.txt")->isSymlink,
              "tar symlink entry");
        if (ta) {
            const auto tg = ArchiveBrowse::extractEntry(tgz, *ta, 1024);
            check(tg.ok && tg.data == "tar hello",
                  "tar entry extracts by stored name");
        }
        // xz/bz2 members list through the same tar route.
        for (const char* ext : {"tar.xz", "tar.bz2"}) {
            const QString packed =
                root.filePath(QStringLiteral("sample.") + ext);
            QProcess tp;
            tp.start(tar, {"-caf", packed, "-C",
                           root.filePath("tree"), "."});
            if (tp.waitForFinished(10000) && tp.exitCode() == 0) {
                const auto pl = ArchiveBrowse::listArchive(packed);
                check(pl.ok && find(pl, "sub/a.txt") != nullptr,
                      ext);
            } else {
                std::printf("SKIP: tar cannot create %s here\n", ext);
            }
        }
        // Corrupt tar.gz: tool error surfaces.
        const QString badTgz = root.filePath("bad.tar.gz");
        QFile bf(badTgz);
        bf.open(QIODevice::WriteOnly);
        bf.write(QByteArray(500, 'q'));
        bf.close();
        const auto bl = ArchiveBrowse::listArchive(badTgz);
        check(!bl.ok && bl.error.contains("Could not list"),
              "corrupt tar error exact");
    }

    std::printf("%s: %d/%d checks passed\n",
                failures ? "FAIL" : "PASS", checks - failures, checks);
    return failures ? 1 : 0;
}
