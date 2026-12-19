// Backend harness: graphExportPath hands out the next free
// "Calculator Graph.png" in Documents and never points at an
// existing file. HOME is a throwaway dir set by the runner.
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
static bool touch(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write("png") == 3;
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-calculator"));
    CalcBackend calc;

    const QString p1 = calc.graphExportPath();
    check(p1.endsWith(QStringLiteral("Documents/Calculator Graph.png")),
          "first export path is Documents/Calculator Graph.png: " + p1);
    check(!QFileInfo::exists(p1), "path is free, not pre-created");
    check(touch(p1), "fixture: first PNG written");
    const QString p2 = calc.graphExportPath();
    check(p2.endsWith(QStringLiteral("Calculator Graph 2.png")) && p2 != p1,
          "second export takes the next name: " + p2);
    check(touch(p2), "fixture: second PNG written");
    check(calc.graphExportPath().endsWith(
              QStringLiteral("Calculator Graph 3.png")),
          "third export keeps counting, never overwrites");

    std::printf(failures ? "FAILURES: %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
