#include "exif.h"
#include <QDateTime>
#include <QFile>
#include <cmath>

namespace {

// ---- TIFF payload reader (the EXIF block inside every container) ----
struct Tiff {
    QByteArray buf;
    bool le = true;
    bool ok = false;

    quint32 u16(qint64 off) const {
        if (off < 0 || off + 2 > buf.size()) return 0;
        const uchar a = uchar(buf[off]), b = uchar(buf[off + 1]);
        return le ? quint32(a | (b << 8)) : quint32((a << 8) | b);
    }
    quint32 u32(qint64 off) const {
        if (off < 0 || off + 4 > buf.size()) return 0;
        quint32 v = 0;
        for (int i = 0; i < 4; ++i) {
            const uchar c = uchar(buf[off + i]);
            v |= le ? (quint32(c) << (8 * i)) : (quint32(c) << (8 * (3 - i)));
        }
        return v;
    }
    qint32 s32(qint64 off) const { return qint32(u32(off)); }

    static int typeSize(quint32 type) {
        switch (type) {
        case 1: case 2: case 6: case 7: return 1;  // BYTE/ASCII/SBYTE/UNDEFINED
        case 3: case 8: return 2;                   // SHORT/SSHORT
        case 4: case 9: case 11: return 4;          // LONG/SLONG/FLOAT
        case 5: case 10: case 12: return 8;         // RATIONAL/SRATIONAL/DOUBLE
        default: return 0;
        }
    }
    // Raw value bytes of one IFD entry, or empty when out of bounds.
    QByteArray entryBytes(qint64 entry) const {
        const quint32 type = u16(entry + 2);
        const quint32 count = u32(entry + 4);
        const int ts = typeSize(type);
        if (ts == 0) return {};
        const qint64 total = qint64(count) * ts;
        if (total <= 0 || total > 1024 * 1024) return {};
        const qint64 at = total <= 4 ? entry + 8 : qint64(u32(entry + 8));
        if (at < 0 || at + total > buf.size()) return {};
        return buf.mid(int(at), int(total));
    }
    // Find `tag` in the IFD at `ifdOff`; returns entry offset or -1.
    qint64 find(quint32 ifdOff, quint32 tag) const {
        if (ifdOff == 0) return -1;
        const quint32 count = u16(ifdOff);
        if (count > 256) return -1; // a real IFD never has this many
        for (quint32 i = 0; i < count; ++i) {
            const qint64 e = qint64(ifdOff) + 2 + qint64(i) * 12;
            if (e + 12 > buf.size()) return -1;
            if (u16(e) == tag) return e;
        }
        return -1;
    }
    QString ascii(quint32 ifd, quint32 tag) const {
        const qint64 e = find(ifd, tag);
        if (e < 0 || u16(e + 2) != 2) return {};
        QByteArray raw = entryBytes(e);
        const int nul = raw.indexOf('\0');
        if (nul >= 0) raw.truncate(nul);
        QString s = QString::fromUtf8(raw).trimmed();
        // Camera strings are plain text; drop control characters a
        // corrupt file might smuggle into the inspector.
        for (QChar& c : s) if (c.unicode() < 0x20) c = QLatin1Char(' ');
        return s.left(200).trimmed();
    }
    // First numeric value (SHORT/LONG/BYTE), -1 when absent.
    qint64 integer(quint32 ifd, quint32 tag) const {
        const qint64 e = find(ifd, tag);
        if (e < 0) return -1;
        const QByteArray raw = entryBytes(e);
        if (raw.isEmpty()) return -1;
        // Re-read through the endian helpers at the value location.
        const qint64 at = raw.size() <= 4 && u32(e + 4) * quint32(typeSize(u16(e + 2))) <= 4
            ? e + 8 : qint64(u32(e + 8));
        switch (u16(e + 2)) {
        case 1: case 7: return uchar(buf[at]);
        case 3: return u16(at);
        case 4: return u32(at);
        case 9: return s32(at);
        default: return -1;
        }
    }
    // Rationals as doubles; empty when absent/invalid (zero divisor).
    QList<double> rationals(quint32 ifd, quint32 tag) const {
        const qint64 e = find(ifd, tag);
        if (e < 0) return {};
        const quint32 type = u16(e + 2);
        if (type != 5 && type != 10) return {};
        const quint32 count = qMin<quint32>(u32(e + 4), 8);
        const qint64 at = qint64(u32(e + 8)); // rationals never inline
        QList<double> out;
        for (quint32 i = 0; i < count; ++i) {
            const qint64 p = at + qint64(i) * 8;
            if (p + 8 > buf.size()) return {};
            const double num = type == 5 ? u32(p) : s32(p);
            const double den = type == 5 ? u32(p + 4) : s32(p + 4);
            if (den == 0) return {};
            out.append(num / den);
        }
        return out;
    }
    quint32 subIfd(quint32 ifd, quint32 tag) const {
        const qint64 v = integer(ifd, tag);
        return v > 0 && v < buf.size() ? quint32(v) : 0;
    }
};

QString trimNum(double v, int decimals) {
    QString s = QString::number(v, 'f', decimals);
    if (s.contains(QLatin1Char('.'))) {
        while (s.endsWith(QLatin1Char('0'))) s.chop(1);
        if (s.endsWith(QLatin1Char('.'))) s.chop(1);
    }
    return s;
}

QVariantMap parseTiff(const QByteArray& payload) {
    QVariantMap out;
    Tiff t;
    t.buf = payload;
    if (payload.size() < 8) return out;
    if (payload.startsWith("II")) t.le = true;
    else if (payload.startsWith("MM")) t.le = false;
    else return out;
    if (t.u16(2) != 42) return out;
    const quint32 ifd0 = t.u32(4);
    if (ifd0 == 0 || ifd0 >= quint32(payload.size())) return out;
    t.ok = true;
    const quint32 exif = t.subIfd(ifd0, 0x8769);
    const quint32 gps = t.subIfd(ifd0, 0x8825);

    const QString make = t.ascii(ifd0, 0x010F);
    const QString model = t.ascii(ifd0, 0x0110);
    QString camera = model;
    if (!make.isEmpty() && !model.isEmpty()
            && !model.startsWith(make, Qt::CaseInsensitive))
        camera = make + QLatin1Char(' ') + model;
    else if (camera.isEmpty())
        camera = make;
    if (!camera.isEmpty()) out[QStringLiteral("camera")] = camera;

    const QString lens = exif ? t.ascii(exif, 0xA434) : QString();
    if (!lens.isEmpty()) out[QStringLiteral("lens")] = lens;
    const QString software = t.ascii(ifd0, 0x0131);
    if (!software.isEmpty()) out[QStringLiteral("software")] = software;
    const QString description = t.ascii(ifd0, 0x010E);
    if (!description.isEmpty()) out[QStringLiteral("description")] = description;

    QString stamp = exif ? t.ascii(exif, 0x9003) : QString();
    if (stamp.isEmpty()) stamp = t.ascii(ifd0, 0x0132);
    const QDateTime captured = QDateTime::fromString(
        stamp, QStringLiteral("yyyy:MM:dd HH:mm:ss"));
    if (captured.isValid()) {
        out[QStringLiteral("captured")] =
            captured.toString(QStringLiteral("yyyy-MM-dd HH:mm"));
        out[QStringLiteral("capturedDateTime")] = captured;
    }

    if (exif) {
        // Backend batch638: EXIF rationals are file-controlled, so
        // range-check them before formatting. The exposure
        // reciprocal went through qRound (int), so a denominator
        // past INT_MAX wrapped to "1/-2147483648 s"; absurd
        // aperture/focal/ISO values were shown as fact. Ceilings
        // are generous physical bounds, far past any real camera;
        // a value past one is corrupt, so the field is omitted
        // like a zero-divisor rational already is.
        const QList<double> exposure = t.rationals(exif, 0x829A);
        if (!exposure.isEmpty() && exposure.first() > 0
                && exposure.first() <= 7 * 24 * 3600) {
            const double v = exposure.first();
            out[QStringLiteral("exposure")] = v >= 1.0
                ? QStringLiteral("%1 s").arg(trimNum(v, 1))
                : QStringLiteral("1/%1 s")
                      .arg(qint64(std::llround(1.0 / v)));
        }
        const QList<double> aperture = t.rationals(exif, 0x829D);
        if (!aperture.isEmpty() && aperture.first() > 0
                && aperture.first() <= 1024)
            out[QStringLiteral("aperture")] =
                QStringLiteral("ƒ/%1").arg(trimNum(aperture.first(), 1));
        const qint64 iso = t.integer(exif, 0x8827);
        if (iso > 0 && iso <= 10000000)
            out[QStringLiteral("iso")] = QString::number(iso);
        const QList<double> focal = t.rationals(exif, 0x920A);
        if (!focal.isEmpty() && focal.first() > 0
                && focal.first() <= 100000)
            out[QStringLiteral("focalLength")] =
                QStringLiteral("%1 mm").arg(trimNum(focal.first(), 1));
        const qint64 focal35 = t.integer(exif, 0xA405);
        if (focal35 > 0 && focal35 <= 100000)
            out[QStringLiteral("focalLength35")] =
                QStringLiteral("%1 mm").arg(focal35);
        const qint64 flash = t.integer(exif, 0x9209);
        if (flash >= 0)
            out[QStringLiteral("flash")] = (flash & 1)
                ? QStringLiteral("Fired") : QStringLiteral("Did not fire");
    }

    // Orientation only when it says something (1 = normal, the norm).
    static const char* kOrientation[] = {
        "", "", "Mirrored horizontally", "Rotated 180°",
        "Mirrored vertically", "Mirrored + rotated 270° CW",
        "Rotated 90° CW", "Mirrored + rotated 90° CW", "Rotated 270° CW"};
    const qint64 orientation = t.integer(ifd0, 0x0112);
    if (orientation >= 2 && orientation <= 8)
        out[QStringLiteral("orientation")] =
            QString::fromUtf8(kOrientation[orientation]);

    if (gps) {
        const QString latRef = t.ascii(gps, 0x0001);
        const QString lonRef = t.ascii(gps, 0x0003);
        const QList<double> lat = t.rationals(gps, 0x0002);
        const QList<double> lon = t.rationals(gps, 0x0004);
        // Backend batch638: minutes/seconds are sexagesimal -- a
        // file claiming 80° 90' is corrupt, not 81.5°, so it must
        // not place the photo (or feed Map grouping) at all.
        auto decimal = [](const QList<double>& dms) -> double {
            if (dms.size() != 3 || dms[0] < 0 || dms[1] < 0
                    || dms[1] >= 60 || dms[2] < 0 || dms[2] >= 60)
                return -1.0;
            return dms[0] + dms[1] / 60.0 + dms[2] / 3600.0;
        };
        const double la = decimal(lat), lo = decimal(lon);
        if (la >= 0 && la <= 90 && lo >= 0 && lo <= 180
                && (latRef == QLatin1String("N") || latRef == QLatin1String("S"))
                && (lonRef == QLatin1String("E") || lonRef == QLatin1String("W"))) {
            out[QStringLiteral("location")] = QStringLiteral("%1° %2, %3° %4")
                .arg(QString::number(la, 'f', 5), latRef,
                     QString::number(lo, 'f', 5), lonRef);
            // Signed decimals for the Map places grouping; the
            // display string above stays the inspector's.
            out[QStringLiteral("latitude")] =
                latRef == QLatin1String("S") ? -la : la;
            out[QStringLiteral("longitude")] =
                lonRef == QLatin1String("W") ? -lo : lo;
        }
        const QList<double> alt = t.rationals(gps, 0x0006);
        if (!alt.isEmpty() && alt.first() >= 0
                && alt.first() <= 100000) {
            const bool below = t.integer(gps, 0x0005) == 1;
            out[QStringLiteral("altitude")] = QStringLiteral("%1 m")
                .arg(trimNum(below ? -alt.first() : alt.first(), 0));
        }
    }
    return out;
}

// ---- containers: locate the TIFF payload without reading image data ----
QByteArray jpegExif(QFile& f) {
    f.seek(2); // past SOI (caller verified FF D8)
    for (int guard = 0; guard < 64; ++guard) {
        const QByteArray hdr = f.read(4);
        if (hdr.size() < 4 || uchar(hdr[0]) != 0xFF) return {};
        const int marker = uchar(hdr[1]);
        const int len = (uchar(hdr[2]) << 8) | uchar(hdr[3]);
        if (len < 2) return {};
        if (marker == 0xDA) return {}; // start of scan: metadata is over
        if (marker == 0xE1) {
            const QByteArray seg = f.read(len - 2);
            if (seg.startsWith(QByteArray("Exif\0\0", 6)))
                return seg.mid(6);
            continue; // some other APP1 (e.g. XMP): keep scanning
        }
        if (!f.seek(f.pos() + (len - 2))) return {};
    }
    return {};
}

QByteArray pngExif(QFile& f) {
    f.seek(8); // past the PNG signature (caller verified it)
    for (int guard = 0; guard < 256; ++guard) {
        const QByteArray hdr = f.read(8);
        if (hdr.size() < 8) return {};
        const quint32 len = (quint32(uchar(hdr[0])) << 24)
            | (quint32(uchar(hdr[1])) << 16) | (quint32(uchar(hdr[2])) << 8)
            | quint32(uchar(hdr[3]));
        const QByteArray type = hdr.mid(4, 4);
        if (type == "eXIf") {
            if (len > 8 * 1024 * 1024) return {};
            return f.read(len); // raw TIFF payload, no "Exif\0\0" prefix
        }
        if (type == "IDAT" || type == "IEND") return {};
        if (!f.seek(f.pos() + qint64(len) + 4)) return {}; // data + CRC
    }
    return {};
}

QByteArray webpExif(QFile& f) {
    f.seek(12); // past RIFF<size>WEBP (caller verified it)
    for (int guard = 0; guard < 64; ++guard) {
        const QByteArray hdr = f.read(8);
        if (hdr.size() < 8) return {};
        const quint32 len = quint32(uchar(hdr[4]))
            | (quint32(uchar(hdr[5])) << 8) | (quint32(uchar(hdr[6])) << 16)
            | (quint32(uchar(hdr[7])) << 24);
        if (hdr.startsWith("EXIF")) {
            if (len > 8 * 1024 * 1024) return {};
            return f.read(len);
        }
        if (!f.seek(f.pos() + qint64(len) + (len & 1))) return {};
    }
    return {};
}

} // namespace

QVariantMap GlassExif::readExif(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray magic = f.read(12);
    QByteArray payload;
    if (magic.size() >= 2 && uchar(magic[0]) == 0xFF && uchar(magic[1]) == 0xD8)
        payload = jpegExif(f);
    else if (magic.startsWith(QByteArray("\x89PNG\r\n\x1a\n", 8)))
        payload = pngExif(f);
    else if (magic.size() >= 12 && magic.startsWith("RIFF")
             && magic.mid(8, 4) == "WEBP")
        payload = webpExif(f);
    else
        return {}; // gif/bmp/unknown: no EXIF container we claim to read
    if (payload.isEmpty()) return {};
    return parseTiff(payload);
}
