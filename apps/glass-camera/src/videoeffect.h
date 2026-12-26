#pragma once
#include "effects.h"
#include "trim.h"
#include <QString>
#include <QStringList>

// Video effects, exported: the stills effects (Mono / Sepia /
// Vivid, maths in effects.h) applied to a whole recorded video
// in the viewer, as a new file beside the original via ffmpeg
// -- the same export machinery as trim (trim.h): async process
// in the backend, -progress, cancel, a hidden partial renamed
// only on success, the original never touched, and an honest
// refusal when ffmpeg is not installed. Pure QtCore here so
// tests/videoeffect-test.cpp can prove the naming, the exact
// ffmpeg argument list, and run that list against a real
// ffmpeg, checking the exported pixels.
//
// The filter is the closest ffmpeg equivalent of the stills
// maths, not a bit-exact copy (the video is YUV and re-encoded
// either way): Mono desaturates (hue=s=0 keeps the luma, the
// stills' BT.601 grey), Sepia runs the identical
// colorchannelmixer matrix effects.h applies per pixel, Vivid
// is eq saturation x1.35 + contrast x1.08, the stills' two
// factors. Re-encoding is unavoidable -- a filter cannot ride
// a stream copy -- and the viewer states it: H.264+AAC (VP9+
// Opus for WebM, like trim's accurate mode), one video plus
// optional audio stream, subtitle/data streams not carried.
// The live preview and the recording itself stay unfiltered;
// this is an export of a finished recording, labelled as such.
namespace VideoEffect {

// "" for None/unknown: an unknown name never invents an
// effect, and exporting "no effect" is refused by the caller
// with validate() below rather than re-encoding for nothing.
inline QString filter(const QString& effectName) {
    switch (PhotoEffect::fromName(effectName)) {
    case PhotoEffect::Kind::Mono:
        return QStringLiteral("hue=s=0");
    case PhotoEffect::Kind::Sepia:
        // The effects.h sepia matrix, verbatim.
        return QStringLiteral(
            "colorchannelmixer=rr=.393:rg=.769:rb=.189"
            ":gr=.349:gg=.686:gb=.168"
            ":br=.272:bg=.534:bb=.131");
    case PhotoEffect::Kind::Vivid:
        return QStringLiteral("eq=saturation=1.35:contrast=1.08");
    case PhotoEffect::Kind::None:
        break;
    }
    return QString();
}

// Display name ("Mono"), "" for None/unknown.
inline QString label(const QString& effectName) {
    return PhotoEffect::name(PhotoEffect::fromName(effectName));
}

// "" when exportable, else the refusal verbatim.
inline QString validate(const QString& effectName) {
    if (filter(effectName).isEmpty())
        return QStringLiteral(
            "Choose Mono, Sepia or Vivid first — exporting "
            "with no effect would just re-encode the video.");
    return QString();
}

// Export name beside the original: "Clip.mp4" + Mono ->
// "Clip Mono.mp4", dedupe n>=2 -> "Clip Mono 2.mp4".
// Extension (and its case) is the original's, so the
// container never silently changes.
inline QString outputName(const QString& fileName,
                          const QString& effectName, int n) {
    const int dot = fileName.lastIndexOf(QLatin1Char('.'));
    const QString base = dot > 0 ? fileName.left(dot) : fileName;
    const QString ext = dot > 0 ? fileName.mid(dot) : QString();
    QString name = base + QLatin1Char(' ') + label(effectName);
    if (n > 1) name += QStringLiteral(" ") + QString::number(n);
    return name + ext;
}
// The partial name ffmpeg writes to (same folder, same
// extension so ffmpeg picks the right muxer); renamed to
// outputName() on success, deleted on failure/cancel.
inline QString partialName(const QString& outName) {
    const int dot = outName.lastIndexOf(QLatin1Char('.'));
    if (dot <= 0) return QStringLiteral(".") + outName
        + QStringLiteral(".effect-part");
    return QStringLiteral(".") + outName.left(dot)
        + QStringLiteral(".effect-part") + outName.mid(dot);
}

// The exact ffmpeg argument list: whole file, video filtered
// and re-encoded, audio re-encoded to the container's codec
// (an audio stream copy could carry a codec the container
// cannot hold). -progress pipe:1 feeds Trim::progressFraction
// against the known duration; -nostdin/-n as in trim.h.
// The H.264/yuv420p chain pads odd dimensions up to even
// (libx264 refuses a width/height not divisible by 2, so an
// odd-sized clip could never export; padding loses no pixel
// and is a no-op on even sizes). VP9 takes odd sizes as-is.
inline QStringList ffmpegArgs(const QString& inputPath,
                              const QString& outputPath,
                              const QString& effectName) {
    const bool webm = Trim::isWebm(outputPath);
    QStringList args{
        QStringLiteral("-nostdin"), QStringLiteral("-hide_banner"),
        QStringLiteral("-loglevel"), QStringLiteral("error"),
        QStringLiteral("-progress"), QStringLiteral("pipe:1"),
        QStringLiteral("-i"), inputPath,
        QStringLiteral("-map"), QStringLiteral("0:v:0"),
        QStringLiteral("-map"), QStringLiteral("0:a?"),
        QStringLiteral("-vf"),
        webm ? filter(effectName)
             : filter(effectName)
                   + QStringLiteral(
                         ",pad=ceil(iw/2)*2:ceil(ih/2)*2"),
    };
    if (webm) {
        args += {QStringLiteral("-c:v"),
                 QStringLiteral("libvpx-vp9"),
                 QStringLiteral("-b:v"), QStringLiteral("0"),
                 QStringLiteral("-crf"), QStringLiteral("30"),
                 QStringLiteral("-c:a"),
                 QStringLiteral("libopus"),
                 QStringLiteral("-b:a"), QStringLiteral("128k")};
    } else {
        args += {QStringLiteral("-c:v"),
                 QStringLiteral("libx264"),
                 QStringLiteral("-preset"),
                 QStringLiteral("medium"),
                 QStringLiteral("-crf"), QStringLiteral("18"),
                 QStringLiteral("-pix_fmt"),
                 QStringLiteral("yuv420p"),
                 QStringLiteral("-c:a"), QStringLiteral("aac"),
                 QStringLiteral("-b:a"), QStringLiteral("192k")};
    }
    args += {QStringLiteral("-n"), outputPath};
    return args;
}

// Status line when an export lands: real file, the effect
// that actually ran, re-encode stated.
inline QString summaryText(const QString& outName,
                           const QString& effectName) {
    return QStringLiteral(
        "Exported %1 (%2, re-encoded — the original video "
        "is unchanged).").arg(outName, label(effectName));
}

} // namespace VideoEffect
