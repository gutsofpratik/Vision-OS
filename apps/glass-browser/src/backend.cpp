#include "backend.h"
#include <QDateTime>
#include <QDesktopServices>
#include <QUrl>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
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
    QFile f(dataFile(name));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(QJsonDocument(QJsonArray::fromVariantList(list)).toJson());
    return true;
}
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
} // namespace

BrowserBackend::BrowserBackend(QObject* parent) : QObject(parent) {
    m_bookmarks = loadList(QStringLiteral("bookmarks.json"));
    m_history = loadList(QStringLiteral("history.json"));
}
void BrowserBackend::persist() {
    bool ok = saveList(QStringLiteral("bookmarks.json"), m_bookmarks)
           && saveList(QStringLiteral("history.json"), m_history);
    m_error = ok ? QString() : QStringLiteral("Could not write browser data in the app data folder.");
    emit changed();
}
QString BrowserBackend::openInput(const QString& input) {
    QString text = input.trimmed();
    if (text.isEmpty()) {
        m_error = QStringLiteral("Type an address or a search first."); emit changed();
        return QString();
    }
    QString url;
    bool looksLikeHost = !text.contains(QLatin1Char(' '))
        && (text.contains(QLatin1Char('.')) || text.startsWith(QStringLiteral("localhost")));
    if (text.startsWith(QStringLiteral("http://"))
        || text.startsWith(QStringLiteral("https://"))) url = text;
    else if (looksLikeHost) url = QStringLiteral("https://") + text;
    else url = QStringLiteral("https://duckduckgo.com/?q=")
             + QString::fromUtf8(QUrl::toPercentEncoding(text));
    m_history.prepend(QVariantMap{{QStringLiteral("id"), newId()},
        {QStringLiteral("input"), text}, {QStringLiteral("url"), url},
        {QStringLiteral("when"),
         QDateTime::currentDateTime().toString(Qt::ISODate)}});
    while (m_history.size() > 200) m_history.removeLast();
    persist();
    if (!QDesktopServices::openUrl(QUrl(url))) {
        m_error = QStringLiteral("No default browser could be opened for that address.");
        emit changed(); return QString();
    }
    return url;
}
void BrowserBackend::addBookmark(const QString& title, const QString& url) {
    if (url.trimmed().isEmpty()) {
        m_error = QStringLiteral("A bookmark needs an address."); emit changed(); return;
    }
    m_bookmarks << QVariantMap{{QStringLiteral("id"), newId()},
        {QStringLiteral("title"),
         title.trimmed().isEmpty() ? url.trimmed() : title.trimmed()},
        {QStringLiteral("url"), url.trimmed()}};
    persist();
}
void BrowserBackend::removeBookmark(const QString& id) {
    for (int i = 0; i < m_bookmarks.size(); ++i)
        if (m_bookmarks[i].toMap().value(QStringLiteral("id")).toString() == id) {
            m_bookmarks.removeAt(i); break; }
    persist();
}
void BrowserBackend::clearHistory() { m_history.clear(); persist(); }
