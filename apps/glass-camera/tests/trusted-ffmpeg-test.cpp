// Backend harness (security batch44): ffmpeg is never
// PATH-resolved. A temp-dir shadow first on PATH must never run
// (it could fake a trim/effect export, or keep the user's video
// path it was handed); absent from trusted dirs = honest
// unavailable. The temp fake runs only under
// GLASS_CAMERA_TEST_HARNESS=1, and even then with a fixed
// trusted PATH and loader hooks stripped. Run via
// tests/run-trusted-ffmpeg-test.sh.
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
// Security batch68 (testing67 race): the fake redirection
// creates the record before printf flushes, so existence alone
// read an empty receipt under load. Wait for the complete
// record: trailing BASH_ENV line present and newline-ended.
static bool waitForRecord(const QString& path) {
    auto complete = [&] {
        const QString c = readFile(path);
        return c.contains("BASH_ENV=") && c.endsWith("\n");
    };
    for (int i = 0; i < 300 && !complete(); ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    return complete();
}
static bool waitIdle(CameraBackend& cam) {
    for (int i = 0; i < 500 && cam.exportActive(); ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
    return !cam.exportActive();
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-camera-test"));
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString root = tmp.path();
    qputenv("HOME", (root + "/home").toLocal8Bit());
    qputenv("XDG_CONFIG_HOME", (root + "/config").toLocal8Bit());
    QDir().mkpath(root + "/home");

    const QString video = root + "/clip.mp4";
    writeFile(video, QStringLiteral("not-a-real-video"));
    const QString fakeBin = root + "/fakebin";
    QDir().mkpath(fakeBin);
    const QString marker = root + "/shadow-ran";
    qputenv("GLASS_SHADOW_MARKER", marker.toLocal8Bit());
    const QString fake = fakeBin + "/ffmpeg";
    // Last argument is the partial output path in both the trim
    // and effect argument lists; write it so a run that does
    // happen looks like a successful export.
    writeFile(fake,
              "#!/bin/sh\n"
              "echo ran >> \"$GLASS_SHADOW_MARKER\"\n"
              "env > \"$GLASS_SHADOW_MARKER.env\"\n"
              "for last; do :; done\n"
              "printf 'fakevideo' > \"$last\"\n"
              "exit 0\n");
    ::chmod(QFile::encodeName(fake).constData(), 0755);
    // Shadow first on PATH; loader hook planted for the child.
    qputenv("PATH", (fakeBin + ":/usr/bin:/bin").toLocal8Bit());
    qputenv("LD_PRELOAD", "/tmp/evil.so");
    qunsetenv("GLASS_CAMERA_TEST_HARNESS");

    {
        CameraBackend cam;
        // A trusted ffmpeg may exist on the harness image; the
        // shadow checks below must hold either way. Without one,
        // a shadow alone must not count as available.
        const bool trustedPresent =
            QFileInfo("/usr/bin/ffmpeg").isExecutable()
            || QFileInfo("/usr/local/bin/ffmpeg").isExecutable();
        if (!trustedPresent)
            check(!cam.trimAvailable() && !cam.exportAvailable(),
                  "shadow-only ffmpeg is not available");
        cam.trimVideo(video, 0, 1000, 2000,
                      QStringLiteral("copy"));
        check(waitIdle(cam), "trim settles");
        check(!QFileInfo::exists(marker),
              "PATH shadow ffmpeg never runs (trim)");
        if (!trustedPresent)
            check(cam.status().contains(
                      QStringLiteral("not installed")),
                  "absent trusted ffmpeg refuses trim honestly");
        cam.exportVideoEffect(video, QStringLiteral("mono"), 2000);
        check(waitIdle(cam), "effect export settles");
        check(!QFileInfo::exists(marker),
              "PATH shadow ffmpeg never runs (effect)");
        if (!trustedPresent)
            check(cam.status().contains(
                      QStringLiteral("not installed")),
                  "absent trusted ffmpeg refuses effect honestly");
    }

    // Explicit harness opt-in: the temp fake may run, but with
    // a fixed trusted PATH and no loader hooks.
    qputenv("GLASS_CAMERA_TEST_HARNESS", "1");
    {
        CameraBackend cam;
        check(cam.trimAvailable(),
              "harness fake counts as available");
        cam.trimVideo(video, 0, 1000, 2000,
                      QStringLiteral("copy"));
        check(waitIdle(cam), "harness trim settles");
        check(QFileInfo::exists(marker), "harness fake ran");
        check(!cam.lastVideo().isEmpty()
                  && QFileInfo::exists(cam.lastVideo()),
              "harness trim saved its file");
        const QString env = readFile(marker + ".env");
        check(env.contains(QStringLiteral(
                  "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
                  "/usr/bin:/sbin:/bin\n")),
              "child PATH is the fixed trusted PATH");
        check(!env.contains(QStringLiteral("LD_PRELOAD")),
              "LD_PRELOAD stripped from child env");
        check(!env.contains(fakeBin),
              "shadow dir nowhere in child env PATH");
        // Handler opens (security batch66): openPhoto/openPictures
        // used QDesktopServices::openUrl, handing the photo/folder
        // to the user's chosen handler with the full env. Trusted
        // xdg-open + scrubbed env instead (xdg-utils declared).
        const QString record = fakeBin + "/xdg-record.txt";
        writeFile(fakeBin + "/xdg-open",
                  "#!/bin/sh\n"
                  "{ printf 'args:%s\\n' \"$*\"; "
                  "printf 'PATH=%s\\n' \"$PATH\"; "
                  "printf 'LD_PRELOAD=%s\\n' \"${LD_PRELOAD-}\"; "
                  "printf 'BASH_ENV=%s\\n' \"${BASH_ENV-}\"; "
                  "} > \"" + record + "\"\n");
        ::chmod(QFile::encodeName(fakeBin + "/xdg-open").constData(), 0755);
        qputenv("BASH_ENV", "/tmp/evil.sh");
        check(cam.openPhoto(video), "camera handler openPhoto ok");
        waitForRecord(record);
        const QString rec = readFile(record);
        check(rec.contains("clip.mp4"),
              "camera handler xdg-open received photo");
        check(rec.contains(QStringLiteral(
                  "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
                  "/usr/bin:/sbin:/bin\n")),
              "camera handler PATH is the fixed trusted PATH");
        check(rec.contains("LD_PRELOAD=\n")
                  && rec.contains("BASH_ENV=\n"),
              "camera handler LD_PRELOAD/BASH_ENV stripped");
        QFile::remove(record);
        check(cam.openPictures(), "camera handler openPictures ok");
        waitForRecord(record);
        check(readFile(record).contains("file://"),
              "camera handler xdg-open received pictures folder");
    }
    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
