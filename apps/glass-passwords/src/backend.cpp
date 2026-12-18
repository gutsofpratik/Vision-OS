#include "backend.h"
#include <QCryptographicHash>
#include <QFile>

#include <QDateTime>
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

namespace {
QString hashOf(const QString& pass) {
    return QString::fromLatin1(QCryptographicHash::hash(
        pass.toUtf8(), QCryptographicHash::Sha256).toHex());
}
QString passFile() { return dataFile(QStringLiteral("passphrase.sha256")); }
void restrictFile(const QString& path) {
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}
} // namespace

PasswordsBackend::PasswordsBackend(QObject* parent) : QObject(parent) {
    m_entries = loadList(QStringLiteral("vault.json"));
    m_deleted = loadList(QStringLiteral("deleted.json"));
}
QString PasswordsBackend::vaultPath() const { return dataFile(QStringLiteral("vault.json")); }
bool PasswordsBackend::hasPassphrase() const { return QFile::exists(passFile()); }
bool PasswordsBackend::setPassphrase(const QString& pass) {
    if (pass.length() < 4) {
        m_error = QStringLiteral("Use at least 4 characters."); emit changed(); return false;
    }
    QFile f(passFile());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        m_error = QStringLiteral("Could not write the passphrase file."); emit changed(); return false;
    }
    f.write(hashOf(pass).toLatin1()); f.close(); restrictFile(passFile());
    m_locked = false; m_error.clear(); emit changed(); return true;
}
bool PasswordsBackend::unlock(const QString& pass) {
    QFile f(passFile());
    if (!f.open(QIODevice::ReadOnly)) {
        m_error = QStringLiteral("No passphrase is set yet."); emit changed(); return false;
    }
    if (QString::fromLatin1(f.readAll()).trimmed() != hashOf(pass)) {
        m_error = QStringLiteral("Wrong passphrase."); emit changed(); return false;
    }
    m_locked = false; m_error.clear(); emit changed(); return true;
}
void PasswordsBackend::lock() { m_locked = true; m_error.clear(); emit changed(); }
void PasswordsBackend::persist() {
    bool ok = saveList(QStringLiteral("vault.json"), m_entries)
        && saveList(QStringLiteral("deleted.json"), m_deleted);
    if (ok) {
        restrictFile(vaultPath());
        restrictFile(dataFile(QStringLiteral("deleted.json")));
    }
    m_error = ok ? QString()
        : QStringLiteral("Could not write vault.json in the app data folder.");
    emit changed();
}
void PasswordsBackend::addEntry(const QString& title, const QString& username,
                                const QString& secret, const QString& notes) {
    if (m_locked || title.trimmed().isEmpty()) return;
    m_entries.prepend(QVariantMap{{QStringLiteral("id"), newId()},
        {QStringLiteral("title"), title.trimmed()},
        {QStringLiteral("username"), username},
        {QStringLiteral("secret"), secret},
        {QStringLiteral("notes"), notes}});
    persist();
}
void PasswordsBackend::removeEntry(const QString& id) {
    if (m_locked) return;
    for (int i = 0; i < m_entries.size(); ++i)
        if (m_entries[i].toMap().value(QStringLiteral("id")).toString() == id) {
            QVariantMap gone = m_entries[i].toMap();
            gone[QStringLiteral("deletedAt")] =
                QDateTime::currentDateTime().toString(Qt::ISODate);
            m_deleted.prepend(gone);
            m_entries.removeAt(i); break; }
    persist();
}
void PasswordsBackend::restoreEntry(const QString& id) {
    if (m_locked) return;
    for (int i = 0; i < m_deleted.size(); ++i)
        if (m_deleted[i].toMap().value(QStringLiteral("id")).toString() == id) {
            QVariantMap back = m_deleted[i].toMap();
            back.remove(QStringLiteral("deletedAt"));
            m_entries.prepend(back);
            m_deleted.removeAt(i); break; }
    persist();
}
void PasswordsBackend::purgeDeleted(const QString& id) {
    if (m_locked) return;
    for (int i = 0; i < m_deleted.size(); ++i)
        if (m_deleted[i].toMap().value(QStringLiteral("id")).toString() == id) {
            m_deleted.removeAt(i); break; }
    persist();
}
