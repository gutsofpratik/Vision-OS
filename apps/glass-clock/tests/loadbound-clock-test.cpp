// Security batch396: ClockBackend's constructor loadList()ed
// alarms.json / zones.json / settings.json with QFile + readAll()
// and no regular-file or size bound. A planted FIFO (or symlink
// to one / to /dev/zero) hung Clock on open forever; a huge store
// streamed whole into memory; drifted zone ids that addZone()
// would refuse (not a real QTimeZone) were loaded as rows anyway.
// Oversize/non-regular stores must be refused promptly (no rows,
// app opens; a regular oversize/corrupt file is still moved aside
// as .corrupt-* so a later save cannot destroy it, a FIFO/symlink
// is left exactly in place), drifted zone ids dropped, a normal
// store still loads exactly. One phase per process (argv[1]) so a
// hang in one phase cannot mask the others; the runner points
// GLASS_CLOCK_DATA_DIR at a fresh throwaway dir per phase.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static void expect(bool cond, const char* what) {
    std::printf("%s %s\n", cond ? "PASS" : "FAIL", what);
    std::fflush(stdout);
    if (!cond) ++failures;
}
static QString dataDir() {
    return QString::fromLocal8Bit(qgetenv("GLASS_CLOCK_DATA_DIR"));
}
static QString zonesPath() { return dataDir() + QStringLiteral("/zones.json"); }
static bool writeZones(const QByteArray& bytes) {
    QDir().mkpath(dataDir());
    QFile f(zonesPath());
    return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size();
}
static bool corruptAsideExists() {
    return !QDir(dataDir()).entryList({QStringLiteral("zones.json.corrupt-*")},
                                      QDir::Files).isEmpty();
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const char* phase = argc > 1 ? argv[1] : "";
    QDir().mkpath(dataDir());

    if (!std::strcmp(phase, "normal")) {
        expect(writeZones("[{\"id\":\"Europe/London\"},"
                          "{\"id\":\"Asia/Tokyo\"}]"), "plant normal");
        ClockBackend b;
        expect(b.zones() == QStringList{"Europe/London", "Asia/Tokyo"},
               "normal zones load exactly");
    } else if (!std::strcmp(phase, "drifted")) {
        expect(writeZones("[{\"id\":\"Europe/London\"},"
                          "{\"id\":\"Not/AZone\"},{\"id\":123},"
                          "{\"id\":\"\"},{\"id\":\"Europe/London\"},"
                          "\"junk\",null]"), "plant drifted");
        ClockBackend b;
        expect(b.zones() == QStringList{"Europe/London"},
               "drifted zone ids dropped/deduped");
    } else if (!std::strcmp(phase, "oversize")) {
        QByteArray big = "[{\"id\":\"Europe/London\"},{\"id\":\"";
        big += QByteArray(5 * 1024 * 1024, 'A');
        big += "\"}]";
        expect(writeZones(big), "plant oversize");
        ClockBackend b;
        expect(b.zones().isEmpty(), "oversize store refused, no zones");
        expect(!QFile::exists(zonesPath()) && corruptAsideExists(),
               "oversize regular file moved aside, not destroyed");
    } else if (!std::strcmp(phase, "corrupt")) {
        expect(writeZones("not json {"), "plant corrupt");
        ClockBackend b;
        expect(b.zones().isEmpty(), "corrupt store loads empty");
        expect(!QFile::exists(zonesPath()) && corruptAsideExists(),
               "corrupt regular file moved aside (existing behaviour)");
    } else if (!std::strcmp(phase, "fifo")) {
        expect(::mkfifo(zonesPath().toUtf8().constData(), 0600) == 0,
               "plant fifo");
        ClockBackend b; // red: QFile open blocks here forever
        expect(b.zones().isEmpty(), "fifo store refused promptly");
        struct stat st {};
        expect(::lstat(zonesPath().toUtf8().constData(), &st) == 0
                   && S_ISFIFO(st.st_mode),
               "fifo left exactly in place");
    } else if (!std::strcmp(phase, "zero")) {
        expect(::symlink("/dev/zero", zonesPath().toUtf8().constData()) == 0,
               "plant /dev/zero symlink");
        ClockBackend b; // red: readAll() streams forever
        expect(b.zones().isEmpty(), "/dev/zero symlink refused promptly");
        expect(QFileInfo(zonesPath()).isSymLink(),
               "symlink left exactly in place");
    } else if (!std::strcmp(phase, "missing")) {
        ClockBackend b;
        expect(b.zones().isEmpty(), "missing store loads empty (first run)");
    } else {
        std::printf("FAIL unknown phase %s\n", phase);
        return 2;
    }
    std::printf("%s phase=%s\n", failures ? "FAILURES" : "ALL PASS", phase);
    return failures ? 1 : 0;
}
