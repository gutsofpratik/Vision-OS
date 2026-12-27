// Harness: trim/export rules (src/trim.h) -- range validation,
// in/out point clamping, ffmpeg argument lists for both modes,
// progress parsing, output/partial naming, error tail. When a
// real ffmpeg is installed the harness also generates a real
// clip and exports both modes with the exact argument lists,
// proving the outputs exist, are non-empty and (via ffprobe
// when present) carry the trimmed duration; without ffmpeg
// that section prints SKIP instead of pretending.
#include "trim.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    std::fflush(stdout);
    if (!ok) ++failures;
}

static int run(const QString& program, const QStringList& args,
               QString* out = nullptr) {
    QProcess p;
    // The sandbox test binary may run against a sysroot Qt
    // (LD_LIBRARY_PATH); a host ffmpeg must not inherit it.
    QProcessEnvironment env =
        QProcessEnvironment::systemEnvironment();
    env.remove(QStringLiteral("LD_LIBRARY_PATH"));
    env.remove(QStringLiteral("QT_PLUGIN_PATH"));
    p.setProcessEnvironment(env);
    p.start(program, args);
    if (!p.waitForFinished(120000)) { p.kill(); return -1; }
    if (out) *out = QString::fromUtf8(p.readAllStandardOutput());
    return p.exitCode();
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    using namespace Trim;

    // Mode ladder.
    check(snapMode(QStringLiteral("accurate")) == QStringLiteral("accurate"),
          "accurate mode snaps");
    check(snapMode(QStringLiteral(" ACCURATE ")) == QStringLiteral("accurate"),
          "mode snap trims/cases");
    check(snapMode(QStringLiteral("junk")) == QStringLiteral("copy"),
          "unknown mode = lossless copy, never surprise re-encode");
    check(modeLabel(QString()).contains(QStringLiteral("keyframe")),
          "copy label states keyframe honesty");

    // Validation.
    check(validate(0, 5000, 10000).isEmpty(), "valid range passes");
    check(validate(0, 5000, 0).isEmpty(),
          "unknown duration: pair alone judged");
    check(!validate(-1, 5000, 10000).isEmpty(), "negative start refused");
    check(!validate(5000, 5000, 10000).isEmpty(), "empty range refused");
    check(!validate(5000, 4000, 10000).isEmpty(), "inverted range refused");
    check(!validate(0, 50, 10000).isEmpty(), "sub-0.1s trim refused");
    check(validate(0, 100, 10000).isEmpty(), "exactly 0.1s passes");
    check(!validate(10000, 11000, 10000).isEmpty(),
          "start at/past end refused");
    check(!validate(0, 10001, 10000).isEmpty(),
          "end past duration refused");

    // In/out setters never invert, clamp to duration.
    Range r{1000, 4000};
    r = withStart(r, 3900, 10000);
    check(r.startMs == 3900 && r.endMs == 4000,
          "start inside range keeps end");
    r = withStart(r, 4500, 10000);
    check(r.startMs == 4500 && r.endMs == 4600,
          "start past end pushes end to min length");
    r = withStart(r, 99999, 10000);
    check(r.endMs == 10000 && r.startMs == 9900,
          "start clamped at duration pulls back for min length");
    r = withEnd({1000, 4000}, 500, 10000);
    check(r.endMs == 500 && r.startMs == 400,
          "end before start pulls start back");
    r = withEnd({1000, 4000}, -50, 10000);
    check(r.startMs == 0 && r.endMs == 100,
          "end clamped at zero pushes range to min length");
    r = withStart({0, 5000}, 2000, 0);
    check(r.startMs == 2000 && r.endMs == 5000,
          "unknown duration: no upper clamp");

    // Seconds text.
    check(secondsText(0) == QStringLiteral("0"), "0ms -> 0");
    check(secondsText(1500) == QStringLiteral("1.5"), "1500ms -> 1.5");
    check(secondsText(62034) == QStringLiteral("62.034"),
          "62034ms -> 62.034");
    check(secondsText(60100) == QStringLiteral("60.1"),
          "trailing zeros trimmed");
    check(secondsText(-5) == QStringLiteral("0"), "negative -> 0");

    // Naming.
    check(outputName(QStringLiteral("Glass Camera x.mp4"), 1)
              == QStringLiteral("Glass Camera x Trim.mp4"),
          "trim name beside original");
    check(outputName(QStringLiteral("Clip.MOV"), 3)
              == QStringLiteral("Clip Trim 3.MOV"),
          "dedupe n, extension case kept");
    check(outputName(QStringLiteral("noext"), 1)
              == QStringLiteral("noext Trim"), "extensionless name");
    check(partialName(QStringLiteral("Clip Trim.mp4"))
              == QStringLiteral(".Clip Trim.trim-part.mp4"),
          "partial keeps extension for muxer choice");
    check(partialName(QStringLiteral("noext"))
              == QStringLiteral(".noext.trim-part"),
          "partial extensionless");

    // Argument lists.
    const QStringList copy = ffmpegArgs(
        QStringLiteral("/p/in.mp4"), QStringLiteral("/p/out.mp4"),
        1500, 4000, QStringLiteral("copy"));
    check(copy.contains(QStringLiteral("-nostdin"))
              && copy.contains(QStringLiteral("copy"))
              && copy.contains(QStringLiteral("make_zero")),
          "copy args: nostdin + stream copy");
    check(copy.indexOf(QStringLiteral("-ss"))
              < copy.indexOf(QStringLiteral("-i")),
          "copy args: fast seek before input");
    check(copy.contains(QStringLiteral("1.5"))
              && copy.contains(QStringLiteral("2.5")),
          "copy args: start + length in seconds");
    check(copy.last() == QStringLiteral("/p/out.mp4")
              && copy.contains(QStringLiteral("-n")),
          "copy args: -n, output last (never overwrite)");
    const QStringList acc = ffmpegArgs(
        QStringLiteral("/p/in.mkv"), QStringLiteral("/p/out.mkv"),
        0, 2000, QStringLiteral("accurate"));
    check(acc.contains(QStringLiteral("libx264"))
              && acc.contains(QStringLiteral("aac"))
              && acc.contains(QStringLiteral("0:a?")),
          "accurate args: x264+aac, optional audio");
    const QStringList webm = ffmpegArgs(
        QStringLiteral("/p/in.webm"), QStringLiteral("/p/out.webm"),
        0, 2000, QStringLiteral("accurate"));
    check(webm.contains(QStringLiteral("libvpx-vp9"))
              && webm.contains(QStringLiteral("libopus"))
              && !webm.contains(QStringLiteral("libx264")),
          "accurate WebM args: vp9+opus, no x264 in WebM");
    // Odd-dimension sources: libx264/yuv420p refuses a width or
    // height not divisible by 2, so accurate H.264 pads up to
    // even; VP9 and stream copy take odd sizes as-is.
    check(acc.join(QLatin1Char(' ')).contains(
              QStringLiteral("pad=ceil(iw/2)*2:ceil(ih/2)*2")),
          "accurate args pad odd dimensions to even for x264");
    check(!webm.join(QLatin1Char(' ')).contains(
              QStringLiteral("pad=ceil"))
              && !copy.join(QLatin1Char(' ')).contains(
                     QStringLiteral("pad=ceil")),
          "webm/copy args need no even pad");

    // Progress parsing.
    check(progressFraction(QStringLiteral("out_time_us=1250000"), 2500)
              == 0.5, "progress half");
    check(progressFraction(QStringLiteral("out_time_ms=2500000"), 2500)
              == 1.0, "out_time_ms read as microseconds (ffmpeg quirk)");
    check(progressFraction(QStringLiteral("frame=42"), 2500) == -1.0,
          "non-progress line ignored");
    check(progressFraction(QStringLiteral("out_time_us=99999999"), 2500)
              == 1.0, "progress clamps at 1");
    check(progressFraction(QStringLiteral("out_time_us=1"), 0) == -1.0,
          "unknown total: no invented progress");
    // Backend batch1078: ffmpeg emits out_time_us=N/A before it
    // knows the output time; a malformed/overflowing value is
    // "no usable out_time" (-1), never 0% resetting the bar.
    check(progressFraction(QStringLiteral("out_time_us=N/A"), 2500)
              == -1.0,
          "out_time_us=N/A ignored, not 0 percent");
    check(progressFraction(QStringLiteral("out_time_ms=N/A"), 2500)
              == -1.0,
          "out_time_ms=N/A ignored, not 0 percent");
    check(progressFraction(QStringLiteral("out_time_us="), 2500)
              == -1.0,
          "empty out_time ignored, not 0 percent");
    check(progressFraction(
              QStringLiteral("out_time_us=1250000junk"), 2500)
              == -1.0,
          "trailing junk out_time ignored, not 0 percent");
    check(progressFraction(
              QStringLiteral("out_time_us=99999999999999999999"),
              2500) == -1.0,
          "overflowing out_time ignored, not 0 percent");
    check(progressFraction(QStringLiteral("out_time_us=0"), 2500)
              == 0.0,
          "real zero out_time still reads 0 percent");

    // Error tail + summary.
    check(errorTail(QStringLiteral("line1\n  real error  \n\n"))
              == QStringLiteral("real error"),
          "error tail = last non-empty line");
    check(errorTail(QString()).isEmpty(), "empty stderr -> empty tail");
    check(errorTail(QString(400, QLatin1Char('x'))).size() == 298,
          "error tail capped");
    check(summaryText(QStringLiteral("A Trim.mp4"), 1000, 3500,
                      QStringLiteral("copy"))
              .contains(QStringLiteral("keyframe")),
          "copy summary states keyframe cut");
    check(summaryText(QStringLiteral("A Trim.mp4"), 1000, 3500,
                      QStringLiteral("accurate"))
              .contains(QStringLiteral("2.5s")),
          "accurate summary names length");

    // Real ffmpeg end-to-end, when installed.
    const QString ffmpeg = QStandardPaths::findExecutable(
        QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty()) {
        std::printf("SKIP real ffmpeg export (ffmpeg not installed)\n");
    } else {
        QTemporaryDir dir;
        check(dir.isValid(), "temp dir for real export");
        const QString src = dir.path() + QStringLiteral("/src.mp4");
        const int gen = run(ffmpeg, {
            QStringLiteral("-nostdin"), QStringLiteral("-hide_banner"),
            QStringLiteral("-loglevel"), QStringLiteral("error"),
            QStringLiteral("-f"), QStringLiteral("lavfi"),
            QStringLiteral("-i"),
            QStringLiteral("testsrc=duration=6:size=320x240:rate=30"),
            QStringLiteral("-f"), QStringLiteral("lavfi"),
            QStringLiteral("-i"),
            QStringLiteral("sine=frequency=440:duration=6"),
            QStringLiteral("-c:v"), QStringLiteral("libx264"),
            QStringLiteral("-g"), QStringLiteral("30"),
            QStringLiteral("-c:a"), QStringLiteral("aac"),
            QStringLiteral("-shortest"), QStringLiteral("-y"), src});
        check(gen == 0 && QFileInfo(src).size() > 0,
              "real source clip generated");
        for (const QString& mode : {QStringLiteral("copy"),
                                    QStringLiteral("accurate")}) {
            const QString out = dir.path() + QLatin1Char('/')
                + outputName(QStringLiteral("src.mp4"),
                             mode == QStringLiteral("copy") ? 1 : 2);
            const QString part = dir.path() + QLatin1Char('/')
                + partialName(QFileInfo(out).fileName());
            const int rc = run(ffmpeg,
                               ffmpegArgs(src, part, 2000, 4500, mode));
            check(rc == 0 && QFileInfo(part).size() > 0,
                  mode == QStringLiteral("copy")
                      ? "real copy export lands non-empty"
                      : "real accurate export lands non-empty");
            check(QFile::rename(part, out) && QFileInfo::exists(out),
                  "partial renames to final name");
            const QString ffprobe = QStandardPaths::findExecutable(
                QStringLiteral("ffprobe"));
            if (!ffprobe.isEmpty()) {
                QString dur;
                const int prc = run(ffprobe, {
                    QStringLiteral("-v"), QStringLiteral("error"),
                    QStringLiteral("-show_entries"),
                    QStringLiteral("format=duration"),
                    QStringLiteral("-of"),
                    QStringLiteral("csv=p=0"), out}, &dur);
                const double secs = dur.trimmed().toDouble();
                // Copy may start at the 1s-earlier keyframe, so
                // allow up to ~1.1s over; accurate must be tight.
                const double hi = mode == QStringLiteral("copy")
                    ? 3.6 : 2.75;
                check(prc == 0 && secs > 2.2 && secs < hi,
                      mode == QStringLiteral("copy")
                          ? "copy export duration ~2.5s (+keyframe lead)"
                          : "accurate export duration ~2.5s tight");
            }
        }
        // Refusal shape: trimming a non-video fails, no output.
        const QString junk = dir.path() + QStringLiteral("/junk.mp4");
        QFile jf(junk);
        jf.open(QIODevice::WriteOnly);
        jf.write("not a video");
        jf.close();
        const QString jout = dir.path()
            + QStringLiteral("/.junk Trim.trim-part.mp4");
        const int jrc = run(ffmpeg, ffmpegArgs(
            junk, jout, 0, 1000, QStringLiteral("copy")));
        check(jrc != 0, "junk input: ffmpeg refuses (nonzero exit)");
    }

    std::printf(failures ? "TRIM TEST FAILURES: %d\n"
                         : "TRIM TEST OK\n", failures);
    return failures ? 1 : 0;
}
