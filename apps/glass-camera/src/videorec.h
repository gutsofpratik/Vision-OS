#pragma once
#include <QString>

// Video recording rules (macOS Camera grammar): the shutter in
// Video mode starts/stops a real QMediaRecorder capture into
// ~/Pictures (backend owns the recorder, the microphone and the
// honest error text). Pure QtCore naming/formatting here so
// tests/videorec-test.cpp can prove it headlessly -- the sandbox
// has no camera, so nothing here claims a recording happened.
namespace VideoRec {

// Container choice (QMediaFormat::FileFormat in the backend).
// The ladder is what the panel offers; the backend intersects
// it with the formats this system can actually encode, so an
// unsupported container is never offered and then failed.
// Anything unknown -- a stale setting, a typo -- snaps to
// MPEG-4, which is what recordings used before the choice
// existed. The codec is the system's pick for the container.
inline QString snapFormat(const QString& format) {
    const QString f = format.trimmed().toLower();
    if (f == QStringLiteral("mpeg4")
            || f == QStringLiteral("quicktime")
            || f == QStringLiteral("matroska")
            || f == QStringLiteral("webm"))
        return f;
    return QStringLiteral("mpeg4");
}
inline QString formatLabel(const QString& format) {
    const QString f = snapFormat(format);
    if (f == QStringLiteral("quicktime"))
        return QStringLiteral("MOV");
    if (f == QStringLiteral("matroska"))
        return QStringLiteral("MKV");
    if (f == QStringLiteral("webm"))
        return QStringLiteral("WebM");
    return QStringLiteral("MP4");
}
inline QString formatExtension(const QString& format) {
    const QString f = snapFormat(format);
    if (f == QStringLiteral("quicktime"))
        return QStringLiteral("mov");
    if (f == QStringLiteral("matroska"))
        return QStringLiteral("mkv");
    if (f == QStringLiteral("webm"))
        return QStringLiteral("webm");
    return QStringLiteral("mp4");
}

// Same naming family as stills ("Glass Camera <stamp>.jpg"), so
// photos and videos sort together by capture time. `n` is the
// same-second dedupe counter: 1 = plain name, 2+ = " 2", " 3"…
// (the backend picks the first name that does not exist; an
// existing file is never overwritten). The extension follows
// the chosen container.
inline QString fileName(const QString& stamp, int n,
                        const QString& format = QString()) {
    QString name = QStringLiteral("Glass Camera ") + stamp;
    if (n > 1) name += QStringLiteral(" ") + QString::number(n);
    return name + QLatin1Char('.') + formatExtension(format);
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

// Recording quality ladder (QMediaRecorder::Quality in the
// backend). The stored/requested value snaps onto these names;
// anything unknown -- a stale setting, a typo -- falls back to
// very-high, which is what recordings used before the choice
// existed, so the default never silently degrades.
inline QString snapQuality(const QString& quality) {
    const QString q = quality.trimmed().toLower();
    if (q == QStringLiteral("low") || q == QStringLiteral("normal")
            || q == QStringLiteral("high")
            || q == QStringLiteral("very-high"))
        return q;
    return QStringLiteral("very-high");
}
inline QString qualityLabel(const QString& quality) {
    const QString q = snapQuality(quality);
    if (q == QStringLiteral("low")) return QStringLiteral("Low");
    if (q == QStringLiteral("normal")) return QStringLiteral("Normal");
    if (q == QStringLiteral("high")) return QStringLiteral("High");
    return QStringLiteral("Very High");
}

// Status line when a recording lands: real file, real duration,
// the quality that recording actually ran at, and whether a
// microphone actually fed it (video-only is stated, never
// dressed up as sound).
inline QString summaryText(const QString& fileName, qint64 durationMs,
                           bool withAudio,
                           const QString& quality = QString(),
                           const QString& format = QString()) {
    QString detail = durationText(durationMs);
    if (!format.isEmpty())
        detail += QStringLiteral(", ") + formatLabel(format);
    if (!quality.isEmpty())
        detail += QStringLiteral(", ") + qualityLabel(quality)
            + QStringLiteral(" quality");
    if (!withAudio)
        detail += QStringLiteral(", no microphone — video only");
    return QStringLiteral("Saved %1 (%2).").arg(fileName, detail);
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
