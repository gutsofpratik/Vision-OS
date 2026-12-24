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
// Security batch411: a mailto: argument is untrusted input --
// any app or web page invoking the scheme handler chooses its
// recipient/subject/body, and the intake below persists it as
// the user's own draft. Header fields therefore never carry
// CR/LF or other controls (a stored "Hi\r\nBcc: ..." subject is
// a header-injection payload for the transport that lands
// later) or bidi overrides (draft-list display spoofing), and
// the recipient must be a plain addr-spec list.
bool isBidiControl(ushort u) {
    return (u >= 0x202a && u <= 0x202e)
        || (u >= 0x2066 && u <= 0x2069)
        || u == 0x200e || u == 0x200f || u == 0x061c;
}
QString stripHeaderUnsafe(const QString& in) {
    QString out;
    out.reserve(in.size());
    for (const QChar c : in) {
        const ushort u = c.unicode();
        if (u < 0x20 || u == 0x7f || isBidiControl(u)) continue;
        out += c;
    }
    return out;
}
bool validRecipientList(const QString& in) {
    if (in.isEmpty()) return true;
    if (in.size() > 998) return false;
    for (const QString& part : in.split(QLatin1Char(','))) {
        const QString addr = part.trimmed();
        const qsizetype at = addr.indexOf(QLatin1Char('@'));
        if (addr.size() < 3 || addr.size() > 320 || at <= 0
            || at != addr.lastIndexOf(QLatin1Char('@'))
            || at == addr.size() - 1)
            return false;
        for (const QChar c : addr) {
            if (c.isLetterOrNumber()) continue;
            if (!QStringLiteral("._%+-@").contains(c)) return false;
        }
    }
    return true;
}
QString cleanMailtoBody(const QString& in) {
    QString out;
    out.reserve(qMin<qsizetype>(in.size(), 32768));
    for (const QChar c : in) {
        const ushort u = c.unicode();
        if (u == 0x0d) continue; // CRLF/CR -> LF below
        if ((u < 0x20 && c != QLatin1Char('\n')
             && c != QLatin1Char('\t')) || u == 0x7f)
            continue;
        out += c;
        if (out.size() > 32768) break;
    }
    if (out.size() > 32768)
        out = out.left(32768)
            + QStringLiteral("\n\n[Truncated — the mail link "
                             "body was too long.]");
    return out;
}
} // namespace

MailBackend::MailBackend(QObject* parent) : QObject(parent) {
    m_drafts = loadList(QStringLiteral("drafts.json"));
    QVariantList acc = loadList(QStringLiteral("account.json"));
    if (!acc.isEmpty()) m_account = acc.first().toMap();
    // Share-sheet / x-scheme-handler/mailto intake: a mailto:
    // argument becomes a real draft (subject/body/recipient
    // from the URL), so sharing to Mail lands somewhere true.
    // Bounded + header-safe (security batch411): the link is
    // untrusted, so an oversize link creates no draft at all
    // (first-party share links stay far below the cap: Notes
    // truncates its mailto body at 1800 chars), the recipient
    // (path plus any ?to=) must be a plain addr-spec list,
    // subject/body are stripped and capped, and ?cc=/?bcc=
    // are surfaced instead of silently dropped -- there is
    // no Cc/Bcc field yet, so the draft must not pretend the
    // link's copies were kept.
    for (const QString& arg : QCoreApplication::arguments().mid(1)) {
        if (!arg.startsWith(QStringLiteral("mailto:"),
                            Qt::CaseInsensitive)) continue;
        if (arg.size() > 65536) {
            m_error = QStringLiteral(
                "That mail link is too large, so no draft was "
                "created from it.");
            break;
        }
        const QUrl url(arg);
        const QUrlQuery q(url);
        QString recipient = url.path().trimmed();
        const QString toQuery = q.queryItemValue(
            QStringLiteral("to"), QUrl::FullyDecoded).trimmed();
        if (!toQuery.isEmpty())
            recipient = recipient.isEmpty()
                ? toQuery
                : recipient + QLatin1Char(',') + toQuery;
        if (!validRecipientList(recipient)) {
            m_error = QStringLiteral(
                "That mail link has an invalid recipient, so no "
                "draft was created from it.");
            break;
        }
        const QString subject = stripHeaderUnsafe(
            q.queryItemValue(QStringLiteral("subject"),
                             QUrl::FullyDecoded)).left(512);
        const QString body = cleanMailtoBody(
            q.queryItemValue(QStringLiteral("body"),
                             QUrl::FullyDecoded));
        saveDraft(QString(), recipient, subject, body);
        const bool hasCopies =
            !q.queryItemValue(QStringLiteral("cc"),
                              QUrl::FullyDecoded).trimmed().isEmpty()
            || !q.queryItemValue(QStringLiteral("bcc"),
                                 QUrl::FullyDecoded).trimmed().isEmpty();
        if (hasCopies && m_error.isEmpty()) {
            m_error = QStringLiteral(
                "The mail link's Cc/Bcc were not added — Mail "
                "has no Cc/Bcc field yet. Check the draft "
                "before using it.");
            emit changed();
        }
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
