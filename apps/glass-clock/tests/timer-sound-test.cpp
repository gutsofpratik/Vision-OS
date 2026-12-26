// Harness for timer-sound tone mapping + resolution (alarmstore.h).
// Usage: timer-sound-test <sounds-dir>   (the app's bundled sounds/)
#include "alarmstore.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <cstdio>
#include <cstdlib>

static int checks = 0, failures = 0;
static void expectTone(const QString& stored, const QString& want) {
    ++checks;
    const QString got = GlassAlarm::timerSoundTone(stored);
    if (got != want) {
        ++failures;
        std::printf("FAIL timerSoundTone(%s) = %s, want %s\n",
                    qPrintable(stored), qPrintable(got), qPrintable(want));
    }
}
static void expect(bool cond, const char* what) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", what); }
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (argc < 2) { std::printf("usage: %s <sounds-dir>\n", argv[0]); return 2; }

    // Canonical values pass through.
    expectTone(QStringLiteral("glass-dawn"), QStringLiteral("glass-dawn"));
    expectTone(QStringLiteral("glass-chime"), QStringLiteral("glass-chime"));
    expectTone(QStringLiteral("glass-pulse"), QStringLiteral("glass-pulse"));
    expectTone(QStringLiteral("none"), QStringLiteral("none"));
    // Legacy display strings keep the user's pick.
    expectTone(QStringLiteral("Radial (Default)"), QStringLiteral("glass-dawn"));
    expectTone(QStringLiteral("Chime"), QStringLiteral("glass-chime"));
    expectTone(QStringLiteral("Bell"), QStringLiteral("glass-pulse"));
    expectTone(QStringLiteral("None"), QStringLiteral("none"));
    // Whitespace tolerated; unknown/empty/traversal fall back, never a path.
    expectTone(QStringLiteral("  glass-chime "), QStringLiteral("glass-chime"));
    expectTone(QString(), QStringLiteral("glass-dawn"));
    expectTone(QStringLiteral("../../etc/passwd"), QStringLiteral("glass-dawn"));
    expectTone(QStringLiteral("glass-dawn.wav"), QStringLiteral("glass-dawn"));

    expect(GlassAlarm::isKnownTimerSound(QStringLiteral("Bell")), "known: Bell");
    expect(GlassAlarm::isKnownTimerSound(QStringLiteral("none")), "known: none");
    expect(!GlassAlarm::isKnownTimerSound(QStringLiteral("Radial")), "unknown: Radial");
    expect(!GlassAlarm::isKnownTimerSound(QString()), "unknown: empty");

    // Resolution against the real bundled tones (copied to a temp
    // dir by the runner: the env override is a harness+temp
    // fixture only, security batch521).
    qputenv("GLASS_CLOCK_TEST_HARNESS", "1");
    qputenv("GLASS_ALARM_SOUND_DIR", argv[1]);
    qunsetenv("GLASS_ALARM_SOUND");
    for (const QString& tone : GlassAlarm::bundledAlarmSounds()) {
        GlassAlarm::AlarmSettings s;
        s.soundName = tone;
        bool silent = true;
        const QString file = GlassAlarm::resolveAlarmSoundFile(s, &silent);
        expect(!silent && file.endsWith(tone + QStringLiteral(".wav"))
                   && QFileInfo::exists(file),
               qPrintable(QStringLiteral("resolves ") + tone));
    }
    {   // "none" is intentionally silent, not a missing file.
        GlassAlarm::AlarmSettings s;
        s.soundName = QStringLiteral("none");
        bool silent = false;
        expect(GlassAlarm::resolveAlarmSoundFile(s, &silent).isEmpty() && silent,
               "none is silent");
    }

    // Player command: volume applied where supported; players are
    // trusted-dir only (batch53), so an empty PATH still finds a
    // trusted player or honestly reports none, never invents one.
    const auto cmd = GlassAlarm::soundPlayerCommand(
        QStringLiteral("/x/glass-dawn.wav"), 80);
    if (!cmd.program.isEmpty()) {
        expect(cmd.args.last() == QStringLiteral("/x/glass-dawn.wav"),
               "player args end with the file");
        if (cmd.name == QStringLiteral("paplay"))
            expect(cmd.args.first() == QStringLiteral("--volume=52428"),
                   "paplay volume scaled to 0..65536");
    }
    const QByteArray path = qgetenv("PATH");
    qputenv("PATH", "/nonexistent-glass-clock-test");
    qunsetenv("GLASS_CLOCK_TEST_HARNESS");
    const QString emptyPathProgram =
        GlassAlarm::soundPlayerCommand(QStringLiteral("/x/a.wav"), 80)
            .program;
    expect(emptyPathProgram.isEmpty()
               || GlassAlarm::clockExeIsTrusted(emptyPathProgram),
           "empty PATH: trusted player or honest absence");
    qputenv("PATH", path);

    // batch521 env gate: without the harness opt-in the data /
    // alarms / sound overrides are ignored (production paths);
    // with it, temp fixtures are honoured and symlink escapes /
    // non-temp paths refused.
    {
        QTemporaryDir td;
        expect(td.isValid(), "batch521 temp dir");
        const QString spoof = td.path() + QStringLiteral("/spoof");
        QDir().mkpath(spoof);
        QFile(spoof + QStringLiteral("/evil.wav")).open(QIODevice::WriteOnly);
        qputenv("GLASS_CLOCK_DATA_DIR", spoof.toLocal8Bit());
        qputenv("GLASS_ALARMS_FILE",
                (spoof + QStringLiteral("/victim.json")).toLocal8Bit());
        qputenv("GLASS_ALARM_SOUND",
                (spoof + QStringLiteral("/evil.wav")).toLocal8Bit());
        qputenv("GLASS_ALARM_SOUND_DIR", spoof.toLocal8Bit());
        qunsetenv("GLASS_CLOCK_TEST_HARNESS");
        expect(GlassAlarm::dataDir() != spoof
                   && GlassAlarm::dataDir().endsWith(
                       QStringLiteral("/GlassOS/glass-clock")),
               "batch521 no-harness data dir ignored");
        expect(!GlassAlarm::alarmsPath().startsWith(spoof),
               "batch521 no-harness alarms file ignored");
        GlassAlarm::AlarmSettings s;
        expect(GlassAlarm::resolveAlarmSoundFile(s)
                   != spoof + QStringLiteral("/evil.wav"),
               "batch521 no-harness alarm sound ignored");
        expect(!GlassAlarm::alarmSoundDirs().contains(spoof),
               "batch521 no-harness sound dir ignored");
        qputenv("GLASS_CLOCK_TEST_HARNESS", "1");
        expect(GlassAlarm::dataDir() == spoof,
               "batch521 harness temp data dir honoured");
        expect(GlassAlarm::alarmsPath()
                   == spoof + QStringLiteral("/victim.json"),
               "batch521 harness temp alarms file honoured");
        expect(GlassAlarm::resolveAlarmSoundFile(s)
                   == spoof + QStringLiteral("/evil.wav"),
               "batch521 harness temp alarm sound honoured");
        const QString fresh = td.path() + QStringLiteral("/not-yet/data");
        qputenv("GLASS_CLOCK_DATA_DIR", fresh.toLocal8Bit());
        expect(GlassAlarm::dataDir() == fresh,
               "batch521 harness not-yet-created temp honoured");
        qunsetenv("GLASS_ALARMS_FILE");  // else dataDir derives from it
        const QString link = td.path() + QStringLiteral("/escape");
        QFile::link(QDir::homePath(), link);
        qputenv("GLASS_CLOCK_DATA_DIR",
                (link + QStringLiteral("/data")).toLocal8Bit());
        expect(GlassAlarm::dataDir() != link + QStringLiteral("/data")
                   && GlassAlarm::dataDir().endsWith(
                       QStringLiteral("/GlassOS/glass-clock")),
               "batch521 symlink escape refused");
        qputenv("GLASS_CLOCK_DATA_DIR", "/etc/glass-clock-spoof");
        expect(GlassAlarm::dataDir().endsWith(
                   QStringLiteral("/GlassOS/glass-clock")),
               "batch521 non-temp refused");
        qunsetenv("GLASS_CLOCK_DATA_DIR");
        qunsetenv("GLASS_ALARMS_FILE");
        qunsetenv("GLASS_ALARM_SOUND");
        qunsetenv("GLASS_ALARM_SOUND_DIR");
        qunsetenv("GLASS_CLOCK_TEST_HARNESS");
    }

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
