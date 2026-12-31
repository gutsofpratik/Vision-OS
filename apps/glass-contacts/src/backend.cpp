#include "backend.h"
#include "glasswallpaper.h"
#include <algorithm>

#include <QCollator>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QSaveFile>
#include "../../../common/glassprivatestore.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QUuid>
namespace {
QString dataFile(const QString& name) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
// Backend batch358: the stored list was loaded raw. Drifted rows
// reached QML unchecked -- a missing/empty id renders but can
// never be selected for edit/delete (selectedId stays ""),
// duplicate ids shadow every copy after the first (save/remove
// hit the first match), blank/non-string names and wrong-typed
// fields render as junk rows, and the next persist wrote it all
// back canonically. The unbounded readAll() also blocked the
// constructor on a FIFO/device and streamed a huge store whole.
// Load only a regular file within a generous bound, and keep
// only canonical rows: distinct non-empty ids (healed when
// missing/duplicate/non-string), a real name (saveContact has
// always required one), string fields trimmed like saveContact.
constexpr qint64 kMaxContactsBytes = 8 * 1024 * 1024;
QString storedString(const QVariantMap& row, const QString& key) {
    const QVariant v = row.value(key);
    return v.typeId() == QMetaType::QString ? v.toString().trimmed()
                                             : QString();
}
QVariantList normalizeStoredContacts(const QVariantList& stored) {
    QVariantList out;
    QSet<QString> seenIds;
    for (const QVariant& v : stored) {
        if (v.typeId() != QMetaType::QVariantMap) continue;
        const QVariantMap row = v.toMap();
        const QString name = storedString(row, QStringLiteral("name"));
        if (name.isEmpty()) continue;
        QString id = storedString(row, QStringLiteral("id"));
        if (id.isEmpty() || seenIds.contains(id)) {
            do { id = newId(); } while (seenIds.contains(id));
        }
        seenIds.insert(id);
        out << QVariantMap{
            {QStringLiteral("id"), id},
            {QStringLiteral("name"), name},
            {QStringLiteral("email"), storedString(row, QStringLiteral("email"))},
            {QStringLiteral("phone"), storedString(row, QStringLiteral("phone"))},
            {QStringLiteral("org"), storedString(row, QStringLiteral("org"))},
            {QStringLiteral("notes"), storedString(row, QStringLiteral("notes"))}};
    }
    return out;
}
// Backend batch813: people type phone numbers as plain digits,
// but contacts store them formatted ("+91 98765 43210",
// "+1 (555) 010-1234"), so a raw substring search could not
// find a number by the digits that identify it -- nor a
// plain-stored number by its formatted spelling. When the
// query is phone-shaped (digits plus phone punctuation only,
// at least three digits), also match on the digit sequence
// alone. Non-ASCII decimal digits count by value, so a query
// typed in Devanagari digits finds the ASCII-stored number.
QString phoneDigits(const QString& text) {
    QString out;
    for (const QChar c : text)
        if (c.isDigit()) out += QChar('0' + c.digitValue());
    return out;
}
bool phoneShapedQuery(const QString& q, QString& digits) {
    digits = phoneDigits(q);
    if (digits.size() < 3) return false;
    for (const QChar c : q)
        if (!c.isDigit() && !c.isSpace()
            && c != QLatin1Char('+') && c != QLatin1Char('(')
            && c != QLatin1Char(')') && c != QLatin1Char('-')
            && c != QLatin1Char('.'))
            return false;
    return true;
}
void sortContacts(QVariantList& list) {
    // Backend batch968: reading order, not codepoint order.
    // QString::compare(CaseInsensitive) put every accented
    // name (Álvarez, Émile, Åsa) after Zebra, numbered names
    // read 10 before 2, and contacts sharing a name kept
    // whatever order the store happened to hold. Collate in
    // the user's locale with numeric runs by value; a
    // C/POSIX locale has no collation rules at all (Qt falls
    // back to codepoints, numeric mode included), so fall
    // back to en_US there rather than silently keeping
    // codepoint order. Ties break by org, then email, then
    // id, so the list is deterministic across loads/saves.
    QLocale locale = QLocale::system();
    if (locale.language() == QLocale::C)
        locale = QLocale(QStringLiteral("en_US"));
    QCollator collator(locale);
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::stable_sort(list.begin(), list.end(),
        [&collator](const QVariant& a, const QVariant& b) {
            const QVariantMap ma = a.toMap(), mb = b.toMap();
            for (const QString& key : {QStringLiteral("name"),
                                       QStringLiteral("org"),
                                       QStringLiteral("email")}) {
                const QString va = ma.value(key).toString();
                const QString vb = mb.value(key).toString();
                const int byKey = collator.compare(va, vb);
                if (byKey != 0) return byKey < 0;
                if (va != vb) return va < vb;
            }
            return ma.value(QStringLiteral("id")).toString()
                 < mb.value(QStringLiteral("id")).toString();
        });
}
QVariantList loadList(const QString& name) {
    const QString path = dataFile(name);
    const QFileInfo info(path);
    if (!info.isFile() || info.size() > kMaxContactsBytes) return {};
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray raw = f.read(kMaxContactsBytes + 1);
    if (raw.size() > kMaxContactsBytes) return {};
    QJsonParseError e; auto doc = QJsonDocument::fromJson(raw, &e);
    if (e.error != QJsonParseError::NoError || !doc.isArray()) return {};
    QVariantList contacts = normalizeStoredContacts(doc.array().toVariantList());
    sortContacts(contacts);
    return contacts;
}
bool saveList(const QString& name, const QVariantList& list) {
    // Security batch1030: contacts.json is private address-book
    // data (emails, phone numbers, notes). A bare QFile
    // WriteOnly|Truncate follows a planted symlink at the store
    // path, overwriting its target outside AppData, and lands
    // default-umask (0644), readable by other local accounts
    // wherever the home directory is traversable; Passwords,
    // Notes and Messages (batch1025) already save 0600. Drop
    // the link first, save atomically via QSaveFile, and set
    // owner-only permissions on the open temp file so the
    // renamed store is 0600 from birth (a pre-existing loose
    // store tightens on this save).
    const QString path = dataFile(name);
    if (!GlassPrivateStore::prepareSave(path)) return false;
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
qint64 serializedSize(QVariantList list) {
    sortContacts(list);
    return QJsonDocument(QJsonArray::fromVariantList(list)).toJson().size();
}
// Backend batch863: search compared contains(CaseInsensitive)
// only, so an unaccented query never found an accented contact
// -- "zoe" missed Zoë, "alvarez" missed Álvarez, and a composed
// query missed a decomposed stored name (and vice versa). Fold
// both sides the way macOS Contacts search does: case-fold,
// decompose (NFD) and drop combining marks after Latin letters
// only (a Hindi/Thai mark is part of the name, never stripped),
// and expand the Latin letters that have no decomposition.
// Substring semantics and the searched fields are unchanged.
QString contactSearchKey(const QString& in) {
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
// Security batch935: Settings Privacy > Contacts master switch.
// Contacts has no portal table, so Settings enforces OFF against
// nothing (saved choice only); native Contacts never read the
// switch, so opening it still loaded contacts.json, search
// exposed every name/email/phone, and save/remove rewrote the
// store. Mirror Settings' privacyMasterOn() exactly: shared
// store first, legacy Settings-local copy second, default on.
bool contactsMasterOn() {
    const QString key = QStringLiteral("customize/privacy-cap-allow-apps-to-request-app-contacts");
    const QVariant v = GlassWallpaper::sharedGet(key, QVariant());
    if (v.isValid()) return v.toBool();
    QSettings s(QStringLiteral("GlassOS"),
                QStringLiteral("glass-settings"));
    return s.value(QStringLiteral("glass-settings-team1/")
                       + key.mid(10),
                   true)
        .toBool();
}
const QString kContactsOffNote = QStringLiteral(
    "Contacts is off in Settings, so Contacts can't read your "
    "address book. Turn it on in Settings, under Privacy, then "
    "try again. Nothing was read or changed.");
} // namespace

bool ContactsBackend::ensureLoaded() const {
    if (m_loaded) return true;
    if (!contactsMasterOn()) { m_error = kContactsOffNote; return false; }
    m_contacts = loadList(QStringLiteral("contacts.json"));
    m_loaded = true;
    if (m_error == kContactsOffNote) m_error.clear();
    return true;
}
QVariantList ContactsBackend::contacts() const {
    if (!contactsMasterOn() || !ensureLoaded()) return {};
    return m_contacts;
}
ContactsBackend::ContactsBackend(QObject* parent) : QObject(parent) {
    // Master OFF: do not even read contacts.json.
    if (!contactsMasterOn()) { m_error = kContactsOffNote; return; }
    m_contacts = loadList(QStringLiteral("contacts.json"));
    m_loaded = true;
}
void ContactsBackend::persist() {
    sortContacts(m_contacts);
    m_error = saveList(QStringLiteral("contacts.json"), m_contacts)
        ? QString() : QStringLiteral("Could not write contacts.json in the app data folder.");
    emit changed();
}
QVariantList ContactsBackend::search(const QString& query) const {
    if (!contactsMasterOn() || !ensureLoaded()) return {};
    if (query.trimmed().isEmpty()) return m_contacts;
    QVariantList out; const QString q = contactSearchKey(query);
    // A query of only combining marks folds to nothing; it must
    // match nothing, not everything (contains("") is always true).
    if (q.isEmpty()) return out;
    QString qDigits;
    const bool phoneQuery =
        phoneShapedQuery(query.trimmed(), qDigits);
    for (const QVariant& v : m_contacts) { QVariantMap m = v.toMap();
        bool hit = false;
        for (const QString& k : {QStringLiteral("name"), QStringLiteral("email"),
                                 QStringLiteral("phone"), QStringLiteral("org"),
                                 QStringLiteral("notes")})
            if (contactSearchKey(m.value(k).toString()).contains(q)) { hit = true; break; }
        if (!hit && phoneQuery)
            hit = phoneDigits(m.value(QStringLiteral("phone")).toString())
                      .contains(qDigits);
        if (hit) out << v; }
    return out;
}
QString ContactsBackend::saveContact(const QString& id, const QString& name,
    const QString& email, const QString& phone, const QString& org,
    const QString& notes) {
    if (!contactsMasterOn()) {
        m_error = kContactsOffNote; emit changed(); return QString();
    }
    if (!ensureLoaded()) { emit changed(); return QString(); }
    if (name.trimmed().isEmpty()) {
        m_error = QStringLiteral("A contact needs at least a name."); emit changed();
        return QString();
    }
    QString useId = id.trimmed().isEmpty() ? newId() : id.trimmed();
    QVariantMap row{{QStringLiteral("id"), useId},
        {QStringLiteral("name"), name.trimmed()},
        {QStringLiteral("email"), email.trimmed()},
        {QStringLiteral("phone"), phone.trimmed()},
        {QStringLiteral("org"), org.trimmed()},
        {QStringLiteral("notes"), notes.trimmed()}};
    QVariantList candidate = m_contacts;
    bool found = false;
    for (QVariant& v : candidate)
        if (v.toMap().value(QStringLiteral("id")).toString() == useId) {
            v = row; found = true; break; }
    if (!found) candidate << row;
    // Backend batch708: never persist a store loadList would
    // refuse whole (>8 MiB, batch358) -- one huge pasted Notes
    // value saved "successfully" and every contact vanished on
    // next launch. Refuse before mutating memory or disk.
    if (serializedSize(candidate) > kMaxContactsBytes) {
        m_error = QStringLiteral(
            "That contact is too large to save (the contacts "
            "store is limited to 8 MB). Shorten the notes and "
            "try again.");
        emit changed();
        return QString();
    }
    m_contacts = candidate;
    persist(); return useId;
}
void ContactsBackend::clearError() {
    if (m_error.isEmpty()) return;
    m_error.clear(); emit changed();
}
void ContactsBackend::removeContact(const QString& id) {
    if (!contactsMasterOn()) {
        m_error = kContactsOffNote; emit changed(); return;
    }
    if (!ensureLoaded()) { emit changed(); return; }
    // Empty/unknown id removes nothing; do not rewrite the store
    // (batch358: it used to persist -- and could delete a
    // blank-id row the user never selected).
    const QString useId = id.trimmed();
    if (useId.isEmpty()) return;
    for (int i = 0; i < m_contacts.size(); ++i)
        if (m_contacts[i].toMap().value(QStringLiteral("id")).toString() == useId) {
            m_contacts.removeAt(i); persist(); return; }
}
