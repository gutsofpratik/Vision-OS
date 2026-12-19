#include "mimeicon.h"

namespace MimeIcon {
namespace {

void add(QStringList& out, const QString& name) {
    if (!name.isEmpty() && !out.contains(name)) out << name;
}

// Archive/package mimes themes commonly only cover generically.
bool isArchiveMime(const QString& mime) {
    static const QSet<QString> kArchives = {
        QStringLiteral("application/zip"),
        QStringLiteral("application/x-tar"),
        QStringLiteral("application/gzip"),
        QStringLiteral("application/x-gzip"),
        QStringLiteral("application/x-bzip2"),
        QStringLiteral("application/x-xz"),
        QStringLiteral("application/x-7z-compressed"),
        QStringLiteral("application/x-rar-compressed"),
        QStringLiteral("application/vnd.rar"),
        QStringLiteral("application/zstd"),
        QStringLiteral("application/x-lz4"),
        QStringLiteral("application/x-lzma"),
        QStringLiteral("application/x-compressed-tar"),
        QStringLiteral("application/x-bzip-compressed-tar"),
        QStringLiteral("application/x-xz-compressed-tar"),
        QStringLiteral("application/x-zstd-compressed-tar"),
        QStringLiteral("application/x-lz4-compressed-tar"),
        QStringLiteral("application/x-lzma-compressed-tar"),
        QStringLiteral("application/x-debian-package"),
        QStringLiteral("application/x-rpm"),
        QStringLiteral("application/vnd.android.package-archive"),
    };
    return kArchives.contains(mime);
}

} // namespace

QStringList candidates(const QString& mimeIn, bool isDir) {
    QStringList out;
    if (isDir) {
        add(out, QStringLiteral("folder"));
        add(out, QStringLiteral("inode-directory"));
        return out;
    }
    // Strip parameters ("text/plain; charset=utf-8") and case.
    QString mime = mimeIn.section(QLatin1Char(';'), 0, 0)
                       .trimmed().toLower();
    const int slash = mime.indexOf(QLatin1Char('/'));
    if (slash <= 0 || slash == mime.size() - 1) {
        add(out, QStringLiteral("application-octet-stream"));
        return out;
    }
    if (mime == QStringLiteral("inode/directory")) {
        add(out, QStringLiteral("folder"));
        add(out, QStringLiteral("inode-directory"));
        return out;
    }
    if (mime == QStringLiteral("inode/symlink")) {
        add(out, QStringLiteral("inode-symlink"));
        add(out, QStringLiteral("emblem-symbolic-link"));
        return out;
    }
    const QString type = mime.left(slash);
    const QString subtype = mime.mid(slash + 1);

    // Exact freedesktop name, then the dots-flattened spelling
    // some themes use for vnd.* subtypes.
    QString exact = mime;
    exact.replace(QLatin1Char('/'), QLatin1Char('-'));
    add(out, exact);
    QString flat = exact;
    flat.replace(QLatin1Char('.'), QLatin1Char('-'));
    flat.replace(QLatin1Char('+'), QLatin1Char('-'));
    add(out, flat);
    // "application/x-foo" is often shipped as "application-foo".
    if (subtype.startsWith(QStringLiteral("x-")))
        add(out, type + QLatin1Char('-') + subtype.mid(2));

    // Well-known aliases themes actually ship.
    if (isArchiveMime(mime))
        add(out, QStringLiteral("package-x-generic"));
    if (mime.contains(QStringLiteral("opendocument.text"))
        || mime == QStringLiteral("application/msword")
        || mime.contains(QStringLiteral("wordprocessingml")))
        add(out, QStringLiteral("x-office-document"));
    if (mime.contains(QStringLiteral("opendocument.spreadsheet"))
        || mime == QStringLiteral("application/vnd.ms-excel")
        || mime.contains(QStringLiteral("spreadsheetml")))
        add(out, QStringLiteral("x-office-spreadsheet"));
    if (mime.contains(QStringLiteral("opendocument.presentation"))
        || mime == QStringLiteral("application/vnd.ms-powerpoint")
        || mime.contains(QStringLiteral("presentationml")))
        add(out, QStringLiteral("x-office-presentation"));
    if (mime == QStringLiteral("application/x-executable")
        || mime == QStringLiteral("application/x-sharedlib")
        || mime == QStringLiteral("application/x-pie-executable"))
        add(out, QStringLiteral("application-x-executable"));
    if (mime == QStringLiteral("text/x-shellscript")
        || mime == QStringLiteral("application/x-shellscript"))
        add(out, QStringLiteral("text-x-script"));

    // Type generics, then the universal binary fallback only
    // where it is honest (application/* and inode/*); an image
    // with no theme artwork keeps the drawn icon instead of a
    // generic binary glyph.
    if (type == QStringLiteral("image"))
        add(out, QStringLiteral("image-x-generic"));
    else if (type == QStringLiteral("audio"))
        add(out, QStringLiteral("audio-x-generic"));
    else if (type == QStringLiteral("video"))
        add(out, QStringLiteral("video-x-generic"));
    else if (type == QStringLiteral("text"))
        add(out, QStringLiteral("text-x-generic"));
    else if (type == QStringLiteral("font"))
        add(out, QStringLiteral("font-x-generic"));
    else if (type == QStringLiteral("application")
             || type == QStringLiteral("inode"))
        add(out, QStringLiteral("application-octet-stream"));
    return out;
}

QString resolve(const QStringList& candidates,
                const QSet<QString>& available) {
    for (const QString& c : candidates)
        if (available.contains(c)) return c;
    return QString();
}

namespace {

// Icon-theme names are [A-Za-z0-9._+-]; anything else (spaces
// already folded by the caller where that helps) is not a name
// a theme can hold, so it never reaches hasThemeIcon/provider.
bool isIconName(const QString& name) {
    if (name.isEmpty()) return false;
    for (const QChar c : name) {
        if (!(c.isLetterOrNumber() && c.unicode() < 128)
            && c != QLatin1Char('-') && c != QLatin1Char('_')
            && c != QLatin1Char('.') && c != QLatin1Char('+'))
            return false;
    }
    return true;
}

void addName(QStringList& out, const QString& name) {
    if (isIconName(name)) add(out, name);
}

// "foo.png" -> "foo"; a name with no image extension (or a
// dotted reverse-DNS name, whose last component is not an
// image extension) is returned whole.
QString stripImageExtension(const QString& name) {
    static const QStringList kExts = {
        QStringLiteral(".png"), QStringLiteral(".svg"),
        QStringLiteral(".xpm"), QStringLiteral(".jpg"),
        QStringLiteral(".jpeg"), QStringLiteral(".ico"),
        QStringLiteral(".svgz"),
    };
    for (const QString& ext : kExts) {
        if (name.size() > ext.size()
            && name.endsWith(ext, Qt::CaseInsensitive))
            return name.left(name.size() - ext.size());
    }
    return name;
}

} // namespace

QStringList appCandidates(const QString& iconKey,
                          const QString& desktopId) {
    QStringList out;
    QString key = iconKey.trimmed();
    if (!key.isEmpty()) {
        // A path (absolute or relative) names a file, not a
        // theme icon; only its basename stem can still match
        // theme artwork when the file itself is missing.
        const int slash = key.lastIndexOf(QLatin1Char('/'));
        if (slash >= 0) key = key.mid(slash + 1);
        key = stripImageExtension(key);
        addName(out, key);
        addName(out, key.toLower());
        QString folded = key;
        folded.replace(QLatin1Char(' '), QLatin1Char('-'));
        addName(out, folded);
        addName(out, folded.toLower());
    }
    QString stem = desktopId.trimmed();
    if (stem.endsWith(QStringLiteral(".desktop")))
        stem.chop(8);
    if (!stem.isEmpty()) {
        addName(out, stem);
        addName(out, stem.toLower());
    }
    add(out, QStringLiteral("application-x-executable"));
    return out;
}

} // namespace MimeIcon
