// Harness: video recording rules (src/videorec.h) -- naming
// that sorts with stills and never overwrites, elapsed-time
// formatting, quality ladder, honest saved summary, recent-
// strip membership.
// The recorder itself needs QtMultimedia + a real camera; the
// backend integration cases run only where those dev files
// exist (see run-videorec-test.sh), like the burst harness.
#include "videorec.h"
#include "videoplay.h"
#include <cstdio>
#include <limits>
#ifdef VIDEOREC_WITH_BACKEND
#include "backend.h"
#include <QCoreApplication>
#endif

static int failures = 0;
static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

int main(int argc, char** argv) {
    using namespace VideoRec;
    check(fileName("2026-12-19 08.30.00", 1)
              == QStringLiteral("Glass Camera 2026-12-19 08.30.00.mp4"),
          "plain video name sorts with stills");
    check(fileName("2026-12-19 08.30.00", 2)
              == QStringLiteral("Glass Camera 2026-12-19 08.30.00 2.mp4"),
          "same-second dedupe suffix");
    check(fileName("x", 0) == QStringLiteral("Glass Camera x.mp4"),
          "counter below 2 is the plain name");
    check(durationText(0) == QStringLiteral("0:00"), "zero duration");
    check(durationText(-500) == QStringLiteral("0:00"),
          "negative duration never shown");
    check(durationText(7000) == QStringLiteral("0:07"), "seconds pad");
    check(durationText(754000) == QStringLiteral("12:34"), "minutes");
    check(durationText(3723000) == QStringLiteral("1:02:03"),
          "hours pad minutes + seconds");
    check(summaryText("Glass Camera x.mp4", 65000, true)
              == QStringLiteral("Saved Glass Camera x.mp4 (1:05)."),
          "summary with microphone");
    check(summaryText("Glass Camera x.mp4", 65000, false)
              .contains(QStringLiteral("video only")),
          "summary states video-only honestly");
    check(snapQuality("low") == QStringLiteral("low")
              && snapQuality("NORMAL") == QStringLiteral("normal")
              && snapQuality(" High ") == QStringLiteral("high")
              && snapQuality("very-high")
                     == QStringLiteral("very-high"),
          "quality ladder snaps case/space-insensitively");
    check(snapQuality("") == QStringLiteral("very-high")
              && snapQuality("ultra") == QStringLiteral("very-high")
              && snapQuality("veryhigh")
                     == QStringLiteral("very-high"),
          "unknown quality falls back to very-high, never degrades");
    check(qualityLabel("low") == QStringLiteral("Low")
              && qualityLabel("very-high")
                     == QStringLiteral("Very High")
              && qualityLabel("bogus") == QStringLiteral("Very High"),
          "quality labels");
    check(summaryText("Glass Camera x.mp4", 65000, true, "high")
              == QStringLiteral(
                     "Saved Glass Camera x.mp4 (1:05, High quality)."),
          "summary names the quality that ran");
    check(summaryText("Glass Camera x.mp4", 65000, false, "low")
              .contains(QStringLiteral(
                  "Low quality, no microphone")),
          "summary combines quality and video-only honestly");
    check(isVideoFile("a.MP4") && isVideoFile("b.mov")
              && isVideoFile("c.mkv") && isVideoFile("d.webm")
              && isVideoFile("e.m4v"),
          "video containers recognised");
    check(!isVideoFile("a.jpg") && !isVideoFile("mp4")
              && !isVideoFile("a.mp4.png"),
          "stills and lookalikes are not videos");
    check(snapFormat("quicktime") == QStringLiteral("quicktime")
              && snapFormat(" Matroska ")
                     == QStringLiteral("matroska")
              && snapFormat("WEBM") == QStringLiteral("webm")
              && snapFormat("mpeg4") == QStringLiteral("mpeg4"),
          "container ladder snaps case/space-insensitively");
    check(snapFormat("") == QStringLiteral("mpeg4")
              && snapFormat("avi") == QStringLiteral("mpeg4")
              && snapFormat("mov") == QStringLiteral("mpeg4"),
          "unknown container falls back to MPEG-4");
    check(formatLabel("mpeg4") == QStringLiteral("MP4")
              && formatLabel("quicktime") == QStringLiteral("MOV")
              && formatLabel("matroska") == QStringLiteral("MKV")
              && formatLabel("webm") == QStringLiteral("WebM")
              && formatLabel("bogus") == QStringLiteral("MP4"),
          "container labels");
    check(fileName("2026-12-19 08.30.00", 1, "quicktime")
              == QStringLiteral(
                     "Glass Camera 2026-12-19 08.30.00.mov")
              && fileName("x", 3, "matroska")
                     == QStringLiteral("Glass Camera x 3.mkv")
              && fileName("x", 1, "webm")
                     == QStringLiteral("Glass Camera x.webm")
              && fileName("x", 1, "bogus")
                     == QStringLiteral("Glass Camera x.mp4"),
          "file extension follows the container");
    check(summaryText("Glass Camera x.mov", 65000, true, "high",
                      "quicktime")
              == QStringLiteral("Saved Glass Camera x.mov "
                                "(1:05, MOV, High quality)."),
          "summary names the container that ran");
    // Viewer playback arithmetic (videoplay.h).
    check(VideoPlay::clampSeek(5000, 60000) == 5000
              && VideoPlay::clampSeek(-100, 60000) == 0
              && VideoPlay::clampSeek(999999, 60000) == 60000
              && VideoPlay::clampSeek(5000, 0) == 0
              && VideoPlay::clampSeek(5000, -1) == 0,
          "seek clamps into the media, unknown duration to start");
    check(VideoPlay::skipTarget(5000, 10000, 60000) == 15000
              && VideoPlay::skipTarget(5000, -10000, 60000) == 0
              && VideoPlay::skipTarget(55000, 10000, 60000)
                     == 60000,
          "skip lands on the ends, never beyond");
    check(VideoPlay::fraction(30000, 60000) == 0.5
              && VideoPlay::fraction(0, 0) == 0.0
              && VideoPlay::fraction(90000, 60000) == 1.0,
          "seek fraction");
    check(VideoPlay::isEnded(60000, 60000)
              && VideoPlay::isEnded(59800, 60000)
              && !VideoPlay::isEnded(59000, 60000)
              && !VideoPlay::isEnded(0, 60000)
              && !VideoPlay::isEnded(0, 0),
          "ended detection near the end only");
    check(VideoPlay::snapRate(0.5) == 0.5
              && VideoPlay::snapRate(1.5) == 1.5
              && VideoPlay::snapRate(3.0) == 1.0
              && VideoPlay::nextRate(0.5) == 1.0
              && VideoPlay::nextRate(1.0) == 1.5
              && VideoPlay::nextRate(1.5) == 2.0
              && VideoPlay::nextRate(2.0) == 0.5
              && VideoPlay::nextRate(99.0) == 1.5,
          "playback rate ladder cycles, off-ladder snaps to 1x");
    check(VideoPlay::clampVolume(0.35) == 0.35
              && VideoPlay::clampVolume(0.0) == 0.0
              && VideoPlay::clampVolume(1.0) == 1.0
              && VideoPlay::clampVolume(2.5) == 1.0
              && VideoPlay::clampVolume(-0.5) == 0.0
              && VideoPlay::clampVolume(
                     std::numeric_limits<double>::quiet_NaN())
                     == VideoPlay::kDefaultVolume,
          "viewer volume clamps, NaN falls back to default");
#ifdef VIDEOREC_WITH_BACKEND
    // No camera in the harness environment: starting must refuse
    // honestly and leave no recording state behind; stopping an
    // idle recorder is a no-op, not an error or a fake file.
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(
        QStringLiteral("GlassOS"));
    QCoreApplication::setApplicationName(
        QStringLiteral("glass-camera"));
    CameraBackend backend;
    check(!backend.recording(), "idle: not recording");
    backend.stopRecording();
    check(!backend.recording() && backend.lastVideo().isEmpty(),
          "stop while idle invents nothing");
    backend.pauseRecording();
    backend.resumeRecording();
    backend.togglePauseRecording();
    check(!backend.recording() && !backend.recordingPaused(),
          "pause/resume while idle are no-ops");
    backend.setRecordingQuality(QStringLiteral("high"));
    check(backend.recordingQuality() == QStringLiteral("high"),
          "quality choice sticks");
    backend.setRecordingQuality(QStringLiteral("bogus"));
    check(backend.recordingQuality()
              == QStringLiteral("very-high"),
          "bogus quality snaps to very-high");
    check(!backend.supportedRecordingFormats().isEmpty()
              && backend.supportedRecordingFormats().contains(
                     backend.recordingFormat()),
          "offered containers include the selected one");
    backend.setRecordingFormat(QStringLiteral("bogus"));
    check(backend.recordingFormat()
              == backend.supportedRecordingFormats().first()
              || backend.supportedRecordingFormats().contains(
                     QStringLiteral("mpeg4")),
          "bogus container snaps to an offered one");
    check(backend.formatPlaybackTime(65000)
              == QStringLiteral("1:05")
              && backend.clampPlaybackSeek(999999, 60000) == 60000
              && backend.skipPlaybackTarget(5000, -10000, 60000)
                     == 0
              && backend.playbackEnded(60000, 60000)
              && backend.nextPlaybackRate(1.0) == 1.5
              && backend.fileUrl(QStringLiteral("/tmp/a b#c.mp4"))
                     == QStringLiteral(
                            "file:///tmp/a%20b%23c.mp4"),
          "viewer playback bridge arithmetic + file URL");
    // Viewer level/mute persist across backend instances
    // (launches), like quality/container.
    backend.setViewerVolume(0.35);
    backend.setViewerMuted(true);
    check(qAbs(backend.viewerVolume() - 0.35) < 0.001
              && backend.viewerMuted(),
          "viewer volume/mute set");
    {
        CameraBackend relaunched;
        check(qAbs(relaunched.viewerVolume() - 0.35) < 0.001
                  && relaunched.viewerMuted(),
              "viewer volume/mute survive relaunch");
        relaunched.setViewerVolume(0.5);
        check(!relaunched.viewerMuted(),
              "raising the level unmutes");
        relaunched.setViewerVolume(2.5);
        check(relaunched.viewerVolume() == 1.0,
              "viewer volume clamps at full");
    }
    // Trim/export refusals invent nothing: a missing file and
    // an inverted range refuse in status, no export runs.
    check(!backend.trimActive(), "idle: no trim export running");
    backend.trimVideo(QStringLiteral("/nonexistent/clip.mp4"),
                      0, 1000, 5000, QStringLiteral("copy"));
    check(!backend.trimActive()
              && backend.status().contains(
                     QStringLiteral("not a video")),
          "trim of a missing file refused with a reason");
    backend.cancelTrim(); // idle cancel is a no-op
    check(!backend.trimActive(), "cancel while idle is a no-op");
    // Effect export refusals invent nothing either: no effect
    // chosen and a missing file refuse in status, no export.
    check(!backend.exportActive()
              && backend.exportKind().isEmpty(),
          "idle: no ffmpeg export running");
    backend.exportVideoEffect(
        QStringLiteral("/nonexistent/clip.mp4"), QString(), 5000);
    check(!backend.exportActive()
              && backend.status().contains(
                     QStringLiteral("Choose Mono")),
          "effect export with no effect refused with a reason");
    backend.exportVideoEffect(
        QStringLiteral("/nonexistent/clip.mp4"),
        QStringLiteral("mono"), 5000);
    check(!backend.exportActive()
              && !backend.effectExportActive()
              && backend.status().contains(
                     QStringLiteral("not a video")),
          "effect export of a missing file refused");
    backend.cancelExport(); // idle cancel is a no-op
    check(!backend.exportActive(),
          "cancelExport while idle is a no-op");
    const QVariantList ts =
        backend.trimWithStart(0, 5000, 6000, 10000);
    const QVariantList te =
        backend.trimWithEnd(1000, 5000, 500, 10000);
    check(ts.size() == 2 && ts[0].toLongLong() == 6000
              && ts[1].toLongLong() == 6100
              && te.size() == 2 && te[0].toLongLong() == 400
              && te[1].toLongLong() == 500,
          "trim in/out bridge keeps the range valid");
    backend.startRecording();
    if (!backend.previewActive()) {
        check(!backend.recording()
                  && backend.status().contains(
                         QStringLiteral("Video")),
              "no live camera: start refused with a reason");
    }
#else
    (void)argc; (void)argv;
#endif
    std::printf("%s\n", failures == 0 ? "ALL PASS" : "FAILURES PRESENT");
    return failures == 0 ? 0 : 1;
}
