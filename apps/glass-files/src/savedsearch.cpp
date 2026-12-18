#include "savedsearch.h"
#include <QDir>
#include <QJsonObject>
#include <QJsonValue>
#include <QLocale>
#include <QSet>

namespace SavedSearch {

QStringList kindCategories() {
    return {QStringLiteral("folder"), QStringLiteral("image"),
            QStringLiteral("document"), QStringLiteral("audio"),
            QStringLiteral("video"), QStringLiteral("archive"),
            QStringLiteral("code"), QStringLiteral("other")};
}

QString kindCategory(const QFileInfo& fi) {
    if (fi.isDir()) return QStringLiteral("folder");
    const QString e = fi.suffix().toLower();
    static const QSet<QString> image = {
        QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
        QStringLiteral("gif"), QStringLiteral("webp"), QStringLiteral("bmp"),
        QStringLiteral("svg"), QStringLiteral("avif"), QStringLiteral("heic"),
        QStringLiteral("tiff"), QStringLiteral("tif")};
    static const QSet<QString> document = {
        QStringLiteral("pdf"), QStringLiteral("doc"), QStringLiteral("docx"),
        QStringLiteral("odt"), QStringLiteral("pages"), QStringLiteral("rtf"),
        QStringLiteral("txt"), QStringLiteral("md"), QStringLiteral("log"),
        QStringLiteral("xls"), QStringLiteral("xlsx"), QStringLiteral("ods"),
        QStringLiteral("csv"), QStringLiteral("ppt"), QStringLiteral("pptx"),
        QStringLiteral("odp"), QStringLiteral("epub")};
    static const QSet<QString> audio = {
        QStringLiteral("mp3"), QStringLiteral("wav"), QStringLiteral("flac"),
        QStringLiteral("ogg"), QStringLiteral("oga"), QStringLiteral("m4a"),
        QStringLiteral("aac"), QStringLiteral("opus")};
    static const QSet<QString> video = {
        QStringLiteral("mp4"), QStringLiteral("mkv"), QStringLiteral("mov"),
        QStringLiteral("webm"), QStringLiteral("avi"), QStringLiteral("m4v")};
    static const QSet<QString> archive = {
        QStringLiteral("zip"), QStringLiteral("tar"), QStringLiteral("gz"),
        QStringLiteral("xz"), QStringLiteral("7z"), QStringLiteral("rar"),
        QStringLiteral("bz2"), QStringLiteral("zst")};
    static const QSet<QString> code = {
        QStringLiteral("cpp"), QStringLiteral("h"), QStringLiteral("hpp"),
        QStringLiteral("c"), QStringLiteral("qml"), QStringLiteral("py"),
        QStringLiteral("js"), QStringLiteral("ts"), QStringLiteral("rs"),
        QStringLiteral("go"), QStringLiteral("java"), QStringLiteral("sh"),
        QStringLiteral("html"), QStringLiteral("css"), QStringLiteral("json"),
        QStringLiteral("xml"), QStringLiteral("toml"), QStringLiteral("yaml"),
        QStringLiteral("yml")};
    if (image.contains(e)) return QStringLiteral("image");
    if (document.contains(e)) return QStringLiteral("document");
    if (audio.contains(e)) return QStringLiteral("audio");
    if (video.contains(e)) return QStringLiteral("video");
    if (archive.contains(e)) return QStringLiteral("archive");
    if (code.contains(e)) return QStringLiteral("code");
    return QStringLiteral("other");
}

bool sanitize(Criteria* c, QString* error) {
    auto fail = [error](const QString& message) {
        if (error) *error = message;
        return false;
    };
    if (!c) return fail(QStringLiteral("No search criteria."));
    c->name = c->name.trimmed();
    c->scope = QDir::cleanPath(c->scope.trimmed());
    c->query = c->query.trimmed();
    c->kind = c->kind.trimmed().toLower();
    c->tag = c->tag.trimmed();
    if (c->name.isEmpty())
        return fail(QStringLiteral("Give the saved search a name."));
    if (c->name.contains(QLatin1Char('/')))
        return fail(QStringLiteral("A name cannot contain “/”."));
    if (c->scope.isEmpty() || !c->scope.startsWith(QLatin1Char('/')))
        return fail(QStringLiteral("The search needs a folder to search in."));
    if (!c->kind.isEmpty() && !kindCategories().contains(c->kind))
        return fail(QStringLiteral("Unknown kind: %1.").arg(c->kind));
    if (c->modifiedDays < 0 || c->modifiedDays > 36500)
        return fail(QStringLiteral("“Modified within” must be between "
                                   "1 day and 100 years, or any time."));
    if (c->minSizeBytes < 0)
        return fail(QStringLiteral("Minimum size cannot be negative."));
    if (c->query.isEmpty() && c->kind.isEmpty() && c->modifiedDays == 0
        && c->minSizeBytes == 0 && c->tag.isEmpty())
        return fail(QStringLiteral("Add at least one criterion — name, "
                                   "kind, date, size or tag — or this "
                                   "would just be the folder itself."));
    return true;
}

bool matches(const QFileInfo& fi, const Criteria& c,
             const QDateTime& now, const QStringList& tags) {
    if (!c.query.isEmpty()
        && !fi.fileName().contains(c.query, Qt::CaseInsensitive))
        return false;
    if (!c.kind.isEmpty() && kindCategory(fi) != c.kind)
        return false;
    if (c.modifiedDays > 0) {
        const QDateTime modified = fi.lastModified();
        if (!modified.isValid()) return false;
        // Future timestamps (clock skew, copied files) are recent,
        // not ancient: only the age in the past is bounded.
        if (modified < now.addDays(-c.modifiedDays)) return false;
    }
    if (c.minSizeBytes > 0 && (fi.isDir() || fi.size() < c.minSizeBytes))
        return false;
    if (!c.tag.isEmpty() && !tags.contains(c.tag))
        return false;
    return true;
}

static QString kindLabel(const QString& kind) {
    if (kind == QStringLiteral("folder")) return QStringLiteral("Folders");
    if (kind == QStringLiteral("image")) return QStringLiteral("Images");
    if (kind == QStringLiteral("document")) return QStringLiteral("Documents");
    if (kind == QStringLiteral("audio")) return QStringLiteral("Audio");
    if (kind == QStringLiteral("video")) return QStringLiteral("Video");
    if (kind == QStringLiteral("archive")) return QStringLiteral("Archives");
    if (kind == QStringLiteral("code")) return QStringLiteral("Code");
    if (kind == QStringLiteral("other")) return QStringLiteral("Other kinds");
    return QString();
}

QString summary(const Criteria& c) {
    QStringList parts;
    if (!c.query.isEmpty())
        parts.append(QStringLiteral("Name contains “%1”").arg(c.query));
    if (!c.kind.isEmpty()) parts.append(kindLabel(c.kind));
    if (c.modifiedDays == 1)
        parts.append(QStringLiteral("modified in the last 24 hours"));
    else if (c.modifiedDays > 1)
        parts.append(QStringLiteral("modified in the last %1 days")
                         .arg(c.modifiedDays));
    if (c.minSizeBytes > 0)
        parts.append(QStringLiteral("at least %1")
                         .arg(QLocale().formattedDataSize(c.minSizeBytes)));
    if (!c.tag.isEmpty())
        parts.append(QStringLiteral("tagged “%1”").arg(c.tag));
    QString scope = c.scope;
    const QString home = QDir::homePath();
    if (scope == home) scope = QStringLiteral("~");
    else if (scope.startsWith(home + QLatin1Char('/')))
        scope = QStringLiteral("~") + scope.mid(home.size());
    parts.append(QStringLiteral("in %1%2")
                     .arg(scope, c.recursive
                                     ? QStringLiteral(" (including subfolders)")
                                     : QString()));
    return parts.join(QStringLiteral(" · "));
}

QJsonArray toJson(const QList<Criteria>& list) {
    QJsonArray array;
    for (const Criteria& c : list) {
        QJsonObject o;
        o[QStringLiteral("name")] = c.name;
        o[QStringLiteral("scope")] = c.scope;
        o[QStringLiteral("query")] = c.query;
        o[QStringLiteral("kind")] = c.kind;
        o[QStringLiteral("modifiedDays")] = c.modifiedDays;
        // JSON numbers are doubles; sizes stay exact below 2^53.
        o[QStringLiteral("minSizeBytes")] = double(c.minSizeBytes);
        o[QStringLiteral("tag")] = c.tag;
        o[QStringLiteral("recursive")] = c.recursive;
        array.append(o);
    }
    return array;
}

QList<Criteria> fromJson(const QJsonArray& array) {
    QList<Criteria> out;
    QSet<QString> seenNames;
    for (const QJsonValue& v : array) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        Criteria c;
        c.name = o.value(QStringLiteral("name")).toString();
        c.scope = o.value(QStringLiteral("scope")).toString();
        c.query = o.value(QStringLiteral("query")).toString();
        c.kind = o.value(QStringLiteral("kind")).toString();
        c.modifiedDays = o.value(QStringLiteral("modifiedDays")).toInt();
        c.minSizeBytes =
            qint64(o.value(QStringLiteral("minSizeBytes")).toDouble());
        c.tag = o.value(QStringLiteral("tag")).toString();
        c.recursive = o.value(QStringLiteral("recursive")).toBool(true);
        if (!sanitize(&c)) continue;
        const QString key = c.name.toLower();
        if (seenNames.contains(key)) continue;
        seenNames.insert(key);
        out.append(c);
    }
    return out;
}

} // namespace SavedSearch
