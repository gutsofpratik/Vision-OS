#include "backend.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QTransform>
#include <QDesktopServices>
#include <QUrl>
#include <QDateTime>
#include <QSaveFile>
#include <algorithm>
#include <cmath>

PhotosBackend::PhotosBackend(QObject* parent) : QObject(parent) { loadFavourites(); }
static QString favouritesFile() {
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
        + QStringLiteral("/favourites.json");
}
void PhotosBackend::loadFavourites() {
    QFile f(favouritesFile());
    if (!f.open(QIODevice::ReadOnly)) return;
    QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    for (const QJsonValue& v : doc.array()) if (v.isString()) m_favourites.append(v.toString());
}
bool PhotosBackend::saveFavourites() {
    QDir().mkpath(QFileInfo(favouritesFile()).absolutePath());
    QSaveFile f(favouritesFile());
    if (!f.open(QIODevice::WriteOnly)) return false;
    QJsonArray arr; for (const QString& p : m_favourites) arr.append(p);
    QByteArray bytes = QJsonDocument(arr).toJson();
    return f.write(bytes) == bytes.size() && f.commit();
}
QString PhotosBackend::picturesDir() const {
    return QDir::homePath() + QStringLiteral("/Pictures");
}

// Capture date from EXIF (JPEG APP1): DateTimeOriginal (0x9003 in
// the Exif IFD), else IFD0 DateTime (0x0132). Grouping by file
// mtime put every imported/copied photo in the import month;
// the camera's own timestamp is the honest group key. Returns an
// invalid QDateTime when absent/unparseable (caller falls back
// to mtime and labels the source).
static QDateTime exifCaptureDate(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray head = f.read(256 * 1024);
    if (head.size() < 4 || uchar(head[0]) != 0xFF || uchar(head[1]) != 0xD8)
        return {}; // not JPEG
    int pos = 2;
    while (pos + 4 <= head.size()) {
        if (uchar(head[pos]) != 0xFF) return {};
        const int marker = uchar(head[pos + 1]);
        const int len = (uchar(head[pos + 2]) << 8) | uchar(head[pos + 3]);
        if (len < 2 || pos + 2 + len > head.size()) return {};
        if (marker == 0xE1 && head.mid(pos + 4, 6) == QByteArray("Exif\0\0", 6)) {
            const int tiff = pos + 10;
            const bool le = head.mid(tiff, 2) == "II";
            if (!le && head.mid(tiff, 2) != "MM") return {};
            auto u16 = [&](int off) -> quint32 {
                if (off < 0 || tiff + off + 2 > head.size()) return 0;
                const uchar a = uchar(head[tiff + off]);
                const uchar b = uchar(head[tiff + off + 1]);
                return le ? quint32(a | (b << 8)) : quint32((a << 8) | b);
            };
            auto u32 = [&](int off) -> quint32 {
                if (off < 0 || tiff + off + 4 > head.size()) return 0;
                quint32 v = 0;
                for (int i = 0; i < 4; ++i) {
                    const uchar c = uchar(head[tiff + off + i]);
                    v |= le ? (quint32(c) << (8 * i))
                            : (quint32(c) << (8 * (3 - i)));
                }
                return v;
            };
            if (u16(2) != 42) return {};
            // Walk an IFD; return the ASCII value of `tag` or "".
            auto tagString = [&](quint32 ifdOff, quint32 tag) -> QString {
                const quint32 count = u16(int(ifdOff));
                for (quint32 i = 0; i < count; ++i) {
                    const int e = int(ifdOff) + 2 + int(i) * 12;
                    if (u16(e) != tag) continue;
                    const quint32 n = u32(e + 4); // byte count
                    const int at = n <= 4 ? tiff + e + 8
                                          : tiff + int(u32(e + 8));
                    if (at < 0 || at >= head.size()) return {};
                    return QString::fromLatin1(
                        head.mid(at, qMin<quint32>(n, 32))).trimmed();
                }
                return {};
            };
            auto tagLong = [&](quint32 ifdOff, quint32 tag) -> quint32 {
                const quint32 count = u16(int(ifdOff));
                for (quint32 i = 0; i < count; ++i) {
                    const int e = int(ifdOff) + 2 + int(i) * 12;
                    if (u16(e) == tag) return u32(e + 8);
                }
                return 0;
            };
            const quint32 ifd0 = u32(4);
            QString stamp;
            const quint32 exifIfd = tagLong(ifd0, 0x8769);
            if (exifIfd) stamp = tagString(exifIfd, 0x9003);
            if (stamp.isEmpty()) stamp = tagString(ifd0, 0x0132);
            const QDateTime dt = QDateTime::fromString(
                stamp, QStringLiteral("yyyy:MM:dd HH:mm:ss"));
            return dt.isValid() ? dt : QDateTime();
        }
        if (marker == 0xDA) break; // start of scan: no more metadata
        pos += 2 + len;
    }
    return {};
}
void PhotosBackend::rebuildItems() {
    m_items.clear();
    for (const QString& path : m_photos) {
        QFileInfo info(path);
        QImageReader reader(path);
        QSize size = reader.size();
        const QDateTime exif = exifCaptureDate(path);
        const bool fromExif = exif.isValid();
        const QDateTime captured = fromExif ? exif : info.lastModified();
        double aspect = (size.width() > 0 && size.height() > 0)
            ? double(size.width()) / double(size.height()) : 1.0;
        m_items.append(QVariantMap{
            {QStringLiteral("path"), path},
            {QStringLiteral("name"), info.fileName()},
            {QStringLiteral("folder"), info.absolutePath()},
            {QStringLiteral("width"), size.width()},
            {QStringLiteral("height"), size.height()},
            {QStringLiteral("aspect"), qBound(0.35, aspect, 3.2)},
            {QStringLiteral("sizeKb"), qint64(info.size() / 1024)},
            {QStringLiteral("modified"), info.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm"))},
            {QStringLiteral("modifiedEpoch"), info.lastModified().toSecsSinceEpoch()},
            {QStringLiteral("capturedEpoch"), captured.toSecsSinceEpoch()},
            {QStringLiteral("dateSource"), fromExif
                 ? QStringLiteral("exif") : QStringLiteral("file")},
            {QStringLiteral("favourite"), m_favourites.contains(path)},
            {QStringLiteral("format"), QString::fromLatin1(reader.format()).toUpper()}});
    }
}
void PhotosBackend::refresh() {
    m_all.clear();
    QString root = QDir::homePath() + QStringLiteral("/Pictures");
    QStringList filters{QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"), QStringLiteral("*.png"),
                        QStringLiteral("*.webp"), QStringLiteral("*.gif"), QStringLiteral("*.bmp")};
    QDirIterator it(root, filters, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext() && m_all.size() < 5000) m_all.append(it.next());
    m_all.sort(Qt::CaseInsensitive);
    m_albums.clear();
    m_albums.append(QVariantMap{{QStringLiteral("name"), QStringLiteral("All Photos")},
        {QStringLiteral("path"), QString()}, {QStringLiteral("count"), m_all.size()},
        {QStringLiteral("cover"), m_all.isEmpty() ? QString() : m_all.first()}});
    QStringList liveFavourites;
    for (const QString& p : m_favourites)
        if (QFileInfo::exists(p)) liveFavourites.append(p);
    m_albums.append(QVariantMap{{QStringLiteral("name"), QStringLiteral("Favourites")},
        {QStringLiteral("path"), QStringLiteral("favourites")},
        {QStringLiteral("count"), liveFavourites.size()},
        {QStringLiteral("cover"), liveFavourites.isEmpty() ? QString() : liveFavourites.first()}});
    QString newest;
    for (const QString& p : m_all)
        if (newest.isEmpty()
            || QFileInfo(p).lastModified() > QFileInfo(newest).lastModified())
            newest = p;
    m_albums.append(QVariantMap{{QStringLiteral("name"), QStringLiteral("Recents")},
        {QStringLiteral("path"), QStringLiteral("recents")},
        {QStringLiteral("count"), qMin(m_all.size(), 200)},
        {QStringLiteral("cover"), newest}});
    // One album per immediate subfolder that actually contains photos.
    QHash<QString, QStringList> byFolder;
    for (const QString& p : m_all) {
        QString rel = QDir(root).relativeFilePath(p);
        QStringList parts = rel.split(QLatin1Char('/'));
        if (parts.size() > 1) byFolder[parts.first()].append(p);
    }
    // Empty subfolders are real albums too (a just-created album must
    // appear in the sidebar before its first photo lands).
    for (const QString& d : QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        if (!byFolder.contains(d)) byFolder[d] = QStringList();
    QStringList names = byFolder.keys(); names.sort(Qt::CaseInsensitive);
    for (const QString& name : names)
        m_albums.append(QVariantMap{{QStringLiteral("name"), name},
            {QStringLiteral("path"), root + QLatin1Char('/') + name},
            {QStringLiteral("count"), byFolder[name].size()},
            {QStringLiteral("cover"), byFolder[name].isEmpty() ? QString() : byFolder[name].first()}});
    if (!QDir(root).exists())
        m_status = QStringLiteral("~/Pictures does not exist yet — nothing to show, nothing seeded.");
    else if (m_all.size() >= 5000 && it.hasNext())
        m_status = QStringLiteral("Showing the first 5,000 photos — this library is larger than Photos can list yet.");
    else
        m_status = QStringLiteral("%1 photos").arg(m_all.size());
    setAlbum(m_album);
}
void PhotosBackend::setAlbum(const QString& albumPath) {
    m_album = albumPath;
    if (albumPath.isEmpty()) m_photos = m_all;
    else if (albumPath == QStringLiteral("favourites")) {
        m_photos.clear();
        for (const QString& p : m_favourites) if (QFileInfo::exists(p)) m_photos.append(p);
    } else if (albumPath == QStringLiteral("recents")) {
        m_photos = m_all;
        std::sort(m_photos.begin(), m_photos.end(), [](const QString& a, const QString& b) {
            return QFileInfo(a).lastModified() > QFileInfo(b).lastModified();
        });
        if (m_photos.size() > 200) m_photos = m_photos.mid(0, 200);
    } else {
        m_photos.clear();
        QString prefix = albumPath.endsWith(QLatin1Char('/')) ? albumPath : albumPath + QLatin1Char('/');
        for (const QString& p : m_all) if (p.startsWith(prefix)) m_photos.append(p);
    }
    rebuildItems();
    emit changed();
}
QVariantMap PhotosBackend::metadata(const QString& path) const {
    QFileInfo info(path);
    QImageReader reader(path);
    QSize size = reader.size();
    return {{QStringLiteral("name"), info.fileName()},
            {QStringLiteral("folder"), info.absolutePath()},
            {QStringLiteral("sizeKb"), qint64(info.size() / 1024)},
            {QStringLiteral("modified"), info.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm"))},
            {QStringLiteral("captured"), (exifCaptureDate(path).isValid()
                 ? exifCaptureDate(path) : info.lastModified())
                 .toString(QStringLiteral("yyyy-MM-dd HH:mm"))},
            {QStringLiteral("width"), size.width()}, {QStringLiteral("height"), size.height()},
            {QStringLiteral("format"), QString::fromLatin1(reader.format()).toUpper()},
            {QStringLiteral("readable"), reader.canRead()},
            {QStringLiteral("megapixels"),
             size.width() > 0 ? QString::number(size.width() * double(size.height()) / 1e6, 'f', 1)
                              : QString()},
            {QStringLiteral("path"), path}};
}
bool PhotosBackend::isFavourite(const QString& path) const { return m_favourites.contains(path); }
void PhotosBackend::toggleFavourite(const QString& path) {
    if (m_favourites.contains(path)) m_favourites.removeAll(path);
    else m_favourites.append(path);
    bool saved = saveFavourites();
    refresh();
    if (!saved) {
        m_status = QStringLiteral("favourite changed for this session only — could not write %1").arg(favouritesFile());
        emit changed();
    }
}
QString PhotosBackend::editCopy(const QString& path, const QString& op) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    QImage img = reader.read();
    if (img.isNull()) {
        m_status = QStringLiteral("could not decode %1: %2").arg(QFileInfo(path).fileName(), reader.errorString());
        emit changed(); return QString();
    }
    if (reader.supportsAnimation() && reader.imageCount() > 1) {
        m_status = QStringLiteral("%1 is animated — editing would keep only the first frame, so nothing was written.")
            .arg(QFileInfo(path).fileName());
        emit changed(); return QString();
    }
    QImage out;
    if (op == QStringLiteral("rotate-left")) out = img.transformed(QTransform().rotate(-90));
    else if (op == QStringLiteral("rotate-right")) out = img.transformed(QTransform().rotate(90));
    else if (op == QStringLiteral("flip-horizontal")) out = img.mirrored(true, false);
    else if (op == QStringLiteral("flip-vertical")) out = img.mirrored(false, true);
    else if (op == QStringLiteral("centre-square")) {
        int side = qMin(img.width(), img.height());
        out = img.copy((img.width() - side) / 2, (img.height() - side) / 2, side, side);
    } else if (op.startsWith(QStringLiteral("crop-"))) {
        double want = op == QStringLiteral("crop-4x3") ? 4.0 / 3.0
                    : op == QStringLiteral("crop-3x2") ? 3.0 / 2.0 : 16.0 / 9.0;
        int w = img.width(), h = img.height();
        if (double(w) / h > want) w = int(h * want); else h = int(w / want);
        out = img.copy((img.width() - w) / 2, (img.height() - h) / 2, w, h);
    } else if (op.startsWith(QStringLiteral("bright")) || op.startsWith(QStringLiteral("dark"))
               || op.contains(QStringLiteral("contrast"))) {
        double factor = op.contains(QStringLiteral("contrast"))
            ? (op.startsWith(QStringLiteral("more")) ? 1.15 : 0.87) : 1.0;
        int delta = op == QStringLiteral("brighter") ? 18 : op == QStringLiteral("darker") ? -18 : 0;
        out = img.convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < out.height(); y++) {
            QRgb* line = reinterpret_cast<QRgb*>(out.scanLine(y));
            for (int x = 0; x < out.width(); x++) {
                auto adj = [&](int v) { return qBound(0, int(std::lround((v - 128) * factor)) + 128 + delta, 255); };
                line[x] = qRgba(adj(qRed(line[x])), adj(qGreen(line[x])), adj(qBlue(line[x])), qAlpha(line[x]));
            }
        }
    } else {
        m_status = QStringLiteral("unknown edit operation: %1").arg(op); emit changed(); return QString();
    }
    QFileInfo info(path);
    QString dest = info.absolutePath() + QLatin1Char('/') + info.completeBaseName() + QStringLiteral("-edited.png");
    for (int n = 2; QFileInfo::exists(dest); n++)
        dest = info.absolutePath() + QLatin1Char('/') + info.completeBaseName()
             + QStringLiteral("-edited-") + QString::number(n) + QStringLiteral(".png");
    if (!out.save(dest, "PNG")) {
        m_status = QStringLiteral("could not write %1").arg(dest); emit changed(); return QString();
    }
    refresh();
    m_status = QStringLiteral("saved edited copy: %1 (original untouched)").arg(dest);
    emit changed();
    return dest;
}

QString PhotosBackend::adjustCopy(const QString& path, int brightness,
                                  int contrast, int saturation) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    QImage img = reader.read();
    if (img.isNull()) {
        m_status = QStringLiteral("could not decode %1: %2")
            .arg(QFileInfo(path).fileName(), reader.errorString());
        emit changed(); return QString();
    }
    if (reader.supportsAnimation() && reader.imageCount() > 1) {
        m_status = QStringLiteral("%1 is animated \u2014 editing would keep only the first frame, so nothing was written.")
            .arg(QFileInfo(path).fileName());
        emit changed(); return QString();
    }
    const double cFactor = 1.0 + qBound(-100, contrast, 100) / 100.0 * 0.6;
    const int delta = qBound(-100, brightness, 100) * 128 / 100;
    const double sFactor = 1.0 + qBound(-100, saturation, 100) / 100.0;
    QImage out = img.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < out.height(); y++) {
        QRgb* line = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < out.width(); x++) {
            int r = qRed(line[x]), g = qGreen(line[x]), b = qBlue(line[x]);
            const int grey = (r * 299 + g * 587 + b * 114) / 1000;
            auto adj = [&](int v) {
                v = int(std::lround(grey + (v - grey) * sFactor));
                return qBound(0, int(std::lround((v - 128) * cFactor)) + 128 + delta, 255);
            };
            line[x] = qRgba(adj(r), adj(g), adj(b), qAlpha(line[x]));
        }
    }
    QFileInfo info(path);
    QString dest = info.absolutePath() + QLatin1Char('/') + info.completeBaseName()
        + QStringLiteral("-edited.png");
    for (int n = 2; QFileInfo::exists(dest); n++)
        dest = info.absolutePath() + QLatin1Char('/') + info.completeBaseName()
             + QStringLiteral("-edited-") + QString::number(n) + QStringLiteral(".png");
    if (!out.save(dest, "PNG")) {
        m_status = QStringLiteral("could not write %1").arg(dest);
        emit changed(); return QString();
    }
    refresh();
    m_status = QStringLiteral("saved edited copy: %1 (original untouched)").arg(dest);
    emit changed();
    return dest;
}
QString PhotosBackend::createAlbum(const QString& name) {
    QString clean = name.trimmed();
    clean.replace(QLatin1Char('/'), QLatin1Char('-'));
    if (clean.isEmpty() || clean.startsWith(QLatin1Char('.'))) {
        // A leading dot makes a hidden folder the album list never shows.
        m_status = QStringLiteral("album name cannot be empty or start with a dot.");
        emit changed(); return QString();
    }
    QString path = picturesDir() + QLatin1Char('/') + clean;
    if (QFileInfo::exists(path)) {
        m_status = QStringLiteral("an album or file named \u201c%1\u201d already exists in ~/Pictures.").arg(clean);
        emit changed(); return QString();
    }
    if (!QDir().mkpath(path)) {
        m_status = QStringLiteral("could not create %1").arg(path);
        emit changed(); return QString();
    }
    refresh();
    setAlbum(path);
    m_status = QStringLiteral("created album \u201c%1\u201d in ~/Pictures.").arg(clean);
    emit changed();
    return path;
}
bool PhotosBackend::moveToTrash(const QString& path) {
    QString trashed;
    if (!QFile::moveToTrash(path, &trashed)) {
        m_status = QStringLiteral("could not move %1 to the trash \u2014 nothing was deleted.")
            .arg(QFileInfo(path).fileName());
        emit changed(); return false;
    }
    m_favourites.removeAll(path);
    bool saved = saveFavourites();
    refresh();
    m_status = saved
        ? QStringLiteral("moved %1 to the trash.").arg(QFileInfo(path).fileName())
        : QStringLiteral("moved %1 to the trash, but favourites could not be updated on disk.")
              .arg(QFileInfo(path).fileName());
    emit changed();
    return true;
}
static QString uniqueDest(const QString& dir, const QString& fileName) {
    QFileInfo info(fileName);
    QString dest = dir + QLatin1Char('/') + info.fileName();
    for (int n = 2; QFileInfo::exists(dest); n++)
        dest = dir + QLatin1Char('/') + info.completeBaseName()
             + QStringLiteral(" ") + QString::number(n)
             + QLatin1Char('.') + info.suffix();
    return dest;
}
int PhotosBackend::importFiles(const QStringList& urls) {
    QString root = picturesDir();
    if (!QDir().mkpath(root)) {
        m_status = QStringLiteral("could not create %1 — nothing imported.").arg(root);
        emit changed(); return 0;
    }
    static const QStringList exts{QStringLiteral("jpg"), QStringLiteral("jpeg"),
        QStringLiteral("png"), QStringLiteral("webp"), QStringLiteral("gif"),
        QStringLiteral("bmp")};
    int landed = 0, skipped = 0;
    for (const QString& u : urls) {
        QString src = u.startsWith(QStringLiteral("file://"))
            ? QUrl(u).toLocalFile() : u;
        QFileInfo info(src);
        if (!info.isFile() || !exts.contains(info.suffix().toLower())
                || info.absolutePath() == root) { skipped++; continue; }
        if (QFile::copy(src, uniqueDest(root, info.fileName()))) landed++;
        else skipped++;
    }
    m_status = landed > 0
        ? QStringLiteral("imported %1 photo(s) into ~/Pictures%2.")
              .arg(landed)
              .arg(skipped ? QStringLiteral(" (%1 skipped)").arg(skipped)
                           : QString())
        : QStringLiteral("nothing imported — drop image files that are not already in ~/Pictures.");
    QString message = m_status;
    refresh();
    m_status = message;
    emit changed();
    return landed;
}
QString PhotosBackend::copyToAlbum(const QString& path, const QString& albumPath) {
    QFileInfo info(path);
    if (!info.isFile() || !QFileInfo(albumPath).isDir()) {
        m_status = QStringLiteral("could not add %1 to that album.")
                       .arg(info.fileName());
        emit changed(); return QString();
    }
    if (info.absolutePath() == albumPath) {
        m_status = QStringLiteral("%1 is already in that album.").arg(info.fileName());
        emit changed(); return QString();
    }
    QString dest = uniqueDest(albumPath, info.fileName());
    if (!QFile::copy(path, dest)) {
        m_status = QStringLiteral("could not copy %1 into %2.")
                       .arg(info.fileName(), QFileInfo(albumPath).fileName());
        emit changed(); return QString();
    }
    refresh();
    m_status = QStringLiteral("added %1 to %2 (copy; original kept).")
                   .arg(info.fileName(), QFileInfo(albumPath).fileName());
    emit changed();
    return dest;
}
bool PhotosBackend::revealInFolder(const QString& path) {
    return QDesktopServices::openUrl(
        QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
}
