#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// Contacts persisted as JSON. No CardDAV sync yet (stated in UI).
class ContactsBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Contacts)
    QML_SINGLETON
    Q_PROPERTY(QVariantList contacts READ contacts NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    explicit ContactsBackend(QObject* parent = nullptr);
    QVariantList contacts() const;
    QString error() const { return m_error; }
    Q_INVOKABLE QVariantList search(const QString& query) const;
    Q_INVOKABLE QString saveContact(const QString& id, const QString& name,
        const QString& email, const QString& phone, const QString& org,
        const QString& notes);
    Q_INVOKABLE void removeContact(const QString& id);
    Q_INVOKABLE void clearError();
signals: void changed();
private:
    void persist();
    bool ensureLoaded() const;
    // mutable: a master-OFF launch loads nothing; the first
    // read/write after the master returns ON reloads the store
    // (batch935) instead of persisting an empty list over it.
    mutable QVariantList m_contacts; mutable QString m_error;
    mutable bool m_loaded = false;
};
