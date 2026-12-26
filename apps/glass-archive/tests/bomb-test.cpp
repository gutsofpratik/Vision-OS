// Backend harness: zip-bomb limits + partial cleanup + env
// scrub (the Files a27d990 rule applied to Archive). Crafted
// archives, real backend, asserted on status + filesystem:
// declared duplicate/ratio/count bombs refuse before writing,
// a size lie in both headers is caught by the monitor/post
// check and its partial tree removed, an EOCD count-lie
// symlink zip and zip-slip entries refuse, a bad-CRC failure
// removes only the partial files this job wrote (pre-existing
// files stay, and so do files another app creates in the
// destination mid-extract — they are not in the listing, so
// they neither trip the monitor nor get deleted), a tar.gz
// ratio bomb refuses, selection extract
// is judged on the selected entries only, UNZIP /
// TAR_OPTIONS in the environment cannot flatten paths or keep
// setuid bits (unopenable 04000/0000 entries included), and
// the fresh-folder sweep is budgeted: a tree deeper than the
// depth cap, a fresh tree over the entry cap, and an
// unlisted link under a non-UTF-8 name all trip it instead
// of being silently undercounted. Run via
// tests/run-bomb-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QThread>
#include <QtEndian>
#include <cstdio>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0, checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static bool waitIdle(ArchiveBackend& arc) {
    // busy drops between probe and extract job while the
    // status still shows the in-progress line (ends "…");
    // wait for a final status too, not just !busy.
    for (int i = 0; i < 3000
         && (arc.busy() || arc.status().endsWith(
                                QStringLiteral("…")));
         ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
    return !arc.busy();
}
static quint32 crc32Of(const QByteArray& data) {
    quint32 crc = 0xFFFFFFFFu;
    for (unsigned char c : data) {
        crc ^= c;
        for (int k = 0; k < 8; ++k)
            crc = (crc >> 1)
                ^ (0xEDB88320u & quint32(-qint32(crc & 1)));
    }
    return crc ^ 0xFFFFFFFFu;
}
struct ZipFixture {
    QString name;
    QByteArray data;
    quint32 extAttrs = 0;
    bool deflate = false;
    qint64 declaredSize = -1; // -1: honest
    bool badCrc = false;
};
static bool writeZip(const QString& path,
                     const QList<ZipFixture>& entries) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    auto w16 = [&](quint16 v) {
        char b[2]; qToLittleEndian(v, b); f.write(b, 2);
    };
    auto w32 = [&](quint32 v) {
        char b[4]; qToLittleEndian(v, b); f.write(b, 4);
    };
    struct Central { ZipFixture e; quint32 crc; quint32 offset;
                     quint32 stored; quint32 declared; };
    QList<Central> centrals;
    for (const auto& e : entries) {
        const QByteArray name = e.name.toUtf8();
        const quint32 crc = e.badCrc ? 0xDEADBEEFu
                                     : crc32Of(e.data);
        const QByteArray stored = e.deflate
            ? qCompress(e.data, 9).mid(6).chopped(4) : e.data;
        const quint32 declared = e.declaredSize >= 0
            ? quint32(e.declaredSize) : quint32(e.data.size());
        centrals.append({e, crc, quint32(f.pos()),
                         quint32(stored.size()), declared});
        w32(0x04034b50); w16(20); w16(0x0800);
        w16(e.deflate ? 8 : 0);
        w16(0); w16(0x21);
        w32(crc); w32(quint32(stored.size())); w32(declared);
        w16(quint16(name.size())); w16(0);
        f.write(name); f.write(stored);
    }
    const quint32 cdStart = quint32(f.pos());
    for (const Central& c : centrals) {
        const QByteArray name = c.e.name.toUtf8();
        w32(0x02014b50); w16((3 << 8) | 20); w16(20); w16(0x0800);
        w16(c.e.deflate ? 8 : 0); w16(0); w16(0x21);
        w32(c.crc); w32(c.stored); w32(c.declared);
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
static mode_t modeOf(const QString& path) {
    struct stat st {};
    return ::stat(QFile::encodeName(path).constData(), &st) == 0
        ? st.st_mode & mode_t(07777) : mode_t(0);
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString root = tmp.path();
    QDir().mkpath(root + "/home");
    QDir().mkpath(root + "/outside");

    // Declared-total bomb via duplicate names: a deduped
    // listing shows one file, extraction would write five.
    {
        QList<ZipFixture> dups;
        for (int i = 0; i < 5; ++i)
            dups.append(ZipFixture{"same.bin", "x", 0, false,
                                   qint64(0xF0000000u), false});
        const QString zip = root + "/home/dupbomb.zip";
        check(writeZip(zip, dups), "duplicate bomb fixture");
        ArchiveBackend arc;
        arc.extract(zip, true);
        check(waitIdle(arc) && arc.isError()
                  && arc.status().contains("zip-bomb"),
              "duplicate-name declared bomb refuses: "
                  + arc.status());
        check(!QFileInfo(root + "/home/dupbomb").exists(),
              "declared bomb wrote nothing");
    }
    // Ratio bomb: 100 MiB declared from a tiny archive.
    {
        const QString zip = root + "/home/ratiobomb.zip";
        check(writeZip(zip, {{"big.bin", "x", 0, false,
                              100 * 1024 * 1024, false}}),
              "ratio bomb fixture");
        ArchiveBackend arc;
        arc.extract(zip, true);
        check(waitIdle(arc) && arc.isError()
                  && arc.status().contains("zip-bomb"),
              "ratio bomb refuses: " + arc.status());
        check(!QFileInfo(root + "/home/ratiobomb").exists(),
              "ratio bomb wrote nothing");
    }
    // Leaked limit hooks without harness opt-in are ignored
    // (security batch536): production extraction of a small
    // archive must not break because the session env carries
    // GLASS_ARCHIVE_EXTRACT_MAX_*=1.
    {
        const QString zip = root + "/home/leakedcap.zip";
        check(writeZip(zip, {{"a.txt", "hello"},
                             {"b.txt", "world"}}),
              "leaked-cap fixture");
        qunsetenv("GLASS_ARCHIVE_TEST_HARNESS");
        qputenv("GLASS_ARCHIVE_EXTRACT_MAX_TOTAL_BYTES", "1");
        qputenv("GLASS_ARCHIVE_EXTRACT_MAX_ENTRIES", "1");
        ArchiveBackend arc;
        arc.extract(zip, true);
        const bool idle = waitIdle(arc);
        qunsetenv("GLASS_ARCHIVE_EXTRACT_MAX_TOTAL_BYTES");
        qunsetenv("GLASS_ARCHIVE_EXTRACT_MAX_ENTRIES");
        check(idle && !arc.isError()
                  && QFileInfo(root + "/home/leakedcap/a.txt")
                         .exists(),
              "no-harness leaked caps ignored, extract ok: "
                  + arc.status());
    }
    // Entry-count cap (env hook only lowers it for the test).
    {
        QList<ZipFixture> many;
        for (int i = 0; i < 5; ++i)
            many.append(ZipFixture{
                QStringLiteral("f%1.txt").arg(i), "x"});
        const QString zip = root + "/home/many.zip";
        check(writeZip(zip, many), "many-entry fixture");
        qputenv("GLASS_ARCHIVE_TEST_HARNESS", "1");
        qputenv("GLASS_ARCHIVE_EXTRACT_MAX_ENTRIES", "3");
        ArchiveBackend arc;
        arc.extract(zip, true);
        const bool idle = waitIdle(arc);
        qunsetenv("GLASS_ARCHIVE_EXTRACT_MAX_ENTRIES");
        qunsetenv("GLASS_ARCHIVE_TEST_HARNESS");
        check(idle && arc.isError()
                  && arc.status().contains("entries"),
              "count cap refuses: " + arc.status());
        check(!QFileInfo(root + "/home/many").exists(),
              "count bomb wrote nothing");
    }
    // Size lie in both headers (declared 10, actual 5 MiB):
    // the runtime/post scan refuses and removes the tree.
    {
        const QString zip = root + "/home/sizelie.zip";
        check(writeZip(zip, {{"big.bin",
                              QByteArray(5 * 1024 * 1024, '\0'),
                              0, true, 10, false}}),
              "size-lie fixture");
        qputenv("GLASS_ARCHIVE_TEST_HARNESS", "1");
        qputenv("GLASS_ARCHIVE_EXTRACT_MAX_TOTAL_BYTES",
                "1048576");
        ArchiveBackend arc;
        arc.extract(zip, true);
        const bool idle = waitIdle(arc);
        qunsetenv("GLASS_ARCHIVE_EXTRACT_MAX_TOTAL_BYTES");
        qunsetenv("GLASS_ARCHIVE_TEST_HARNESS");
        check(idle && arc.isError()
                  && arc.status().contains("zip-bomb"),
              "size-lie refused by monitor: " + arc.status());
        check(!QFileInfo(root + "/home/sizelie").exists(),
              "size-lie partial tree removed: " + arc.status());
    }
    // EOCD count lie hiding a symlink record.
    {
        const QString zip = root + "/home/countlie.zip";
        check(writeZip(zip, {
                  {"ok.txt", "fine"},
                  {"alias", (root + "/outside").toUtf8(),
                   quint32(0120777) << 16},
                  {"alias/pwned.txt", "PWN"}}),
              "count-lie fixture");
        QFile f(zip);
        f.open(QIODevice::ReadWrite);
        QByteArray bytes = f.readAll();
        const qsizetype eocd = bytes.size() - 22;
        qToLittleEndian(quint16(1), bytes.data() + eocd + 8);
        qToLittleEndian(quint16(1), bytes.data() + eocd + 10);
        f.seek(0); f.write(bytes); f.close();
        ArchiveBackend arc;
        arc.extract(zip, true);
        check(waitIdle(arc) && arc.isError(),
              "count-lie symlink zip refuses: " + arc.status());
        check(!QFileInfo(root + "/home/countlie").exists()
                  && !QFileInfo(root + "/outside/pwned.txt")
                          .exists(),
              "count-lie wrote nothing anywhere");
    }
    // Zip-slip entries refuse.
    {
        const QString zip = root + "/home/slip.zip";
        check(writeZip(zip, {{"../outside/pwned.txt", "PWN"},
                             {"/tmp/pwned.txt", "PWN"}}),
              "slip fixture");
        ArchiveBackend arc;
        arc.extract(zip, true);
        check(waitIdle(arc) && arc.isError()
                  && !QFileInfo(root + "/outside/pwned.txt")
                          .exists(),
              "zip-slip refuses: " + arc.status());
    }
    // Bad CRC into a fresh folder: no partial tree remains.
    {
        const QString zip = root + "/home/badcrc.zip";
        check(writeZip(zip, {{"a.txt", "hello", 0, false, -1,
                              true}}),
              "bad-crc fixture");
        ArchiveBackend arc;
        arc.extract(zip, true);
        check(waitIdle(arc) && arc.isError(),
              "bad-crc extract fails: " + arc.status());
        check(!QFileInfo(root + "/home/badcrc").exists(),
              "failed extract left no partial tree: "
                  + arc.status());
    }
    // Bad CRC beside the archive: only this job's partial
    // files go; the user's own file stays.
    {
        const QString dest = root + "/beside";
        QDir().mkpath(dest);
        QFile keep(dest + "/keep.txt");
        keep.open(QIODevice::WriteOnly);
        keep.write("mine\n");
        keep.close();
        const QString zip = dest + "/partial.zip";
        check(writeZip(zip, {{"a.txt", "hello"},
                             {"b.txt", "world", 0, false, -1,
                              true}}),
              "partial fixture");
        ArchiveBackend arc;
        arc.extract(zip, false);
        check(waitIdle(arc) && arc.isError(),
              "partial extract fails: " + arc.status());
        check(!QFileInfo(dest + "/a.txt").exists()
                  && !QFileInfo(dest + "/b.txt").exists(),
              "partial files removed beside archive: "
                  + arc.status());
        check(QFileInfo(dest + "/keep.txt").exists()
                  && QFileInfo(zip).exists(),
              "pre-existing files kept");
    }
    // Concurrent arrivals in a shared destination: files
    // created after extraction starts are not archive
    // entries, so the monitor must not count them (a huge
    // sparse file + a link would trip the old snapshot-diff
    // judge) and partial cleanup must not delete them —
    // including one inside the implicit folder this job
    // created. The job itself still fails on bad CRC and
    // its own partial files still go.
    {
        const QString dest = root + "/shared";
        QDir().mkpath(dest);
        const QString zip = dest + "/concurrent.zip";
        check(writeZip(zip,
                  {{"sub/a.txt", "hello"},
                   {"sub/big.bin",
                    QByteArray(60 * 1024 * 1024, '\0'), 0,
                    true},
                   {"sub/b.txt", "world", 0, false, -1, true}}),
              "concurrent fixture");
        ArchiveBackend arc;
        arc.extract(zip, false);
        // Wait until extraction is actually writing (the
        // scope is fixed by then), then plant the arrivals.
        bool planted = false;
        for (int i = 0; i < 30000 && arc.busy(); ++i) {
            QCoreApplication::processEvents();
            if (!planted
                    && QFileInfo(dest + "/sub/a.txt").exists()) {
                QFile theirs(dest + "/theirs.txt");
                theirs.open(QIODevice::WriteOnly);
                theirs.write("not yours\n");
                theirs.close();
                QFile inside(dest + "/sub/theirs.txt");
                inside.open(QIODevice::WriteOnly);
                inside.write("also not yours\n");
                inside.close();
                QFile huge(dest + "/huge.bin");
                huge.open(QIODevice::WriteOnly);
                huge.resize(qint64(20) * 1024 * 1024 * 1024);
                huge.close();
                QFile::link(dest + "/theirs.txt",
                            dest + "/theirs-link");
                planted = true;
            }
            QThread::msleep(1);
        }
        check(planted && waitIdle(arc) && arc.isError()
                  && !arc.status().contains("zip-bomb"),
              "concurrent arrivals do not trip monitor: "
                  + arc.status());
        check(!QFileInfo(dest + "/sub/a.txt").exists()
                  && !QFileInfo(dest + "/sub/big.bin").exists()
                  && !QFileInfo(dest + "/sub/b.txt").exists(),
              "partial files removed from shared dest: "
                  + arc.status());
        check(QFileInfo(dest + "/theirs.txt").exists()
                  && QFileInfo(dest + "/sub/theirs.txt")
                         .exists()
                  && QFileInfo(dest + "/huge.bin").exists()
                  && QFileInfo(dest + "/theirs-link")
                         .isSymbolicLink(),
              "concurrent arrivals kept by cleanup");
    }
    // Divergent name + lying header: "evil\nname.txt" lists
    // as "evil^Jname.txt" but unzip strips the control
    // character and writes "evilname.txt" — outside the
    // listed-only monitor/cleanup scope. Declared 10 B,
    // actual 200,000 B: the probe must refuse it by name
    // before anything is written, cap or no cap.
    {
        const QString zip = root + "/home/divergent.zip";
        check(writeZip(zip, {{"evil\nname.txt",
                              QByteArray(200000, '\0'),
                              0, true, 10, false}}),
              "divergent control-char fixture");
        qputenv("GLASS_ARCHIVE_TEST_HARNESS", "1");
        qputenv("GLASS_ARCHIVE_EXTRACT_MAX_TOTAL_BYTES",
                "1048576");
        ArchiveBackend arc;
        arc.extract(zip, true);
        const bool idle = waitIdle(arc);
        qunsetenv("GLASS_ARCHIVE_EXTRACT_MAX_TOTAL_BYTES");
        qunsetenv("GLASS_ARCHIVE_TEST_HARNESS");
        check(idle && arc.isError()
                  && arc.status().contains("different name"),
              "control-char lying-header entry refuses: "
                  + arc.status());
        check(!QFileInfo(root + "/home/divergent").exists()
                  && !QFileInfo(root + "/home/evilname.txt")
                          .exists(),
              "divergent entry wrote nothing anywhere");
    }
    // Trailing-space name: the listing parser trims it, so
    // the judged name is not the written name — refuse.
    {
        const QString zip = root + "/home/trailspace.zip";
        check(writeZip(zip, {{"evil.txt ", "x"}}),
              "trailing-space fixture");
        ArchiveBackend arc;
        arc.extract(zip, true);
        const bool idle = waitIdle(arc);
        check(idle && arc.isError()
                  && arc.status().contains("different name"),
              "trailing-space entry refuses: " + arc.status());
        check(!QFileInfo(root + "/home/trailspace").exists(),
              "trailing-space entry wrote nothing");
    }
    // Tar control-char name: GNU tar lists it escaped
    // ("evil\nname.txt") but writes the raw control
    // character — same divergence, same refusal.
    {
        const QString src = root + "/tar-div-src";
        QDir().mkpath(src);
        QFile evil(src + "/evil\nname.txt");
        evil.open(QIODevice::WriteOnly);
        evil.write("x");
        evil.close();
        const QString tarPath = root + "/home/tardiv.tar";
        QProcess tar;
        tar.setWorkingDirectory(src);
        tar.start("tar", {"-cf", tarPath, "."});
        check(tar.waitForFinished(30000) && tar.exitCode() == 0,
              "tar divergent fixture");
        ArchiveBackend arc;
        arc.extract(tarPath, true);
        const bool idle = waitIdle(arc);
        check(idle && arc.isError()
                  && arc.status().contains("different name"),
              "tar control-char entry refuses: "
                  + arc.status());
        check(!QFileInfo(root + "/home/tardiv").exists(),
              "tar divergent entry wrote nothing");
    }
    // Fresh-folder sweep backstop: a file landing in the
    // fresh destination under no listed name trips the
    // limits (here planted mid-extract; a divergent tool
    // write is the real case) — but the sweep only trips,
    // cleanup stays listed-only, so the planted file is
    // kept while this job's partial files are removed.
    {
        const QString zip = root + "/home/sweep.zip";
        check(writeZip(zip,
                  {{"sub/a.txt", "hello"},
                   {"sub/big.bin",
                    QByteArray(60 * 1024 * 1024, '\0'), 0,
                    true}}),
              "sweep fixture");
        qputenv("GLASS_ARCHIVE_TEST_HARNESS", "1");
        qputenv("GLASS_ARCHIVE_EXTRACT_MAX_TOTAL_BYTES",
                "104857600");
        ArchiveBackend arc;
        arc.extract(zip, true);
        bool planted = false;
        for (int i = 0; i < 30000 && arc.busy(); ++i) {
            QCoreApplication::processEvents();
            if (!planted
                    && QFileInfo(root
                                 + "/home/sweep/sub/a.txt")
                            .exists()) {
                QFile unlisted(root
                               + "/home/sweep/unlisted.bin");
                unlisted.open(QIODevice::WriteOnly);
                unlisted.resize(qint64(50) * 1024 * 1024);
                unlisted.close();
                planted = true;
            }
            QThread::msleep(1);
        }
        const bool idle = waitIdle(arc);
        qunsetenv("GLASS_ARCHIVE_EXTRACT_MAX_TOTAL_BYTES");
        qunsetenv("GLASS_ARCHIVE_TEST_HARNESS");
        check(planted && idle && arc.isError()
                  && arc.status().contains("zip-bomb"),
              "unlisted file in fresh folder trips limits: "
                  + arc.status());
        check(QFileInfo(root + "/home/sweep/unlisted.bin")
                      .exists()
                  && !QFileInfo(root
                                + "/home/sweep/sub/big.bin")
                          .exists(),
              "sweep trips only: unlisted kept, partial removed");
    }
    // Fresh-folder sweep depth budget: one listed file 600
    // folders deep. The walk must trip on depth (bounded
    // stack/fds) instead of recursing a fd per level, and
    // the partial tree is cleaned up whole.
    {
        QString deepName;
        for (int i = 0; i < 600; ++i) deepName += "d/";
        deepName += "f.txt";
        const QString zip = root + "/home/deep.zip";
        check(writeZip(zip, {{deepName, "x"}}),
              "deep-tree fixture");
        ArchiveBackend arc;
        arc.extract(zip, true);
        check(waitIdle(arc) && arc.isError()
                  && arc.status().contains("too deep"),
              "600-deep fresh tree trips depth budget: "
                  + arc.status());
        check(!QFileInfo(root + "/home/deep").exists(),
              "deep partial tree removed whole");
    }
    // Fresh-folder sweep entry budget: one listed file under
    // 20 implicit folders is 21 fresh-tree entries, over a
    // lowered cap of 10 — the walk trips on its budget
    // rather than materialising the whole tree first.
    {
        QString nestName;
        for (int i = 0; i < 20; ++i) nestName += "d/";
        nestName += "f.txt";
        const QString zip = root + "/home/nest.zip";
        check(writeZip(zip, {{nestName, "x"}}),
              "nested-tree fixture");
        qputenv("GLASS_ARCHIVE_TEST_HARNESS", "1");
        qputenv("GLASS_ARCHIVE_EXTRACT_MAX_ENTRIES", "10");
        ArchiveBackend arc;
        arc.extract(zip, true);
        const bool idle = waitIdle(arc);
        qunsetenv("GLASS_ARCHIVE_EXTRACT_MAX_ENTRIES");
        qunsetenv("GLASS_ARCHIVE_TEST_HARNESS");
        check(idle && arc.isError()
                  && arc.status().contains("too many entries"),
              "fresh tree over entry cap trips budget: "
                  + arc.status());
        check(!QFileInfo(root + "/home/nest").exists(),
              "nested partial tree removed whole");
    }
    // Fresh-folder sweep, non-UTF-8 name: an unlisted link
    // planted mid-extract under a raw 0xFF name must trip
    // the sweep as itself — decoded lossily it would land
    // in scope under a mangled spelling, fail its lstat and
    // never be judged at all.
    {
        const QString zip = root + "/home/sweep2.zip";
        check(writeZip(zip,
                  {{"sub/a.txt", "hello"},
                   {"sub/big.bin",
                    QByteArray(60 * 1024 * 1024, '\0'), 0,
                    true}}),
              "non-UTF-8 sweep fixture");
        qputenv("GLASS_ARCHIVE_TEST_HARNESS", "1");
        qputenv("GLASS_ARCHIVE_EXTRACT_MAX_TOTAL_BYTES",
                "104857600");
        ArchiveBackend arc;
        arc.extract(zip, true);
        const std::string rawLink =
            (root + "/home/sweep2").toStdString()
            + "/\xff-link";
        bool planted = false;
        for (int i = 0; i < 30000 && arc.busy(); ++i) {
            QCoreApplication::processEvents();
            if (!planted
                    && QFileInfo(root
                                 + "/home/sweep2/sub/a.txt")
                            .exists())
                planted = ::symlink(
                              (root + "/outside")
                                  .toUtf8().constData(),
                              rawLink.c_str()) == 0;
            QThread::msleep(1);
        }
        const bool idle = waitIdle(arc);
        qunsetenv("GLASS_ARCHIVE_EXTRACT_MAX_TOTAL_BYTES");
        qunsetenv("GLASS_ARCHIVE_TEST_HARNESS");
        check(planted && idle && arc.isError()
                  && arc.status().contains("zip-bomb"),
              "unlisted non-UTF-8 link trips limits: "
                  + arc.status());
        struct stat lst {};
        check(::lstat(rawLink.c_str(), &lst) == 0
                  && S_ISLNK(lst.st_mode)
                  && !QFileInfo(root
                                + "/home/sweep2/sub/big.bin")
                          .exists(),
              "sweep trips only: non-UTF-8 link kept, "
              "partial removed");
        // QTemporaryDir cannot remove the non-UTF-8 name.
        ::unlink(rawLink.c_str());
        ::rmdir((root + "/home/sweep2")
                    .toUtf8().constData());
    }
    // Tar.gz ratio bomb: 70 MiB of zeros in a tiny archive.
    {
        const QString src = root + "/zeros-src";
        QDir().mkpath(src);
        QFile zeros(src + "/zeros.bin");
        zeros.open(QIODevice::WriteOnly);
        const QByteArray chunk(1024 * 1024, '\0');
        for (int i = 0; i < 70; ++i) zeros.write(chunk);
        zeros.close();
        const QString tgz = root + "/home/zeros.tar.gz";
        QProcess tar;
        tar.setWorkingDirectory(src);
        tar.start("tar", {"-czf", tgz, "zeros.bin"});
        check(tar.waitForFinished(60000) && tar.exitCode() == 0,
              "tar.gz ratio fixture");
        ArchiveBackend arc;
        arc.extract(tgz, true);
        check(waitIdle(arc) && arc.isError()
                  && arc.status().contains("zip-bomb"),
              "tar.gz ratio bomb refuses: " + arc.status());
        check(!QFileInfo(root + "/home/zeros").exists(),
              "tar.gz bomb wrote nothing");
    }
    // Selection extract is judged on the selected entries:
    // a bomb sibling neither blocks nor is written.
    {
        const QString zip = root + "/home/mixed.zip";
        check(writeZip(zip, {{"big.bin", "x", 0, false,
                              100 * 1024 * 1024, false},
                             {"small.txt", "hi\n"}}),
              "mixed fixture");
        ArchiveBackend arc;
        arc.extractEntry(zip, "small.txt", true);
        check(waitIdle(arc) && !arc.isError(),
              "clean selection extracts: " + arc.status());
        check(QFileInfo(root + "/home/mixed/small.txt").exists()
                  && !QFileInfo(root + "/home/mixed/big.bin")
                          .exists(),
              "only the selected entry was written");
    }
    // UNZIP env cannot flatten paths (-j) or keep setuid (-K).
    // The 04000/0000 entries are unopenable by their owner:
    // the strip sweep must still reach them parent-relative
    // (chmod + capability check) instead of passing over
    // them, and must not report a failure for the capability
    // that is not there.
    {
        const QString zip = root + "/home/suid.zip";
        check(writeZip(zip, {{"sub/tool", "#!/bin/sh\n",
                              quint32(0104755) << 16},
                             {"sub/noaccess-tool", "#!/bin/sh\n",
                              quint32(0104000) << 16},
                             {"sub/noaccess", "secret\n",
                              quint32(0100000) << 16}}),
              "setuid zip fixture");
        qputenv("UNZIP", "-K -j");
        ArchiveBackend arc;
        arc.extract(zip, true);
        const bool idle = waitIdle(arc);
        qunsetenv("UNZIP");
        check(idle && !arc.isError(),
              "setuid zip extracts: " + arc.status());
        check(QFileInfo(root + "/home/suid/sub/tool").exists()
                  && !QFileInfo(root + "/home/suid/tool").exists(),
              "UNZIP -j ignored (paths not flattened)");
        check(!(modeOf(root + "/home/suid/sub/tool")
                & mode_t(07000)),
              "setuid bit stripped despite UNZIP -K");
        check(modeOf(root + "/home/suid/sub/noaccess-tool")
                  == mode_t(0)
                  && modeOf(root + "/home/suid/sub/noaccess")
                         == mode_t(0),
              "unopenable 04000/0000 entries stripped to 0000");
        check(!arc.status().contains("Could not remove"),
              "no strip failure reported for unopenable "
              "entries: " + arc.status());
    }
    // TAR_OPTIONS cannot strip components or restore setuid.
    {
        const QString src = root + "/tar-src";
        QDir().mkpath(src + "/sub");
        QFile tool(src + "/sub/tool");
        tool.open(QIODevice::WriteOnly);
        tool.write("#!/bin/sh\n");
        tool.close();
        ::chmod(QFile::encodeName(src + "/sub/tool").constData(),
                04755);
        const QString dest = root + "/tar-dest";
        QDir().mkpath(dest);
        QProcess tar;
        tar.setWorkingDirectory(src);
        tar.start("tar", {"-cf", dest + "/a.tar", "sub"});
        check(tar.waitForFinished(30000) && tar.exitCode() == 0,
              "setuid tar fixture");
        qputenv("TAR_OPTIONS", "--strip-components=1");
        ArchiveBackend arc;
        arc.extract(dest + "/a.tar", false);
        const bool idle = waitIdle(arc);
        qunsetenv("TAR_OPTIONS");
        check(idle && !arc.isError(),
              "setuid tar extracts: " + arc.status());
        check(QFileInfo(dest + "/sub/tool").exists()
                  && !QFileInfo(dest + "/tool").exists(),
              "TAR_OPTIONS ignored (paths not stripped)");
        check(!(modeOf(dest + "/sub/tool") & mode_t(07000)),
              "tar setuid bit not restored");
    }

    std::printf("%s: %d/%d checks passed\n",
                failures ? "FAIL" : "PASS", checks - failures,
                checks);
    return failures ? 1 : 0;
}
