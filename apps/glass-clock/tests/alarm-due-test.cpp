// Harness for the in-app alarm due check (GlassAlarm::dueAlarmIds):
// a near-term alarm fires in its minute, two alarms in the same
// minute both fire, fired/disabled/wrong-day alarms do not.
#include "alarmstore.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

static int checks = 0, failures = 0;
static void expect(bool cond, const char* what) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", what); }
}
static QVariantMap alarm(const char* id, const char* time, bool enabled,
                         const char* days) {
    return {{QStringLiteral("id"), QString::fromLatin1(id)},
            {QStringLiteral("time"), QString::fromLatin1(time)},
            {QStringLiteral("label"), QString()},
            {QStringLiteral("enabled"), enabled},
            {QStringLiteral("days"), QString::fromLatin1(days)}};
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    // Wednesday 2026-12-23 07:30:15 local (weekday 3).
    const QDateTime now(QDate(2026, 12, 23), QTime(7, 30, 15));
    expect(now.date().dayOfWeek() == 3, "fixture is Wednesday");

    const QVariantList alarms = {
        alarm("a", "07:30", true, ""),        // due, every day
        alarm("b", "07:30", true, "3"),       // due, Wednesdays
        alarm("c", "07:30", false, ""),       // disabled
        alarm("d", "07:30", true, "1,2"),     // wrong day
        alarm("e", "07:31", true, ""),        // next minute
        alarm("f", "07:29", true, "never"),   // past minute
        alarm("g", "07:30", true, "never"),   // one-time, due
    };
    const QStringList due = GlassAlarm::dueAlarmIds(alarms, now, {});
    expect(due == QStringList({QStringLiteral("a"), QStringLiteral("b"),
                               QStringLiteral("g")}),
           "all due alarms this minute fire, incl. two+ same minute");

    // Already fired this minute: not again; the rest still fire.
    const QSet<QString> fired = {QStringLiteral("a@2026-12-23 07:30")};
    expect(GlassAlarm::dueAlarmIds(alarms, now, fired)
               == QStringList({QStringLiteral("b"), QStringLiteral("g")}),
           "fired alarm does not re-fire, others still do");

    // A minute later nothing from 07:30 is due; 07:31 is.
    expect(GlassAlarm::dueAlarmIds(alarms, now.addSecs(60), {})
               == QStringList({QStringLiteral("e")}),
           "next minute only its own alarm");

    // Near-term: alarm set for the current minute fires immediately
    // on the next 1 s tick (the QML alarm timer's cadence).
    const QDateTime soon = QDateTime::currentDateTime();
    const QVariantList nearTerm = {
        alarm("n", qPrintable(soon.toString(QStringLiteral("HH:mm"))),
              true, "")};
    expect(GlassAlarm::dueAlarmIds(nearTerm, soon, {})
               == QStringList({QStringLiteral("n")}),
           "near-term alarm due now");

    // Stored-state coercion (backend328): the writer only stores a
    // real bool for enabled, and glass-alarmd reads it strictly
    // (QJsonValue::toBool). A hand-edited / foreign alarms.json
    // with enabled "true"/1/"1"/2 must not read as on in the app
    // (toggle, nextAlarm, in-app due check) while the daemon
    // reads it off and never rings with Clock closed.
    QVariantList coerced;
    const QVariant wrong[] = {QStringLiteral("true"), 1,
                              QStringLiteral("1"), 2, true, false,
                              QStringLiteral("false"), 0};
    const char* wrongIds[] = {"s1", "n1", "s2", "n2",
                              "real-on", "real-off", "s3", "n0"};
    for (int i = 0; i < 8; ++i) {
        QVariantMap m = alarm(wrongIds[i], "07:30", false, "");
        m[QStringLiteral("enabled")] = wrong[i];
        coerced << m;
    }
    expect(GlassAlarm::dueAlarmIds(coerced, now, {})
               == QStringList({QStringLiteral("real-on")}),
           "only real-bool enabled is due, wrong-typed reads off");

    // App/daemon agreement on the same stored file: loadAlarms
    // (daemon) and the app-side normalization must agree row by
    // row, extra fields preserved, canonical bool persisted.
    QTemporaryDir tmp;
    expect(tmp.isValid(), "temp dir for stored alarms");
    const QString path = tmp.path() + QStringLiteral("/alarms.json");
    QFile seed(path);
    expect(seed.open(QIODevice::WriteOnly | QIODevice::Truncate),
           "seed alarms.json written");
    seed.write(R"([
      {"id":"s1","time":"07:30","label":"str","enabled":"true","days":"","extra":9},
      {"id":"n1","time":"07:30","label":"num","enabled":1,"days":""},
      {"id":"real-on","time":"07:30","label":"on","enabled":true,"days":""},
      {"id":"real-off","time":"07:30","label":"off","enabled":false,"days":""}
    ])");
    seed.close();
    QList<GlassAlarm::Alarm> daemon;
    expect(GlassAlarm::loadAlarms(path, daemon) && daemon.size() == 4,
           "daemon loads stored alarms");
    QFile raw(path);
    raw.open(QIODevice::ReadOnly);
    const QVariantList stored = QJsonDocument::fromJson(raw.readAll())
                                    .array().toVariantList();
    const QVariantList normalized =
        GlassAlarm::normalizeStoredAlarms(stored);
    bool agree = normalized.size() == daemon.size();
    for (int i = 0; agree && i < daemon.size(); ++i) {
        const QVariant en = normalized.at(i).toMap()
                                .value(QStringLiteral("enabled"));
        agree = en.metaType().id() == QMetaType::Bool
            && en.toBool() == daemon.at(i).enabled;
    }
    expect(agree, "app normalization agrees with daemon enabled");
    expect(normalized.at(0).toMap().value(QStringLiteral("extra")).toInt()
               == 9,
           "unknown extra field preserved");
    expect(GlassAlarm::dueAlarmIds(normalized, now, {})
               == QStringList({QStringLiteral("real-on")}),
           "normalized stored alarms due only when real-on");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
