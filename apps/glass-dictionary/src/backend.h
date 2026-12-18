#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// Uses the system wordlist (/usr/share/dict/words etc.) when installed:
// that gives spelling/prefix lookup, NOT definitions, and the UI says so.
// When no wordlist exists the app is honestly empty apart from words the
// user adds (with their own definitions, persisted locally).
class DictionaryBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Dictionary)
    QML_SINGLETON
    Q_PROPERTY(int wordlistCount READ wordlistCount CONSTANT)
    Q_PROPERTY(QString wordlistPath READ wordlistPath CONSTANT)
    Q_PROPERTY(QVariantList userWords READ userWords NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    explicit DictionaryBackend(QObject* parent = nullptr);
    int wordlistCount() const { return int(m_words.size()); }
    QString wordlistPath() const { return m_wordlistPath; }
    QVariantList userWords() const { return m_userWords; }
    QString error() const { return m_error; }
    Q_INVOKABLE QVariantList search(const QString& query) const;
    Q_INVOKABLE void addWord(const QString& word, const QString& definition);
    Q_INVOKABLE void removeWord(const QString& id);
signals: void changed();
private:
    void persist();
    QStringList m_words; QString m_wordlistPath;
    QVariantList m_userWords; QString m_error;
};
