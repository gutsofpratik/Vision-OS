#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>

// Plain-text / Markdown file IO for the Writer. Paths are typed by the
// user (no file dialog in glass-ui yet); ~ expands to the home folder.
// Recent files persist as JSON in AppDataLocation.
class WriterBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Writer)
    QML_SINGLETON
    Q_PROPERTY(QStringList recent READ recent NOTIFY changed)
    Q_PROPERTY(QString home READ home CONSTANT)
public:
    explicit WriterBackend(QObject* parent = nullptr);
    QStringList recent() const { return m_recent; }
    QString home() const;
    Q_INVOKABLE QVariant readFile(const QString& path);
    Q_INVOKABLE QVariant writeFile(const QString& path, const QString& text);
signals: void changed();
private:
    QString expand(const QString& path) const;
    void remember(const QString& path);
    QStringList m_recent;
};
