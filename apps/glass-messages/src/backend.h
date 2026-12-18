#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QVariantList>

// Local-only conversations persisted as JSON in AppDataLocation.
// There is no network delivery yet; the UI labels every message so.
class MessagesBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Messages)
    QML_SINGLETON
    Q_PROPERTY(QVariantList conversations READ conversations NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString storagePath READ storagePath CONSTANT)
public:
    explicit MessagesBackend(QObject* parent = nullptr);
    QVariantList conversations() const { return m_convs; }
    QString error() const { return m_error; }
    QString storagePath() const;
    Q_INVOKABLE QVariantList search(const QString& query) const;
    Q_INVOKABLE QVariantList messagesFor(const QString& id) const;
    Q_INVOKABLE QString createConversation(const QString& name);
    Q_INVOKABLE bool sendMessage(const QString& id, const QString& text);
    Q_INVOKABLE bool deleteConversation(const QString& id);
signals: void changed();
private:
    void load(); bool save();
    QVariantList m_convs; QString m_error;
};
