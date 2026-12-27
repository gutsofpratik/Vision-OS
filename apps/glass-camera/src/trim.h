#pragma once
#include <QString>
#include <QStringList>
#include <QtGlobal>

// Trim/export rules for a recorded video (the viewer owns the
// in/out points; the backend owns the ffmpeg process). Pure
// QtCore here so tests/trim-test.cpp can prove the arithmetic
// and the exact ffmpeg argument list headlessly, and run that
// list against a real ffmpeg when one is installed.
//
// Two honest modes, stated in the viewer:
//   - "copy": stream copy, no re-encode, every stream kept.
//     Fast and lossless, but the cut lands on the keyframe at
//     or before the start point, so the export can begin a
//     little early -- it is never sold as frame-accurate.
//   - "accurate": re-encode (H.264+AAC, VP9+Opus for WebM) so
//     the cut is frame-accurate. Slower, one video + optional
//     audio stream; subtitle/data streams are not carried.
// The original file is never touched: the export is a new file
// beside it ("… Trim.mp4", deduped, never overwriting), built
// under a partial name and renamed only when ffmpeg succeeds
// and the result is non-empty. No ffmpeg on the system means
// the backend refuses in `status` and exports nothing.
namespace Trim {

inline constexpr qint64 kMinTrimMs = 100;

// Snap a mode string onto the ladder; unknown = copy (the
// lossless default, never a surprise re-encode).
inline QString snapMode(const QString& mode) {
    return mode.trimmed().toLower() == QStringLiteral("accurate")
        ? QStringLiteral("accurate") : QStringLiteral("copy");
}
inline QString modeLabel(const QString& mode) {
    return snapMode(mode) == QStringLiteral("accurate")
        ? QStringLiteral("Accurate (re-encode)")
        : QStringLiteral("Lossless (keyframe)");
}

// Validate an in/out pair against the known duration
// (durationMs <= 0 = unknown: only the pair itself is judged).
// Returns "" when exportable, else the refusal verbatim.
inline QString validate(qint64 startMs, qint64 endMs,
                        qint64 durationMs) {
    if (startMs < 0)
        return QStringLiteral("The trim start cannot be before "
                              "the beginning of the video.");
    if (endMs <= startMs)
        return QStringLiteral("Set the trim end after the trim "
                              "start.");
    if (endMs - startMs < kMinTrimMs)
        return QStringLiteral("That trim is shorter than 0.1 "
                              "seconds — widen it a little.");
    if (durationMs > 0 && startMs >= durationMs)
        return QStringLiteral("The trim start is at or past the "
                              "end of the video.");
    if (durationMs > 0 && endMs > durationMs)
        return QStringLiteral("The trim end is past the end of "
                              "the video.");
    return QString();
}

// In/out point setters for the viewer: setting one end never
// inverts the range (the other end is pushed just past it),
// and both clamp into [0, duration] when duration is known.
inline qint64 clampPoint(qint64 pointMs, qint64 durationMs) {
    if (pointMs < 0) return 0;
    if (durationMs > 0 && pointMs > durationMs) return durationMs;
    return pointMs;
}
struct Range { qint64 startMs; qint64 endMs; };
inline Range withStart(Range r, qint64 pointMs, qint64 durationMs) {
    r.startMs = clampPoint(pointMs, durationMs);
    if (r.endMs < r.startMs + kMinTrimMs) {
        r.endMs = clampPoint(r.startMs + kMinTrimMs, durationMs);
        if (r.endMs < r.startMs + kMinTrimMs)
            r.startMs = qMax<qint64>(0, r.endMs - kMinTrimMs);
    }
    return r;
}
inline Range withEnd(Range r, qint64 pointMs, qint64 durationMs) {
    r.endMs = clampPoint(pointMs, durationMs);
    if (r.endMs < r.startMs + kMinTrimMs) {
        r.startMs = qMax<qint64>(0, r.endMs - kMinTrimMs);
        if (r.endMs < r.startMs + kMinTrimMs)
            r.endMs = clampPoint(r.startMs + kMinTrimMs, durationMs);
    }
    return r;
}

// Milliseconds -> ffmpeg seconds with millisecond precision
// ("0", "1.5", "62.034"), no locale, no trailing zeros.
inline QString secondsText(qint64 ms) {
    if (ms < 0) ms = 0;
    const qint64 whole = ms / 1000;
    const int frac = int(ms % 1000);
    if (frac == 0) return QString::number(whole);
    QString f = QString::number(frac).rightJustified(3, QLatin1Char('0'));
    while (f.endsWith(QLatin1Char('0'))) f.chop(1);
    return QString::number(whole) + QLatin1Char('.') + f;
}

// Export name beside the original: "Clip.mp4" -> "Clip Trim.mp4",
// dedupe n>=2 -> "Clip Trim 2.mp4". Extension (and its case) is
// the original's, so the container never silently changes.
inline QString outputName(const QString& fileName, int n) {
    const int dot = fileName.lastIndexOf(QLatin1Char('.'));
    const QString base = dot > 0 ? fileName.left(dot) : fileName;
    const QString ext = dot > 0 ? fileName.mid(dot) : QString();
    QString name = base + QStringLiteral(" Trim");
    if (n > 1) name += QStringLiteral(" ") + QString::number(n);
    return name + ext;
}
// The partial name ffmpeg writes to (same folder, same
// extension so ffmpeg picks the right muxer, hidden-ish and
// clearly unfinished); renamed to outputName() on success,
// deleted on failure/cancel.
inline QString partialName(const QString& outName) {
    const int dot = outName.lastIndexOf(QLatin1Char('.'));
    if (dot <= 0) return QStringLiteral(".") + outName
        + QStringLiteral(".trim-part");
    return QStringLiteral(".") + outName.left(dot)
        + QStringLiteral(".trim-part") + outName.mid(dot);
}

inline bool isWebm(const QString& path) {
    return path.endsWith(QStringLiteral(".webm"),
                         Qt::CaseInsensitive);
}

// The exact ffmpeg argument list. -ss before -i: fast seek;
// with stream copy it lands on the keyframe at/before the
// point (stated in the UI), with re-encode modern ffmpeg
// decodes and discards to the exact frame. -t bounds the
// length. -progress pipe:1 feeds progressFraction() below;
// -nostdin so ffmpeg never waits on a terminal; -n so an
// existing partial is an error, never an overwrite prompt
// (the backend removes stale partials first).
inline QStringList ffmpegArgs(const QString& inputPath,
                              const QString& outputPath,
                              qint64 startMs, qint64 endMs,
                              const QString& mode) {
    QStringList args{
        QStringLiteral("-nostdin"), QStringLiteral("-hide_banner"),
        QStringLiteral("-loglevel"), QStringLiteral("error"),
        QStringLiteral("-progress"), QStringLiteral("pipe:1"),
        QStringLiteral("-ss"), secondsText(startMs),
        QStringLiteral("-i"), inputPath,
        QStringLiteral("-t"), secondsText(endMs - startMs),
    };
    if (snapMode(mode) == QStringLiteral("accurate")) {
        args += {QStringLiteral("-map"), QStringLiteral("0:v:0"),
                 QStringLiteral("-map"), QStringLiteral("0:a?")};
        if (isWebm(outputPath)) {
            args += {QStringLiteral("-c:v"),
                     QStringLiteral("libvpx-vp9"),
                     QStringLiteral("-b:v"), QStringLiteral("0"),
                     QStringLiteral("-crf"), QStringLiteral("30"),
                     QStringLiteral("-c:a"),
                     QStringLiteral("libopus"),
                     QStringLiteral("-b:a"), QStringLiteral("128k")};
        } else {
            // Pad odd dimensions up to even: libx264/yuv420p
            // refuses a width/height not divisible by 2, so an
            // odd-sized clip could never trim accurately;
            // padding loses no pixel, no-op on even sizes.
            // (VP9 above takes odd sizes as-is.)
            args += {QStringLiteral("-vf"),
                     QStringLiteral(
                         "pad=ceil(iw/2)*2:ceil(ih/2)*2"),
                     QStringLiteral("-c:v"),
                     QStringLiteral("libx264"),
                     QStringLiteral("-preset"),
                     QStringLiteral("medium"),
                     QStringLiteral("-crf"), QStringLiteral("18"),
                     QStringLiteral("-pix_fmt"),
                     QStringLiteral("yuv420p"),
                     QStringLiteral("-c:a"), QStringLiteral("aac"),
                     QStringLiteral("-b:a"), QStringLiteral("192k")};
        }
    } else {
        args += {QStringLiteral("-map"), QStringLiteral("0"),
                 QStringLiteral("-c"), QStringLiteral("copy"),
                 QStringLiteral("-avoid_negative_ts"),
                 QStringLiteral("make_zero")};
    }
    args += {QStringLiteral("-n"), outputPath};
    return args;
}

// One -progress line -> fraction of the requested length
// done, or -1 when the line carries no usable out_time.
// ffmpeg reports out_time_us (and out_time_ms, which is
// really microseconds too -- a long-standing ffmpeg quirk);
// both are read as microseconds.
inline double progressFraction(const QString& line,
                               qint64 totalMs) {
    if (totalMs <= 0) return -1.0;
    const QString t = line.trimmed();
    if (!t.startsWith(QStringLiteral("out_time_us="))
        && !t.startsWith(QStringLiteral("out_time_ms=")))
        return -1.0;
    // Backend batch1078: ffmpeg reports out_time_us=N/A before
    // it knows the output time, and toLongLong() without the ok
    // flag reads that (and any malformed/overflowing value) as
    // 0 -- a usable-looking 0% that resets the export bar
    // instead of the -1 "no usable out_time" this returns for
    // every other unusable line.
    bool ok = false;
    const qint64 us = t.mid(12).toLongLong(&ok);
    if (!ok || us < 0) return -1.0;
    return qBound(0.0, double(us) / 1000.0 / double(totalMs), 1.0);
}

// The refusal text from ffmpeg's stderr: the last non-empty
// line (the actual error, after any context), capped so a
// spewing log cannot flood the status. "" when stderr is
// empty -- the caller states the exit code instead.
inline QString errorTail(const QString& stderrText) {
    const QStringList lines = stderrText.split(QLatin1Char('\n'));
    for (int i = lines.size() - 1; i >= 0; --i) {
        const QString line = lines[i].trimmed();
        if (!line.isEmpty())
            return line.size() > 300 ? line.left(297)
                + QStringLiteral("…") : line;
    }
    return QString();
}

// Status line when an export lands: real file, real length,
// the mode that actually ran (keyframe honesty included).
inline QString summaryText(const QString& outName, qint64 startMs,
                           qint64 endMs, const QString& mode) {
    const qint64 len = endMs - startMs;
    const QString lenText = len >= 1000
        ? QStringLiteral("%1s").arg(secondsText(len))
        : QStringLiteral("%1 ms").arg(len);
    return snapMode(mode) == QStringLiteral("accurate")
        ? QStringLiteral("Exported %1 (%2, frame-accurate "
                         "re-encode).").arg(outName, lenText)
        : QStringLiteral("Exported %1 (%2, lossless copy — the "
                         "cut may start at the keyframe before "
                         "your start point).")
              .arg(outName, lenText);
}

} // namespace Trim
