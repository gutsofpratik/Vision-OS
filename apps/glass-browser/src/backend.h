#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// Honest stub: no embedded web engine in this build (QtWebEngine is
// not available here), so pages open in the system default browser.
// Bookmarks + history are real and persisted as JSON.
class BrowserBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Browser)
    QML_SINGLETON
    Q_PROPERTY(QVariantList bookmarks READ bookmarks NOTIFY changed)
    Q_PROPERTY(QVariantList history READ history NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString initialUrl READ initialUrl CONSTANT)
public:
    explicit BrowserBackend(QObject* parent = nullptr);
    QVariantList bookmarks() const { return m_bookmarks; }
    QVariantList history() const { return m_history; }
    QString error() const { return m_error; }
    QString initialUrl() const { return m_initialUrl; }
    // Normalises input to a URL (bare host -> https, otherwise a
    // DuckDuckGo search), records history, opens externally.
    Q_INVOKABLE QString openInput(const QString& input);
    // batch617: shared Go/Share/Bookmark normalisation + row edits.
    Q_INVOKABLE QString normalizeInput(const QString& input) const;
    Q_INVOKABLE void updateBookmark(const QString& id,
                                    const QString& title);
    Q_INVOKABLE void removeHistory(const QString& id);
    Q_INVOKABLE void newWindow();
    Q_INVOKABLE void addBookmark(const QString& title, const QString& url);
    Q_INVOKABLE void removeBookmark(const QString& id);
    Q_INVOKABLE void clearHistory();
signals: void changed();
private:
    void persist();
    QVariantList m_bookmarks; QVariantList m_history; QString m_error;
    QString m_initialUrl;
};
