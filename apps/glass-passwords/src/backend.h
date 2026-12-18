#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// HONEST STATE: this vault is NOT encrypted yet. Entries are plain JSON in
// the app data folder (file mode 0600); the passphrase only gates this
// app's UI (stored as a SHA-256 hash, which protects nothing on disk).
// The UI labels this in plain language. Real encryption is future work.
class PasswordsBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Passwords)
    QML_SINGLETON
    Q_PROPERTY(bool locked READ locked NOTIFY changed)
    Q_PROPERTY(bool hasPassphrase READ hasPassphrase NOTIFY changed)
    Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)
    // Recently deleted (Settings > Passwords & Keys > Deleted):
    // removeEntry moves the entry to deleted.json with a
    // deletedAt stamp; restoreEntry moves it back,
    // purgeDeleted removes it for good. Same plain-JSON honesty
    // as the vault itself.
    Q_PROPERTY(QVariantList deletedEntries READ deletedEntries NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString vaultPath READ vaultPath CONSTANT)
public:
    explicit PasswordsBackend(QObject* parent = nullptr);
    bool locked() const { return m_locked; }
    bool hasPassphrase() const;
    QVariantList entries() const { return m_locked ? QVariantList() : m_entries; }
    QVariantList deletedEntries() const { return m_locked ? QVariantList() : m_deleted; }
    QString error() const { return m_error; }
    QString vaultPath() const;
    Q_INVOKABLE bool setPassphrase(const QString& pass);
    Q_INVOKABLE bool unlock(const QString& pass);
    Q_INVOKABLE void lock();
    Q_INVOKABLE void addEntry(const QString& title, const QString& username,
                              const QString& secret, const QString& notes);
    Q_INVOKABLE void removeEntry(const QString& id);
    Q_INVOKABLE void restoreEntry(const QString& id);
    Q_INVOKABLE void purgeDeleted(const QString& id);
signals: void changed();
private:
    void persist();
    QVariantList m_entries; QVariantList m_deleted;
    QString m_error; bool m_locked = true;
};
