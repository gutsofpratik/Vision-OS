#include "backend.h"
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
#include <algorithm>
#include <limits>

namespace {
// Security batch486: Messages is the x-scheme-handler/sms app,
// so argv intake is untrusted -- any local app or web-page click
// can deliver an sms: URL or shared text. It was persisted
// verbatim into the "Shared" conversation: a near-ARG_MAX body
// bloated conversations.json on every click, bidi/control
// characters spoofed the message bubble, a recipient-only
// sms:+1... stored the number itself as if it were a message,
// and smsto: URLs were stored whole. Cap + strip intake, and
// an sms:/smsto: URL with no body creates nothing (there is no
// recipient conversation to open -- local-only, no delivery).
bool isBidiControl(ushort u) {
    return (u >= 0x202a && u <= 0x202e)
        || (u >= 0x2066 && u <= 0x2069)
        || u == 0x200e || u == 0x200f || u == 0x061c;
}
QString sanitizeIntakeText(const QString& in) {
    QString out;
    out.reserve(qMin(in.size(), 32768));
    for (const QChar c : in) {
        const ushort u = c.unicode();
        if ((u < 0x20 && c != QLatin1Char('\n')
             && c != QLatin1Char('\t'))
            || u == 0x7f || isBidiControl(u))
            continue;
        out += c;
        if (out.size() >= 32768) break;
    }
    return out;
}
// Backend batch873: search compared contains(CaseInsensitive)
// only, so an unaccented query never found an accented
// conversation or message -- "zoe" missed Zoë, "cafe" missed
// café, and a composed query missed decomposed stored text
// (and vice versa). Fold both sides the way macOS Messages
// search does: case-fold, decompose (NFD) and drop combining
// marks after Latin letters only (a Hindi/Thai mark is part
// of the text, never stripped), and expand the Latin letters
// that have no decomposition. Substring semantics and the
// searched fields (name + message text) are unchanged.
QString messageSearchKey(const QString& in) {
    const QString decomposed =
        in.trimmed().toCaseFolded().normalized(
            QString::NormalizationForm_D);
    QString out;
    out.reserve(decomposed.size());
    ushort lastBase = 0;
    for (const QChar c : decomposed) {
        const QChar::Category cat = c.category();
        if (cat == QChar::Mark_NonSpacing
            || cat == QChar::Mark_SpacingCombining
            || cat == QChar::Mark_Enclosing) {
            const bool latinBase =
                (lastBase >= 0x41 && lastBase <= 0x5a)
                || (lastBase >= 0x61 && lastBase <= 0x7a)
                || (lastBase >= 0xc0 && lastBase <= 0x24f)
                || (lastBase >= 0x1e00 && lastBase <= 0x1eff)
                || (lastBase >= 0xff21 && lastBase <= 0xff5a);
            if (latinBase) continue;
            out += c;
            continue;
        }
        lastBase = c.unicode();
        switch (c.unicode()) {
        case 0x00e6: out += QStringLiteral("ae"); break; // æ
        case 0x0153: out += QStringLiteral("oe"); break; // œ
        case 0x00df: out += QStringLiteral("ss"); break; // ß
        case 0x00f8: out += QLatin1Char('o'); break;     // ø
        case 0x0111: out += QLatin1Char('d'); break;     // đ
        case 0x0142: out += QLatin1Char('l'); break;     // ł
        case 0x00fe: out += QStringLiteral("th"); break; // þ
        case 0x00f0: out += QLatin1Char('d'); break;     // ð
        case 0x0131: out += QLatin1Char('i'); break;     // ı
        default: out += c; break;
        }
    }
    return out;
}
// Backend batch973: the conversation list was creation order --
// a new conversation landed at the bottom, sending never moved
// its conversation up, and load kept whatever order the store
// had, so the conversation just used sank under older ones.
// The list is most-recent-activity first (macOS Messages
// grammar): each conversation carries an "updated" stamp set
// on create/send, create/send move it to the top, and load
// orders by activity, falling back to the last message time
// for stores written before "updated" existed (empty
// conversations with neither sink last, stable among equals).
QString nowStamp() {
    return QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
}
qint64 activityKey(const QVariantMap& conv) {
    QDateTime at = QDateTime::fromString(
        conv.value(QStringLiteral("updated")).toString(),
        Qt::ISODateWithMs);
    if (!at.isValid()) {
        const QVariantList msgs =
            conv.value(QStringLiteral("messages")).toList();
        if (!msgs.isEmpty())
            at = QDateTime::fromString(
                msgs.last().toMap().value(QStringLiteral("ts")).toString(),
                QStringLiteral("yyyy-MM-dd hh:mm"));
    }
    return at.isValid() ? at.toMSecsSinceEpoch()
                        : std::numeric_limits<qint64>::min();
}
} // namespace

MessagesBackend::MessagesBackend(QObject* parent) : QObject(parent) {
    load();
    // Share-sheet intake: shared text / a file path / an sms:
    // URL lands in a local "Shared" conversation (labelled
    // local-only in the UI like every message here -- there is
    // no network delivery to pretend otherwise).
    for (const QString& arg : QCoreApplication::arguments().mid(1)) {
        if (arg.startsWith(QLatin1Char('-'))) continue;
        QString text = arg;
        const bool isSms = arg.startsWith(QStringLiteral("sms:"),
                                          Qt::CaseInsensitive);
        const bool isSmsto = arg.startsWith(QStringLiteral("smsto:"),
                                            Qt::CaseInsensitive);
        if (isSms || isSmsto) {
            const QUrlQuery q{QUrl(arg)};
            text = q.queryItemValue(QStringLiteral("body"),
                                    QUrl::FullyDecoded);
            if (text.isEmpty() && isSmsto) {
                // smsto:<number>:<body> colon form.
                const QString rest = arg.mid(6);
                const int colon = rest.indexOf(QLatin1Char(':'));
                if (colon >= 0)
                    text = QUrl::fromPercentEncoding(
                        rest.mid(colon + 1).toUtf8());
            }
            // No body: recipient-only URL, nothing to store --
            // never persist the number as a fake message.
            if (text.trimmed().isEmpty()) break;
        }
        text = sanitizeIntakeText(text);
        if (text.trimmed().isEmpty()) continue;
        QString id;
        for (const QVariant& v : m_convs)
            if (v.toMap().value(QStringLiteral("name")).toString()
                == QStringLiteral("Shared"))
                id = v.toMap().value(QStringLiteral("id")).toString();
        if (id.isEmpty()) id = createConversation(QStringLiteral("Shared"));
        if (!id.isEmpty()) sendMessage(id, text);
        break;
    }
}
QString MessagesBackend::storagePath() const {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/conversations.json");
}
void MessagesBackend::load() {
    QFile f(storagePath());
    if (!f.exists()) return; // first run: genuinely empty, nothing seeded
    if (!f.open(QIODevice::ReadOnly)) {
        m_error = QStringLiteral("Could not read ") + storagePath(); return;
    }
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        m_error = QStringLiteral("Stored conversations file is not valid JSON; left untouched at ")
            + storagePath(); return;
    }
    for (const QJsonValue& v : doc.object().value(QStringLiteral("conversations")).toArray()) {
        QJsonObject o = v.toObject();
        QVariantList msgs;
        for (const QJsonValue& mv : o.value(QStringLiteral("messages")).toArray()) {
            QJsonObject mo = mv.toObject();
            msgs << QVariantMap{{QStringLiteral("text"), mo.value(QStringLiteral("text")).toString()},
                                {QStringLiteral("ts"), mo.value(QStringLiteral("ts")).toString()}};
        }
        m_convs << QVariantMap{
            {QStringLiteral("id"), o.value(QStringLiteral("id")).toString()},
            {QStringLiteral("name"), o.value(QStringLiteral("name")).toString()},
            {QStringLiteral("updated"),
             o.value(QStringLiteral("updated")).toString()},
            {QStringLiteral("count"), msgs.size()},
            {QStringLiteral("messages"), msgs}};
    }
    std::stable_sort(m_convs.begin(), m_convs.end(),
                     [](const QVariant& a, const QVariant& b) {
        return activityKey(a.toMap()) > activityKey(b.toMap());
    });
}
bool MessagesBackend::save() {
    QDir().mkpath(QFileInfo(storagePath()).absolutePath());
    QJsonArray arr;
    for (const QVariant& v : m_convs) {
        QVariantMap c = v.toMap(); QJsonArray msgs;
        for (const QVariant& mv : c.value(QStringLiteral("messages")).toList()) {
            QVariantMap m = mv.toMap();
            msgs << QJsonObject{{QStringLiteral("text"), m.value(QStringLiteral("text")).toString()},
                                {QStringLiteral("ts"), m.value(QStringLiteral("ts")).toString()},
                                {QStringLiteral("local"), true}};
        }
        arr << QJsonObject{{QStringLiteral("id"), c.value(QStringLiteral("id")).toString()},
                           {QStringLiteral("name"), c.value(QStringLiteral("name")).toString()},
                           {QStringLiteral("updated"),
                            c.value(QStringLiteral("updated")).toString()},
                           {QStringLiteral("messages"), msgs}};
    }
    // Security batch1025: conversations.json is private message
    // text. QSaveFile commit follows a planted symlink at the
    // store path, writing the store over its target outside
    // AppData (batch463 pattern) -- drop the link first so the
    // save lands as a regular file here. And the store must be
    // owner-only: a bare QSaveFile lands default-umask (0644),
    // readable by other local accounts wherever the home
    // directory is traversable; Passwords/Notes already save
    // 0600. setPermissions on the open QSaveFile sets the temp
    // file's mode, so the renamed store is 0600 from birth and
    // a pre-existing loose store tightens on this save.
    if (QFileInfo(storagePath()).isSymLink())
        QFile::remove(storagePath());
    QSaveFile f(storagePath());
    if (!f.open(QIODevice::WriteOnly)) {
        m_error = QStringLiteral("Could not write ") + storagePath(); emit changed(); return false;
    }
    const QByteArray bytes =
        QJsonDocument(QJsonObject{{QStringLiteral("conversations"), arr}}).toJson();
    // A short write (full disk / size limit) must never rename
    // the truncated temp over conversations.json and report
    // success: cancel, keep the previous store byte-exact, and
    // surface the error so callers roll their change back
    // (backend117; same shape as Writer backend114).
    if (f.write(bytes) != bytes.size()) {
        f.cancelWriting();
        m_error = QStringLiteral("Could not save ") + storagePath()
            + QStringLiteral(" (the write came up short -- the disk may be full)"
                             " -- the previous conversations were left unchanged");
        emit changed(); return false;
    }
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    if (!f.commit()) {
        m_error = QStringLiteral("Could not save ") + storagePath(); emit changed(); return false;
    }
    QFile::setPermissions(storagePath(),
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    m_error.clear(); return true;
}
QVariantList MessagesBackend::search(const QString& query) const {
    if (query.trimmed().isEmpty()) return m_convs;
    const QString q = messageSearchKey(query);
    QVariantList out;
    // A query of only combining marks folds to nothing; it must
    // match nothing, not everything (contains("") is always true).
    if (q.isEmpty()) return out;
    for (const QVariant& v : m_convs) {
        QVariantMap c = v.toMap(); bool hit =
            messageSearchKey(c.value(QStringLiteral("name")).toString()).contains(q);
        if (!hit) for (const QVariant& mv : c.value(QStringLiteral("messages")).toList())
            if (messageSearchKey(mv.toMap().value(QStringLiteral("text")).toString()).contains(q)) { hit = true; break; }
        if (hit) out << v;
    }
    return out;
}
QVariantList MessagesBackend::messagesFor(const QString& id) const {
    for (const QVariant& v : m_convs)
        if (v.toMap().value(QStringLiteral("id")).toString() == id)
            return v.toMap().value(QStringLiteral("messages")).toList();
    return {};
}
QString MessagesBackend::createConversation(const QString& name) {
    QString n = name.trimmed();
    if (n.isEmpty()) return QString();
    QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_convs.prepend(QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("name"), n},
                           {QStringLiteral("updated"), nowStamp()},
                           {QStringLiteral("count"), 0}, {QStringLiteral("messages"), QVariantList{}}});
    if (!save()) { m_convs.removeFirst(); return QString(); }
    emit changed(); return id;
}
bool MessagesBackend::sendMessage(const QString& id, const QString& text) {
    QString t = text.trimmed();
    if (t.isEmpty()) return false;
    for (int i = 0; i < m_convs.size(); ++i) {
        QVariantMap c = m_convs[i].toMap();
        if (c.value(QStringLiteral("id")).toString() != id) continue;
        QVariantList msgs = c.value(QStringLiteral("messages")).toList();
        msgs << QVariantMap{{QStringLiteral("text"), t},
            {QStringLiteral("ts"), QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd hh:mm"))}};
        c[QStringLiteral("messages")] = msgs;
        c[QStringLiteral("count")] = msgs.size();
        c[QStringLiteral("updated")] = nowStamp();
        QVariantList backup = m_convs;
        m_convs.removeAt(i);
        m_convs.prepend(c);
        if (!save()) { m_convs = backup; return false; }
        emit changed(); return true;
    }
    return false;
}
bool MessagesBackend::deleteConversation(const QString& id) {
    for (int i = 0; i < m_convs.size(); ++i)
        if (m_convs[i].toMap().value(QStringLiteral("id")).toString() == id) {
            QVariantList backup = m_convs; m_convs.removeAt(i);
            if (!save()) { m_convs = backup; return false; }
            emit changed(); return true;
        }
    return false;
}
