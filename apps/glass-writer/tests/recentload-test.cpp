// Security batch391: WriterBackend's constructor QFile-opened and
// readAll()ed recent.json with no regular-file or size bound. A
// planted FIFO (or symlink to one / to /dev/zero) hung Writer on
// open forever; a huge store streamed whole into memory; drifted
// entries (numbers/null/blank/duplicates, more than the 12
// remember() keeps) invented blank Recent rows. Oversize or
// non-regular store must be refused promptly (no recents, app
// opens), drifted entries dropped/deduped/capped, a normal store
// still loads exactly. One phase per process (argv[1]) so a hang
// in one phase cannot mask the others; HOME is throwaway, set by
// run-recentload-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static void check(bool ok, const char* label) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", label);
    std::fflush(stdout);
    if (!ok) ++failures;
}
static QString recentPath() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/recent.json");
}
static bool plant(const QByteArray& bytes) {
    QDir().mkpath(QFileInfo(recentPath()).absolutePath());
    QFile f(recentPath());
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && f.write(bytes) == bytes.size();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-writer"));
    const QString phase = argc > 1 ? QString::fromLatin1(argv[1]) : QString();

    if (phase == QStringLiteral("normal")) {
        check(plant("{\"recent\":[\"/tmp/a.md\",\"/tmp/b.md\"]}"),
              "plant normal store");
        WriterBackend b;
        check(b.recent() == QStringList({"/tmp/a.md", "/tmp/b.md"}),
              "normal store loads exactly");
    } else if (phase == QStringLiteral("drifted")) {
        QByteArray json = "{\"recent\":[123,null,true,\"\",\"  \","
                          "\"/tmp/a.md\",\"/tmp/a.md\"";
        for (int i = 0; i < 15; ++i)
            json += ",\"/tmp/f" + QByteArray::number(i) + ".md\"";
        json += "]}";
        check(plant(json), "plant drifted store");
        WriterBackend b;
        const QStringList r = b.recent();
        check(!r.contains(QString()) && r.size() <= 12
                  && r.count(QStringLiteral("/tmp/a.md")) == 1
                  && r.value(0) == QStringLiteral("/tmp/a.md"),
              "drifted entries dropped, deduped, capped at 12");
    } else if (phase == QStringLiteral("oversize")) {
        QByteArray json = "{\"recent\":[\"/tmp/a.md\"],\"pad\":\"";
        json += QByteArray(200 * 1024, 'x');
        json += "\"}";
        check(plant(json), "plant oversize store");
        WriterBackend b;
        check(b.recent().isEmpty(), "oversize store refused, no recents");
    } else if (phase == QStringLiteral("fifo")) {
        QDir().mkpath(QFileInfo(recentPath()).absolutePath());
        check(::mkfifo(recentPath().toUtf8().constData(), 0600) == 0,
              "plant FIFO store");
        WriterBackend b; // must not block on open
        check(b.recent().isEmpty(), "FIFO store refused promptly");
    } else if (phase == QStringLiteral("zero")) {
        QDir().mkpath(QFileInfo(recentPath()).absolutePath());
        check(::symlink("/dev/zero",
                        recentPath().toUtf8().constData()) == 0,
              "plant /dev/zero symlink store");
        WriterBackend b; // must not stream forever
        check(b.recent().isEmpty(), "/dev/zero store refused promptly");
    } else if (phase == QStringLiteral("missing")) {
        WriterBackend b;
        check(b.recent().isEmpty(), "missing store: no recents, app opens");
    } else {
        std::printf("FAIL unknown phase\n");
        return 2;
    }
    std::printf("%s phase=%s failures=%d\n",
                failures ? "FAIL" : "ALL PASS", qPrintable(phase), failures);
    return failures ? 1 : 0;
}
