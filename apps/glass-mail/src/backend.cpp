#include "backend.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QUrl>
#include <QUrlQuery>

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

MailBackend::MailBackend(QObject* parent) : QObject(parent) {
    m_drafts = loadList(QStringLiteral("drafts.json"));
    QVariantList acc = loadList(QStringLiteral("account.json"));
    if (!acc.isEmpty()) m_account = acc.first().toMap();
    // Share-sheet / x-scheme-handler/mailto intake: a mailto:
    // argument becomes a real draft (subject/body/recipient
    // from the URL), so sharing to Mail lands somewhere true.
    for (const QString& arg : QCoreApplication::arguments().mid(1)) {
        if (!arg.startsWith(QStringLiteral("mailto:"),
                            Qt::CaseInsensitive)) continue;
        const QUrl url(arg);
        const QUrlQuery q(url);
        saveDraft(QString(), url.path(),
                  q.queryItemValue(QStringLiteral("subject"),
                                   QUrl::FullyDecoded),
                  q.queryItemValue(QStringLiteral("body"),
                                   QUrl::FullyDecoded));
        break;
    }
}
void MailBackend::persist() {
    bool ok = saveList(QStringLiteral("drafts.json"), m_drafts)
           && saveList(QStringLiteral("account.json"),
                       m_account.isEmpty() ? QVariantList{} : QVariantList{m_account});
    m_error = ok ? QString() : QStringLiteral("Could not write mail data in the app data folder.");
    emit changed();
}
QString MailBackend::saveDraft(const QString& id, const QString& to,
                               const QString& subject, const QString& body) {
    QString useId = id.isEmpty() ? newId() : id;
    QVariantMap row{{QStringLiteral("id"), useId},
        {QStringLiteral("to"), to}, {QStringLiteral("subject"), subject},
        {QStringLiteral("body"), body},
        {QStringLiteral("updated"),
         QDateTime::currentDateTime().toString(Qt::ISODate)}};
    bool found = false;
    for (QVariant& v : m_drafts)
        if (v.toMap().value(QStringLiteral("id")).toString() == useId) {
            v = row; found = true; break; }
    if (!found) m_drafts.prepend(row);
    persist(); return useId;
}
void MailBackend::removeDraft(const QString& id) {
    for (int i = 0; i < m_drafts.size(); ++i)
        if (m_drafts[i].toMap().value(QStringLiteral("id")).toString() == id) {
            m_drafts.removeAt(i); break; }
    persist();
}
void MailBackend::saveAccount(const QString& name, const QString& email,
                              const QString& imapHost, const QString& smtpHost) {
    // No password field anywhere: credentials belong in a keyring flow
    // that does not exist yet, so we never collect one here.
    m_account = QVariantMap{{QStringLiteral("name"), name.trimmed()},
        {QStringLiteral("email"), email.trimmed()},
        {QStringLiteral("imap"), imapHost.trimmed()},
        {QStringLiteral("smtp"), smtpHost.trimmed()}};
    persist();
}
