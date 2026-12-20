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
    check(listing.hasLinkOrSpecial,
          "listing flags link/special for extract pre-check");
    // A link overwritten by a later same-name regular file
    // dedupes away in the listing, but extraction would
    // still process it first: the flag must survive.
    const QString dupLink = root.filePath("dup-link.zip");
    check(writeZip(dupLink, {
        {"dup.txt", "docs/readme.txt", 0x0800,
         quint32(0120777) << 16},
        {"dup.txt", "regular"},
    }), "dup-link zip fixture");
    const auto dupListing = ArchiveBrowse::listArchive(dupLink);
    check(dupListing.ok && find(dupListing, "dup.txt")
              && !find(dupListing, "dup.txt")->isSymlink
              && dupListing.hasLinkOrSpecial,
          "overwritten link still flags hasLinkOrSpecial");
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
        check(tl.hasLinkOrSpecial && tl.skipped == 0,
              "tar link flagged; ./ root entry not a skip");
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
        // Hardlink entries are flagged and never opened.
        root.mkpath("tree2");
        QFile orig(root.filePath("tree2/orig.txt"));
        orig.open(QIODevice::WriteOnly); orig.write("orig"); orig.close();
        check(::link(QFile::encodeName(root.filePath("tree2/orig.txt"))
                         .constData(),
                     QFile::encodeName(root.filePath("tree2/hard.txt"))
                         .constData()) == 0,
              "hardlink fixture link");
        const QString hardTar = root.filePath("hard.tar");
        QProcess hp;
        hp.start(tar, {"-cf", hardTar, "-C",
                       root.filePath("tree2"), "."});
        check(hp.waitForFinished(10000) && hp.exitCode() == 0,
              "hardlink tar fixture");
        const auto hl = ArchiveBrowse::listArchive(hardTar);
        // tar stores one name as the file, the other as the
        // hardlink entry (order is the tool's choice).
        const auto* hard = find(hl, "hard.txt");
        if (!hard || !hard->isHardlink) hard = find(hl, "orig.txt");
        check(hl.ok && hl.hasLinkOrSpecial && hard
                  && hard->isHardlink,
              "tar hardlink entry flagged");
        if (hard)
            check(!ArchiveBrowse::extractEntry(hardTar, *hard, 1024).ok,
                  "hardlink entry never opened");
        // Stderr flood: a tool writing far past the 64K pipe
        // buffer to stderr before its listing must not
        // deadlock runTool (fake bsdtar floods, then lists).
        root.mkpath("fakebin");
        const QString fake = root.filePath("fakebin/bsdtar");
        QFile ff(fake);
        ff.open(QIODevice::WriteOnly);
        ff.write("#!/bin/sh\n"
                 "python3 -c \"import sys; "
                 "sys.stderr.write('x' * 300000)\"\n"
                 "echo '-rw-r--r-- 0 user group 5 Dec 19 2026 a.txt'\n");
        ff.close();
        QFile::setPermissions(fake, QFileDevice::ReadOwner
            | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", QFile::encodeName(root.filePath("fakebin"))
                            + ":" + oldPath);
        // Temp fake tool only under explicit harness opt-in
        // (security batch42: PATH shadows never run otherwise).
        qputenv("GLASS_FILES_TEST_HARNESS", "1");
        const auto flood = ArchiveBrowse::listArchive(hardTar);
        qunsetenv("GLASS_FILES_TEST_HARNESS");
        qputenv("PATH", oldPath);
        check(flood.ok && find(flood, "a.txt") != nullptr,
              "stderr flood drained, listing survives");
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

    // EOCD count lie: directory holds a symlink record the
    // count hides; listing must still flag it (extractors scan
    // the directory, not the count) and mark the divergence.
    {
        const QString countLie = root.filePath("countlie.zip");
        check(writeZip(countLie, {
            {"ok.txt", "fine"},
            {"alias", "/etc", 0x0800, quint32(0120777) << 16},
            {"alias/pwned.txt", "PWN"},
        }), "count-lie fixture");
        QFile f(countLie);
        f.open(QIODevice::ReadWrite);
        QByteArray bytes = f.readAll();
        const qsizetype eocd = bytes.size() - 22;
        qToLittleEndian(quint16(1), bytes.data() + eocd + 8);
        qToLittleEndian(quint16(1), bytes.data() + eocd + 10);
        f.seek(0); f.write(bytes); f.close();
        const auto cl = ArchiveBrowse::listArchive(countLie);
        check(cl.ok && cl.hasLinkOrSpecial && cl.skipped > 0
                  && cl.rawEntryCount == 3,
              "count-lie symlink judged, divergence skipped");
    }
    // Raw totals count duplicates (zip-bomb pre-check input).
    {
        const QString dup = root.filePath("dup.zip");
        check(writeZip(dup, {{"same.bin", QByteArray(1000, 'x')},
                             {"same.bin", QByteArray(2000, 'y')},
                             {"other.bin", QByteArray(500, 'z')}}),
              "duplicate totals fixture");
        const auto dl = ArchiveBrowse::listArchive(dup);
        check(dl.ok && dl.rawEntryCount == 3
                  && dl.totalUncompressed == 3500
                  && dl.maxEntrySize == 2000
                  && dl.totalCompressed == 3500,
              "raw totals include duplicate entries");
    }

    std::printf("%s: %d/%d checks passed\n",
                failures ? "FAIL" : "PASS", checks - failures, checks);
    return failures ? 1 : 0;
}
