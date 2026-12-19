// Backend harness: extract conflict pause (Replace / Skip Existing /
// Cancel) against the real zip/tar/7z tools. No QML, no fakes: builds
// real archives in a temp dir, extracts beside real conflicting files,
// and asserts on filesystem contents + backend status after each step.
// The extract probe is async: waitIdle() pumps events until the
// probe finishes and the backend is paused (busy=false) or done.
// Run via tests/run-conflict-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QThread>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static bool writeFile(const QString& path, const QString& text) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(text.toUtf8()) >= 0;
}
static QString readFile(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll())
                                       : QStringLiteral("<missing>");
}
static bool waitIdle(ArchiveBackend& arc) {
    for (int i = 0; i < 1500 && arc.busy(); ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
    return !arc.busy();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString root = tmp.path();

    // Source tree shared by all formats: a.txt, sub/b.txt, c.txt.
    writeFile(root + "/src/a.txt", "new-a\n");
    writeFile(root + "/src/sub/b.txt", "new-b\n");
    writeFile(root + "/src/c.txt", "new-c\n");

    struct Format { QString name, file; QStringList make; };
    const QList<Format> formats = {
        {"zip", "t.zip", {"zip", "-qr", root + "/t.zip", "a.txt", "sub", "c.txt"}},
        // tar owner/group pinned to 0: the sandbox's nogroup gid
        // cannot be chowned back on extract (exit 2, files fine).
        {"tar.gz", "t.tar.gz", {"tar", "--owner=0", "--group=0", "-czf", root + "/t.tar.gz", "a.txt", "sub", "c.txt"}},
        {"7z", "t.7z", {"7z", "a", "-bso0", root + "/t.7z", "a.txt", "sub", "c.txt"}},
    };

    for (const Format& fmt : formats) {
        QProcess make;
        make.setWorkingDirectory(root + "/src");
        make.start(fmt.make.first(), fmt.make.mid(1));
        if (!make.waitForFinished(30000) || make.exitCode() != 0) {
            check(false, fmt.name + ": create fixture archive");
            continue;
        }
        // Fresh destination per format, archive copied beside conflicts.
        const QString dest = root + "/" + fmt.name + "-dest";
        QDir().mkpath(dest + "/sub");
        QFile::copy(root + "/" + fmt.file, dest + "/" + fmt.file);
        writeFile(dest + "/a.txt", "old-a\n");
        writeFile(dest + "/sub/b.txt", "old-b\n");
        const QString archive = dest + "/" + fmt.file;

        ArchiveBackend arc;
        arc.extract(archive, false);
        waitIdle(arc); // async probe -> conflict pause
        check(arc.extractConflictPending(),
              fmt.name + ": pauses on conflicts");
        check(arc.extractConflicts()
                  == QStringList{"a.txt", "sub/b.txt"},
              fmt.name + ": conflict list is the real existing items ("
                  + arc.extractConflicts().join(",") + ")");
        check(arc.extractConflictDestination() == dest,
              fmt.name + ": conflict destination");
        check(!QFileInfo::exists(dest + "/c.txt")
                  && readFile(dest + "/a.txt") == "old-a\n",
              fmt.name + ": nothing written while paused");

        arc.cancelExtractConflict();
        check(!arc.extractConflictPending()
                  && !QFileInfo::exists(dest + "/c.txt"),
              fmt.name + ": cancel writes nothing");

        arc.extract(archive, false);
        waitIdle(arc);
        arc.resolveExtractConflict(false); // Skip Existing
        bool skipOk = waitIdle(arc) && !arc.isError();
        check(skipOk, fmt.name + ": skip-existing job succeeds: "
                  + arc.status());
        check(readFile(dest + "/a.txt") == "old-a\n"
                  && readFile(dest + "/sub/b.txt") == "old-b\n"
                  && readFile(dest + "/c.txt") == "new-c\n",
              fmt.name + ": skip keeps existing, extracts the rest");
        check(arc.status().contains("skipping 2"),
              fmt.name + ": status names the skip count");

        arc.extract(archive, false); // now a, sub/b and c all exist
        waitIdle(arc);
        check(arc.extractConflictPending()
                  && arc.extractConflicts().size() == 3,
              fmt.name + ": re-extract pauses with all 3 conflicts");
        arc.resolveExtractConflict(true); // Replace
        bool replaceOk = waitIdle(arc) && !arc.isError();
        check(replaceOk, fmt.name + ": replace job succeeds: "
                  + arc.status());
        check(readFile(dest + "/a.txt") == "new-a\n"
                  && readFile(dest + "/sub/b.txt") == "new-b\n",
              fmt.name + ": replace overwrites");
        check(arc.status().contains("replacing 3"),
              fmt.name + ": status names the replace count");

        // New-folder extract never pauses (fresh suffixed folder).
        arc.extract(archive, true);
        check(!arc.extractConflictPending() && waitIdle(arc)
                  && !arc.isError(),
              fmt.name + ": new-folder extract runs without pause");
    }

    // No-conflict beside extract runs immediately.
    {
        const QString dest = root + "/clean-dest";
        QDir().mkpath(dest);
        QFile::copy(root + "/t.zip", dest + "/t.zip");
        ArchiveBackend arc;
        arc.extract(dest + "/t.zip", false);
        check(!arc.extractConflictPending() && waitIdle(arc)
                  && readFile(dest + "/a.txt") == "new-a\n",
              "clean beside extract: no pause, files extracted");
    }
    // Kind mismatch (folder where a file entry lands) is a conflict;
    // Skip Existing leaves the folder and extracts the rest.
    {
        const QString dest = root + "/mismatch-dest";
        QDir().mkpath(dest + "/a.txt");
        QFile::copy(root + "/t.zip", dest + "/t.zip");
        ArchiveBackend arc;
        arc.extract(dest + "/t.zip", false);
        waitIdle(arc);
        check(arc.extractConflicts().contains("a.txt"),
              "kind mismatch: listed as conflict");
        arc.resolveExtractConflict(false);
        check(waitIdle(arc) && !arc.isError()
                  && QFileInfo(dest + "/a.txt").isDir()
                  && readFile(dest + "/c.txt") == "new-c\n",
              "kind mismatch: skip keeps folder, rest extracted");
    }
    // Ancestor plain file blocks entries under it.
    {
        const QString dest = root + "/blocked-dest";
        QDir().mkpath(dest);
        writeFile(dest + "/sub", "plain file\n");
        QFile::copy(root + "/t.zip", dest + "/t.zip");
        ArchiveBackend arc;
        arc.extract(dest + "/t.zip", false);
        waitIdle(arc);
        check(arc.extractConflicts().contains("sub/b.txt"),
              "blocked ancestor: sub/b.txt listed as conflict");
        arc.cancelExtractConflict();
    }
    // Broken symlink at the target path is a conflict, not invisible.
    {
        const QString dest = root + "/link-dest";
        QDir().mkpath(dest);
        QFile::link(root + "/does-not-exist", dest + "/a.txt");
        QFile::copy(root + "/t.zip", dest + "/t.zip");
        ArchiveBackend arc;
        arc.extract(dest + "/t.zip", false);
        waitIdle(arc);
        check(arc.extractConflicts().contains("a.txt"),
              "broken symlink: listed as conflict");
        arc.cancelExtractConflict();
    }

    std::printf(failures ? "%d FAILURE(S)\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
