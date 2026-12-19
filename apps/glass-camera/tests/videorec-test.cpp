// Harness: video recording rules (src/videorec.h) -- naming
// that sorts with stills and never overwrites, elapsed-time
// formatting, quality ladder, honest saved summary, recent-
// strip membership.
// The recorder itself needs QtMultimedia + a real camera; the
// backend integration cases run only where those dev files
// exist (see run-videorec-test.sh), like the burst harness.
#include "videorec.h"
#include <cstdio>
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
#ifdef VIDEOREC_WITH_BACKEND
    // No camera in the harness environment: starting must refuse
    // honestly and leave no recording state behind; stopping an
    // idle recorder is a no-op, not an error or a fake file.
    QCoreApplication app(argc, argv);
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
