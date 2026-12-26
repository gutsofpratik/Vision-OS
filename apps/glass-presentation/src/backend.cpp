#include "backend.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

PresentationBackend::PresentationBackend(QObject* parent) : QObject(parent) {}
namespace {
// Backend batch678: a deck entry is title/body text or it is not
// a slide. loadDeck coerced every entry with toObject()/
// toString(), so non-object entries and numeric title/body in a
// shared deck loaded as blank slides with ok=true -- and the
// next Save overwrote the file with those blanks. The 2 MB byte
// cap also still admitted ~100k empty-object slides into the
// slide list. Refuse malformed entries and over-cap decks
// honestly, and refuse the same shapes on save so saveDeck
// never writes a deck loadDeck would refuse (previous deck
// left byte-exact). Missing title/body keys stay blank (a
// partial slide is still a slide); present-but-not-text is not.
constexpr int kMaxSlides = 2000;
bool jsonTextField(const QJsonObject& o, const QString& key) {
    return !o.contains(key) || o.value(key).isString();
}
bool variantTextField(const QVariantMap& m, const QString& key) {
    return !m.contains(key)
        || m.value(key).typeId() == QMetaType::QString;
}
} // namespace
static QString expandPath(const QString& path) {
    QString p = path.trimmed();
    QString home = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    if (p == QStringLiteral("~")) return home;
    if (p.startsWith(QStringLiteral("~/"))) p = home + p.mid(1);
    return QDir::cleanPath(p);
}
QVariant PresentationBackend::saveDeck(const QString& path, const QVariantList& slides) const {
    QString p = expandPath(path);
    if (p.isEmpty())
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("Type a path first, e.g. ~/Documents/deck.json")}};
    if (!QFileInfo(p).absoluteDir().exists())
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("Folder does not exist: ")
                    + QFileInfo(p).absolutePath()}};
    if (slides.size() > kMaxSlides)
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"),
                 QStringLiteral("That deck has over 2000 slides and was not saved.")}};
    QJsonArray arr;
    for (const QVariant& v : slides) {
        if (v.typeId() != QMetaType::QVariantMap)
            return QVariantMap{{QStringLiteral("ok"), false},
                    {QStringLiteral("error"),
                     QStringLiteral("A slide is not title/body text; the deck was not saved.")}};
        QVariantMap s = v.toMap();
        if (!variantTextField(s, QStringLiteral("title"))
            || !variantTextField(s, QStringLiteral("body")))
            return QVariantMap{{QStringLiteral("ok"), false},
                    {QStringLiteral("error"),
                     QStringLiteral("A slide is not title/body text; the deck was not saved.")}};
        arr << QJsonObject{{QStringLiteral("title"), s.value(QStringLiteral("title")).toString()},
                           {QStringLiteral("body"), s.value(QStringLiteral("body")).toString()}};
    }
    QSaveFile f(p);
    QByteArray data = QJsonDocument(QJsonObject{{QStringLiteral("slides"), arr}}).toJson();
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit())
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("Could not write ") + p}};
    return QVariantMap{{QStringLiteral("ok"), true}, {QStringLiteral("path"), p},
            {QStringLiteral("error"), QString()}};
}
QVariant PresentationBackend::loadDeck(const QString& path) const {
    QString p = expandPath(path);
    // Security batch117: this readAll()ed any path with no regular-file
    // or size check -- a huge shared/downloaded deck OOMs the app, and
    // a deck path symlinked to /dev/zero never finishes reading. Same
    // 2 MB cap as the Writer/Code editors and Spreadsheet loadFile;
    // regular files only, bounded read so a file growing after the
    // size check still cannot run away.
    constexpr qint64 kMaxDeckBytes = 2 * 1024 * 1024;
    QFileInfo fi(p);
    if (!fi.isFile())
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("No readable file at ") + p}};
    if (fi.size() > kMaxDeckBytes)
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"),
                 QStringLiteral("That deck is over the 2 MB limit and was not opened.")}};
    QFile f(p);
    if (!f.open(QIODevice::ReadOnly))
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("No readable file at ") + p}};
    const QByteArray data = f.read(kMaxDeckBytes + 1);
    if (data.size() > kMaxDeckBytes)
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"),
                 QStringLiteral("That deck is over the 2 MB limit and was not opened.")}};
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(data, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()
        || !doc.object().value(QStringLiteral("slides")).isArray())
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("That file is not a saved deck (JSON with a slides list).")}};
    const QJsonArray stored =
        doc.object().value(QStringLiteral("slides")).toArray();
    if (stored.size() > kMaxSlides)
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"),
                 QStringLiteral("That deck has over 2000 slides and was not opened.")}};
    QVariantList slides;
    for (const QJsonValue& v : stored) {
        if (!v.isObject())
            return QVariantMap{{QStringLiteral("ok"), false},
                    {QStringLiteral("error"),
                     QStringLiteral("That file is not a saved deck (a slide is not title/body text).")}};
        QJsonObject o = v.toObject();
        if (!jsonTextField(o, QStringLiteral("title"))
            || !jsonTextField(o, QStringLiteral("body")))
            return QVariantMap{{QStringLiteral("ok"), false},
                    {QStringLiteral("error"),
                     QStringLiteral("That file is not a saved deck (a slide is not title/body text).")}};
        slides << QVariantMap{{QStringLiteral("title"), o.value(QStringLiteral("title")).toString()},
                              {QStringLiteral("body"), o.value(QStringLiteral("body")).toString()}};
    }
    if (slides.isEmpty())
        slides << QVariantMap{{QStringLiteral("title"), QString()},
                              {QStringLiteral("body"), QString()}};
    return QVariantMap{{QStringLiteral("ok"), true}, {QStringLiteral("path"), p},
            {QStringLiteral("slides"), slides}, {QStringLiteral("error"), QString()}};
}
