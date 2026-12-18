#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// Scans ~/Books for real local files. Plain text / Markdown open in the
// built-in reader; EPUB/PDF are listed honestly as not readable yet.
class BooksBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Books)
    QML_SINGLETON
    Q_PROPERTY(QVariantList books READ books NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString folder READ folder CONSTANT)
public:
    explicit BooksBackend(QObject* parent = nullptr);
    QVariantList books() const { return m_books; }
    QString error() const { return m_error; }
    QString folder() const;
    Q_INVOKABLE void refresh();
    Q_INVOKABLE QVariantList search(const QString& query) const;
    Q_INVOKABLE QVariantMap readBook(const QString& path) const;
signals: void changed();
private:
    QVariantList m_books; QString m_error;
};
