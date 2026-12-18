#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>

// File IO + local run for the Code editor. Run writes the current buffer
// to a temp file under AppDataLocation and executes it with python3 or
// node if that interpreter exists on PATH (5 s timeout, output captured).
// If the interpreter is missing the error says so; nothing is faked.
class CodeBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Code)
    QML_SINGLETON
    Q_PROPERTY(QStringList recent READ recent NOTIFY changed)
public:
    explicit CodeBackend(QObject* parent = nullptr);
    QStringList recent() const { return m_recent; }
    Q_INVOKABLE QVariant readFile(const QString& path);
    Q_INVOKABLE QVariant writeFile(const QString& path, const QString& text);
    // language: "python" or "javascript"
    Q_INVOKABLE QVariant runBuffer(const QString& language, const QString& text) const;
    Q_INVOKABLE QString interpreterFor(const QString& language) const;
signals: void changed();
private:
    QString expand(const QString& path) const;
    void remember(const QString& path);
    QStringList m_recent;
};
