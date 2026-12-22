// Security batch116: loadFile must bound what it reads. The grid is
// only 12x20, but loadFile readAll()ed the whole file and built a
// full CSV grid before truncating -- a huge shared/downloaded sheet
// OOMs the app, and a sheet path symlinked to /dev/zero never ends.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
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
    SpreadsheetBackend b;

    const QString csv = dir.path() + QStringLiteral("/small.csv");
    writeFile(csv, "1,2\n3,4\n");
    QVariantMap r = b.loadFile(csv, 12, 20).toMap();
    check("normal csv still loads",
          r.value(QStringLiteral("ok")).toBool()
          && r.value(QStringLiteral("cells")).toList().value(0).toString() == QStringLiteral("1")
          && r.value(QStringLiteral("cells")).toList().value(13).toString() == QStringLiteral("4"));

    const QString json = dir.path() + QStringLiteral("/small.json");
    writeFile(json, "{\"cols\":12,\"rows\":20,\"cells\":[\"7\"]}");
    r = b.loadFile(json, 12, 20).toMap();
    check("normal json still loads",
          r.value(QStringLiteral("ok")).toBool()
          && r.value(QStringLiteral("cells")).toList().value(0).toString() == QStringLiteral("7"));

    const QString big = dir.path() + QStringLiteral("/big.csv");
    writeFile(big, QByteArray(3 * 1024 * 1024, 'x'));
    r = b.loadFile(big, 12, 20).toMap();
    check("batch116 oversized sheet refused, not read whole",
          !r.value(QStringLiteral("ok")).toBool()
          && r.value(QStringLiteral("error")).toString().contains(QStringLiteral("2 MB")));

    const QString zero = dir.path() + QStringLiteral("/zero.csv");
    QFile::link(QStringLiteral("/dev/zero"), zero);
    r = b.loadFile(zero, 12, 20).toMap();
    check("batch116 non-regular sheet (/dev/zero) refused promptly",
          !r.value(QStringLiteral("ok")).toBool());

    std::printf(failures ? "%d FAIL\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
