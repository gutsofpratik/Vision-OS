// Backend harness: tar extract never restores the archive's
// recorded ownership. A tar carrying a foreign uid/gid extracts
// owned by the extracting user — as root, plain tar would chown
// to the foreign owner (and exit 2 after writing when that owner
// cannot be applied); --no-same-owner removes both. Real tar,
// real backend, asserted on stat() of the extracted items.
// Run via tests/run-ownership-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QThread>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0, checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static bool waitIdle(ArchiveBackend& arc) {
    for (int i = 0; i < 1500 && arc.busy(); ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
    return !arc.busy();
}
static bool ownedByExtractor(const QString& path) {
    struct stat st {};
    return ::stat(QFile::encodeName(path).constData(), &st) == 0
        && st.st_uid == ::getuid() && st.st_gid == ::getgid();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString root = tmp.path();
    QDir().mkpath(root + "/src/sub");
    {
        QFile f(root + "/src/sub/a.txt");
        f.open(QIODevice::WriteOnly);
        f.write("owned\n");
    }
    // Foreign owner recorded in the archive, distinct from both
    // root and any plausible test uid.
    const QString foreign = QString::number(int(::getuid()) + 424242);
    for (const QString& file : {QStringLiteral("t.tar"),
                                QStringLiteral("t.tar.gz")}) {
        QProcess make;
        make.setWorkingDirectory(root + "/src");
        QStringList args = {"--owner=" + foreign,
                            "--group=" + foreign, "-cf",
                            root + "/" + file, "sub"};
        if (file.endsWith(".gz")) args[2] = "-czf";
        make.start("tar", args);
        if (!make.waitForFinished(30000) || make.exitCode() != 0) {
            check(false, file + ": create foreign-owned fixture");
            continue;
        }
        const QString dest = root + "/" + file + "-dest";
        QDir().mkpath(dest);
        QFile::copy(root + "/" + file, dest + "/" + file);
        ArchiveBackend arc;
        arc.extract(dest + "/" + file, false);
        const bool idle = waitIdle(arc);
        check(idle && !arc.isError()
                  && arc.status().startsWith("Extracted"),
              file + ": extract succeeds: " + arc.status());
        check(ownedByExtractor(dest + "/sub/a.txt"),
              file + ": file owned by extractor, not archive owner");
        check(ownedByExtractor(dest + "/sub"),
              file + ": folder owned by extractor");
        QFile f(dest + "/sub/a.txt");
        check(f.open(QIODevice::ReadOnly)
                  && f.readAll() == "owned\n",
              file + ": contents intact");
    }
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
