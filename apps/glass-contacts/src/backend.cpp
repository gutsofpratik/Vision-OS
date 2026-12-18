#include "backend.h"
#include <algorithm>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QUuid>
namespace {
QString dataFile(const QString& name) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}
QVariantList loadList(const QString& name) {
    QFile f(dataFile(name));
    if (!f.open(QIODevice::ReadOnly)) return {};
    QJsonParseError e; auto doc = QJsonDocument::fromJson(f.readAll(), &e);
    if (e.error != QJsonParseError::NoError || !doc.isArray()) return {};
    return doc.array().toVariantList();
}
bool saveList(const QString& name, const QVariantList& list) {
    QFile f(dataFile(name));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(QJsonDocument(QJsonArray::fromVariantList(list)).toJson());
    return true;
}
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
} // namespace

ContactsBackend::ContactsBackend(QObject* parent) : QObject(parent) {
    m_contacts = loadList(QStringLiteral("contacts.json"));
}
void ContactsBackend::persist() {
    std::stable_sort(m_contacts.begin(), m_contacts.end(),
        [](const QVariant& a, const QVariant& b) {
            return a.toMap().value(QStringLiteral("name")).toString()
                .compare(b.toMap().value(QStringLiteral("name")).toString(),
                         Qt::CaseInsensitive) < 0; });
    m_error = saveList(QStringLiteral("contacts.json"), m_contacts)
        ? QString() : QStringLiteral("Could not write contacts.json in the app data folder.");
    emit changed();
}
QVariantList ContactsBackend::search(const QString& query) const {
    if (query.trimmed().isEmpty()) return m_contacts;
    QVariantList out; QString q = query.trimmed();
    for (const QVariant& v : m_contacts) { QVariantMap m = v.toMap();
        for (const QString& k : {QStringLiteral("name"), QStringLiteral("email"),
                                 QStringLiteral("phone"), QStringLiteral("org")})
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
    QString useId = id.isEmpty() ? newId() : id;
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
void ContactsBackend::removeContact(const QString& id) {
    for (int i = 0; i < m_contacts.size(); ++i)
        if (m_contacts[i].toMap().value(QStringLiteral("id")).toString() == id) {
            m_contacts.removeAt(i); break; }
    persist();
}
