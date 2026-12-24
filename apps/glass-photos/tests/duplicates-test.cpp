// Standalone harness for src/duplicates.cpp: exact-duplicate
// grouping (size-first, SHA-256 proof), the merge-time
// stillIdentical re-check, and keeper choice — including the
// stale/duplicate/empty inputs a real library can hand it.
#include "duplicates.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0, checks = 0;
static void expectTrue(const char* what, bool cond) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", what); }
}
static void expectInt(const char* what, long long got, long long want) {
    ++checks;
    if (got != want) {
        ++failures;
        std::printf("FAIL %s: got %lld want %lld\n", what, got, want);
    }
}
static QString writeFile(const QString& path, const QByteArray& bytes) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size())
        std::printf("SETUP FAIL writing %s\n", qPrintable(path));
    return path;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    using namespace GlassDuplicates;
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("no temp dir\n"); return 1; }
    const QString root = tmp.path();

    // Fixture: a 3-copy group (root + album + deeper album), a
    // same-size-different-bytes pair, a unique-size file, two
    // zero-byte files, and one path that does not exist.
    const QByteArray photoA(4096, 'A');
    const QString aRoot = writeFile(root + "/a.jpg", photoA);
    const QString aAlbum = writeFile(root + "/Album/a-copy.jpg", photoA);
    const QString aDeep = writeFile(root + "/Album/Sub/a-again.jpg", photoA);
    const QString bOne = writeFile(root + "/b.jpg", QByteArray(2048, 'B'));
    const QString bTwo = writeFile(root + "/c.jpg", QByteArray(2048, 'C'));
    const QString unique = writeFile(root + "/unique.jpg",
                                     QByteArray(1234, 'U'));
    const QString emptyOne = writeFile(root + "/empty1.jpg", {});
    const QString emptyTwo = writeFile(root + "/empty2.jpg", {});
    const QString missing = root + "/gone.jpg";

    const ScanResult r = findExactDuplicates(
        {aRoot, aAlbum, aDeep, bOne, bTwo, unique,
         emptyOne, emptyTwo, missing,
         aRoot /* same path twice: not its own duplicate */});
    expectInt("scanned distinct", r.scanned, 9);
    expectInt("one group", r.groups.size(), 1);
    expectInt("unreadable counts missing", r.unreadable, 1);
    expectTrue("not cancelled", !r.cancelled);
    // Only size collisions are hashed: 3x A + 2x B/C; the unique
    // size and the zero-byte files are never read.
    expectInt("hashed collisions only", r.hashed, 5);
    if (r.groups.size() == 1) {
        const Group& g = r.groups.first();
        expectInt("group of three", g.paths.size(), 3);
        expectTrue("group holds all copies",
                   g.paths.contains(aRoot) && g.paths.contains(aAlbum)
                       && g.paths.contains(aDeep));
        expectInt("group size", g.sizeBytes, 4096);
        expectInt("reclaimable is two copies",
                  g.reclaimableBytes(), 8192);
        expectTrue("hash recorded", g.sha256.size() == 64);
    }
    expectInt("extra count", r.extraCount, 2);
    expectInt("total reclaimable", r.reclaimableBytes, 8192);

    // Same size, different bytes: never grouped (b/c above prove
    // it inside the big scan; prove it alone too).
    expectInt("same size diff bytes",
              findExactDuplicates({bOne, bTwo}).groups.size(), 0);
    // Zero-byte files are not duplicates of each other.
    expectInt("empty files ignored",
              findExactDuplicates({emptyOne, emptyTwo}).groups.size(), 0);
    expectInt("empty scan", findExactDuplicates({}).groups.size(), 0);

    // Ordering: most reclaimable first.
    const QString dOne = writeFile(root + "/d1.jpg", QByteArray(9000, 'D'));
    const QString dTwo = writeFile(root + "/d2.jpg", QByteArray(9000, 'D'));
    const ScanResult ordered =
        findExactDuplicates({aRoot, aAlbum, dOne, dTwo});
    expectInt("two groups", ordered.groups.size(), 2);
    if (ordered.groups.size() == 2)
        expectTrue("bigger reclaim first",
                   ordered.groups.first().paths.contains(dOne));

    // sha256OfFile: known vector, size guard, missing/empty.
    const QString abc = writeFile(root + "/abc.bin", "abc");
    expectTrue("sha256(abc)",
               sha256OfFile(abc) == QStringLiteral(
                   "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb"
                   "410ff61f20015ad"));
    expectTrue("size mismatch refused", sha256OfFile(abc, 99).isEmpty());
    expectTrue("missing refused", sha256OfFile(missing).isEmpty());
    expectTrue("empty refused", sha256OfFile(emptyOne).isEmpty());

    // stillIdentical: the merge-time re-check.
    expectTrue("identical pair", stillIdentical(aRoot, aAlbum));
    expectTrue("same path is not a pair", !stillIdentical(aRoot, aRoot));
    expectTrue("different bytes", !stillIdentical(bOne, bTwo));
    expectTrue("missing side", !stillIdentical(aRoot, missing));
    // Edited after the scan (same size, new bytes): refused.
    writeFile(aAlbum, QByteArray(4096, 'Z'));
    expectTrue("edited copy refused", !stillIdentical(aRoot, aAlbum));
    writeFile(aAlbum, photoA); // restore for keeper checks below

    // suggestedKeeper: favourite > album depth > path order.
    expectTrue("keeper empty", suggestedKeeper({}, {}).isEmpty());
    expectTrue("album copy beats loose root",
               suggestedKeeper({aRoot, aAlbum}, {}) == aAlbum);
    expectTrue("deeper album beats album",
               suggestedKeeper({aAlbum, aDeep}, {}) == aDeep);
    expectTrue("favourite beats depth",
               suggestedKeeper({aRoot, aDeep}, {aRoot}) == aRoot);
    expectTrue("deterministic tie",
               suggestedKeeper({bTwo, bOne}, {}) == bOne);

    // Same file, different spelling: a symlink to a photo, a
    // ./ ../ alias, and the same file through a symlinked folder
    // are ONE photo -- grouping them would offer to trash the
    // only real copy. A real second copy still groups, once.
    const QString aLink = root + "/a-link.jpg";
    expectTrue("setup symlink", QFile::link(aRoot, aLink));
    const ScanResult alias = findExactDuplicates({aRoot, aLink});
    expectInt("symlink alias no group", alias.groups.size(), 0);
    expectInt("symlink alias scanned once", alias.scanned, 1);
    expectInt("symlink alias nothing reclaimable",
              alias.reclaimableBytes, 0);
    QDir().mkpath(root + "/Sub");
    const ScanResult dotted = findExactDuplicates(
        {aRoot, root + "/./a.jpg", root + "/Sub/../a.jpg"});
    expectInt("dot aliases no group", dotted.groups.size(), 0);
    expectInt("dot aliases scanned once", dotted.scanned, 1);
    const QString albumLink = root + "/AlbumLink";
    expectTrue("setup folder symlink",
               QFile::link(root + "/Album", albumLink));
    const ScanResult viaLink =
        findExactDuplicates({aAlbum, albumLink + "/a-copy.jpg"});
    expectInt("folder-symlink alias no group",
              viaLink.groups.size(), 0);
    const ScanResult aliasCopy =
        findExactDuplicates({aRoot, aLink, aAlbum});
    expectInt("alias plus real copy one group",
              aliasCopy.groups.size(), 1);
    expectInt("alias plus real copy scanned two",
              aliasCopy.scanned, 2);
    if (aliasCopy.groups.size() == 1)
        expectInt("alias plus real copy two paths",
                  aliasCopy.groups.first().paths.size(), 2);

    // Cancellation: flagged, and no group is claimed from a scan
    // that stopped before proving anything.
    const ScanResult cancelled =
        findExactDuplicates({aRoot, aAlbum, aDeep},
                            [] { return true; });
    expectTrue("cancelled flagged", cancelled.cancelled);
    expectInt("cancelled claims nothing", cancelled.groups.size(), 0);

    std::printf("duplicates: %d/%d checks passed\n",
                checks - failures, checks);
    return failures ? 1 : 0;
}
