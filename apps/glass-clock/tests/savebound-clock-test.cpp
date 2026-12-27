// Backend batch1158 (clock1158): loadList refuses a Clock
// store past 4 MiB whole (batch396, moved aside as
// .corrupt-*), but addAlarm/editAlarm had no intake bound and
// saveList wrote unbounded with an unchecked write -- one
// pasted 5 MiB alarm label saved "successfully" into a store
// the loader then refused, taking every existing alarm with
// it on the next launch. Never persist a store the loader
// refuses: the oversize add/edit is refused before mutating,
// the previous store stays byte-exact, and existing alarms
// still load afterwards.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    std::fflush(stdout);
    if (!ok) ++failures;
}
static QString dataDir() {
    return QString::fromLocal8Bit(qgetenv("GLASS_CLOCK_DATA_DIR"));
}
static QByteArray readAll(const QString& p) {
    QFile f(p);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QDir().mkpath(dataDir());
    const QString alarmsPath = dataDir() + QStringLiteral("/alarms.json");
    const QString huge(5 * 1024 * 1024, QLatin1Char('x'));

    QString keepId;
    QByteArray before;
    {
        ClockBackend clock;
        clock.addAlarm(QStringLiteral("07:30"),
                       QStringLiteral("Keep me"), QString());
        check(clock.alarms().size() == 1,
              QStringLiteral("batch1158 normal alarm added"));
        check(clock.error().isEmpty(),
              QStringLiteral("batch1158 normal alarm no error"));
        if (clock.alarms().size() == 1)
            keepId = clock.alarms().first().toMap()
                         .value(QStringLiteral("id")).toString();
        before = readAll(alarmsPath);
        check(!before.isEmpty() && before.size() <= 4 * 1024 * 1024,
              QStringLiteral("batch1158 normal store within bound"));

        clock.addAlarm(QStringLiteral("08:00"), huge, QString());
        check(clock.alarms().size() == 1,
              QStringLiteral("batch1158 oversize add refused, no fake row"));
        check(clock.error().contains(QStringLiteral("4 MB")),
              QStringLiteral("batch1158 oversize add names the limit: ")
                  + clock.error());
        check(readAll(alarmsPath) == before,
              QStringLiteral("batch1158 oversize add leaves store byte-exact"));

        clock.editAlarm(keepId, QStringLiteral("07:30"), huge,
                        QString());
        check(clock.alarms().size() == 1
                  && clock.alarms().first().toMap()
                             .value(QStringLiteral("label")).toString()
                         == QStringLiteral("Keep me"),
              QStringLiteral("batch1158 oversize edit leaves original intact"));
        check(clock.error().contains(QStringLiteral("4 MB")),
              QStringLiteral("batch1158 oversize edit names the limit"));
        check(readAll(alarmsPath) == before,
              QStringLiteral("batch1158 oversize edit leaves store byte-exact"));
    }
    {
        ClockBackend clock;
        check(clock.alarms().size() == 1
                  && clock.alarms().first().toMap()
                             .value(QStringLiteral("label")).toString()
                         == QStringLiteral("Keep me"),
              QStringLiteral("batch1158 existing alarm survives relaunch"));
        check(QDir(dataDir())
                  .entryList({QStringLiteral("alarms.json.corrupt-*")},
                             QDir::Files)
                  .isEmpty(),
              QStringLiteral("batch1158 no corrupt-aside store after relaunch"));
        clock.addAlarm(QStringLiteral("09:15"),
                       QStringLiteral("Still works"), QString());
        check(clock.alarms().size() == 2 && clock.error().isEmpty(),
              QStringLiteral("batch1158 normal add still works after refusal"));
    }
    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
