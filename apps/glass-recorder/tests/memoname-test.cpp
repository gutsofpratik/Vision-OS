// Backend batch838: a dangling symlink planted at the predictable
// "Memo yyyy-MM-dd HH.mm.ss.wav" name must count as taken, like a
// real file, so recording takes the next " (2)"/" (3)" name.
// NewOnly reservation already refused to write through the link,
// but the taken-name check used QFileInfo::exists(), which
// follows links: a dangling link read as free, so startRecording
// reported "Could not create a recording" and recorded nothing
// instead of skipping to the next name (Calendar batch321 twin,
// Recorder surface). Normal recording unchanged; link target is
// never created.
#include "backend.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QThread>
#include <cstdio>
#include <sys/stat.h>

static int failures = 0;
static int checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    std::fflush(stdout);
    if (!ok) ++failures;
}
static bool writeFile(const QString& path, const QString& text) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(text.toUtf8()) >= 0;
}
static void pump(int ms) {
    for (int i = 0; i < ms / 10; ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-recorder-memoname-test"));
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString root = tmp.path();
    const QString fakeBin = root + QStringLiteral("/fakebin");
    QDir().mkpath(fakeBin);
    qputenv("GLASS_RECORDER_TEST_HARNESS", "1");
    qputenv("GLASS_RECORDER_TEST_STOP_MS", "300");
    qputenv("PATH", (fakeBin + QStringLiteral(":/usr/bin:/bin")).toLocal8Bit());
    const QString fake = fakeBin + QStringLiteral("/pw-record");
    writeFile(fake, QStringLiteral(
        "#!/bin/sh\n"
        "for last; do :; done\n"
        "printf 'fakewavfakewavfakewavfakewavfakewavfakewavfakewav' > \"$last\"\n"
        "exec sleep 30\n"));
    ::chmod(QFile::encodeName(fake).constData(), 0755);

    // Planted dangling links at the base and " (2)" names for
    // every second startRecording could pick.
    {
        const QString home = root + QStringLiteral("/home-planted");
        const QString folder = home + QStringLiteral("/Recordings");
        QDir().mkpath(folder);
        qputenv("HOME", home.toLocal8Bit());
        const QString target = root + QStringLiteral("/outside-target.wav");
        const QDateTime now = QDateTime::currentDateTime();
        for (int s = -1; s <= 3; ++s) {
            const QString base = folder + QStringLiteral("/Memo ")
                + now.addSecs(s).toString(
                      QStringLiteral("yyyy-MM-dd HH.mm.ss"));
            QFile::link(target, base + QStringLiteral(".wav"));
            QFile::link(target, base + QStringLiteral(" (2).wav"));
        }
        RecorderBackend rec;
        rec.startRecording();
        pump(500);
        check(rec.recording(),
              QStringLiteral("dangling-link memo names: recording starts, error: ")
                  + rec.error());
        check(rec.error().isEmpty(),
              QStringLiteral("dangling-link memo names: no create error, got: ")
                  + rec.error());
        const QStringList made = QDir(folder).entryList(
            {QStringLiteral("Memo * (3).wav")}, QDir::Files);
        check(made.size() == 1,
              QStringLiteral("recording lands at next free (3) name, found %1")
                  .arg(made.size()));
        check(!QFileInfo::exists(target),
              QStringLiteral("dangling-link target never created"));
        rec.stopRecording();
        pump(800);
        check(!rec.recording(),
              QStringLiteral("user stop still stops the recording"));
    }

    // Normal case: no plants, base name is used.
    {
        const QString home = root + QStringLiteral("/home-normal");
        QDir().mkpath(home);
        qputenv("HOME", home.toLocal8Bit());
        RecorderBackend rec;
        rec.startRecording();
        pump(500);
        check(rec.recording() && rec.error().isEmpty(),
              QStringLiteral("normal recording starts, error: ") + rec.error());
        const QStringList made = QDir(home + QStringLiteral("/Recordings"))
            .entryList({QStringLiteral("Memo *.wav")}, QDir::Files);
        check(made.size() == 1
                  && !made.first().contains(QStringLiteral(" (")),
              QStringLiteral("normal recording uses the base memo name"));
        rec.stopRecording();
        pump(800);
    }

    if (failures) std::printf("%d/%d FAIL\n", failures, checks);
    else std::printf("ALL PASS %d/%d\n", checks, checks);
    return failures ? 1 : 0;
}
