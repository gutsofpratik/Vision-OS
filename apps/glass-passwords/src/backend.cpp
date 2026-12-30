#include "backend.h"
#include "totp.h"
#include <QCryptographicHash>
#include <QClipboard>
#include <QGuiApplication>
#include <QFile>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include "../../../common/glassprivatestore.h"
#include <QStandardPaths>
#include <QUuid>
namespace {
QString dataFile(const QString& name) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}
// batch463+466 merged: vault.json / deleted.json were readAll()ed raw in
// the constructor -- a planted FIFO (or /dev/zero symlink)
// hung Passwords on open, a huge store streamed whole into
// memory, and drifted rows (numeric/blank/bidi/huge title,
// duplicate or missing id, numeric secret, extra keys,
// invalid TOTP) reached QML raw, with duplicate ids shadowing
// every copy after the first. Bounded regular-file reads,
// strict entry cleaning, count cap; an oversize or invalid
// regular store is preserved aside as .corrupt-* so the next
// save cannot silently destroy it. FIFO/device stores load
// empty promptly and are healed by the next QSaveFile save.
// security466: judge the OPENED fd, not the path (a stat-then-
// open pair is a symlink-swap race onto a FIFO/device).
// O_NONBLOCK so a FIFO cannot wedge the open, fstat so only a
// regular file is read, bounded read so a /dev/zero symlink or
// huge store cannot stream unbounded. State distinguishes
// absent / non-regular / oversize-regular so loadList can
// preserve an oversize regular store aside (batch463) while a
// planted FIFO simply loads empty.
enum class StoreRead { Ok, Absent, NonRegular, Oversize, Error };
StoreRead readBoundedFile(const QString& path, qint64 cap,
                          QByteArray* out) {
    const int fd = ::open(qPrintable(path),
                          O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
        return errno == ENOENT ? StoreRead::Absent : StoreRead::Error;
    struct stat st {};
    StoreRead state = StoreRead::Ok;
    if (::fstat(fd, &st) != 0) state = StoreRead::Error;
    else if (!S_ISREG(st.st_mode)) state = StoreRead::NonRegular;
    else if (st.st_size < 0 || st.st_size > cap)
        state = StoreRead::Oversize;
    QByteArray data;
    while (state == StoreRead::Ok) {
        char buf[65536];
        const ssize_t n = ::read(fd, buf, sizeof(buf));
        if (n > 0) {
            data.append(buf, int(n));
            if (data.size() > cap) state = StoreRead::Oversize;
        } else if (n == 0) break;
        else if (errno != EINTR) state = StoreRead::Error;
    }
    ::close(fd);
    if (state == StoreRead::Ok) *out = data;
    return state;
}
constexpr qint64 kMaxVaultBytes = 16 * 1024 * 1024;
constexpr int kMaxVaultEntries = 4096;
// Field caps cleanVaultEntry enforces on load; intake
// (addEntry/setEntryTotp, batch758) must refuse the same
// shapes up front instead of persisting an entry that
// vanishes whole on next launch.
constexpr int kMaxTitleChars = 512;
constexpr int kMaxUsernameChars = 512;
constexpr int kMaxSecretChars = 8192;
constexpr int kMaxNotesChars = 16384;
constexpr int kMaxTotpChars = 2048;
bool hasSpoofChars(const QString& s, bool allowNewlineTab) {
    for (const QChar c : s) {
        const ushort u = c.unicode();
        if ((u >= 0x202A && u <= 0x202E) || (u >= 0x2066 && u <= 0x2069)
            || u == 0x200E || u == 0x200F || u == 0x061C)
            return true;
        if (u < 0x20 && !(allowNewlineTab && (c == QLatin1Char('\n')
                                             || c == QLatin1Char('\t'))))
            return true;
        if (u == 0x7F) return true;
    }
    return false;
}
bool intakeFieldOk(const QString& v, int max, bool newlineTab) {
    return v.size() <= max && !hasSpoofChars(v, newlineTab);
}
bool cleanVaultEntry(const QJsonValue& v, bool deleted, QVariantMap* out) {
    if (!v.isObject()) return false;
    const QJsonObject o = v.toObject();
    auto field = [&o](const char* key, int max, bool newlineTab,
                      QString* dst, bool required) {
        const QJsonValue f = o.value(QLatin1String(key));
        if (f.isUndefined() && !required) { *dst = QString(); return true; }
        if (!f.isString()) return false;
        *dst = f.toString();
        return dst->size() <= max && !hasSpoofChars(*dst, newlineTab);
    };
    QString id, title, username, secret, notes;
    if (!field("id", 64, false, &id, true) || id.isEmpty()) return false;
    for (const QChar c : id)
        if (!c.isLetterOrNumber() && c != QLatin1Char('-')) return false;
    if (!field("title", kMaxTitleChars, false, &title, true)
        || title.trimmed().isEmpty()) return false;
    if (!field("username", kMaxUsernameChars, false, &username, false)
        || !field("secret", kMaxSecretChars, true, &secret, false)
        || !field("notes", kMaxNotesChars, true, &notes, false))
        return false;
    QVariantMap row{{QStringLiteral("id"), id},
        {QStringLiteral("title"), title},
        {QStringLiteral("username"), username},
        {QStringLiteral("secret"), secret},
        {QStringLiteral("notes"), notes}};
    const QJsonValue totp = o.value(QStringLiteral("totp"));
    if (totp.isString() && totp.toString().size() <= kMaxTotpChars
        && !hasSpoofChars(totp.toString(), false)
        && Totp::parse(totp.toString()).valid())
        row[QStringLiteral("totp")] = totp.toString();
    if (deleted) {
        const QJsonValue at = o.value(QStringLiteral("deletedAt"));
        if (at.isString()
            && QDateTime::fromString(at.toString(), Qt::ISODate).isValid())
            row[QStringLiteral("deletedAt")] = at.toString();
    }
    *out = row;
    return true;
}
void preserveAside(const QString& path) {
    const QString stamp = QDateTime::currentDateTime()
        .toString(QStringLiteral("yyyyMMddhhmmsszzz"));
    for (int i = 0; i < 100; ++i) {
        const QString aside = path + QStringLiteral(".corrupt-") + stamp
            + (i ? QStringLiteral("-") + QString::number(i) : QString());
        if (!QFile::exists(aside) && QFile::rename(path, aside)) return;
    }
}
QVariantList loadList(const QString& name, bool deleted) {
    const QString path = dataFile(name);
    QByteArray raw;
    const StoreRead state = readBoundedFile(path, kMaxVaultBytes, &raw);
    if (state == StoreRead::Oversize) { preserveAside(path); return {}; }
    if (state != StoreRead::Ok) return {}; // absent/FIFO/device: prompt empty
    QJsonParseError e; auto doc = QJsonDocument::fromJson(raw, &e);
    if (e.error != QJsonParseError::NoError || !doc.isArray()) {
        preserveAside(path);
        return {};
    }
    QVariantList out;
    QSet<QString> seen;
    for (const QJsonValue& v : doc.array()) {
        if (out.size() >= kMaxVaultEntries) break;
        QVariantMap row;
        if (!cleanVaultEntry(v, deleted, &row)) continue;
        const QString id = row.value(QStringLiteral("id")).toString();
        if (seen.contains(id)) continue;
        seen.insert(id);
        out << row;
    }
    return out;
}
bool prepareVaultFile(const QString& path) {
    // batch463: QSaveFile follows symlinks on commit, so a
    // planted vault/passphrase symlink would redirect the
    // save onto its target outside AppData. Drop the link
    // first; the save then lands as a regular file here.
    return GlassPrivateStore::prepareSave(path);
}
bool saveList(const QString& name, const QVariantList& list) {
    if (!prepareVaultFile(dataFile(name))) return false;
    // Atomic replace via QSaveFile, never QFile Truncate in
    // place: truncating vault.json first meant a short write
    // (full disk / size limit) destroyed the previous vault
    // and still returned true, so persist() cleared the error
    // and the truncated JSON loaded as an empty vault next
    // launch. Size-check the write, cancel on shortfall, keep
    // the previous file byte-exact (backend119; same shape as
    // Reminders backend118 / Messages backend117).
    QSaveFile f(dataFile(name));
    if (!f.open(QIODevice::WriteOnly)) return false;
    const QByteArray bytes =
        QJsonDocument(QJsonArray::fromVariantList(list)).toJson();
    if (f.write(bytes) != bytes.size() || !f.flush()) {
        f.cancelWriting();
        return false;
    }
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return f.commit();
}
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
} // namespace

namespace {
QString hashOf(const QString& pass) {
    return QString::fromLatin1(QCryptographicHash::hash(
        pass.toUtf8(), QCryptographicHash::Sha256).toHex());
}
QString passFile() { return dataFile(QStringLiteral("passphrase.sha256")); }
void restrictFile(const QString& path) {
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}
} // namespace

PasswordsBackend::PasswordsBackend(QObject* parent) : QObject(parent) {
    m_entries = loadList(QStringLiteral("vault.json"), false);
    m_deleted = loadList(QStringLiteral("deleted.json"), true);
}
QString PasswordsBackend::vaultPath() const { return dataFile(QStringLiteral("vault.json")); }
bool PasswordsBackend::hasPassphrase() const {
    // security466 fail-closed: lstat, not exists()/isRegularFile
    // (batch463 read a planted FIFO/device as NO passphrase, so
    // the UI offered set-a-new-passphrase over a live vault).
    // Anything present at the hash path counts as set; unlock()
    // judges the opened fd and refuses non-regular promptly.
    struct stat st {};
    return ::lstat(qPrintable(passFile()), &st) == 0;
}
bool PasswordsBackend::setPassphrase(const QString& pass) {
    if (pass.length() < 4) {
        m_error = QStringLiteral("Use at least 4 characters."); emit changed(); return false;
    }
    // Same QSaveFile discipline as saveList: truncating the
    // hash file in place and ignoring the write result meant
    // a short write destroyed the previous passphrase, still
    // returned true and unlocked -- and no passphrase could
    // ever unlock again (backend119).
    if (!prepareVaultFile(passFile())) return false;
    QSaveFile f(passFile());
    if (!f.open(QIODevice::WriteOnly)) {
        m_error = QStringLiteral("Could not write the passphrase file."); emit changed(); return false;
    }
    const QByteArray bytes = hashOf(pass).toLatin1();
    if (f.write(bytes) != bytes.size() || !f.flush()) {
        f.cancelWriting();
        m_error = QStringLiteral("Could not write the passphrase file."); emit changed(); return false;
    }
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    if (!f.commit()) {
        m_error = QStringLiteral("Could not write the passphrase file."); emit changed(); return false;
    }
    restrictFile(passFile());
    m_locked = false; m_error.clear(); emit changed(); return true;
}
bool PasswordsBackend::unlock(const QString& pass) {
    // batch463+466: fd-judged bounded regular-file read --
    // readAll() on a planted FIFO hung unlock forever and a
    // /dev/zero symlink streamed unbounded. A real hash file
    // is 64 hex chars; present-but-unreadable is NOT "no
    // passphrase" (fail-closed, never offer a fresh set).
    QByteArray raw;
    if (readBoundedFile(passFile(), 256, &raw) != StoreRead::Ok) {
        m_error = hasPassphrase()
            ? QStringLiteral("The passphrase file is unreadable.")
            : QStringLiteral("No passphrase is set yet.");
        emit changed(); return false;
    }
    if (QString::fromLatin1(raw).trimmed() != hashOf(pass)) {
        m_error = QStringLiteral("Wrong passphrase."); emit changed(); return false;
    }
    m_locked = false; m_error.clear(); emit changed(); return true;
}
void PasswordsBackend::lock() { m_locked = true; m_error.clear(); emit changed(); }
bool PasswordsBackend::persist() {
    bool ok = saveList(QStringLiteral("vault.json"), m_entries)
        && saveList(QStringLiteral("deleted.json"), m_deleted);
    if (ok) {
        restrictFile(vaultPath());
        restrictFile(dataFile(QStringLiteral("deleted.json")));
    }
    m_error = ok ? QString()
        : QStringLiteral("Could not write vault.json in the app data folder.");
    emit changed();
    return ok;
}
bool PasswordsBackend::copyText(const QString& text) {
    QClipboard* clip = QGuiApplication::clipboard();
    if (!clip) return false;
    clip->setText(text);
    return true;
}
QString PasswordsBackend::addEntry(const QString& title, const QString& username,
                                const QString& secret, const QString& notes,
                                const QString& totpSecret) {
    // batch627 F2: never silently eat the form -- empty
    // title/secret is a visible error and nothing is stored.
    if (m_locked) {
        m_error = QStringLiteral("The vault is locked."); emit changed();
        return QString();
    }
    if (title.trimmed().isEmpty()) {
        m_error = QStringLiteral("Give the entry a title first.");
        emit changed(); return QString();
    }
    if (secret.isEmpty()) {
        m_error = QStringLiteral("Give the entry a password or secret first.");
        emit changed(); return QString();
    }
    // batch758+1163: never persist what cleanVaultEntry refuses on
    // load (oversize/spoof title/username/secret/notes, or a
    // totp over the loader cap) -- it saved with no error and
    // the whole entry vanished next launch. Refuse visibly,
    // store nothing; the form keeps its text.
    if (!intakeFieldOk(title.trimmed(), kMaxTitleChars, false)
        || !intakeFieldOk(username, kMaxUsernameChars, false)
        || !intakeFieldOk(secret, kMaxSecretChars, true)
        || !intakeFieldOk(notes, kMaxNotesChars, true)
        || !intakeFieldOk(totpSecret.trimmed(), kMaxTotpChars, false)) {
        m_error = QStringLiteral(
            "That entry is too long or contains characters "
            "Passwords cannot store; entry not added.");
        emit changed(); return QString();
    }
    if (m_entries.size() >= kMaxVaultEntries) {
        m_error = QStringLiteral(
            "Passwords already holds the maximum number of "
            "entries; entry not added.");
        emit changed(); return QString();
    }
    if (!totpSecret.trimmed().isEmpty()
        && !Totp::parse(totpSecret).valid()) {
        m_error = QStringLiteral(
            "That verification-code secret is not valid base32 "
            "or an otpauth:// URL; entry not added.");
        emit changed(); return QString();
    }
    const QString id = newId();
    QVariantMap entry{{QStringLiteral("id"), id},
        {QStringLiteral("title"), title.trimmed()},
        {QStringLiteral("username"), username},
        {QStringLiteral("secret"), secret},
        {QStringLiteral("notes"), notes}};
    if (!totpSecret.trimmed().isEmpty())
        entry[QStringLiteral("totp")] = totpSecret.trimmed();
    const QVariantList before = m_entries;
    m_entries.prepend(entry);
    if (!persist()) { m_entries = before; emit changed(); return QString(); }
    return id;
}
bool PasswordsBackend::updateEntry(const QString& id, const QString& title,
                                   const QString& username,
                                   const QString& secret,
                                   const QString& notes) {
    if (m_locked) {
        m_error = QStringLiteral("The vault is locked."); emit changed();
        return false;
    }
    if (title.trimmed().isEmpty()) {
        m_error = QStringLiteral("Give the entry a title first.");
        emit changed(); return false;
    }
    if (secret.isEmpty()) {
        m_error = QStringLiteral("Give the entry a password or secret first.");
        emit changed(); return false;
    }
    // batch1163: updateEntry never got the batch758 intake
    // guard (its addEntry copy landed misplaced inside
    // copyText, breaking the build and leaving both paths
    // unguarded). An edit to an oversize/spoof field saved
    // "successfully", then cleanVaultEntry dropped the whole
    // entry on next launch. Refuse visibly, change nothing.
    if (!intakeFieldOk(title.trimmed(), kMaxTitleChars, false)
        || !intakeFieldOk(username, kMaxUsernameChars, false)
        || !intakeFieldOk(secret, kMaxSecretChars, true)
        || !intakeFieldOk(notes, kMaxNotesChars, true)) {
        m_error = QStringLiteral(
            "That entry is too long or contains characters "
            "Passwords cannot store; entry not changed.");
        emit changed(); return false;
    }
    for (int i = 0; i < m_entries.size(); ++i) {
        QVariantMap e = m_entries[i].toMap();
        if (e.value(QStringLiteral("id")).toString() != id) continue;
        const QVariantList before = m_entries;
        e[QStringLiteral("title")] = title.trimmed();
        e[QStringLiteral("username")] = username;
        e[QStringLiteral("secret")] = secret;
        e[QStringLiteral("notes")] = notes;
        m_entries[i] = e;
        if (!persist()) { m_entries = before; emit changed(); return false; }
        return true;
    }
    m_error = QStringLiteral("That entry no longer exists.");
    emit changed(); return false;
}
QVariantMap PasswordsBackend::totpCode(const QString& id) const {
    if (m_locked) return {};
    for (const QVariant& v : m_entries) {
        const QVariantMap e = v.toMap();
        if (e.value(QStringLiteral("id")).toString() != id)
            continue;
        const Totp::Params params = Totp::parse(
            e.value(QStringLiteral("totp")).toString());
        if (!params.valid()) return {};
        const qint64 now =
            QDateTime::currentSecsSinceEpoch();
        return {{QStringLiteral("code"),
                 Totp::codeAt(params, now)},
                {QStringLiteral("secondsRemaining"),
                 Totp::secondsRemaining(params, now)}};
    }
    return {};
}
bool PasswordsBackend::setEntryTotp(const QString& id,
                                    const QString& totpSecret) {
    if (m_locked) return false;
    if (!intakeFieldOk(totpSecret.trimmed(), kMaxTotpChars, false)) {
        m_error = QStringLiteral(
            "That verification-code secret is too long or "
            "contains characters Passwords cannot store; "
            "nothing changed.");
        emit changed(); return false;
    }
    if (!totpSecret.trimmed().isEmpty()
        && !Totp::parse(totpSecret).valid()) {
        m_error = QStringLiteral(
            "That verification-code secret is not valid base32 "
            "or an otpauth:// URL; nothing changed.");
        emit changed(); return false;
    }
    for (int i = 0; i < m_entries.size(); ++i) {
        QVariantMap e = m_entries[i].toMap();
        if (e.value(QStringLiteral("id")).toString() != id)
            continue;
        const QVariantList before = m_entries;
        if (totpSecret.trimmed().isEmpty())
            e.remove(QStringLiteral("totp"));
        else
            e[QStringLiteral("totp")] = totpSecret.trimmed();
        m_entries[i] = e;
        if (!persist()) { m_entries = before; emit changed(); return false; }
        return true;
    }
    m_error = QStringLiteral("That entry no longer exists.");
    emit changed(); return false;
}
void PasswordsBackend::removeEntry(const QString& id) {
    if (m_locked) return;
    const QVariantList beforeE = m_entries, beforeD = m_deleted;
    for (int i = 0; i < m_entries.size(); ++i)
        if (m_entries[i].toMap().value(QStringLiteral("id")).toString() == id) {
            QVariantMap gone = m_entries[i].toMap();
            gone[QStringLiteral("deletedAt")] =
                QDateTime::currentDateTime().toString(Qt::ISODate);
            m_deleted.prepend(gone);
            m_entries.removeAt(i); break; }
    if (!persist()) { m_entries = beforeE; m_deleted = beforeD; emit changed(); }
}
void PasswordsBackend::restoreEntry(const QString& id) {
    if (m_locked) return;
    const QVariantList beforeE = m_entries, beforeD = m_deleted;
    for (int i = 0; i < m_deleted.size(); ++i)
        if (m_deleted[i].toMap().value(QStringLiteral("id")).toString() == id) {
            QVariantMap back = m_deleted[i].toMap();
            back.remove(QStringLiteral("deletedAt"));
            m_entries.prepend(back);
            m_deleted.removeAt(i); break; }
    if (!persist()) { m_entries = beforeE; m_deleted = beforeD; emit changed(); }
}
void PasswordsBackend::purgeDeleted(const QString& id) {
    if (m_locked) return;
    const QVariantList beforeE = m_entries, beforeD = m_deleted;
    for (int i = 0; i < m_deleted.size(); ++i)
        if (m_deleted[i].toMap().value(QStringLiteral("id")).toString() == id) {
            m_deleted.removeAt(i); break; }
    if (!persist()) { m_entries = beforeE; m_deleted = beforeD; emit changed(); }
}
