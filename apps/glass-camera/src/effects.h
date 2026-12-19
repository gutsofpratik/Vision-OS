#pragma once
#include <QImage>
#include <QString>
#include <algorithm>

// Photo effects, kept pure (QtGui only) so the harness can prove
// the pixel maths without a camera: None / Mono / Sepia / Vivid,
// applied by the backend to the saved still on both capture routes
// (QImageCapture and the V4L2 fallback) so they cannot drift. The
// live preview is NOT filtered — the panel labels that honestly.
namespace PhotoEffect {

enum class Kind { None, Mono, Sepia, Vivid };

inline Kind fromName(const QString& name) {
    const QString n = name.trimmed().toLower();
    if (n == QStringLiteral("mono")) return Kind::Mono;
    if (n == QStringLiteral("sepia")) return Kind::Sepia;
    if (n == QStringLiteral("vivid")) return Kind::Vivid;
    return Kind::None; // unknown names never invent an effect
}
inline QString name(Kind kind) {
    switch (kind) {
    case Kind::Mono: return QStringLiteral("Mono");
    case Kind::Sepia: return QStringLiteral("Sepia");
    case Kind::Vivid: return QStringLiteral("Vivid");
    case Kind::None: break;
    }
    return QString();
}

namespace detail {
inline int clamp255(int v) { return std::clamp(v, 0, 255); }
// BT.601 luma, integer maths (299/587/114 per mille).
inline int luma(int r, int g, int b) {
    return (299 * r + 587 * g + 114 * b + 500) / 1000;
}
inline QRgb applyPixel(QRgb px, Kind kind) {
    const int r = qRed(px), g = qGreen(px), b = qBlue(px);
    const int a = qAlpha(px);
    switch (kind) {
    case Kind::Mono: {
        const int y = luma(r, g, b);
        return qRgba(y, y, y, a);
    }
    case Kind::Sepia:
        // Classic sepia matrix (Microsoft's), clamped per channel.
        return qRgba(clamp255((393 * r + 769 * g + 189 * b) / 1000),
                     clamp255((349 * r + 686 * g + 168 * b) / 1000),
                     clamp255((272 * r + 534 * g + 131 * b) / 1000), a);
    case Kind::Vivid: {
        // Saturation x1.35 around luma, then a gentle contrast
        // stretch around mid-grey. Grey pixels stay grey.
        const int y = luma(r, g, b);
        auto channel = [y](int c) {
            const int saturated = y + (c - y) * 135 / 100;
            return clamp255(128 + (saturated - 128) * 108 / 100);
        };
        return qRgba(channel(r), channel(g), channel(b), a);
    }
    case Kind::None:
        break;
    }
    return px;
}
} // namespace detail

// Returns a filtered copy; None (or a null image) returns the input
// unchanged. Alpha is preserved exactly.
inline QImage apply(const QImage& image, Kind kind) {
    if (kind == Kind::None || image.isNull()) return image;
    QImage out = image.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < out.height(); ++y) {
        QRgb* line = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < out.width(); ++x)
            line[x] = detail::applyPixel(line[x], kind);
    }
    return out;
}
inline QImage apply(const QImage& image, const QString& effectName) {
    return apply(image, fromName(effectName));
}

} // namespace PhotoEffect
