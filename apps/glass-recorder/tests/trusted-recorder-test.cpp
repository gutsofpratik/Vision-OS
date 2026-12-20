// Backend harness (security batch45): pw-record/arecord are
// never PATH-resolved. A temp-dir shadow first on PATH must
// never run (it could fake a recording, or really capture the
// microphone itself and keep it); absent from trusted dirs =
// honest unavailable. The temp fake runs only under
// GLASS_RECORDER_TEST_HARNESS=1, and even then with a fixed
// trusted PATH and loader hooks stripped. Run via
// tests/run-trusted-recorder-test.sh.
#include "backend.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QThread>
#include <cstdio>
#include <sys/stat.h>

static int failures = 0;
static void check(bool ok, const QString& what) {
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
static bool waitFor(const QString& path) {
    for (int i = 0; i < 300 && !QFileInfo::exists(path); ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
    return QFileInfo::exists(path);
}
static void settle() {
    for (int i = 0; i < 50; ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-recorder-test"));
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString root = tmp.path();
    qputenv("HOME", (root + "/home").toLocal8Bit());
    qputenv("XDG_CONFIG_HOME", (root + "/config").toLocal8Bit());
    QDir().mkpath(root + "/home");

    const QString fakeBin = root + "/fakebin";
    QDir().mkpath(fakeBin);
    const QString marker = root + "/shadow-ran";
    qputenv("GLASS_SHADOW_MARKER", marker.toLocal8Bit());
    // Last argument is the WAV path for both pw-record and
    // arecord (-f cd <path>); write >44 bytes so a run that
    // does happen looks like a real recording, then stay
    // alive like a recorder until terminated.
    const QString script =
        "#!/bin/sh\n"
        "echo \"$0\" >> \"$GLASS_SHADOW_MARKER\"\n"
        "env > \"$GLASS_SHADOW_MARKER.env\"\n"
        "for last; do :; done\n"
        "printf 'fakewavfakewavfakewavfakewavfakewavfakewav"
        "fakewavfakewav' > \"$last\"\n"
        "exec sleep 30\n";
    for (const QString& name :
         {QStringLiteral("pw-record"), QStringLiteral("arecord")}) {
        const QString fake = fakeBin + "/" + name;
        writeFile(fake, script);
        ::chmod(QFile::encodeName(fake).constData(), 0755);
    }
    // Shadows first on PATH; loader hook planted for the child.
    qputenv("PATH", (fakeBin + ":/usr/bin:/bin").toLocal8Bit());
    qputenv("LD_PRELOAD", "/tmp/evil.so");
    qunsetenv("GLASS_RECORDER_TEST_HARNESS");

    {
        RecorderBackend rec;
        // A trusted recorder may exist on the harness image;
        // the shadow checks below must hold either way.
        // Without one, shadows alone must not count as a tool.
        const bool trustedPresent =
            QFileInfo("/usr/bin/pw-record").isExecutable()
            || QFileInfo("/usr/local/bin/pw-record").isExecutable()
            || QFileInfo("/usr/bin/arecord").isExecutable()
            || QFileInfo("/usr/local/bin/arecord").isExecutable();
        check(!rec.tool().startsWith(fakeBin),
              "tool is never the PATH shadow");
        if (!trustedPresent) {
            check(rec.tool().isEmpty(),
                  "shadow-only recorder is not available");
            rec.startRecording();
            settle();
            check(!rec.recording(),
                  "shadow-only recorder does not record");
            check(rec.error().contains(
                      QStringLiteral("No recorder found")),
                  "absent trusted recorder refuses honestly");
            check(!QFileInfo::exists(marker),
                  "PATH shadow pw-record/arecord never runs");
        }
    }

    // Explicit harness opt-in: the temp fake may run, but with
    // a fixed trusted PATH and no loader hooks.
    qputenv("GLASS_RECORDER_TEST_HARNESS", "1");
    {
        RecorderBackend rec;
        check(rec.tool().endsWith(QStringLiteral("/pw-record")),
              "harness fake pw-record counts as the tool");
        rec.startRecording();
        check(waitFor(marker), "harness fake pw-record ran");
        rec.stopRecording();
        settle();
        const QString env = readFile(marker + ".env");
        check(env.contains(QStringLiteral(
                  "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
                  "/usr/bin:/sbin:/bin\n")),
              "child PATH is the fixed trusted PATH");
        check(!env.contains(QStringLiteral("LD_PRELOAD")),
              "LD_PRELOAD stripped from child env");
        check(!env.contains(fakeBin),
              "shadow dir nowhere in child env PATH");
    }

    // arecord fallback: same rules when pw-record is absent.
    QFile::remove(fakeBin + "/pw-record");
    QFile::remove(marker);
    {
        RecorderBackend rec;
        check(rec.tool().endsWith(QStringLiteral("/arecord")),
              "harness fake arecord is the fallback tool");
        rec.startRecording();
        check(waitFor(marker), "harness fake arecord ran");
        rec.stopRecording();
        settle();
    }
    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
