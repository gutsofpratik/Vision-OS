// Security batch120: importIcs must bound what it reads. A shared /
// downloaded .ics is attacker-controlled: readAll() with no regular-
// file or size check OOMs on a huge file and never returns on a
// path symlinked to /dev/zero. Normal imports must keep working.
#include "backend.h"
#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
#include <unistd.h>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    std::fflush(stdout);
    if (!ok) ++failures;
}
static bool writeFile(const QString& path, const QByteArray& data) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}
static const char* kIcs =
    "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nPRODID:-//Other//EN\r\n"
    "BEGIN:VEVENT\r\nUID:limit-1@other\r\nDTSTAMP:20261219T000000Z\r\n"
    "DTSTART:20270105T100000\r\nDTEND:20270105T110000\r\n"
    "SUMMARY:Imported\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n";

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-calendar"));
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString dir = tmp.path();
    CalendarBackend b;

    check(writeFile(dir + "/ok.ics", kIcs), "normal fixture writable");
    const QVariantMap ok = b.importIcs(dir + "/ok.ics").toMap();
    check(ok.value(QStringLiteral("ok")).toBool()
              && ok.value(QStringLiteral("added")).toInt() == 1,
          "batch120 normal ics imports: "
              + ok.value(QStringLiteral("error")).toString());

    // 17 MiB of padding: over the 16 MB cap, must be refused by size
    // before parsing, with an honest over-limit error.
    QByteArray big = kIcs;
    big.append(QByteArray(17 * 1024 * 1024, 'A'));
    check(writeFile(dir + "/big.ics", big), "oversized fixture writable");
    const QVariantMap over = b.importIcs(dir + "/big.ics").toMap();
    check(!over.value(QStringLiteral("ok")).toBool()
              && over.value(QStringLiteral("error")).toString()
                     .contains(QStringLiteral("16 MB")),
          "batch120 oversized ics refused: "
              + over.value(QStringLiteral("error")).toString().left(120));

    // Symlink to /dev/zero: not a regular file, must refuse promptly
    // (unbounded readAll() here never returns).
    check(::symlink("/dev/zero", qPrintable(dir + "/zero.ics")) == 0,
          "devzero symlink created");
    const QVariantMap zero = b.importIcs(dir + "/zero.ics").toMap();
    check(!zero.value(QStringLiteral("ok")).toBool()
              && zero.value(QStringLiteral("error")).toString()
                     .contains(QStringLiteral("not a regular file")),
          "batch120 non-regular ics refused: "
              + zero.value(QStringLiteral("error")).toString().left(120));

    std::printf(failures ? "%d failure(s)\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
