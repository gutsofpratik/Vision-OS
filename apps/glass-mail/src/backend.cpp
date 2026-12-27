#include "backend.h"
#include <algorithm>
#include <QCoreApplication>
#include <QDateTime>
#include <QUrl>
#include <QUrlQuery>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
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
    // Security batch1040: drafts.json (draft recipients,
    // subjects, bodies) and account.json (name, email,
    // IMAP/SMTP hosts) are private. A bare QFile
    // WriteOnly|Truncate follows a planted symlink at the
    // store path, overwriting its target outside AppData, and
    // lands default-umask (0644), readable by other local
    // accounts wherever the home directory is traversable;
    // Passwords, Notes, Messages (batch1025), Contacts
    // (batch1030) and Calendar (batch1035) already save 0600.
    // Drop the link first, save atomically via QSaveFile, and
    // set owner-only permissions on the open temp file so the
    // renamed store is 0600 from birth (a pre-existing loose
    // store tightens on this save).
    const QString path = dataFile(name);
    if (QFileInfo(path).isSymLink()) QFile::remove(path);
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    const QByteArray bytes =
        QJsonDocument(QJsonArray::fromVariantList(list)).toJson();
    if (f.write(bytes) != bytes.size()) {
        f.cancelWriting();
        return false;
    }
    f.setPermissions(QFileDevice::ReadOwner
                     | QFileDevice::WriteOwner);
    if (!f.commit()) return false;
    QFile::setPermissions(path, QFileDevice::ReadOwner
                                    | QFileDevice::WriteOwner);
    return true;
}
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
// Backend batch954: the Drafts list is newest-first (a new
// draft is prepended and each card shows its "updated" time),
// but editing an existing draft updated its timestamp in
// place -- the just-edited draft stayed under drafts it is
// now newer than -- and a stored list in any other order
// loaded as-is. Keep the list ordered by updated, newest
// first; an undated/unparseable row sorts last, stable.
void sortDraftsNewestFirst(QVariantList& drafts) {
    std::stable_sort(drafts.begin(), drafts.end(),
        [](const QVariant& a, const QVariant& b) {
            const QDateTime ta = QDateTime::fromString(
                a.toMap().value(QStringLiteral("updated")).toString(),
                Qt::ISODate);
            const QDateTime tb = QDateTime::fromString(
                b.toMap().value(QStringLiteral("updated")).toString(),
                Qt::ISODate);
            if (ta.isValid() != tb.isValid()) return ta.isValid();
            return ta > tb;
        });
}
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
// batch622 (F7/F8): compose/account saves get the same
// header-safety the mailto intake already had -- a typed
// recipient/subject must not reopen the CR/LF header-injection
// hole for the future transport, and account fields are
// validated before they overwrite the stored account.
bool validHost(const QString& in) {
    if (in.isEmpty()) return true;
    if (in.size() > 253 || in.startsWith(QLatin1Char('.'))
        || in.endsWith(QLatin1Char('.'))
        || in.contains(QStringLiteral("..")))
        return false;
    for (const QString& label : in.split(QLatin1Char('.'))) {
        if (label.isEmpty() || label.size() > 63
            || label.startsWith(QLatin1Char('-'))
            || label.endsWith(QLatin1Char('-')))
            return false;
        for (const QChar c : label)
            if (!c.isLetterOrNumber() && c != QLatin1Char('-'))
                return false;
    }
    return true;
}
bool cleanComposeBody(const QString& in, QString& out) {
    out.clear();
    out.reserve(in.size());
    for (const QChar c : in) {
        const ushort u = c.unicode();
        if (u == 0x0d) continue;
        if ((u < 0x20 && c != QLatin1Char('\n')
             && c != QLatin1Char('\t')) || u == 0x7f
            || isBidiControl(u))
            continue;
        out += c;
    }
    return out.size() <= 262144;
}
} // namespace

MailBackend::MailBackend(QObject* parent) : QObject(parent) {
    m_drafts = loadList(QStringLiteral("drafts.json"));
    sortDraftsNewestFirst(m_drafts);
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
        // Backend batch1143 (mailto1143): RFC 6068 hfields may
        // repeat and hnames are case-insensitive. queryItemValue
        // returns only the first exact-case match, so
        // ?to=a&to=b silently dropped b from the draft, and a
        // ?TO=/?Subject=/?Body= link from another producer
        // landed as an empty draft (or none). Walk every
        // hfield: each to adds recipients, cc/bcc anywhere
        // counts for the warning below, first subject/body win.
        QString recipient = url.path().trimmed();
        QString subjectRaw, bodyRaw;
        bool haveSubject = false, haveBody = false, hasCopies = false;
        for (const auto& item : q.queryItems(QUrl::FullyDecoded)) {
            const QString name = item.first.trimmed().toLower();
            const QString value = item.second;
            if (name == QStringLiteral("to")) {
                const QString toQuery = value.trimmed();
                if (!toQuery.isEmpty())
                    recipient = recipient.isEmpty()
                        ? toQuery
                        : recipient + QLatin1Char(',') + toQuery;
            } else if (name == QStringLiteral("subject")
                       && !haveSubject) {
                subjectRaw = value; haveSubject = true;
            } else if (name == QStringLiteral("body") && !haveBody) {
                bodyRaw = value; haveBody = true;
            } else if ((name == QStringLiteral("cc")
                        || name == QStringLiteral("bcc"))
                       && !value.trimmed().isEmpty()) {
                hasCopies = true;
            }
        }
        if (!validRecipientList(recipient)) {
            m_error = QStringLiteral(
                "That mail link has an invalid recipient, so no "
                "draft was created from it.");
            break;
        }
        const QString subject =
            stripHeaderUnsafe(subjectRaw).left(512);
        const QString body = cleanMailtoBody(bodyRaw);
        saveDraft(QString(), recipient, subject, body);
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
bool MailBackend::persist() {
    bool ok = saveList(QStringLiteral("drafts.json"), m_drafts)
           && saveList(QStringLiteral("account.json"),
                       m_account.isEmpty() ? QVariantList{} : QVariantList{m_account});
    m_error = ok ? QString() : QStringLiteral("Could not write mail data in the app data folder.");
    emit changed();
    return ok;
}
QString MailBackend::saveDraft(const QString& id, const QString& to,
                               const QString& subject, const QString& body) {
    const QString cleanTo = stripHeaderUnsafe(to).trimmed();
    const QString cleanSubject =
        stripHeaderUnsafe(subject).trimmed().left(512);
    QString cleanBody;
    if (!cleanComposeBody(body, cleanBody)) {
        m_error = QStringLiteral(
            "That draft body is too long to save.");
        emit changed(); return QString();
    }
    if (cleanTo.isEmpty() && cleanSubject.isEmpty()
        && cleanBody.trimmed().isEmpty()) {
        m_error = QStringLiteral(
            "Nothing to save — the draft is empty.");
        emit changed(); return QString();
    }
    if (!validRecipientList(cleanTo)) {
        m_error = QStringLiteral(
            "That recipient is not a valid email address, so "
            "the draft was not saved.");
        emit changed(); return QString();
    }
    // batch622 F12: an exact duplicate of an existing draft
    // updates that draft instead of piling up indistinguishable
    // rows.
    QString useId = id;
    if (useId.isEmpty())
        for (const QVariant& v : m_drafts) {
            const QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("to")).toString() == cleanTo
                && m.value(QStringLiteral("subject")).toString()
                       == cleanSubject
                && m.value(QStringLiteral("body")).toString()
                       == cleanBody) {
                useId = m.value(QStringLiteral("id")).toString();
                break;
            }
        }
    if (useId.isEmpty()) useId = newId();
    QVariantMap row{{QStringLiteral("id"), useId},
        {QStringLiteral("to"), cleanTo},
        {QStringLiteral("subject"), cleanSubject},
        {QStringLiteral("body"), cleanBody},
        {QStringLiteral("updated"),
         QDateTime::currentDateTime().toString(Qt::ISODate)}};
    const QVariantList before = m_drafts;
    // batch954: an edit makes this the newest draft, so it
    // moves to the top instead of keeping its old slot.
    for (int i = 0; i < m_drafts.size(); ++i)
        if (m_drafts[i].toMap().value(QStringLiteral("id")).toString()
                == useId) {
            m_drafts.removeAt(i); break; }
    m_drafts.prepend(row);
    if (!persist()) { // F2: never fake a save that did not land
        m_drafts = before;
        emit changed();
        return QString();
    }
    return useId;
}
bool MailBackend::removeDraft(const QString& id) {
    const QVariantList before = m_drafts;
    for (int i = 0; i < m_drafts.size(); ++i)
        if (m_drafts[i].toMap().value(QStringLiteral("id")).toString() == id) {
            m_drafts.removeAt(i); break; }
    if (m_drafts.size() == before.size()) return false;
    if (!persist()) {
        m_drafts = before;
        emit changed();
        return false;
    }
    return true;
}
bool MailBackend::saveAccount(const QString& name, const QString& email,
                              const QString& imapHost, const QString& smtpHost) {
    // No password field anywhere: credentials belong in a keyring flow
    // that does not exist yet, so we never collect one here.
    const QString cleanName =
        stripHeaderUnsafe(name).trimmed().left(128);
    const QString cleanEmail = stripHeaderUnsafe(email).trimmed();
    const QString cleanImap = stripHeaderUnsafe(imapHost).trimmed();
    const QString cleanSmtp = stripHeaderUnsafe(smtpHost).trimmed();
    if (cleanName.isEmpty() && cleanEmail.isEmpty()
        && cleanImap.isEmpty() && cleanSmtp.isEmpty()) {
        m_error = QStringLiteral(
            "Nothing to save — all account fields are empty, so "
            "the stored account was kept.");
        emit changed(); return false;
    }
    if (!cleanEmail.isEmpty()
        && (!validRecipientList(cleanEmail)
            || cleanEmail.contains(QLatin1Char(',')))) {
        m_error = QStringLiteral(
            "That email address is not valid, so the account "
            "was not saved.");
        emit changed(); return false;
    }
    if (!validHost(cleanImap) || !validHost(cleanSmtp)) {
        m_error = QStringLiteral(
            "That mail server host is not valid, so the account "
            "was not saved.");
        emit changed(); return false;
    }
    const QVariantMap before = m_account;
    m_account = QVariantMap{{QStringLiteral("name"), cleanName},
        {QStringLiteral("email"), cleanEmail},
        {QStringLiteral("imap"), cleanImap},
        {QStringLiteral("smtp"), cleanSmtp}};
    if (!persist()) {
        m_account = before;
        emit changed();
        return false;
    }
    return true;
}
