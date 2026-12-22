// Security batch117: loadDeck must bound what it reads. It
// readAll()ed any path with no regular-file or size check -- a huge
// shared/downloaded deck OOMs the app, and a deck path symlinked to
// /dev/zero never finishes reading.
#include "backend.h"
#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <QVariantMap>
#include <cstdio>

static int failures = 0;
static void check(const char* name, bool ok) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    std::fflush(stdout);
    if (!ok) ++failures;
}
static bool writeFile(const QString& path, const QByteArray& data) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    if (!dir.isValid()) return 2;
    PresentationBackend b;

    const QString deck = dir.path() + QStringLiteral("/small.json");
    writeFile(deck, "{\"slides\":[{\"title\":\"Hi\",\"body\":\"There\"}]}");
    QVariantMap r = b.loadDeck(deck).toMap();
    check("normal deck still loads",
          r.value(QStringLiteral("ok")).toBool()
          && r.value(QStringLiteral("slides")).toList().value(0).toMap()
                 .value(QStringLiteral("title")).toString() == QStringLiteral("Hi"));

    const QString big = dir.path() + QStringLiteral("/big.json");
    writeFile(big, QByteArray(3 * 1024 * 1024, 'x'));
    r = b.loadDeck(big).toMap();
    check("batch117 oversized deck refused, not read whole",
          !r.value(QStringLiteral("ok")).toBool()
          && r.value(QStringLiteral("error")).toString().contains(QStringLiteral("2 MB")));

    const QString zero = dir.path() + QStringLiteral("/zero.json");
    QFile::link(QStringLiteral("/dev/zero"), zero);
    r = b.loadDeck(zero).toMap();
    check("batch117 non-regular deck (/dev/zero) refused promptly",
          !r.value(QStringLiteral("ok")).toBool());

    std::printf(failures ? "%d FAIL\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
