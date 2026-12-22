#include "backend.h"
#include "totp.h"
#include <QCryptographicHash>
#include <QFile>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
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
    // Atomic replace via QSaveFile, never QFile Truncate in
    // place: truncating vault.json first meant a short write
    // (full disk / size limit) destroyed the previous vault
    // and still returned true, so persist() cleared the error
    // and the truncated JSON loaded as an empty vault next
    // launch. Size-check the write, cancel on shortfall, keep
    // the previous file byte-exact (backend119; same shape as
    // Reminders backend118 / Messages backend117).
    QSaveFile f(dataFile(name));
    if (!f.open(QIODevice::WriteOnly)) return false;
    const QByteArray bytes =
        QJsonDocument(QJsonArray::fromVariantList(list)).toJson();
    if (f.write(bytes) != bytes.size() || !f.flush()) {
        f.cancelWriting();
        return false;
    }
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return f.commit();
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
    // Same QSaveFile discipline as saveList: truncating the
    // hash file in place and ignoring the write result meant
    // a short write destroyed the previous passphrase, still
    // returned true and unlocked -- and no passphrase could
    // ever unlock again (backend119).
    QSaveFile f(passFile());
    if (!f.open(QIODevice::WriteOnly)) {
        m_error = QStringLiteral("Could not write the passphrase file."); emit changed(); return false;
    }
    const QByteArray bytes = hashOf(pass).toLatin1();
    if (f.write(bytes) != bytes.size() || !f.flush()) {
        f.cancelWriting();
        m_error = QStringLiteral("Could not write the passphrase file."); emit changed(); return false;
    }
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    if (!f.commit()) {
        m_error = QStringLiteral("Could not write the passphrase file."); emit changed(); return false;
    }
    restrictFile(passFile());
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
                                const QString& secret, const QString& notes,
                                const QString& totpSecret) {
    if (m_locked || title.trimmed().isEmpty()) return;
    if (!totpSecret.trimmed().isEmpty()
        && !Totp::parse(totpSecret).valid()) {
        m_error = QStringLiteral(
            "That verification-code secret is not valid base32 "
            "or an otpauth:// URL; entry not added.");
        emit changed(); return;
    }
    QVariantMap entry{{QStringLiteral("id"), newId()},
        {QStringLiteral("title"), title.trimmed()},
        {QStringLiteral("username"), username},
        {QStringLiteral("secret"), secret},
        {QStringLiteral("notes"), notes}};
    if (!totpSecret.trimmed().isEmpty())
        entry[QStringLiteral("totp")] = totpSecret.trimmed();
    m_entries.prepend(entry);
    persist();
}
QVariantMap PasswordsBackend::totpCode(const QString& id) const {
    if (m_locked) return {};
    for (const QVariant& v : m_entries) {
        const QVariantMap e = v.toMap();
        if (e.value(QStringLiteral("id")).toString() != id)
            continue;
        const Totp::Params params = Totp::parse(
            e.value(QStringLiteral("totp")).toString());
        if (!params.valid()) return {};
        const qint64 now =
            QDateTime::currentSecsSinceEpoch();
        return {{QStringLiteral("code"),
                 Totp::codeAt(params, now)},
                {QStringLiteral("secondsRemaining"),
                 Totp::secondsRemaining(params, now)}};
    }
    return {};
}
bool PasswordsBackend::setEntryTotp(const QString& id,
                                    const QString& totpSecret) {
    if (m_locked) return false;
    if (!totpSecret.trimmed().isEmpty()
        && !Totp::parse(totpSecret).valid()) {
        m_error = QStringLiteral(
            "That verification-code secret is not valid base32 "
            "or an otpauth:// URL; nothing changed.");
        emit changed(); return false;
    }
    for (int i = 0; i < m_entries.size(); ++i) {
        QVariantMap e = m_entries[i].toMap();
        if (e.value(QStringLiteral("id")).toString() != id)
            continue;
        if (totpSecret.trimmed().isEmpty())
            e.remove(QStringLiteral("totp"));
        else
            e[QStringLiteral("totp")] = totpSecret.trimmed();
        m_entries[i] = e;
        persist();
        return true;
    }
    return false;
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
