#include "backend.h"
#include <QDateTime>
#include <algorithm>

#include <QColor>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QFont>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQuickTextDocument>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextList>
#include <QTextListFormat>
#include <QTextTable>
#include <QTextTableFormat>
#include <QUuid>
namespace {
QString dataFile(const QString& name) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}
QVariantList loadList(const QString& name) {
    const QString path = dataFile(name);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray raw = f.readAll();
    QJsonParseError e;
    auto doc = QJsonDocument::fromJson(raw, &e);
    if (e.error != QJsonParseError::NoError || !doc.isArray()) {
        // Never let a later save silently destroy a corrupt-but-recoverable
        // file: move it aside first (empty file = fresh start, no backup).
        if (!raw.trimmed().isEmpty())
            QFile::rename(path, path + QStringLiteral(".corrupt-")
                + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
        return {};
    }
    return doc.array().toVariantList();
}
bool saveList(const QString& name, const QVariantList& list) {
    // Atomic replace: a crash/power loss mid-write keeps the old file.
    QSaveFile f(dataFile(name));
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(QJsonDocument(QJsonArray::fromVariantList(list)).toJson());
    return f.commit();
}
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
QString nowIso() { return QDateTime::currentDateTime().toString(Qt::ISODate); }
const QString kHome = QStringLiteral("Notes");
bool isPseudo(const QString& f) {
    return f == QStringLiteral("All Notes") || f == QStringLiteral("Pinned")
        || f == QStringLiteral("Recently Deleted");
}
} // namespace

NotesBackend::NotesBackend(QObject* parent) : QObject(parent) {
    for (const QVariant& v : loadList(QStringLiteral("folders.json"))) {
        const QString name = v.toString().trimmed();
        if (!name.isEmpty() && !isPseudo(name) && !m_folders.contains(name))
            m_folders << name;
    }
    if (!m_folders.contains(kHome)) m_folders.prepend(kHome);
    for (const QVariant& v : loadList(QStringLiteral("notes.json"))) {
        QVariantMap m = v.toMap();
        if (!m.contains(QStringLiteral("folder"))
            || !m_folders.contains(m.value(QStringLiteral("folder")).toString()))
            m[QStringLiteral("folder")] = kHome;
        if (!m.contains(QStringLiteral("deleted"))) m[QStringLiteral("deleted")] = false;
        if (!m.contains(QStringLiteral("created")))
            m[QStringLiteral("created")] = m.value(QStringLiteral("updated"));
        m_notes << m;
    }
    sortNotes(); // pinned first even before the first save
}
void NotesBackend::sortNotes() {
    std::stable_sort(m_notes.begin(), m_notes.end(), [](const QVariant& a, const QVariant& b) {
        const QVariantMap ma = a.toMap(), mb = b.toMap();
        const bool da = ma.value(QStringLiteral("deleted")).toBool();
        const bool db = mb.value(QStringLiteral("deleted")).toBool();
        if (da != db) return db;
        const bool pa = ma.value(QStringLiteral("pinned")).toBool();
        const bool pb = mb.value(QStringLiteral("pinned")).toBool();
        if (!da && pa != pb) return pa;
        return ma.value(QStringLiteral("updated")).toString()
             > mb.value(QStringLiteral("updated")).toString();
    });
}
QString NotesBackend::plainText(const QString& body) const {
    if (!body.contains(QLatin1Char('<'))) return body;
    QTextDocument doc;
    doc.setHtml(body);
    return doc.toPlainText();
}
QVariantMap NotesBackend::enriched(const QVariantMap& m) const {
    QVariantMap out = m;
    QString plain = plainText(m.value(QStringLiteral("body")).toString());
    plain.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral(" "));
    out[QStringLiteral("preview")] = plain.trimmed().left(160);
    return out;
}
QVariantList NotesBackend::notes() const {
    QVariantList out;
    for (const QVariant& v : m_notes) out << enriched(v.toMap());
    return out;
}
void NotesBackend::persist() {
    sortNotes();
    m_error = saveList(QStringLiteral("notes.json"), m_notes)
        ? QString() : QStringLiteral("Could not write notes.json in the app data folder.");
    emit changed();
}
void NotesBackend::persistFolders() {
    QVariantList list;
    for (const QString& f : m_folders) list << f;
    if (!saveList(QStringLiteral("folders.json"), list))
        m_error = QStringLiteral("Could not write folders.json in the app data folder.");
    else
        m_error.clear();
    emit changed();
}
QString NotesBackend::createNote(const QString& folder) {
    const QString id = newId();
    m_notes.prepend(QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("title"), QString()},
        {QStringLiteral("body"), QString()},
        {QStringLiteral("folder"), m_folders.contains(folder) ? folder : kHome},
        {QStringLiteral("pinned"), false}, {QStringLiteral("deleted"), false},
        {QStringLiteral("created"), nowIso()}, {QStringLiteral("updated"), nowIso()}});
    persist();
    return id;
}
void NotesBackend::updateNote(const QString& id, const QString& title, const QString& body) {
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != id) continue;
        if (m.value(QStringLiteral("title")).toString() == title
            && m.value(QStringLiteral("body")).toString() == body)
            return; // no-op: do not churn `updated` or re-sort under the typist
        m[QStringLiteral("title")] = title;
        m[QStringLiteral("body")] = body;
        m[QStringLiteral("updated")] = nowIso();
        v = m;
        break;
    }
    persist();
}
void NotesBackend::togglePin(const QString& id) {
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            m[QStringLiteral("pinned")] = !m.value(QStringLiteral("pinned")).toBool();
            v = m; break;
        }
    }
    persist();
}
void NotesBackend::setFolder(const QString& id, const QString& folder) {
    if (!m_folders.contains(folder)) return;
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            m[QStringLiteral("folder")] = folder;
            m[QStringLiteral("deleted")] = false;
            v = m; break;
        }
    }
    persist();
}
QString NotesBackend::duplicateNote(const QString& id) {
    for (const QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != id) continue;
        const QString title = m.value(QStringLiteral("title")).toString();
        m[QStringLiteral("id")] = newId();
        m[QStringLiteral("title")] = title.isEmpty()
            ? QStringLiteral("Untitled copy") : title + QStringLiteral(" copy");
        m[QStringLiteral("deleted")] = false;
        m[QStringLiteral("created")] = nowIso();
