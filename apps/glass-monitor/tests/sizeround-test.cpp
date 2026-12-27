// Backend batch944: Monitor size text at rounding boundaries.
// human()/humanBytes() chose the unit before rounding, so a
// value just under the next unit printed "1024 MB" /
// "1024.0 MB" / "1024 KB" instead of promoting to 1.00 GB /
// 1.0 MB. Normal sizes must stay byte-identical.
#include "sizefmt.h"
#include <QCoreApplication>
#include <cstdio>
static int checks = 0, failures = 0;
static void expectStr(const QString& got, const QString& want, const char* what) {
    ++checks;
    if (got != want) { ++failures; std::printf("FAIL %s: got %s want %s\n", what, qPrintable(got), qPrintable(want)); }
    else std::printf("PASS %s\n", what);
}
int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    using monitorsize::human; using monitorsize::humanBytes;
    // Boundaries (red at tip)
    expectStr(human(1048575), QStringLiteral("1.00 GB"), "human just under 1GiB promotes");
    expectStr(humanBytes((qint64(1) << 30) - 1), QStringLiteral("1.00 GB"), "humanBytes just under 1GiB promotes");
    expectStr(humanBytes((qint64(1) << 20) - 1), QStringLiteral("1.0 MB"), "humanBytes just under 1MiB promotes");
    // Unchanged normal sizes
    expectStr(human(512), QStringLiteral("512 KB"), "human KB");
    expectStr(human(2048), QStringLiteral("2 MB"), "human MB");
    expectStr(human(2 * 1024 * 1024), QStringLiteral("2.00 GB"), "human GB");
    expectStr(human(1000000), QStringLiteral("977 MB"), "human 977MB unchanged");
    expectStr(humanBytes(512), QStringLiteral("512 B"), "bytes B");
    expectStr(humanBytes(2048), QStringLiteral("2 KB"), "bytes KB");
    expectStr(humanBytes(5 * 1048576), QStringLiteral("5.0 MB"), "bytes MB");
    expectStr(humanBytes(qint64(3) << 30), QStringLiteral("3.00 GB"), "bytes GB");
    expectStr(humanBytes(-1), QStringLiteral("—"), "bytes negative dash");
    // batch1178 (sizetb1178): GB was the ceiling, so a 2 TB disk
    // and cumulative disk/network totals printed "2048.00 GB"
    // while Disks/Archive/Screenshot promote to TB/PB. Promote
    // TB/PB with the same rounding rule (just under 1 TiB reads
    // 1.00 TB, never 1024.00 GB); smaller sizes unchanged above.
    expectStr(humanBytes(qint64(2) << 40), QStringLiteral("2.00 TB"), "bytes 2TB disk");
    expectStr(humanBytes((qint64(1) << 40) - 1), QStringLiteral("1.00 TB"), "bytes just under 1TiB promotes");
    expectStr(humanBytes(qint64(3) << 50), QStringLiteral("3.00 PB"), "bytes PB");
    expectStr(humanBytes((qint64(1) << 50) - 1), QStringLiteral("1.00 PB"), "bytes just under 1PiB promotes");
    expectStr(human(qint64(2) * 1024 * 1024 * 1024), QStringLiteral("2.00 TB"), "human TB");
    expectStr(human(qint64(1024) * 1024 * 1024 - 1), QStringLiteral("1.00 TB"), "human just under 1TiB promotes");
    std::printf("%d checks, %d failure(s)\n", checks, failures);
    return failures ? 1 : 0;
}
