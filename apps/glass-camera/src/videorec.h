#pragma once
#include <QString>

// Video recording rules (macOS Camera grammar): the shutter in
// Video mode starts/stops a real QMediaRecorder capture into
// ~/Pictures (backend owns the recorder, the microphone and the
// honest error text). Pure QtCore naming/formatting here so
// tests/videorec-test.cpp can prove it headlessly -- the sandbox
// has no camera, so nothing here claims a recording happened.
namespace VideoRec {

// Same naming family as stills ("Glass Camera <stamp>.jpg"), so
// photos and videos sort together by capture time. `n` is the
// same-second dedupe counter: 1 = plain name, 2+ = " 2", " 3"…
// (the backend picks the first name that does not exist; an
// existing file is never overwritten).
inline QString fileName(const QString& stamp, int n) {
    QString name = QStringLiteral("Glass Camera ") + stamp;
    if (n > 1) name += QStringLiteral(" ") + QString::number(n);
    return name + QStringLiteral(".mp4");
}

// Elapsed recording time for the capsule/pill: "0:07", "12:34",
// "1:02:03". Negative/unknown reads as 0:00, never a fake total.
inline QString durationText(qint64 ms) {
    if (ms < 0) ms = 0;
    const qint64 total = ms / 1000;
    const qint64 h = total / 3600;
    const qint64 m = (total % 3600) / 60;
    const qint64 sec = total % 60;
    const QString ss = sec < 10 ? QStringLiteral("0") + QString::number(sec)
                                : QString::number(sec);
    if (h > 0) {
        const QString mm = m < 10 ? QStringLiteral("0") + QString::number(m)
                                  : QString::number(m);
        return QString::number(h) + QLatin1Char(':') + mm
            + QLatin1Char(':') + ss;
    }
    return QString::number(m) + QLatin1Char(':') + ss;
}

// Status line when a recording lands: real file, real duration,
// and whether a microphone actually fed it (video-only is
// stated, never dressed up as sound).
inline QString summaryText(const QString& fileName, qint64 durationMs,
                           bool withAudio) {
    return QStringLiteral("Saved %1 (%2%3).")
        .arg(fileName, durationText(durationMs),
             withAudio ? QString()
                       : QStringLiteral(", no microphone — video only"));
}

// Recent-strip membership: the containers this build records or
// a user may already keep in Pictures. Extension only -- the
// strip never claims a duration/resolution it did not read.
inline bool isVideoFile(const QString& fileName) {
    const QString lower = fileName.toLower();
    return lower.endsWith(QStringLiteral(".mp4"))
        || lower.endsWith(QStringLiteral(".mov"))
        || lower.endsWith(QStringLiteral(".mkv"))
        || lower.endsWith(QStringLiteral(".webm"))
        || lower.endsWith(QStringLiteral(".m4v"));
}

} // namespace VideoRec
