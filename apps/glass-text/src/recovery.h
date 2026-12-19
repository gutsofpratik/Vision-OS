#pragma once
#include <QByteArray>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

// Unsaved-changes recovery snapshots. While a document is
// dirty the editor periodically writes every dirty tab here
// (backend: AppDataLocation/recovery.json, atomic QSaveFile);
// on launch, snapshots that still differ from their saved
// text come back as tabs marked "recovered unsaved changes".
// Saving or discarding every dirty tab clears the file, so a
// clean quit never resurrects anything. This header is the
// pure encode/decode/filter logic so the harness can test it
// without touching the real AppData directory.
namespace textrecovery {

struct Entry {
    QString path;
    QString text;      // unsaved content
    QString savedText; // last loaded/saved content
    QString format;    // "UTF-8 · LF" label, re-applied on save
};

inline constexpr int kMaxEntries = 32;

// Only genuinely dirty entries are worth recovering: a
// snapshot whose text equals its saved text is dropped, as
// are path-less entries. Newest first is the caller's order
// and is preserved.
inline QByteArray encode(const QList<Entry>& entries) {
    QJsonArray array;
    for (const Entry& e : entries) {
        if (e.path.trimmed().isEmpty() || e.text == e.savedText)
            continue;
        array.append(QJsonObject{
            {QStringLiteral("path"), e.path},
            {QStringLiteral("text"), e.text},
            {QStringLiteral("savedText"), e.savedText},
            {QStringLiteral("format"), e.format}});
        if (array.size() >= kMaxEntries) break;
    }
    return QJsonDocument(array).toJson(QJsonDocument::Compact);
}

inline QList<Entry> decode(const QByteArray& bytes) {
    QList<Entry> out;
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError || !doc.isArray())
        return out; // corrupt snapshot: recover nothing, never guess
    for (const QJsonValue& v : doc.array()) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        Entry e{o.value(QStringLiteral("path")).toString(),
                o.value(QStringLiteral("text")).toString(),
                o.value(QStringLiteral("savedText")).toString(),
                o.value(QStringLiteral("format")).toString()};
        if (e.path.trimmed().isEmpty() || e.text == e.savedText)
            continue;
        out.append(e);
        if (out.size() >= kMaxEntries) break;
    }
    return out;
}

inline QList<Entry> fromVariantList(const QVariantList& list) {
    QList<Entry> out;
    for (const QVariant& v : list) {
        const QVariantMap m = v.toMap();
        out.append({m.value(QStringLiteral("path")).toString(),
                    m.value(QStringLiteral("text")).toString(),
                    m.value(QStringLiteral("savedText")).toString(),
                    m.value(QStringLiteral("format")).toString()});
    }
    return out;
}

inline QVariantList toVariantList(const QList<Entry>& entries) {
    QVariantList out;
    for (const Entry& e : entries)
        out.append(QVariantMap{
            {QStringLiteral("path"), e.path},
            {QStringLiteral("text"), e.text},
            {QStringLiteral("savedText"), e.savedText},
            {QStringLiteral("format"), e.format}});
    return out;
}

} // namespace textrecovery
