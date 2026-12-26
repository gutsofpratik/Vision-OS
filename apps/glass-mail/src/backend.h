#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// Local drafts + account settings persisted as JSON. No IMAP/SMTP
// backend yet: there is deliberately NO inbox and NO fake mail --
// sending is disabled and labelled until a real transport lands.
class MailBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Mail)
    QML_SINGLETON
    Q_PROPERTY(QVariantList drafts READ drafts NOTIFY changed)
    Q_PROPERTY(QVariantMap account READ account NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    explicit MailBackend(QObject* parent = nullptr);
    QVariantList drafts() const { return m_drafts; }
    QVariantMap account() const { return m_account; }
    QString error() const { return m_error; }
    Q_INVOKABLE QString accountField(const QString& key) const {
        return m_account.value(key).toString(); }
    // batch622: saves report failure honestly -- saveDraft
    // returns an empty id and saveAccount/removeDraft return
    // false on validation or write failure (in-memory state
    // rolled back), so the UI never fakes success (F2/F7/F8).
    Q_INVOKABLE QString saveDraft(const QString& id, const QString& to,
        const QString& subject, const QString& body);
    Q_INVOKABLE bool removeDraft(const QString& id);
    Q_INVOKABLE bool saveAccount(const QString& name, const QString& email,
        const QString& imapHost, const QString& smtpHost);
signals: void changed();
private:
    bool persist();
    QVariantList m_drafts; QVariantMap m_account; QString m_error;
};
