// Frontend batch592 (testing589 F8/F9): percent/exponent literals,
// COUNT numeric-only vs COUNTA, empty-range MIN/MAX/AVERAGE errors,
// explicit .csv/.json, truncation reporting, fileExists.
#include "backend.h"
#include <QGuiApplication>
#include <QFile>
#include <QTemporaryDir>
#include <QVariantMap>
#include <cstdio>
static int failures = 0;
static void check(const char* n, bool ok) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", n); if (!ok) ++failures;
}
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    SpreadsheetBackend b;
    auto one = [&](const QString& f) {
        QVariantList c; c << f; while (c.size() < 240) c << QString();
        return b.compute(c, 12, 20).value(0);
    };
    check("=50% is 0.5", one("=50%") == "0.5");
    check("=1e3 is 1000", one("=1e3") == "1000");
    check("=(1+1)% is 0.02", one("=(1+1)%") == "0.02");
    QVariantList c; c << "10" << "text" << "20";
    while (c.size() < 240) c << QString();
    c[12] = "=COUNT(A1:C1)"; c[13] = "=COUNTA(A1:C1)";
    c[14] = "=MIN(A5:B6)"; c[15] = "=AVERAGE(A5:B6)"; c[16] = "=SUM(A5:B6)";
    QStringList out = b.compute(c, 12, 20);
    check("COUNT numeric only", out.value(12) == "2");
    check("COUNTA non-empty", out.value(13) == "3");
    check("MIN empty #VALUE", out.value(14) == "#VALUE");
    check("AVERAGE empty #DIV/0", out.value(15) == "#DIV/0");
    check("SUM empty 0", out.value(16) == "0");
    QTemporaryDir dir;
    const QString wide = dir.path() + "/wide.csv";
    { QFile f(wide); f.open(QIODevice::WriteOnly); f.write("1,2,3,4,5,6,7,8,9,10,11,12,13,14\n"); }
    QVariantMap r = b.loadFile(wide, 12, 20).toMap();
    check("wide csv truncated flag", r.value("ok").toBool() && r.value("truncated").toBool());
    check("fileExists", b.fileExists(wide) && !b.fileExists(dir.path() + "/no.csv"));
    r = b.saveFile(dir.path() + "/x.txt", c, 12, 20).toMap();
    check("txt save refused explicitly", !r.value("ok").toBool());
    b.copyText("hello");
    check("clipboard roundtrip", b.clipboardText() == "hello");
    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
