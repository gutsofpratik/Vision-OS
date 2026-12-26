// Harness: video effect export rules (src/videoeffect.h) --
// filter strings matching the stills effects, validation,
// output/partial naming, ffmpeg argument lists. When a real
// ffmpeg is installed the harness also generates a real clip
// (known colour + audio tone) and exports Mono/Sepia/Vivid
// with the exact argument lists, proving from the exported
// pixels that each effect really landed, the audio stream
// survived, and the original is byte-unchanged; without
// ffmpeg that section prints SKIP instead of pretending.
#include "videoeffect.h"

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
               QByteArray* out = nullptr) {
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
    if (out) *out = p.readAllStandardOutput();
    return p.exitCode();
}
static QByteArray readFile(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
// First frame's first pixel as RGB, via ffmpeg rawvideo.
static bool firstPixel(const QString& ffmpeg, const QString& path,
                       int& r, int& g, int& b) {
    QByteArray raw;
    const int rc = run(ffmpeg, {
        QStringLiteral("-nostdin"), QStringLiteral("-hide_banner"),
        QStringLiteral("-loglevel"), QStringLiteral("error"),
        QStringLiteral("-i"), path,
        QStringLiteral("-frames:v"), QStringLiteral("1"),
        QStringLiteral("-f"), QStringLiteral("rawvideo"),
        QStringLiteral("-pix_fmt"), QStringLiteral("rgb24"),
        QStringLiteral("-")}, &raw);
    if (rc != 0 || raw.size() < 3) return false;
    r = quint8(raw[0]); g = quint8(raw[1]); b = quint8(raw[2]);
    return true;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    using namespace VideoEffect;

    // Filters: the stills effects, ffmpeg spelling.
    check(filter(QStringLiteral("mono"))
              == QStringLiteral("hue=s=0"),
          "mono filter desaturates");
    check(filter(QStringLiteral("sepia")).contains(
              QStringLiteral("colorchannelmixer=rr=.393")),
          "sepia filter carries the stills matrix");
    check(filter(QStringLiteral("vivid"))
              == QStringLiteral("eq=saturation=1.35:contrast=1.08"),
          "vivid filter carries the stills factors");
    check(filter(QString()).isEmpty()
              && filter(QStringLiteral("junk")).isEmpty(),
          "none/unknown invents no filter");
    check(label(QStringLiteral(" SEPIA "))
              == QStringLiteral("Sepia"),
          "label trims/cases");
    check(validate(QStringLiteral("mono")).isEmpty()
              && !validate(QString()).isEmpty()
              && !validate(QStringLiteral("junk")).isEmpty(),
          "validate refuses none/unknown with a reason");

    // Naming: deduped, extension and case kept.
    check(outputName(QStringLiteral("Clip.mp4"),
                     QStringLiteral("mono"), 1)
              == QStringLiteral("Clip Mono.mp4"),
          "output name beside original");
    check(outputName(QStringLiteral("Clip.MP4"),
                     QStringLiteral("sepia"), 2)
              == QStringLiteral("Clip Sepia 2.MP4"),
          "dedupe suffix, extension case kept");
    check(outputName(QStringLiteral("noext"),
                     QStringLiteral("vivid"), 1)
              == QStringLiteral("noext Vivid"),
          "extensionless name still exports");
    check(partialName(QStringLiteral("Clip Mono.mp4"))
              == QStringLiteral(".Clip Mono.effect-part.mp4"),
          "partial name hidden, same extension");

    // Argument lists: filtered re-encode, audio mapped,
    // progress pipe, never overwrite.
    const QStringList args = ffmpegArgs(
        QStringLiteral("/in/Clip.mp4"),
        QStringLiteral("/in/.Clip Mono.effect-part.mp4"),
        QStringLiteral("mono"));
    check(args.contains(QStringLiteral("-vf"))
              && args.join(QLatin1Char(' ')).contains(
                     QStringLiteral("hue=s=0"))
              && args.contains(QStringLiteral("libx264"))
              && args.contains(QStringLiteral("aac"))
              && args.contains(QStringLiteral("0:a?"))
              && args.contains(QStringLiteral("pipe:1"))
              && args.last()
                     == QStringLiteral(
                            "/in/.Clip Mono.effect-part.mp4"),
          "mp4 args: filter + H.264/AAC + progress");
    const QStringList webm = ffmpegArgs(
        QStringLiteral("/in/Clip.webm"),
        QStringLiteral("/in/.Clip Vivid.effect-part.webm"),
        QStringLiteral("vivid"));
    check(webm.contains(QStringLiteral("libvpx-vp9"))
              && webm.contains(QStringLiteral("libopus"))
              && !webm.contains(QStringLiteral("libx264")),
          "webm args: VP9/Opus");
    // Odd-dimension sources: libx264/yuv420p refuses a width or
    // height not divisible by 2, so the H.264 chain pads up to
    // even (no pixel lost); VP9 takes odd sizes as-is.
    check(args.join(QLatin1Char(' ')).contains(
              QStringLiteral("pad=ceil(iw/2)*2:ceil(ih/2)*2")),
          "mp4 args pad odd dimensions to even for x264");
    check(!webm.join(QLatin1Char(' ')).contains(
              QStringLiteral("pad=ceil")),
          "webm args need no even pad");
    check(summaryText(QStringLiteral("Clip Mono.mp4"),
                      QStringLiteral("mono"))
              .contains(QStringLiteral("re-encoded")),
          "summary states the re-encode");

    // Real ffmpeg exports, pixel-checked.
    const QString ffmpeg = QStandardPaths::findExecutable(
        QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty()) {
        std::printf("SKIP real ffmpeg effect export "
                    "(ffmpeg not installed)\n");
    } else {
        QTemporaryDir dir;
        check(dir.isValid(), "temp dir");
        const QString src = dir.path()
            + QStringLiteral("/src.mp4");
        // Known colour (200,100,50) + a tone, 1s.
        const int gen = run(ffmpeg, {
            QStringLiteral("-nostdin"),
            QStringLiteral("-hide_banner"),
            QStringLiteral("-loglevel"), QStringLiteral("error"),
            QStringLiteral("-f"), QStringLiteral("lavfi"),
            QStringLiteral("-i"),
            QStringLiteral("color=c=0xC86432:size=64x64:"
                           "duration=1:rate=10"),
            QStringLiteral("-f"), QStringLiteral("lavfi"),
            QStringLiteral("-i"),
            QStringLiteral("sine=frequency=440:duration=1"),
            QStringLiteral("-c:v"), QStringLiteral("libx264"),
            QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
            QStringLiteral("-c:a"), QStringLiteral("aac"),
            QStringLiteral("-shortest"),
            QStringLiteral("-y"), src});
        check(gen == 0 && QFileInfo(src).size() > 0,
              "real source clip generated");
        const QByteArray srcBytes = readFile(src);
        int r0 = 0, g0 = 0, b0 = 0;
        check(firstPixel(ffmpeg, src, r0, g0, b0)
                  && r0 > 170 && g0 > 70 && g0 < 130 && b0 < 80,
              "source pixel is the known colour");

        struct Case { const char* effect; const char* what; };
        for (const Case& c : {Case{"mono", "mono"},
                              Case{"sepia", "sepia"},
                              Case{"vivid", "vivid"}}) {
            const QString effect = QString::fromLatin1(c.effect);
            const QString out = dir.path() + QLatin1Char('/')
                + outputName(QStringLiteral("src.mp4"), effect, 1);
            const QString part = dir.path() + QLatin1Char('/')
                + partialName(QFileInfo(out).fileName());
            const int rc = run(ffmpeg, ffmpegArgs(src, part, effect));
            check(rc == 0 && QFileInfo(part).size() > 0
                      && QFile::rename(part, out),
                  qPrintable(QStringLiteral(
                      "real %1 export lands").arg(effect)));
            int r = 0, g = 0, b = 0;
            const bool px = firstPixel(ffmpeg, out, r, g, b);
            if (effect == QStringLiteral("mono")) {
                // BT.601 luma of (200,100,50) is 124; YUV
                // round-trip may shift it a few steps.
                check(px && qAbs(r - g) <= 3 && qAbs(g - b) <= 3
                          && r > 105 && r < 145,
                      "mono pixels are grey at the luma");
            } else if (effect == QStringLiteral("sepia")) {
                // Stills matrix on (200,100,50) is ~(165,140,
                // 104); the YUV round-trip shifts it, but the
                // warm r>g>b ordering and lift must hold.
                check(px && r > g && g > b && b > b0 + 25,
                      "sepia pixels are warm-shifted");
            } else {
                check(px && r > r0 + 8 && b < b0 - 8,
                      "vivid pixels are more saturated");
            }
            // Audio stream survived the export.
            const QString ffprobe = QStandardPaths::findExecutable(
                QStringLiteral("ffprobe"));
            if (!ffprobe.isEmpty()) {
                QByteArray streams;
                const int prc = run(ffprobe, {
                    QStringLiteral("-v"), QStringLiteral("error"),
                    QStringLiteral("-show_entries"),
                    QStringLiteral("stream=codec_type"),
                    QStringLiteral("-of"),
                    QStringLiteral("csv=p=0"), out}, &streams);
                check(prc == 0
                          && streams.contains("video")
                          && streams.contains("audio"),
                      qPrintable(QStringLiteral(
                          "%1 export keeps audio").arg(effect)));
            }
        }
        check(readFile(src) == srcBytes,
              "original byte-unchanged by exports");
        // Refusal shape: junk input fails, no output kept.
        const QString junk = dir.path()
            + QStringLiteral("/junk.mp4");
        QFile jf(junk);
        jf.open(QIODevice::WriteOnly);
        jf.write("not a video");
        jf.close();
        const QString jout = dir.path()
            + QStringLiteral("/.junk Mono.effect-part.mp4");
        const int jrc = run(ffmpeg, ffmpegArgs(
            junk, jout, QStringLiteral("mono")));
        check(jrc != 0, "junk input: ffmpeg refuses (nonzero)");
        // Odd dimensions (65x65): x264/yuv420p alone refuses
        // ("width not divisible by 2"); the padded chain lands.
        const QString odd = dir.path()
            + QStringLiteral("/odd.mp4");
        const int ogen = run(ffmpeg, {
            QStringLiteral("-nostdin"),
            QStringLiteral("-hide_banner"),
            QStringLiteral("-loglevel"), QStringLiteral("error"),
            QStringLiteral("-f"), QStringLiteral("lavfi"),
            QStringLiteral("-i"),
            QStringLiteral("color=c=0xC86432:size=65x65:"
                           "duration=1:rate=10"),
            QStringLiteral("-c:v"), QStringLiteral("libx264"),
            QStringLiteral("-pix_fmt"), QStringLiteral("yuv444p"),
            QStringLiteral("-y"), odd});
        const QString oddOut = dir.path()
            + QStringLiteral("/.odd Mono.effect-part.mp4");
        const int orc = ogen == 0
            ? run(ffmpeg, ffmpegArgs(odd, oddOut,
                                     QStringLiteral("mono")))
            : -1;
        int orr = 0, og = 0, ob = 0;
        check(orc == 0 && QFileInfo(oddOut).size() > 0
                  && firstPixel(ffmpeg, oddOut, orr, og, ob)
                  && qAbs(orr - og) <= 3 && qAbs(og - ob) <= 3,
              "odd-dimension mono export lands, grey pixels");
    }

    std::printf(failures ? "VIDEOEFFECT TEST FAILURES: %d\n"
                         : "VIDEOEFFECT TEST OK\n", failures);
    return failures ? 1 : 0;
}
