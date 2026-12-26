// Standalone harness for src/exif.cpp: crafts JPEG/PNG/WebP files
// with real EXIF blocks (both endiannesses, GPS, corrupt variants)
// in a temp dir and checks every formatted field the inspector shows.
#include "exif.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0, checks = 0;
static void expect(const QString& what, const QString& got, const QString& want) {
    ++checks;
    if (got != want) {
        ++failures;
        std::printf("FAIL %s: got [%s] want [%s]\n", qPrintable(what),
                    qPrintable(got), qPrintable(want));
    }
}
static void expectTrue(const QString& what, bool cond) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", qPrintable(what)); }
}

// ---- tiny TIFF builder -------------------------------------------------
struct Entry {
    quint16 tag, type;
    quint32 count;
    QByteArray data; // raw value bytes, already in file endianness
};
struct Builder {
    bool le;
    explicit Builder(bool littleEndian) : le(littleEndian) {}
    QByteArray u16(quint32 v) const {
        QByteArray b(2, 0);
        b[le ? 0 : 1] = char(v & 0xFF); b[le ? 1 : 0] = char((v >> 8) & 0xFF);
        return b;
    }
    QByteArray u32(quint32 v) const {
        QByteArray b(4, 0);
        for (int i = 0; i < 4; ++i) b[le ? i : 3 - i] = char((v >> (8 * i)) & 0xFF);
        return b;
    }
    Entry ascii(quint16 tag, const QString& s) const {
        QByteArray d = s.toLatin1(); d.append('\0');
        return {tag, 2, quint32(d.size()), d};
    }
    Entry shorts(quint16 tag, std::initializer_list<quint32> vs) const {
        QByteArray d; for (quint32 v : vs) d += u16(v);
        return {tag, 3, quint32(vs.size()), d};
    }
    Entry bytes(quint16 tag, std::initializer_list<quint32> vs) const {
        QByteArray d; for (quint32 v : vs) d.append(char(v));
        return {tag, 1, quint32(vs.size()), d};
    }
    Entry longs(quint16 tag, std::initializer_list<quint32> vs) const {
        QByteArray d; for (quint32 v : vs) d += u32(v);
        return {tag, 4, quint32(vs.size()), d};
    }
    Entry rationals(quint16 tag,
                    std::initializer_list<std::pair<quint32, quint32>> vs) const {
        QByteArray d;
        for (auto [n, dn] : vs) { d += u32(n); d += u32(dn); }
        return {tag, 5, quint32(vs.size()), d};
    }
    // header + IFD0 (+Exif/GPS sub-IFDs when non-empty) + external data.
    // Sub-IFD pointer entries are added to IFD0 automatically.
    QByteArray tiff(QList<Entry> ifd0, QList<Entry> exif, QList<Entry> gps) const {
        const int ifd0Count = ifd0.size() + (exif.isEmpty() ? 0 : 1)
                            + (gps.isEmpty() ? 0 : 1);
        const int ifd0Size = 2 + ifd0Count * 12 + 4;
        const int exifOff = 8 + ifd0Size;
        const int exifSize = exif.isEmpty() ? 0 : 2 + exif.size() * 12 + 4;
        const int gpsOff = exifOff + exifSize;
        const int gpsSize = gps.isEmpty() ? 0 : 2 + gps.size() * 12 + 4;
        const int dataOff = gpsOff + gpsSize;
        if (!exif.isEmpty()) ifd0.append(longs(0x8769, {quint32(exifOff)}));
        if (!gps.isEmpty()) ifd0.append(longs(0x8825, {quint32(gpsOff)}));
        QByteArray external;
        auto writeIfd = [&](const QList<Entry>& entries) {
            QByteArray out = u16(quint32(entries.size()));
            for (const Entry& e : entries) {
                out += u16(e.tag); out += u16(e.type); out += u32(e.count);
                if (e.data.size() <= 4) {
                    out += e.data.leftJustified(4, '\0');
                } else {
                    out += u32(quint32(dataOff + external.size()));
                    external += e.data;
                    if (external.size() & 1) external.append('\0');
                }
            }
            out += u32(0); // next IFD
            return out;
        };
        QByteArray out = le ? QByteArray("II") : QByteArray("MM");
        out += u16(42); out += u32(8);
        out += writeIfd(ifd0);
        if (!exif.isEmpty()) out += writeIfd(exif);
        if (!gps.isEmpty()) out += writeIfd(gps);
        out += external;
        return out;
    }
};

static QString writeFile(const QDir& dir, const QString& name, const QByteArray& bytes) {
    const QString path = dir.filePath(name);
    QFile f(path);
    f.open(QIODevice::WriteOnly); f.write(bytes); f.close();
    return path;
}
static QByteArray jpeg(const QByteArray& tiffPayload) {
    QByteArray seg = QByteArray("Exif\0\0", 6) + tiffPayload;
    QByteArray out("\xFF\xD8\xFF\xE1", 4);
    const int len = seg.size() + 2;
    out.append(char((len >> 8) & 0xFF)); out.append(char(len & 0xFF));
    out += seg;
    out += QByteArray("\xFF\xDA", 2); // start of scan
    return out;
}
static QByteArray png(const QByteArray& tiffPayload) {
    QByteArray out("\x89PNG\r\n\x1a\n", 8);
    auto chunk = [](const char* type, const QByteArray& data) {
        QByteArray c;
        const quint32 len = quint32(data.size());
        for (int i = 3; i >= 0; --i) c.append(char((len >> (8 * i)) & 0xFF));
        c += QByteArray(type, 4); c += data; c += QByteArray(4, 0); // CRC unread
        return c;
    };
    out += chunk("IHDR", QByteArray(13, 0));
    out += chunk("eXIf", tiffPayload);
    out += chunk("IEND", {});
    return out;
}
static QByteArray webp(const QByteArray& tiffPayload) {
    QByteArray chunk = QByteArray("EXIF", 4);
    const quint32 len = quint32(tiffPayload.size());
    for (int i = 0; i < 4; ++i) chunk.append(char((len >> (8 * i)) & 0xFF));
    chunk += tiffPayload;
    if (len & 1) chunk.append('\0');
    QByteArray out = QByteArray("RIFF", 4);
    const quint32 riffLen = 4 + quint32(chunk.size());
    for (int i = 0; i < 4; ++i) out.append(char((riffLen >> (8 * i)) & 0xFF));
    out += QByteArray("WEBP", 4); out += chunk;
    return out;
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 2;
    const QDir dir(tmp.path());
    auto get = [](const QVariantMap& m, const char* key) {
        return m.value(QLatin1String(key)).toString();
    };

    // 1. Little-endian JPEG, full camera block + GPS.
    {
        Builder b(true);
        const QByteArray t = b.tiff(
            {b.ascii(0x010F, "Canon"), b.ascii(0x0110, "Canon EOS R6"),
             b.ascii(0x0131, "Adobe Lightroom"), b.ascii(0x010E, "Harbour at dusk"),
             b.shorts(0x0112, {6}), b.ascii(0x0132, "2026:12:18 14:32:05")},
            {b.ascii(0x9003, "2026:12:17 09:15:30"),
             b.rationals(0x829A, {{1, 250}}), b.rationals(0x829D, {{28, 10}}),
             b.shorts(0x8827, {400}), b.rationals(0x920A, {{24, 1}}),
             b.shorts(0xA405, {36}), b.shorts(0x9209, {1}),
             b.ascii(0xA434, "RF24-105mm F4 L")},
            {b.ascii(0x0001, "N"), b.rationals(0x0002, {{19, 1}, {4, 1}, {336, 10}}),
             b.ascii(0x0003, "E"), b.rationals(0x0004, {{72, 1}, {52, 1}, {3992, 100}}),
             b.bytes(0x0005, {0}), b.rationals(0x0006, {{12, 1}})});
        const QVariantMap m = GlassExif::readExif(writeFile(dir, "full.jpg", jpeg(t)));
        expect("camera dedupes make", get(m, "camera"), "Canon EOS R6");
        expect("lens", get(m, "lens"), "RF24-105mm F4 L");
        expect("software", get(m, "software"), "Adobe Lightroom");
        expect("description", get(m, "description"), "Harbour at dusk");
        expect("captured prefers original", get(m, "captured"), "2026-12-17 09:15");
        expect("exposure", get(m, "exposure"), "1/250 s");
        expect("aperture", get(m, "aperture"), QString::fromUtf8("ƒ/2.8"));
        expect("iso", get(m, "iso"), "400");
        expect("focal", get(m, "focalLength"), "24 mm");
        expect("focal35", get(m, "focalLength35"), "36 mm");
        expect("flash fired", get(m, "flash"), "Fired");
        expect("orientation", get(m, "orientation"),
               QString::fromUtf8("Rotated 90° CW"));
        expect("location", get(m, "location"),
               QString::fromUtf8("19.07600° N, 72.87776° E"));
        expect("altitude", get(m, "altitude"), "12 m");
        expectTrue("signed latitude/longitude for Map",
                   qAbs(m.value("latitude").toDouble() - 19.076) < 0.00001
                       && qAbs(m.value("longitude").toDouble() - 72.87776)
                              < 0.00001);
        expectTrue("capturedDateTime valid",
                   m.value("capturedDateTime").toDateTime().isValid());
    }
    // 2. Big-endian PNG eXIf, phone-style block, no GPS.
    {
        Builder b(false);
        const QByteArray t = b.tiff(
            {b.ascii(0x010F, "Apple"), b.ascii(0x0110, "iPhone 16 Pro"),
             b.shorts(0x0112, {1}), b.ascii(0x0132, "2026:01:02 03:04:05")},
            {b.rationals(0x829A, {{2, 1}}), b.rationals(0x829D, {{18, 10}}),
             b.shorts(0x8827, {64}), b.rationals(0x920A, {{42, 10}}),
             b.shorts(0x9209, {0})},
            {});
        const QVariantMap m = GlassExif::readExif(writeFile(dir, "phone.png", png(t)));
        expect("BE camera joins make", get(m, "camera"), "Apple iPhone 16 Pro");
        expect("BE captured falls back to DateTime", get(m, "captured"),
               "2026-01-02 03:04");
        expect("long exposure", get(m, "exposure"), "2 s");
        expect("BE aperture", get(m, "aperture"), QString::fromUtf8("ƒ/1.8"));
        expect("BE iso", get(m, "iso"), "64");
        expect("decimal focal", get(m, "focalLength"), "4.2 mm");
        expect("flash did not fire", get(m, "flash"), "Did not fire");
        expectTrue("normal orientation omitted", !m.contains("orientation"));
        expectTrue("no GPS, no location", !m.contains("location"));
        expectTrue("no GPS, no coordinates", !m.contains("latitude"));
    }
    // 3. WebP EXIF chunk, model only; S/W GPS + below-sea altitude.
    {
        Builder b(true);
        const QByteArray t = b.tiff(
            {b.ascii(0x0110, "Pixel 9")}, {},
            {b.ascii(0x0001, "S"), b.rationals(0x0002, {{33, 1}, {51, 1}, {0, 1}}),
             b.ascii(0x0003, "W"), b.rationals(0x0004, {{151, 1}, {12, 1}, {0, 1}}),
             b.bytes(0x0005, {1}), b.rationals(0x0006, {{5, 1}})});
        const QVariantMap m = GlassExif::readExif(writeFile(dir, "x.webp", webp(t)));
        expect("webp model", get(m, "camera"), "Pixel 9");
        expect("S/W location", get(m, "location"),
               QString::fromUtf8("33.85000° S, 151.20000° W"));
        expect("below-sea altitude", get(m, "altitude"), "-5 m");
        expectTrue("S/W coordinates are negative",
                   m.value("latitude").toDouble() < 0
                       && m.value("longitude").toDouble() < 0);
    }
    // 4. No EXIF anywhere -> empty map, honestly.
    {
        const QByteArray plainJpeg("\xFF\xD8\xFF\xE0\x00\x10JFIF\0", 11);
        expectTrue("jpeg without exif is empty",
                   GlassExif::readExif(writeFile(dir, "plain.jpg", plainJpeg)).isEmpty());
        expectTrue("gif is empty",
                   GlassExif::readExif(writeFile(dir, "x.gif", "GIF89a....")).isEmpty());
        expectTrue("missing file is empty",
                   GlassExif::readExif(dir.filePath("nope.jpg")).isEmpty());
        expectTrue("empty file is empty",
                   GlassExif::readExif(writeFile(dir, "e.jpg", {})).isEmpty());
    }
    // 5. Corrupt blocks: no crash, no invented fields.
    {
        Builder b(true);
        QByteArray t = b.tiff({b.ascii(0x0110, "GoodCam")},
                              {b.rationals(0x829A, {{1, 0}})}, {}); // zero divisor
        QVariantMap m = GlassExif::readExif(writeFile(dir, "zdiv.jpg", jpeg(t)));
        expect("zero-divisor keeps camera", get(m, "camera"), "GoodCam");
        expectTrue("zero-divisor drops exposure", !m.contains("exposure"));

        QByteArray truncated = t.left(20);
        m = GlassExif::readExif(writeFile(dir, "trunc.jpg", jpeg(truncated)));
        expectTrue("truncated tiff does not crash", true);

        QByteArray bogus = b.tiff({b.ascii(0x0110, "Cam")}, {}, {});
        bogus[4] = char(0xFF); bogus[5] = char(0xFF); // IFD0 offset far away
        bogus[6] = char(0xFF); bogus[7] = char(0x7F);
        m = GlassExif::readExif(writeFile(dir, "bogus.jpg", jpeg(bogus)));
        expectTrue("bogus IFD offset is empty", m.isEmpty());

        QByteArray badMagic = b.tiff({b.ascii(0x0110, "Cam")}, {}, {});
        badMagic[2] = char(0xFF); // magic 42 -> garbage
        m = GlassExif::readExif(writeFile(dir, "badmagic.jpg", jpeg(badMagic)));
        expectTrue("bad TIFF magic is empty", m.isEmpty());
    }
    // 6. Formatting edges: whole aperture, 1/3 s, ISO as LONG.
    {
        Builder b(true);
        const QByteArray t = b.tiff(
            {b.ascii(0x0110, "Cam")},
            {b.rationals(0x829A, {{10, 30}}), b.rationals(0x829D, {{8, 1}}),
             b.longs(0x8827, {12800})},
            {});
        const QVariantMap m = GlassExif::readExif(writeFile(dir, "edge.jpg", jpeg(t)));
        expect("third-second exposure", get(m, "exposure"), "1/3 s");
        expect("whole aperture", get(m, "aperture"), QString::fromUtf8("ƒ/8"));
        expect("ISO as LONG", get(m, "iso"), "12800");
    }

    // 7. Backend batch638: file-controlled rationals are range-
    // checked before formatting. An extreme exposure denominator
    // used to qRound-overflow into "1/-2147483648 s"; absurd
    // aperture/focal/altitude/ISO values and GPS minutes past 59
    // were shown as fact instead of being omitted.
    {
        Builder b(true);
        const QByteArray t = b.tiff(
            {b.ascii(0x0110, "Cam")},
            {b.rationals(0x829A, {{1, 4294967295u}}),
             b.rationals(0x829D, {{4294967295u, 1}}),
             b.longs(0x8827, {4294967295u}),
             b.rationals(0x920A, {{4294967295u, 1}}),
             b.longs(0xA405, {4294967295u})},
            {b.ascii(0x0001, "N"),
             b.rationals(0x0002, {{80, 1}, {90, 1}, {0, 1}}),
             b.ascii(0x0003, "E"),
             b.rationals(0x0004, {{72, 1}, {52, 1}, {60, 1}}),
             b.bytes(0x0005, {0}),
             b.rationals(0x0006, {{4294967295u, 1}})});
        const QVariantMap m = GlassExif::readExif(writeFile(dir, "extreme.jpg", jpeg(t)));
        expect("extreme exposure denominator", get(m, "exposure"),
               "1/4294967295 s");
        expectTrue("absurd aperture omitted", !m.contains("aperture"));
        expectTrue("absurd ISO omitted", !m.contains("iso"));
        expectTrue("absurd focal omitted", !m.contains("focalLength"));
        expectTrue("absurd focal35 omitted", !m.contains("focalLength35"));
        expectTrue("GPS minutes/seconds past 59 omitted",
                   !m.contains("location") && !m.contains("latitude"));
        expectTrue("absurd altitude omitted", !m.contains("altitude"));
        // Generous-but-real values still show.
        const QByteArray t2 = b.tiff(
            {b.ascii(0x0110, "Cam")},
            {b.rationals(0x829A, {{1, 32000}}),
             b.rationals(0x829D, {{64, 1}}),
             b.longs(0x8827, {409600}),
             b.rationals(0x920A, {{1200, 1}})},
            {b.ascii(0x0001, "N"),
             b.rationals(0x0002, {{89, 1}, {59, 1}, {5999, 100}}),
             b.ascii(0x0003, "E"),
             b.rationals(0x0004, {{179, 1}, {59, 1}, {5999, 100}}),
             b.bytes(0x0005, {0}), b.rationals(0x0006, {{8848, 1}})});
        const QVariantMap m2 = GlassExif::readExif(writeFile(dir, "real.jpg", jpeg(t2)));
        expect("fast real exposure", get(m2, "exposure"), "1/32000 s");
        expect("small real aperture", get(m2, "aperture"),
               QString::fromUtf8("ƒ/64"));
        expect("high real ISO", get(m2, "iso"), "409600");
        expect("long real focal", get(m2, "focalLength"), "1200 mm");
        expectTrue("edge-of-range GPS kept", m2.contains("location"));
        expect("Everest altitude", get(m2, "altitude"), "8848 m");
    }

    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
