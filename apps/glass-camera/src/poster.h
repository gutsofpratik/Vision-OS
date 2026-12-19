#pragma once
#include <QCryptographicHash>
#include <QSize>
#include <QString>

// Filmstrip poster frames for videos: the backend extracts one
// real frame per recent video (QMediaPlayer + QVideoSink, no
// audio output attached) and caches it as a small JPEG under
// the app cache dir; the strip and the last-capture thumb show
// that frame with a play badge instead of the old plain "Video"
// card. These pure QtCore rules own the cache identity, the
// seek target, the thumbnail size and the failure-retry
// cadence so tests/poster-test.cpp can prove them headlessly
// (this sandbox has no camera or recorded file to decode).
// Nothing here invents a frame: a video that cannot be decoded
// keeps the badge card and a failure marker, and extraction is
// retried only after the marker ages out or the file changes.
namespace Poster {

// Cache identity: path + size + mtime, so a re-recorded or
// replaced file (same name, new bytes) never shows the old
// video's frame, and an unchanged file hits the cache across
// launches. Hex SHA-256, safe as a filename.
inline QString cacheKey(const QString& path, qint64 size,
                        qint64 mtimeMs) {
    const QByteArray material = path.toUtf8() + '\0'
        + QByteArray::number(size) + '\0'
        + QByteArray::number(mtimeMs);
    return QString::fromLatin1(QCryptographicHash::hash(
        material, QCryptographicHash::Sha256).toHex());
}
inline QString cacheFileName(const QString& path, qint64 size,
                             qint64 mtimeMs) {
    return cacheKey(path, size, mtimeMs)
        + QStringLiteral(".jpg");
}
inline QString failureFileName(const QString& path, qint64 size,
                               qint64 mtimeMs) {
    return cacheKey(path, size, mtimeMs)
        + QStringLiteral(".fail");
}
// Our own cache entries only (64 hex chars + suffix), so the
// prune pass can never delete a foreign file that happens to
// sit in the cache folder.
inline bool isCacheFileName(const QString& name) {
    const bool poster = name.endsWith(QStringLiteral(".jpg"));
    const bool failure = name.endsWith(QStringLiteral(".fail"));
    if (!poster && !failure) return false;
    const QString stem = name.left(name.size()
                                   - (poster ? 4 : 5));
    if (stem.size() != 64) return false;
    for (QChar c : stem)
        if (!((c >= QLatin1Char('0') && c <= QLatin1Char('9'))
              || (c >= QLatin1Char('a')
                  && c <= QLatin1Char('f'))))
            return false;
    return true;
}

// Where to grab the frame: a tenth in (past the black/fade-in
// first frames of a recording), at least a quarter second in,
// at most five seconds in. An unknown duration (still loading,
// or a container that does not report one) grabs the first
// frame rather than seeking blind past the end of a short
// clip; a sub-second clip grabs its middle.
inline qint64 seekTargetMs(qint64 durationMs) {
    if (durationMs <= 0) return 0;
    if (durationMs < 500) return durationMs / 2;
    return qBound(qint64(250), durationMs / 10, qint64(5000));
}

// Thumbnail size: fit inside 320x180 (the strip card is 78x54,
// the thumb 52x52; 320 wide stays crisp on a 2x display),
// aspect preserved, never upscaled past the real frame, and
// never a zero dimension for a valid frame.
inline QSize thumbnailSize(const QSize& frame) {
    if (frame.isEmpty()) return {};
    const QSize box(320, 180);
    if (frame.width() <= box.width()
            && frame.height() <= box.height())
        return frame;
    QSize scaled = frame.scaled(box, Qt::KeepAspectRatio);
    if (scaled.width() < 1) scaled.setWidth(1);
    if (scaled.height() < 1) scaled.setHeight(1);
    return scaled;
}

// A failed extraction (corrupt file, unsupported codec) is
// not retried on every refresh: the marker holds for a day,
// then one more attempt is allowed (a codec may have been
// installed meanwhile). A marker from the future (clock
// change) counts as fresh, not as infinitely old.
inline constexpr qint64 kFailureRetryMs = 24 * 60 * 60 * 1000;
inline bool failureRetryDue(qint64 markerMtimeMs, qint64 nowMs) {
    if (markerMtimeMs < 0) return true; // no marker
    if (nowMs < markerMtimeMs) return false;
    return nowMs - markerMtimeMs >= kFailureRetryMs;
}

} // namespace Poster
