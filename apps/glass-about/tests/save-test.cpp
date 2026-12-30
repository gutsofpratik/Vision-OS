// Backend harness: saveSummary writes the real report to Documents,
// never overwrites an earlier save, and reports the real path.
// HOME is a throwaway dir set by tests/run-save-test.sh.
#include "backend.h"
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QString readAll(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly | QIODevice::Text)
        ? QString::fromUtf8(f.readAll()) : QString();
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    AboutBackend b;
    const QVariantMap first = b.saveSummary().toMap();
    check(!b.summaryText().isEmpty(), "immediate save populates real report text");
    check(first.value(QStringLiteral("ok")).toBool(),
          "first save succeeds: " + first.value(QStringLiteral("error")).toString());
    const QString p1 = first.value(QStringLiteral("path")).toString();
    check(p1.endsWith(QStringLiteral("Vision OS System Report.txt")),
          "first save uses the plain name: " + p1);
    const QString body1 = readAll(p1);
    check(body1.startsWith(b.summaryText()),
          "saved file is the same report Copy uses");

    const QVariantMap second = b.saveSummary().toMap();
    const QString p2 = second.value(QStringLiteral("path")).toString();
    check(second.value(QStringLiteral("ok")).toBool() && p2 != p1
              && p2.endsWith(QStringLiteral("Vision OS System Report 2.txt")),
          "second save takes the next name, never overwrites: " + p2);
    check(readAll(p1) == body1, "first report untouched by second save");

    // Security batch846: planted DANGLING symlinks at the next
    // two report names (pointing at an absent scratch target)
    // must count as taken and advance the walk -- NewOnly
    // rightly refuses to write through them, but the old
    // QFileInfo::exists() taken-check followed the links,
    // saw "free", and failed the whole save instead.
    const QString dir = QFileInfo(p1).absolutePath();
    const QString scratch = dir + QStringLiteral("/scratch-target.txt");
    const QString link3 = dir
        + QStringLiteral("/Vision OS System Report 3.txt");
    const QString link4 = dir
        + QStringLiteral("/Vision OS System Report 4.txt");
    check(QFile::link(scratch, link3) && QFile::link(scratch, link4),
          "planted dangling links at report 3 and 4 names");
    const QVariantMap third = b.saveSummary().toMap();
    const QString p3 = third.value(QStringLiteral("path")).toString();
    check(third.value(QStringLiteral("ok")).toBool()
              && p3.endsWith(
                     QStringLiteral("Vision OS System Report 5.txt")),
          "save advances past dangling links to report 5: " + p3
              + third.value(QStringLiteral("error")).toString());
    check(!QFileInfo::exists(scratch),
          "dangling-link target was not created");
    check(QFileInfo(link3).isSymLink() && QFileInfo(link4).isSymLink(),
          "planted links left untouched");
    check(readAll(p3).startsWith(b.summaryText()),
          "report 5 holds the real report");

    std::printf(failures ? "FAILURES: %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
