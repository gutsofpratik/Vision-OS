// Backend harness (backend114): a save whose write fails partway
// (disk full / file-size limit) must report failure and leave the
// original document byte-exact -- never rename a truncated temp
// over it and claim success. RLIMIT_FSIZE stands in for a full
// disk; HOME is a throwaway dir set by run-savefailure-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <csignal>
#include <cstdio>
#include <sys/resource.h>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QByteArray readAll(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-writer"));
    QTemporaryDir dir;
    check(dir.isValid(), "temp dir created");
    const QString doc = dir.path() + QStringLiteral("/note.md");
    WriterBackend b;

    const QString original = QStringLiteral("# keep me\noriginal body\n");
    const QVariantMap first = b.writeFile(doc, original).toMap();
    check(first.value(QStringLiteral("ok")).toBool(),
          "normal save succeeds: "
              + first.value(QStringLiteral("error")).toString());
    check(readAll(doc) == original.toUtf8(),
          "normal save contents exact");

    // Cap file size far below the new text: the temp write must
    // come up short, exactly as on a full disk.
    std::signal(SIGXFSZ, SIG_IGN);
    struct rlimit lim {};
    getrlimit(RLIMIT_FSIZE, &lim);
    const rlim_t savedSoft = lim.rlim_cur;
    lim.rlim_cur = 4096;
    check(setrlimit(RLIMIT_FSIZE, &lim) == 0, "file-size cap set");
    const QString big(64 * 1024, QLatin1Char('x'));
    const QVariantMap failed = b.writeFile(doc, big).toMap();
    lim.rlim_cur = savedSoft;
    setrlimit(RLIMIT_FSIZE, &lim);

    check(!failed.value(QStringLiteral("ok")).toBool(),
          "short-write save reports failure, not success");
    check(!failed.value(QStringLiteral("error")).toString().isEmpty(),
          "short-write save carries an error: "
              + failed.value(QStringLiteral("error")).toString());
    check(readAll(doc) == original.toUtf8(),
          "original document preserved byte-exact after failed save");
    check(QDir(dir.path()).entryList(QDir::Files).size() == 1,
          "no truncated temp left beside the document");

    const QVariantMap again = b.writeFile(doc, big).toMap();
    check(again.value(QStringLiteral("ok")).toBool()
              && readAll(doc) == big.toUtf8(),
          "save succeeds again once space is back, contents exact");

    std::printf(failures ? "FAILURES: %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
