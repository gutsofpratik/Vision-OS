// Backend harness: saveSummary writes the real report to Documents,
// never overwrites an earlier save, and reports the real path.
// HOME is a throwaway dir set by tests/run-save-test.sh.
#include "backend.h"
#include <QFile>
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
    check(!b.summaryText().isEmpty(), "report text is real and non-empty");

    const QVariantMap first = b.saveSummary().toMap();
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

    std::printf(failures ? "FAILURES: %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
