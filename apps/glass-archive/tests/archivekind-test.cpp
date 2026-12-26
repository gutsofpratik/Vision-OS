// Backend batch833: Archive kindOf() echoed the entry/source
// suffix verbatim and unbounded as "<SUFFIX> file". Archive
// entry names are not bounded by the 255-byte on-disk limit,
// so a crafted archive (or a dropped source file) named
// "x.<very long>", "x. pdf document" or "x.<U+202E>fdp" put
// an unbounded / multiline / bidi-spoofed string in the Kind
// column. Files kindFor() got this guard in batch418; the
// Archive twin never did. Legit kinds must stay exact:
// Folder, Link, XYZ/C++/H264 file, no-suffix File.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 2;
    const QString dir = tmp.path();
    auto make = [&](const QString& name) {
        QFile f(dir + QLatin1Char('/') + name);
        f.open(QIODevice::WriteOnly);
        f.write("x");
        f.close();
        return dir + QLatin1Char('/') + name;
    };
    const QString longSuffix = QString(200, QLatin1Char('a'));
    QStringList paths;
    paths << make(QStringLiteral("report.xyz"));
    paths << make(QStringLiteral("code.c++"));
    paths << make(QStringLiteral("clip.h264"));
    paths << make(QStringLiteral("README"));
    paths << make(QStringLiteral("x.") + longSuffix);
    paths << make(QStringLiteral("x. pdf document"));
    paths << make(QStringLiteral("x.\u202efdp"));
    paths << make(QStringLiteral("x.12345678901234567")); // 17 chars
    QDir().mkdir(dir + QStringLiteral("/folder.xyz"));
    paths << dir + QStringLiteral("/folder.xyz");

    ArchiveBackend arc;
    arc.addSources(paths);
    const QVariantList rows = arc.sources();
    check(rows.size() == paths.size(), "all sources listed");
    auto kind = [&](int i) {
        return rows.at(i).toMap().value(QStringLiteral("kind")).toString();
    };
    check(kind(0) == QStringLiteral("XYZ file"), "xyz kind exact");
    check(kind(1) == QStringLiteral("C++ file"), "c++ kind exact");
    check(kind(2) == QStringLiteral("H264 file"), "h264 kind exact");
    check(kind(3) == QStringLiteral("File"), "no suffix is File");
    check(kind(4) == QStringLiteral("File"),
          "200-char suffix not echoed (kind=" + QString::number(kind(4).size()) + " chars)");
    check(kind(5) == QStringLiteral("File"),
          "space suffix does not spoof a kind: " + kind(5));
    check(kind(6) == QStringLiteral("File"),
          "bidi suffix not echoed verbatim");
    check(kind(7) == QStringLiteral("File"), "17-char suffix not echoed");
    check(kind(8) == QStringLiteral("Folder"), "folder kind exact");
    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
