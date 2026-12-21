// Backend harness: the extract safety/conflict probe is async.
// A tar.bz2 whose listing must inflate ~448 MiB of zeros takes
// seconds to probe: extract() must return at once with busy/probing
// set, the event loop must keep ticking (UI thread free), a second
// action must be refused without disturbing the probe, and Cancel
// must stop it with nothing written. Then the same probe path is
// shown completing into a real extract, a conflict pause, and the
// unsafe-path / zip-symlink / corrupt-archive refusals, plus the
// fresh-folder destination being re-resolved if it appears while
// probing. Real tools, real files. Run via tests/run-probe-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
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
    for (int i = 0; i < 3000 && arc.busy(); ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
    return !arc.busy();
}
static bool make(const QString& workDir, const QStringList& cmd) {
    QProcess p;
    p.setWorkingDirectory(workDir);
    p.start(cmd.first(), cmd.mid(1));
    return p.waitForFinished(120000) && p.exitCode() == 0;
}
// Sparse zeros: the archive is tiny, but listing it must inflate the
// whole stream, so the probe genuinely takes seconds.
static bool makeBigTarBz2(const QString& dir, const QString& archive,
                          qint64 zerosBytes) {
    QDir().mkpath(dir);
    QFile f(dir + "/zeros.bin");
    if (!f.open(QIODevice::WriteOnly) || !f.resize(zerosBytes))
        return false;
    f.close();
    // Owner/group pinned to 0 so the later extract does not fail
    // trying to chown to the sandbox's nogroup.
    return make(dir, {"tar", "--owner=0", "--group=0", "-cjf",
                      archive, "zeros.bin"});
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString root = tmp.path();

    writeFile(root + "/src/a.txt", "new-a\n");
    writeFile(root + "/src/c.txt", "new-c\n");
    check(make(root + "/src", {"zip", "-qr", root + "/small.zip",
                               "a.txt", "c.txt"}),
          "fixture small zip");
    check(makeBigTarBz2(root + "/big-src", root + "/big.tar.bz2",
                        448LL * 1024 * 1024),
          "fixture slow-probe tar.bz2 (448 MiB of zeros)");

    // Async + responsive + cancellable, nothing written.
    {
        ArchiveBackend arc;
        QElapsedTimer timer;
        timer.start();
        arc.extract(root + "/big.tar.bz2", true);
        const qint64 returnedMs = timer.elapsed();
        check(returnedMs < 1000,
              QStringLiteral("extract returns at once (%1 ms), probe "
                             "does not block the caller")
                  .arg(returnedMs));
        check(arc.busy() && arc.probing(),
              "busy + probing set while the probe runs");
        check(arc.status().contains("nothing written yet")
                  && arc.jobLabel().contains("Checking")
                  && arc.progressPercent() == -1,
              "status/job honest, no fake percent: " + arc.status());
        check(!QFileInfo::exists(root + "/big"),
              "destination folder not created before the probe passes");
        // The event loop (UI thread) keeps running during the probe.
        int ticks = 0;
        QTimer ticker;
        QObject::connect(&ticker, &QTimer::timeout,
                         [&ticks] { ++ticks; });
        ticker.start(50);
        QElapsedTimer pump;
        pump.start();
        while (arc.probing() && ticks < 4 && pump.elapsed() < 5000) {
            QCoreApplication::processEvents();
            QThread::msleep(5);
        }
        ticker.stop();
        check(ticks >= 4 && arc.probing(),
              QStringLiteral("event loop ticked %1x while still "
                             "probing (UI responsive)").arg(ticks));
        // A second action is refused and leaves the probe alone.
        arc.list(root + "/small.zip");
        arc.extract(root + "/small.zip", true);
        check(arc.probing() && arc.status().contains("Busy"),
              "second action refused while probing: " + arc.status());
        arc.cancel();
        const bool cancelIdle = waitIdle(arc);
        check(cancelIdle && !arc.probing() && !arc.isError(),
              "cancel ends the probe cleanly: " + arc.status());
        check(arc.status().contains("cancelled")
                  && arc.status().contains("nothing was written"),
              "cancel status says nothing was written");
        check(!QFileInfo::exists(root + "/big")
                  && !QFileInfo::exists(root + "/zeros.bin"),
              "cancel wrote nothing (no folder, no extracted file)");
    }

    // Probe completes into a real extract (zip: all three stages).
    {
        ArchiveBackend arc;
        arc.extract(root + "/small.zip", true);
        check(arc.busy() && arc.probing(),
              "small zip: probing immediately after extract()");
        const bool smallIdle = waitIdle(arc);
        check(smallIdle && !arc.probing() && !arc.isError()
                  && readFile(root + "/small/a.txt") == "new-a\n"
                  && readFile(root + "/small/c.txt") == "new-c\n",
              "small zip: probe passes, files extracted: "
                  + arc.status());
    }

    // Probe completes into the conflict pause, writing nothing.
    {
        const QString dest = root + "/conflict-dest";
        QDir().mkpath(dest);
        QFile::copy(root + "/small.zip", dest + "/small.zip");
        writeFile(dest + "/a.txt", "old-a\n");
        ArchiveBackend arc;
        arc.extract(dest + "/small.zip", false);
        const bool conflictIdle = waitIdle(arc);
        check(conflictIdle && arc.extractConflictPending()
                  && arc.extractConflicts() == QStringList{"a.txt"}
                  && !QFileInfo::exists(dest + "/c.txt")
                  && readFile(dest + "/a.txt") == "old-a\n",
              "conflict pause after async probe, nothing written");
        arc.cancelExtractConflict();
        check(!arc.extractConflictPending()
                  && !QFileInfo::exists(dest + "/c.txt"),
              "conflict cancel still writes nothing");
    }

    // Unsafe entry path refused after the async probe.
    {
        const QString dest = root + "/evil-dest";
        QDir().mkpath(dest);
        check(make(root + "/src",
                   {"tar", "-cf", dest + "/evil.tar", "--transform",
                    "s|a.txt|../evil.txt|", "a.txt"}),
              "fixture tar with ../ entry");
        ArchiveBackend arc;
        arc.extract(dest + "/evil.tar", false);
        const bool evilIdle = waitIdle(arc);
        check(evilIdle && arc.isError()
                  && arc.status().contains("Refused")
                  && arc.status().contains("unsafe path")
                  && !QFileInfo::exists(root + "/evil.txt"),
              "unsafe ../ entry refused, nothing written: "
                  + arc.status());
    }

    // Zip symlink entry refused by the async zip sub-check.
    {
        const QString dest = root + "/link-dest";
        QDir().mkpath(dest);
        QFile::link(root + "/src/a.txt", root + "/src/link.txt");
        check(make(root + "/src",
                   {"zip", "-qry", dest + "/link.zip", "link.txt",
                    "a.txt"}),
              "fixture zip with symlink entry");
        ArchiveBackend arc;
        arc.extract(dest + "/link.zip", false);
        const bool linkIdle = waitIdle(arc);
        check(linkIdle && arc.isError()
                  && arc.status().contains("symbolic link")
                  && !QFileInfo::exists(dest + "/a.txt"),
              "zip symlink refused, nothing written: " + arc.status());
    }

    // Corrupt archive: probe failure is an error, nothing written.
    {
        writeFile(root + "/corrupt.zip", "this is not a zip archive\n");
        ArchiveBackend arc;
        arc.extract(root + "/corrupt.zip", true);
        const bool corruptIdle = waitIdle(arc);
        check(corruptIdle && arc.isError() && !arc.probing()
                  && arc.status().contains("nothing extracted")
                  && !QFileInfo::exists(root + "/corrupt"),
              "corrupt archive refused by probe: " + arc.status());
    }

    // Fresh folder appearing while probing: extract takes the next
    // free suffix instead of merging into the unseen folder. (The
    // mkdir lands before events are pumped, so the probe cannot
    // have applied its checks yet — deterministic.)
    // The payload must stay under the 64 MiB zip-bomb ratio
    // floor: at 160 MiB of zeros this fixture expands ~749000x
    // its own size and bombRefusal (correctly, see bomb-test's
    // 70 MiB zeros tar.gz) refuses it before the destination
    // re-resolution this case exists to cover. 32 MiB still
    // inflates through the real probe path.
    {
        check(makeBigTarBz2(root + "/med-src", root + "/medium.tar.bz2",
                            32LL * 1024 * 1024),
              "fixture medium tar.bz2");
        ArchiveBackend arc;
        arc.extract(root + "/medium.tar.bz2", true);
        QDir().mkpath(root + "/medium");
        writeFile(root + "/medium/keep.txt", "keep\n");
        const bool mediumIdle = waitIdle(arc);
        check(mediumIdle && !arc.isError()
                  && readFile(root + "/medium/keep.txt") == "keep\n"
                  && QFileInfo(root + "/medium 2/zeros.bin").size()
                         == 32LL * 1024 * 1024,
              "dest appearing mid-probe: extracted to 'medium 2', "
              "existing folder untouched: " + arc.status()
                  + " [medium/zeros.bin exists="
                  + (QFileInfo::exists(root + "/medium/zeros.bin")
                         ? "yes" : "no")
                  + ", medium 2/zeros.bin size="
                  + QString::number(
                        QFileInfo(root + "/medium 2/zeros.bin").size())
                  + "]");
    }

    std::printf(failures ? "%d FAILURE(S)\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
