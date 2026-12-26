#include "backend.h"
#include <algorithm>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QStandardPaths>
#include <QUuid>
namespace {
QString dataFile(const QString& name) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
// Backend batch358: the stored list was loaded raw. Drifted rows
// reached QML unchecked -- a missing/empty id renders but can
// never be selected for edit/delete (selectedId stays ""),
// duplicate ids shadow every copy after the first (save/remove
// hit the first match), blank/non-string names and wrong-typed
// fields render as junk rows, and the next persist wrote it all
// back canonically. The unbounded readAll() also blocked the
// constructor on a FIFO/device and streamed a huge store whole.
// Load only a regular file within a generous bound, and keep
// only canonical rows: distinct non-empty ids (healed when
// missing/duplicate/non-string), a real name (saveContact has
// always required one), string fields trimmed like saveContact.
constexpr qint64 kMaxContactsBytes = 8 * 1024 * 1024;
QString storedString(const QVariantMap& row, const QString& key) {
    const QVariant v = row.value(key);
    return v.typeId() == QMetaType::QString ? v.toString().trimmed()
                                             : QString();
}
QVariantList normalizeStoredContacts(const QVariantList& stored) {
    QVariantList out;
    QSet<QString> seenIds;
    for (const QVariant& v : stored) {
        if (v.typeId() != QMetaType::QVariantMap) continue;
        const QVariantMap row = v.toMap();
        const QString name = storedString(row, QStringLiteral("name"));
        if (name.isEmpty()) continue;
        QString id = storedString(row, QStringLiteral("id"));
        if (id.isEmpty() || seenIds.contains(id)) {
            do { id = newId(); } while (seenIds.contains(id));
        }
        seenIds.insert(id);
        out << QVariantMap{
            {QStringLiteral("id"), id},
            {QStringLiteral("name"), name},
            {QStringLiteral("email"), storedString(row, QStringLiteral("email"))},
            {QStringLiteral("phone"), storedString(row, QStringLiteral("phone"))},
            {QStringLiteral("org"), storedString(row, QStringLiteral("org"))},
            {QStringLiteral("notes"), storedString(row, QStringLiteral("notes"))}};
    }
    return out;
}
void sortContacts(QVariantList& list) {
    std::stable_sort(list.begin(), list.end(),
        [](const QVariant& a, const QVariant& b) {
            return a.toMap().value(QStringLiteral("name")).toString()
                .compare(b.toMap().value(QStringLiteral("name")).toString(),
                         Qt::CaseInsensitive) < 0; });
}
QVariantList loadList(const QString& name) {
    const QString path = dataFile(name);
    const QFileInfo info(path);
    if (!info.isFile() || info.size() > kMaxContactsBytes) return {};
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray raw = f.read(kMaxContactsBytes + 1);
    if (raw.size() > kMaxContactsBytes) return {};
    QJsonParseError e; auto doc = QJsonDocument::fromJson(raw, &e);
    if (e.error != QJsonParseError::NoError || !doc.isArray()) return {};
    QVariantList contacts = normalizeStoredContacts(doc.array().toVariantList());
    sortContacts(contacts);
    return contacts;
}
bool saveList(const QString& name, const QVariantList& list) {
    QFile f(dataFile(name));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(QJsonDocument(QJsonArray::fromVariantList(list)).toJson());
    return true;
}
} // namespace

ContactsBackend::ContactsBackend(QObject* parent) : QObject(parent) {
    m_contacts = loadList(QStringLiteral("contacts.json"));
}
void ContactsBackend::persist() {
    sortContacts(m_contacts);
    m_error = saveList(QStringLiteral("contacts.json"), m_contacts)
        ? QString() : QStringLiteral("Could not write contacts.json in the app data folder.");
    emit changed();
}
QVariantList ContactsBackend::search(const QString& query) const {
    if (query.trimmed().isEmpty()) return m_contacts;
    QVariantList out; QString q = query.trimmed();
    for (const QVariant& v : m_contacts) { QVariantMap m = v.toMap();
        for (const QString& k : {QStringLiteral("name"), QStringLiteral("email"),
                                 QStringLiteral("phone"), QStringLiteral("org"),
                                 QStringLiteral("notes")})
            if (m.value(k).toString().contains(q, Qt::CaseInsensitive)) { out << v; break; } }
    return out;
}
QString ContactsBackend::saveContact(const QString& id, const QString& name,
    const QString& email, const QString& phone, const QString& org,
    const QString& notes) {
    if (name.trimmed().isEmpty()) {
        m_error = QStringLiteral("A contact needs at least a name."); emit changed();
        return QString();
    }
    QString useId = id.trimmed().isEmpty() ? newId() : id.trimmed();
    QVariantMap row{{QStringLiteral("id"), useId},
        {QStringLiteral("name"), name.trimmed()},
        {QStringLiteral("email"), email.trimmed()},
        {QStringLiteral("phone"), phone.trimmed()},
        {QStringLiteral("org"), org.trimmed()},
        {QStringLiteral("notes"), notes.trimmed()}};
    bool found = false;
    for (QVariant& v : m_contacts)
        if (v.toMap().value(QStringLiteral("id")).toString() == useId) {
            v = row; found = true; break; }
    if (!found) m_contacts << row;
    persist(); return useId;
}
void ContactsBackend::clearError() {
    if (m_error.isEmpty()) return;
    m_error.clear(); emit changed();
}
void ContactsBackend::removeContact(const QString& id) {
    // Empty/unknown id removes nothing; do not rewrite the store
    // (batch358: it used to persist -- and could delete a
    // blank-id row the user never selected).
    const QString useId = id.trimmed();
    if (useId.isEmpty()) return;
    for (int i = 0; i < m_contacts.size(); ++i)
        if (m_contacts[i].toMap().value(QStringLiteral("id")).toString() == useId) {
            m_contacts.removeAt(i); persist(); return; }
}
