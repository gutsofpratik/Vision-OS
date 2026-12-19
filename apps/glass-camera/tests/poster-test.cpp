// Harness: filmstrip poster-frame rules (src/poster.h) --
// cache identity, seek target, thumbnail size, failure-retry
// cadence and the prune guard. Pure QtCore; the decode itself
// (QMediaPlayer + QVideoSink in the backend) needs
// QtMultimedia and a real recorded file, neither of which
// this sandbox has.
#include "poster.h"

#include <cstdio>

static int failures = 0;
static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    std::fflush(stdout);
    if (!ok) ++failures;
}

int main() {
    const QString path =
        QStringLiteral("/home/user/Pictures/Glass Camera "
                       "2026-12-19 10.00.00.mp4");
    // Cache identity: stable for the same bytes, different
    // when any of path/size/mtime changes (a re-recorded file
    // must never show the old video's frame).
    check(Poster::cacheKey(path, 12345, 67890)
              == Poster::cacheKey(path, 12345, 67890),
          "cache key stable");
    check(Poster::cacheKey(path, 12345, 67890)
              != Poster::cacheKey(path, 12346, 67890),
          "cache key changes with size");
    check(Poster::cacheKey(path, 12345, 67890)
              != Poster::cacheKey(path, 12345, 67891),
          "cache key changes with mtime");
    check(Poster::cacheKey(path, 12345, 67890)
              != Poster::cacheKey(path + QStringLiteral("x"),
                                  12345, 67890),
          "cache key changes with path");
    check(Poster::cacheFileName(path, 1, 2).endsWith(
              QStringLiteral(".jpg"))
              && Poster::failureFileName(path, 1, 2).endsWith(
                     QStringLiteral(".fail")),
          "cache/failure file names");
    // Prune guard: only our own entries are ever deleted.
    check(Poster::isCacheFileName(
              Poster::cacheFileName(path, 1, 2))
              && Poster::isCacheFileName(
                     Poster::failureFileName(path, 1, 2)),
          "own cache names recognised");
    check(!Poster::isCacheFileName(QStringLiteral("photo.jpg"))
              && !Poster::isCacheFileName(
                     QString(64, QLatin1Char('g'))
                     + QStringLiteral(".jpg"))
              && !Poster::isCacheFileName(
                     QString(63, QLatin1Char('a'))
                     + QStringLiteral(".jpg"))
              && !Poster::isCacheFileName(
                     QString(64, QLatin1Char('A'))
                     + QStringLiteral(".jpg"))
              && !Poster::isCacheFileName(
                     QString(64, QLatin1Char('a'))
                     + QStringLiteral(".png"))
              && !Poster::isCacheFileName(QString()),
          "foreign files never pruned");
    // Seek target: a tenth in, clamped; unknown duration
    // grabs the first frame; a sub-second clip its middle.
    check(Poster::seekTargetMs(0) == 0
              && Poster::seekTargetMs(-5) == 0,
          "unknown duration: first frame");
    check(Poster::seekTargetMs(400) == 200,
          "sub-second clip: middle");
    check(Poster::seekTargetMs(1000) == 250,
          "short clip: quarter-second floor");
    check(Poster::seekTargetMs(30000) == 3000,
          "30s clip: a tenth in");
    check(Poster::seekTargetMs(3600000) == 5000,
          "long clip: five-second cap");
    // Thumbnail size: fit 320x180, aspect kept, no upscale,
    // no zero dimension.
    check(Poster::thumbnailSize(QSize(1920, 1080))
              == QSize(320, 180),
          "1080p frame fits the box");
    check(Poster::thumbnailSize(QSize(1080, 1920))
              == QSize(101, 180),
          "portrait frame fits by height");
    check(Poster::thumbnailSize(QSize(160, 90))
              == QSize(160, 90),
          "small frame never upscaled");
    check(Poster::thumbnailSize(QSize(4000, 10))
              == QSize(320, 1),
          "extreme aspect keeps a visible row");
    check(Poster::thumbnailSize(QSize()).isEmpty()
              && Poster::thumbnailSize(QSize(0, 100)).isEmpty(),
          "invalid frame: no thumbnail");
    // Failure retry: marker holds for a day, then one more
    // attempt; a future marker (clock change) stays fresh.
    const qint64 now = 1700000000000LL;
    check(Poster::failureRetryDue(-1, now),
          "no marker: attempt allowed");
    check(!Poster::failureRetryDue(now - 1000, now),
          "fresh marker: no retry");
    check(!Poster::failureRetryDue(
              now - Poster::kFailureRetryMs + 1, now),
          "marker just under a day: no retry");
    check(Poster::failureRetryDue(
              now - Poster::kFailureRetryMs, now),
          "marker a day old: retry due");
    check(!Poster::failureRetryDue(now + 60000, now),
          "future marker counts as fresh");
    std::printf("%s\n", failures == 0 ? "ALL PASS"
                                      : "FAILURES PRESENT");
    return failures == 0 ? 0 : 1;
}
