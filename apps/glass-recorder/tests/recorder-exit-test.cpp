// Backend harness (batch57): recorder helper exit honesty.
// pw-record/arecord run until the user presses stop, so ANY
// spontaneous exit is a failure the UI must name -- a recorder
// that dies mid-memo (mic unplugged, audio server down) after
// writing a partial WAV must not look like a finished memo,
// a crash must not be misreported as "failed to start", and a
// recorder that ignores SIGTERM must not be reported stopped
// while it still holds the microphone (nor block the next
// recording forever). Run via tests/run-recorder-exit-test.sh.
#include "backend.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QThread>
#include <csignal>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static int checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static bool writeFile(const QString& path, const QString& text) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(text.toUtf8()) >= 0;
}
static QString readFile(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly)
        ? QString::fromUtf8(f.readAll()) : QString();
}
static void pump(int ms) {
    for (int i = 0; i < ms / 10; ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
}
static bool waitUntilRecording(RecorderBackend& rec, bool want,
                               int timeoutMs = 5000) {
    for (int i = 0; i < timeoutMs / 10; ++i) {
        if (rec.recording() == want) return true;
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
    return rec.recording() == want;
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-recorder-exit-test"));
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString root = tmp.path();
    const QString fakeBin = root + "/fakebin";
    QDir().mkpath(fakeBin);
    const QString modeFile = root + "/mode";
    const QString pidFile = root + "/pid";
    qputenv("GLASS_RECORDER_FAKE_MODE_FILE", modeFile.toLocal8Bit());
    qputenv("GLASS_RECORDER_FAKE_PID_FILE", pidFile.toLocal8Bit());
    qputenv("GLASS_RECORDER_TEST_HARNESS", "1");
    qputenv("GLASS_RECORDER_TEST_STOP_MS", "300");
    qputenv("PATH", (fakeBin + ":/usr/bin:/bin").toLocal8Bit());

    // Fake pw-record: last arg is the WAV path. Mode decides how
    // it ends. "big" = >44-byte partial WAV, "small" = header only.
    const QString script =
        "#!/bin/sh\n"
        "echo $$ > \"$GLASS_RECORDER_FAKE_PID_FILE\"\n"
        "mode=$(cat \"$GLASS_RECORDER_FAKE_MODE_FILE\")\n"
        "for last; do :; done\n"
        "case \"$mode\" in\n"
        "  *small*) printf 'RIFF' > \"$last\" ;;\n"
        "  *) printf 'fakewavfakewavfakewavfakewavfakewav"
        "fakewavfakewavfakewav' > \"$last\" ;;\n"
        "esac\n"
        "case \"$mode\" in\n"
        "  die-nonzero*) exit 3 ;;\n"
        "  die-clean*) exit 0 ;;\n"
        "  crash*) kill -SEGV $$ ;;\n"
        "  ignore-term*) trap '' TERM; while :; do sleep 1; done ;;\n"
        "  *) exec sleep 30 ;;\n"
        "esac\n";
    const QString fake = fakeBin + "/pw-record";
    writeFile(fake, script);
    ::chmod(QFile::encodeName(fake).constData(), 0755);

    int scenario = 0;
    auto runScenario = [&](const QString& mode) {
        ++scenario;
        const QString home = root + "/home" + QString::number(scenario);
        QDir().mkpath(home);
        qputenv("HOME", home.toLocal8Bit());
        writeFile(modeFile, mode);
        QFile::remove(pidFile);
        auto* rec = new RecorderBackend;
        rec->startRecording();
        return rec;
    };

    {   // Dies nonzero after a partial WAV: must name the failure,
        // not present the truncated memo as a clean recording.
        RecorderBackend* rec = runScenario("die-nonzero-big");
        check(waitUntilRecording(*rec, false),
              "nonzero-big: recording state clears");
        pump(200);
        check(rec->error().contains(QStringLiteral("stopped unexpectedly"))
                  && rec->error().contains(QStringLiteral("exit 3")),
              "nonzero-big: honest error names exit 3, got: "
                  + rec->error());
        check(rec->recordings().size() == 1,
              "nonzero-big: partial memo still listed");
        delete rec;
    }
    {   // Clean spontaneous exit: recorder should run until stop.
        RecorderBackend* rec = runScenario("die-clean-big");
        check(waitUntilRecording(*rec, false),
              "clean-big: recording state clears");
        pump(200);
        check(rec->error().contains(QStringLiteral("stopped")),
              "clean-big: spontaneous stop is reported, got: "
                  + rec->error());
        delete rec;
    }
    {   // Crash after partial WAV: crash wording, never the
        // misleading "failed to start" from errorOccurred.
        RecorderBackend* rec = runScenario("crash-big");
        check(waitUntilRecording(*rec, false),
              "crash-big: recording state clears");
        pump(200);
        check(!rec->error().contains(QStringLiteral("failed to start")),
              "crash-big: not misreported as failed to start, got: "
                  + rec->error());
        check(rec->error().contains(QStringLiteral("Recorder crashed"))
                  || rec->error().contains(
                         QStringLiteral("stopped unexpectedly")),
              "crash-big: honest crash error, got: " + rec->error());
        delete rec;
    }
    {   // Control: nonzero with no audio was already honest.
        RecorderBackend* rec = runScenario("die-nonzero-small");
        check(waitUntilRecording(*rec, false),
              "nonzero-small: recording state clears");
        pump(200);
        check(rec->error().contains(QStringLiteral("no audio")),
              "nonzero-small: no-audio error kept, got: "
                  + rec->error());
        delete rec;
    }
    {   // Control: normal user stop stays silent success.
        RecorderBackend* rec = runScenario("normal");
        pump(300);
        check(rec->recording(), "normal: recording runs");
        rec->stopRecording();
        check(waitUntilRecording(*rec, false),
              "normal: user stop clears recording");
        pump(200);
        check(rec->error().isEmpty(),
              "normal: user stop has no error, got: " + rec->error());
        check(rec->recordings().size() == 1,
              "normal: memo listed after stop");
        delete rec;
    }
    {   // Ignores SIGTERM: UI must not claim stopped while the
        // process still holds the mic; escalation must end it,
        // and a user stop must not surface as a crash error.
        RecorderBackend* rec = runScenario("ignore-term");
        pump(300);
        check(rec->recording(), "ignore-term: recording runs");
        rec->stopRecording();
        pump(100);
        check(rec->recording(),
              "ignore-term: still recording until process exits");
        check(waitUntilRecording(*rec, false),
              "ignore-term: escalation ends the recording");
        pump(200);
        check(rec->error().isEmpty(),
              "ignore-term: forced user stop has no error, got: "
                  + rec->error());
        const pid_t pid = readFile(pidFile).trimmed().toInt();
        check(pid > 0 && ::kill(pid, 0) != 0,
              "ignore-term: recorder process is really gone");
        if (pid > 0) ::kill(pid, SIGKILL); // harness cleanup
        delete rec;
    }
    {   // Same-second collision (batch58): a memo already named
        // for this second must never be overwritten by the next
        // recording -- pw-record truncates its target silently.
        ++scenario;
        const QString home = root + "/home" + QString::number(scenario);
        const QString folder = home + "/Recordings";
        QDir().mkpath(folder);
        QStringList seeded;
        for (int s = 0; s < 3; ++s) {
            const QString name = QStringLiteral("Memo ")
                + QDateTime::currentDateTime().addSecs(s)
                      .toString(QStringLiteral("yyyy-MM-dd HH.mm.ss"))
                + QStringLiteral(".wav");
            seeded << folder + "/" + name;
            writeFile(seeded.last(), "sentinel-" + QString::number(s));
        }
        qputenv("HOME", home.toLocal8Bit());
        writeFile(modeFile, "normal");
        QFile::remove(pidFile);
        auto* rec = new RecorderBackend;
        rec->startRecording();
        pump(300);
        rec->stopRecording();
        check(waitUntilRecording(*rec, false),
              "collision: recording stops");
        pump(200);
        bool intact = true;
        for (int s = 0; s < 3; ++s)
            intact = intact
                && readFile(seeded.at(s))
                       == "sentinel-" + QString::number(s);
        check(intact, "collision: existing same-second memo not overwritten");
        const QStringList wavs = QDir(folder).entryList(
            {QStringLiteral("*.wav")}, QDir::Files);
        check(wavs.size() == 4,
              "collision: new memo is a fourth file, got: "
                  + wavs.join(", "));
        check(wavs.join(", ").contains(QStringLiteral(" (2).wav")),
              "collision: new memo uses Finder-style (2) suffix, got: "
                  + wavs.join(", "));
        delete rec;
    }
    {   // Recordings folder cannot be created (a file sits in
        // its place): honest error, tool never spawned, no fake
        // recording state (batch58).
        ++scenario;
        const QString home = root + "/home" + QString::number(scenario);
        QDir().mkpath(home);
        writeFile(home + "/Recordings", "not a folder");
        qputenv("HOME", home.toLocal8Bit());
        writeFile(modeFile, "normal");
        QFile::remove(pidFile);
        auto* rec = new RecorderBackend;
        rec->startRecording();
        pump(300);
        check(!rec->recording(),
              "mkpath: not recording when folder cannot be created");
        check(rec->error().contains(QStringLiteral("recordings folder")),
              "mkpath: honest folder error, got: " + rec->error());
        check(!QFile::exists(pidFile),
              "mkpath: recorder tool never spawned");
        delete rec;
    }
    {   // Deleting the in-progress memo (listed after a refresh
        // mid-recording) must be refused, and a later successful
        // delete must clear the stale error (batch58).
        RecorderBackend* rec = runScenario("normal");
        pump(300);
        check(rec->recording(), "delete-live: recording runs");
        rec->refresh();
        check(rec->recordings().size() == 1,
              "delete-live: in-progress memo listed after refresh");
        const QString path = rec->recordings().isEmpty()
            ? QString()
            : rec->recordings().first().toMap()
                  .value(QStringLiteral("path")).toString();
        rec->removeRecording(path);
        check(QFile::exists(path),
              "delete-live: in-progress file not deleted");
        check(rec->error().contains(QStringLiteral("still in progress")),
              "delete-live: refusal is named, got: " + rec->error());
        check(rec->recording(), "delete-live: still recording");
        rec->stopRecording();
        check(waitUntilRecording(*rec, false),
              "delete-live: user stop clears recording");
        pump(200);
        rec->removeRecording(rec->folder() + "/Memo gone.wav");
        check(!rec->error().isEmpty(),
              "delete-live: deleting a missing file errors");
        rec->removeRecording(path);
        check(!QFile::exists(path),
              "delete-live: finished memo deletes");
        check(rec->error().isEmpty(),
              "delete-live: successful delete clears stale error, got: "
                  + rec->error());
        delete rec;
    }
    {   // Control: unstartable tool is an honest start failure.
        writeFile(fake, "#!/nonexistent/interp\n");
        ::chmod(QFile::encodeName(fake).constData(), 0755);
        RecorderBackend* rec = runScenario("normal");
        check(waitUntilRecording(*rec, false),
              "failedtostart: recording state clears");
        pump(200);
        check(rec->error().contains(QStringLiteral("failed to start")),
              "failedtostart: honest error, got: " + rec->error());
        delete rec;
    }

    std::printf("%d checks, %d failure(s)\n", checks, failures);
    return failures ? 1 : 0;
}
