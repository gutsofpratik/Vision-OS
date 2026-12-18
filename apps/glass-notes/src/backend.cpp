#include "backend.h"
#include "notecrypto.h"
#include <QDateTime>
#include <algorithm>

#include <QClipboard>
#include <QColor>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QMimeData>
#include <QPageSize>
#include <QPdfWriter>
#include <QProcess>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QFont>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQuickTextDocument>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextList>
#include <QTextListFormat>
#include <QTextTable>
#include <QTextTableFormat>
#include <QUuid>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QUrl>
namespace {
QString dataFile(const QString& name) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}
QVariantList loadList(const QString& name) {
    const QString path = dataFile(name);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray raw = f.readAll();
    QJsonParseError e;
    auto doc = QJsonDocument::fromJson(raw, &e);
    if (e.error != QJsonParseError::NoError || !doc.isArray()) {
        // Never let a later save silently destroy a corrupt-but-recoverable
        // file: move it aside first (empty file = fresh start, no backup).
        if (!raw.trimmed().isEmpty())
            QFile::rename(path, path + QStringLiteral(".corrupt-")
                + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
        return {};
    }
    return doc.array().toVariantList();
}
bool saveList(const QString& name, const QVariantList& list) {
    // Atomic replace: a crash/power loss mid-write keeps the old file.
    QSaveFile f(dataFile(name));
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(QJsonDocument(QJsonArray::fromVariantList(list)).toJson());
    return f.commit();
}
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
QString nowIso() { return QDateTime::currentDateTime().toString(Qt::ISODate); }
const QString kHome = QStringLiteral("Notes");
QString attachmentDir(const QString& noteId) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/attachments/") + noteId;
    QDir().mkpath(dir); return dir;
}
void deleteAttachments(const QVariantMap& m) {
    QDir(attachmentDir(m.value(QStringLiteral("id")).toString())).removeRecursively();
}
bool isPseudo(const QString& f) {
    return f == QStringLiteral("All Notes") || f == QStringLiteral("Pinned")
        || f == QStringLiteral("Recently Deleted");
}
QVariantMap okResult() { return {{QStringLiteral("ok"), true}}; }
QVariantMap errResult(const QString& e) {
    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), e}};
}
QString b64(const QByteArray& b) { return QString::fromLatin1(b.toBase64()); }
QByteArray unb64(const QVariant& v) {
    return QByteArray::fromBase64(v.toString().toLatin1());
}
// Encrypted attachment file layout: iv(12) | tag(16) | cipher.
bool encryptFileTo(const QByteArray& key, const QString& src, const QString& dst) {
    QFile in(src);
    if (!in.open(QIODevice::ReadOnly)) return false;
    QByteArray iv, tag; bool ok = false;
    const QByteArray cipher = notecrypto::encrypt(key, in.readAll(), iv, tag, ok);
    if (!ok) return false;
    QSaveFile out(dst);
    if (!out.open(QIODevice::WriteOnly)) return false;
    out.write(iv); out.write(tag); out.write(cipher);
    return out.commit();
}
bool decryptFileTo(const QByteArray& key, const QString& src, const QString& dst) {
    QFile in(src);
    if (!in.open(QIODevice::ReadOnly)) return false;
    const QByteArray raw = in.readAll();
    if (raw.size() < notecrypto::kIvBytes + 16) return false;
    bool ok = false;
    QByteArray plain = notecrypto::decrypt(
        key, raw.left(notecrypto::kIvBytes),
        raw.mid(notecrypto::kIvBytes, 16),
        raw.mid(notecrypto::kIvBytes + 16), ok);
    if (!ok) return false;
    QSaveFile out(dst);
    if (!out.open(QIODevice::WriteOnly)) { notecrypto::cleanse(plain); return false; }
    out.write(plain);
    notecrypto::cleanse(plain);
    return out.commit();
}
QString safeFileStem(const QString& title) {
    QString s = title.trimmed();
    s.replace(QRegularExpression(QStringLiteral("[/\\\\:*?\"<>|\\x00-\\x1f]")),
              QStringLiteral("-"));
    s = s.left(60).trimmed();
    return s.isEmpty() ? QStringLiteral("Untitled") : s;
}
QString htmlEscaped(const QString& s) { return s.toHtmlEscaped(); }
} // namespace

NotesBackend::NotesBackend(QObject* parent) : QObject(parent) {
    // Decrypted attachment copies from a crashed/killed previous run
    // must not linger in temp: a fresh process starts fully locked.
    QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)
         + QStringLiteral("/glass-notes-unlocked")).removeRecursively();
    for (const QVariant& v : loadList(QStringLiteral("folders.json"))) {
        const QString name = v.toString().trimmed();
        if (!name.isEmpty() && !isPseudo(name) && !m_folders.contains(name))
            m_folders << name;
    }
    if (!m_folders.contains(kHome)) m_folders.prepend(kHome);
    for (const QVariant& v : loadList(QStringLiteral("notes.json"))) {
        QVariantMap m = v.toMap();
        if (!m.contains(QStringLiteral("folder"))
            || !m_folders.contains(m.value(QStringLiteral("folder")).toString()))
            m[QStringLiteral("folder")] = kHome;
        if (!m.contains(QStringLiteral("deleted"))) m[QStringLiteral("deleted")] = false;
        if (!m.contains(QStringLiteral("created")))
            m[QStringLiteral("created")] = m.value(QStringLiteral("updated"));
        m_notes << m;
    }
    sortNotes(); // pinned first even before the first save
}
void NotesBackend::sortNotes() {
    std::stable_sort(m_notes.begin(), m_notes.end(), [](const QVariant& a, const QVariant& b) {
        const QVariantMap ma = a.toMap(), mb = b.toMap();
        const bool da = ma.value(QStringLiteral("deleted")).toBool();
        const bool db = mb.value(QStringLiteral("deleted")).toBool();
        if (da != db) return db;
        const bool pa = ma.value(QStringLiteral("pinned")).toBool();
        const bool pb = mb.value(QStringLiteral("pinned")).toBool();
        if (!da && pa != pb) return pa;
        return ma.value(QStringLiteral("updated")).toString()
             > mb.value(QStringLiteral("updated")).toString();
    });
}
QString NotesBackend::plainText(const QString& body) const {
    if (!body.contains(QLatin1Char('<'))) return body;
    QTextDocument doc;
    doc.setHtml(body);
    return doc.toPlainText();
}
bool NotesBackend::isLocked(const QVariantMap& m) {
    return m.value(QStringLiteral("locked")).toBool()
        && m.contains(QStringLiteral("lock"));
}
QString NotesBackend::sessionTempDir(const QString& id) const {
    return QStandardPaths::writableLocation(QStandardPaths::TempLocation)
        + QStringLiteral("/glass-notes-unlocked/") + id;
}
void NotesBackend::dropSession(const QString& id) {
    auto it = m_session.find(id);
    if (it == m_session.end()) return;
    notecrypto::cleanse(it->key);
    it->body.clear();
    m_session.erase(it);
    QDir(sessionTempDir(id)).removeRecursively();
}
bool NotesBackend::sealSession(const QString& id) {
    auto sit = m_session.find(id);
    if (sit == m_session.end()) return false;
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != id) continue;
        QVariantMap lock = m.value(QStringLiteral("lock")).toMap();
        const QJsonObject payload{
            {QStringLiteral("body"), sit->body},
            {QStringLiteral("attachments"),
             QJsonArray::fromVariantList(sit->attachments)}};
        QByteArray iv, tag; bool ok = false;
        const QByteArray cipher = notecrypto::encrypt(
            sit->key, QJsonDocument(payload).toJson(QJsonDocument::Compact),
            iv, tag, ok);
        if (!ok) return false;
        lock[QStringLiteral("v")] = 1;
        lock[QStringLiteral("kdf")] = QStringLiteral("PBKDF2-HMAC-SHA256");
        lock[QStringLiteral("cipher")] = QStringLiteral("AES-256-GCM");
        lock[QStringLiteral("iv")] = b64(iv);
        lock[QStringLiteral("tag")] = b64(tag);
        lock[QStringLiteral("data")] = b64(cipher);
        m[QStringLiteral("lock")] = lock;
        m[QStringLiteral("locked")] = true;
        m.remove(QStringLiteral("body"));
        m.remove(QStringLiteral("attachments"));
        v = m;
        return true;
    }
    return false;
}
QVariantMap NotesBackend::enriched(const QVariantMap& m) const {
    QVariantMap out = m;
    out.remove(QStringLiteral("lock")); // never hand cipher material to QML
    const QString id = m.value(QStringLiteral("id")).toString();
    const bool locked = isLocked(m);
    const auto sit = m_session.constFind(id);
    const bool unlocked = locked && sit != m_session.constEnd();
    out[QStringLiteral("locked")] = locked;
    out[QStringLiteral("sessionUnlocked")] = unlocked;
    if (locked && !unlocked) {
        out[QStringLiteral("body")] = QString();
        out[QStringLiteral("attachments")] = QVariantList{};
        out[QStringLiteral("preview")] = QString();
        return out;
    }
    if (unlocked) {
        out[QStringLiteral("body")] = sit->body;
        QVariantList atts;
        for (const QVariant& av : sit->attachments) {
            QVariantMap a = av.toMap();
            a[QStringLiteral("path")] = sessionTempDir(id) + QLatin1Char('/')
                + a.value(QStringLiteral("id")).toString() + QLatin1Char('-')
                + a.value(QStringLiteral("name")).toString();
            a.remove(QStringLiteral("enc"));
            atts << a;
        }
        out[QStringLiteral("attachments")] = atts;
    }
    QString plain = plainText(out.value(QStringLiteral("body")).toString());
    plain.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral(" "));
    out[QStringLiteral("preview")] = plain.trimmed().left(160);
    return out;
}
QVariantList NotesBackend::notes() const {
    QVariantList out;
    for (const QVariant& v : m_notes) out << enriched(v.toMap());
    return out;
}
void NotesBackend::persist() {
    sortNotes();
    m_error = saveList(QStringLiteral("notes.json"), m_notes)
        ? QString() : QStringLiteral("Could not write notes.json in the app data folder.");
    emit changed();
}
void NotesBackend::persistFolders() {
    QVariantList list;
    for (const QString& f : m_folders) list << f;
    if (!saveList(QStringLiteral("folders.json"), list))
        m_error = QStringLiteral("Could not write folders.json in the app data folder.");
    else
        m_error.clear();
    emit changed();
}
QString NotesBackend::createNote(const QString& folder) {
    const QString id = newId();
    m_notes.prepend(QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("title"), QString()},
        {QStringLiteral("body"), QString()},
        {QStringLiteral("folder"), m_folders.contains(folder) ? folder : kHome},
        {QStringLiteral("pinned"), false}, {QStringLiteral("deleted"), false},
        {QStringLiteral("created"), nowIso()}, {QStringLiteral("updated"), nowIso()}});
    persist();
    return id;
}
void NotesBackend::updateNote(const QString& id, const QString& title, const QString& body) {
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != id) continue;
        if (isLocked(m)) {
            auto sit = m_session.find(id);
            if (sit == m_session.end()) return; // locked: refuse edits
            if (m.value(QStringLiteral("title")).toString() == title
                && sit->body == body)
                return;
            m[QStringLiteral("title")] = title;
            m[QStringLiteral("updated")] = nowIso();
            v = m;
            sit->body = body;
            if (!sealSession(id)) {
                m_error = QStringLiteral("Could not re-encrypt the locked note.");
                emit changed();
                return;
            }
            break;
        }
        if (m.value(QStringLiteral("title")).toString() == title
            && m.value(QStringLiteral("body")).toString() == body)
            return; // no-op: do not churn `updated` or re-sort under the typist
        m[QStringLiteral("title")] = title;
        m[QStringLiteral("body")] = body;
        m[QStringLiteral("updated")] = nowIso();
        v = m;
        break;
    }
    persist();
}
void NotesBackend::togglePin(const QString& id) {
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            m[QStringLiteral("pinned")] = !m.value(QStringLiteral("pinned")).toBool();
            v = m; break;
        }
    }
    persist();
}
void NotesBackend::setFolder(const QString& id, const QString& folder) {
    if (!m_folders.contains(folder)) return;
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            m[QStringLiteral("folder")] = folder;
            m[QStringLiteral("deleted")] = false;
            v = m; break;
        }
    }
    persist();
}
QString NotesBackend::duplicateNote(const QString& id) {
    for (const QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != id) continue;
        const QString title = m.value(QStringLiteral("title")).toString();
        m[QStringLiteral("id")] = newId();
        m[QStringLiteral("title")] = title.isEmpty()
            ? QStringLiteral("Untitled copy") : title + QStringLiteral(" copy");
        m[QStringLiteral("deleted")] = false;
        m[QStringLiteral("created")] = nowIso();
        m[QStringLiteral("updated")] = nowIso();
        const QString newNoteId = m.value(QStringLiteral("id")).toString();
        if (isLocked(m)) {
            // Copy the encrypted attachment files as-is; the duplicate
            // stays locked under the same password. When the original
            // is session-unlocked, re-seal the copy with a fresh IV so
            // the two ciphertexts are not identical.
            const QDir srcDir(attachmentDir(id));
            for (const QString& f : srcDir.entryList(
                     {QStringLiteral("*.enc")}, QDir::Files))
                QFile::copy(srcDir.filePath(f),
                            attachmentDir(newNoteId) + QLatin1Char('/') + f);
            m_notes.prepend(m);
            auto sit = m_session.constFind(id);
            if (sit != m_session.constEnd()) {
                SessionUnlock copy = *sit;
                // Deep-copy the key: QByteArray implicit sharing would
                // let dropSession's cleanse wipe the original's key too.
                copy.key = QByteArray(sit->key.constData(), sit->key.size());
                m_session.insert(newNoteId, copy);
                sealSession(newNoteId);
                dropSession(newNoteId);
            }
            persist();
            return newNoteId;
        }
        QVariantList copied;
        for (const QVariant& av : m.value(QStringLiteral("attachments")).toList()) {
            QVariantMap a = av.toMap();
            const QString src = a.value(QStringLiteral("path")).toString();
            const QString dst = attachmentDir(m.value(QStringLiteral("id")).toString())
                + QLatin1Char('/') + QFileInfo(src).fileName();
            if (QFile::copy(src, dst)) { a[QStringLiteral("path")] = dst; copied << a; }
        }
        m[QStringLiteral("attachments")] = copied;
        m_notes.prepend(m);
        persist();
        return m.value(QStringLiteral("id")).toString();
    }
    return QString();
}
void NotesBackend::removeNote(const QString& id) {
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            m[QStringLiteral("deleted")] = true;
            m[QStringLiteral("updated")] = nowIso();
            v = m; break;
        }
    }
    persist();
}
void NotesBackend::restoreNote(const QString& id) {
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            m[QStringLiteral("deleted")] = false;
            if (!m_folders.contains(m.value(QStringLiteral("folder")).toString()))
                m[QStringLiteral("folder")] = kHome;
            v = m; break;
        }
    }
    persist();
}
void NotesBackend::purgeNote(const QString& id) {
    dropSession(id);
    for (int i = 0; i < m_notes.size(); ++i)
        if (m_notes[i].toMap().value(QStringLiteral("id")).toString() == id) {
            deleteAttachments(m_notes[i].toMap()); m_notes.removeAt(i); break;
        }
    persist();
}
void NotesBackend::emptyTrash() {
    for (const QVariant& v : m_notes)
        if (v.toMap().value(QStringLiteral("deleted")).toBool()) {
            dropSession(v.toMap().value(QStringLiteral("id")).toString());
            deleteAttachments(v.toMap());
        }
    m_notes.erase(std::remove_if(m_notes.begin(), m_notes.end(),
        [](const QVariant& v) {
            return v.toMap().value(QStringLiteral("deleted")).toBool();
        }), m_notes.end());
    persist();
}
bool NotesBackend::createFolder(const QString& name) {
    const QString clean = name.trimmed().left(40);
    if (clean.isEmpty() || isPseudo(clean)) {
        m_error = QStringLiteral("That folder name cannot be used."); emit changed();
        return false;
    }
    for (const QString& f : m_folders)
        if (f.compare(clean, Qt::CaseInsensitive) == 0) {
            m_error = QStringLiteral("A folder with that name already exists.");
            emit changed(); return false;
        }
    m_folders << clean;
    persistFolders();
    return m_error.isEmpty();
}
bool NotesBackend::renameFolder(const QString& oldName, const QString& newName) {
    const QString clean = newName.trimmed().left(40);
    if (oldName == kHome || !m_folders.contains(oldName) || clean.isEmpty()
        || isPseudo(clean)) {
        m_error = QStringLiteral("That folder cannot be renamed to that name.");
        emit changed(); return false;
    }
    for (const QString& f : m_folders)
        if (f != oldName && f.compare(clean, Qt::CaseInsensitive) == 0) {
            m_error = QStringLiteral("A folder with that name already exists.");
            emit changed(); return false;
        }
    m_folders[m_folders.indexOf(oldName)] = clean;
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("folder")).toString() == oldName) {
            m[QStringLiteral("folder")] = clean; v = m;
        }
    }
    persistFolders();
    const QString folderError = m_error;
    persist();
    if (!folderError.isEmpty()) m_error = folderError;
    return m_error.isEmpty();
}
void NotesBackend::removeFolder(const QString& name) {
    if (name == kHome || !m_folders.contains(name)) return;
    m_folders.removeAll(name);
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("folder")).toString() == name) {
            m[QStringLiteral("folder")] = kHome; v = m;
        }
    }
    persistFolders();
    const QString folderError = m_error;
    persist();
    if (!folderError.isEmpty()) { m_error = folderError; emit changed(); }
}
int NotesBackend::folderCount(const QString& folder) const {
    int n = 0;
    for (const QVariant& v : m_notes) {
        const QVariantMap m = v.toMap();
        const bool deleted = m.value(QStringLiteral("deleted")).toBool();
        if (folder == QStringLiteral("Recently Deleted")) { if (deleted) ++n; }
        else if (deleted) continue;
        else if (folder == QStringLiteral("All Notes")) ++n;
        else if (folder == QStringLiteral("Pinned")) {
            if (m.value(QStringLiteral("pinned")).toBool()) ++n;
        } else if (m.value(QStringLiteral("folder")).toString() == folder) ++n;
    }
    return n;
}
QVariantList NotesBackend::search(const QString& query, const QString& folder) const {
    const QString q = query.trimmed();
    QVariantList out;
    for (const QVariant& v : m_notes) {
        const QVariantMap m = v.toMap();
        const bool deleted = m.value(QStringLiteral("deleted")).toBool();
        if (folder == QStringLiteral("Recently Deleted")) { if (!deleted) continue; }
        else if (deleted) continue;
        else if (folder == QStringLiteral("Pinned")) {
            if (!m.value(QStringLiteral("pinned")).toBool()) continue;
        } else if (folder != QStringLiteral("All Notes")
                   && m.value(QStringLiteral("folder")).toString() != folder) continue;
        // Match against the effective (visible) content only: a locked
        // note that is not session-unlocked matches on title alone --
        // its body and attachment names are ciphertext, not searchable.
        const QVariantMap eff = enriched(m);
        if (!q.isEmpty()
            && !eff.value(QStringLiteral("title")).toString().contains(q, Qt::CaseInsensitive)
            && !plainText(eff.value(QStringLiteral("body")).toString())
                    .contains(q, Qt::CaseInsensitive)) {
            bool hit = false;
            for (const QVariant& av : eff.value(QStringLiteral("attachments")).toList())
                hit = hit || av.toMap().value(QStringLiteral("name")).toString()
                                 .contains(q, Qt::CaseInsensitive);
            if (!hit) continue;
        }
        out << eff;
    }
    return out;
}
QVariantMap NotesBackend::noteById(const QString& id) const {
    for (const QVariant& v : m_notes)
        if (v.toMap().value(QStringLiteral("id")).toString() == id)
            return enriched(v.toMap());
    return {};
}

QVariantMap NotesBackend::addAttachment(const QString& id, const QString& url) {
    const QString src = QUrl(url).isLocalFile() ? QUrl(url).toLocalFile() : url;
    QFileInfo info(src);
    if (!info.isFile()) return {{QStringLiteral("ok"), false},
        {QStringLiteral("error"), QStringLiteral("That file could not be read.")}};
    if (info.size() > 25 * 1024 * 1024) return {{QStringLiteral("ok"), false},
        {QStringLiteral("error"), QStringLiteral("Attachments are limited to 25 MB.")}};
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != id) continue;
        const QString aid = newId();
        if (isLocked(m)) {
            auto sit = m_session.find(id);
            if (sit == m_session.end()) return errResult(
                QStringLiteral("Unlock this note before adding attachments."));
            // Plaintext copy only in the session temp dir; at rest the
            // attachment is an encrypted .enc file like the others.
            QDir().mkpath(sessionTempDir(id));
            const QString tmp = sessionTempDir(id) + QLatin1Char('/') + aid
                + QLatin1Char('-') + info.fileName();
            const QString enc = attachmentDir(id) + QLatin1Char('/') + aid
                + QStringLiteral(".enc");
            if (!QFile::copy(src, tmp) || !encryptFileTo(sit->key, tmp, enc)) {
                QFile::remove(tmp); QFile::remove(enc);
                return errResult(QStringLiteral("Could not encrypt the attachment."));
            }
            QVariantMap a{{QStringLiteral("id"), aid},
                {QStringLiteral("name"), info.fileName()},
                {QStringLiteral("mime"), QMimeDatabase().mimeTypeForFile(info).name()},
                {QStringLiteral("size"), info.size()},
                {QStringLiteral("enc"), aid + QStringLiteral(".enc")}};
            sit->attachments << a;
            m[QStringLiteral("updated")] = nowIso(); v = m;
            if (!sealSession(id)) return errResult(
                QStringLiteral("Could not re-encrypt the locked note."));
            persist();
            a.remove(QStringLiteral("enc"));
            a[QStringLiteral("path")] = tmp;
            a[QStringLiteral("ok")] = true; return a;
        }
        const QString dst = attachmentDir(id) + QLatin1Char('/') + aid
            + QLatin1Char('-') + info.fileName();
        if (!QFile::copy(src, dst)) return {{QStringLiteral("ok"), false},
            {QStringLiteral("error"), QStringLiteral("Could not copy the attachment.")}};
        QVariantMap a{{QStringLiteral("id"), aid}, {QStringLiteral("name"), info.fileName()},
            {QStringLiteral("mime"), QMimeDatabase().mimeTypeForFile(info).name()},
            {QStringLiteral("size"), info.size()}, {QStringLiteral("path"), dst}};
        QVariantList list = m.value(QStringLiteral("attachments")).toList();
        list << a; m[QStringLiteral("attachments")] = list;
        m[QStringLiteral("updated")] = nowIso(); v = m; persist();
        a[QStringLiteral("ok")] = true; return a;
    }
    return {{QStringLiteral("ok"), false},
            {QStringLiteral("error"), QStringLiteral("Note not found.")}};
}
void NotesBackend::removeAttachment(const QString& id, const QString& attachmentId) {
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != id) continue;
        if (isLocked(m)) {
            auto sit = m_session.find(id);
            if (sit == m_session.end()) return; // locked: no changes
            QVariantList kept;
            for (const QVariant& av : sit->attachments) {
                const QVariantMap a = av.toMap();
                if (a.value(QStringLiteral("id")).toString() == attachmentId) {
                    QFile::remove(attachmentDir(id) + QLatin1Char('/')
                        + a.value(QStringLiteral("enc")).toString());
                    QFile::remove(sessionTempDir(id) + QLatin1Char('/')
                        + attachmentId + QLatin1Char('-')
                        + a.value(QStringLiteral("name")).toString());
                } else kept << a;
            }
            sit->attachments = kept;
            m[QStringLiteral("updated")] = nowIso(); v = m;
            sealSession(id);
            persist(); return;
        }
        QVariantList kept;
        for (const QVariant& av : m.value(QStringLiteral("attachments")).toList()) {
            const QVariantMap a = av.toMap();
            if (a.value(QStringLiteral("id")).toString() == attachmentId)
                QFile::remove(a.value(QStringLiteral("path")).toString());
            else kept << a;
        }
        m[QStringLiteral("attachments")] = kept;
        m[QStringLiteral("updated")] = nowIso(); v = m; persist(); return;
    }
}
// ---- note lock --------------------------------------------------------

QVariantMap NotesBackend::lockNote(const QString& id, const QString& password) {
    if (password.size() < 6)
        return errResult(QStringLiteral("Use a password of at least 6 characters."));
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != id) continue;
        if (isLocked(m)) return errResult(QStringLiteral("This note is already locked."));
        const QByteArray salt = notecrypto::randomBytes(notecrypto::kSaltBytes);
        QByteArray key = notecrypto::deriveKey(password, salt,
                                               notecrypto::kIterations);
        if (salt.isEmpty() || key.isEmpty())
            return errResult(QStringLiteral("Could not derive a key for this note."));
        // Encrypt attachment files first; originals are deleted only
        // after every .enc is safely written (abort leaves note intact).
        QVariantList payloadAtts;
        QStringList encWritten;
        for (const QVariant& av : m.value(QStringLiteral("attachments")).toList()) {
            const QVariantMap a = av.toMap();
            const QString encName = a.value(QStringLiteral("id")).toString()
                + QStringLiteral(".enc");
            const QString encPath = attachmentDir(id) + QLatin1Char('/') + encName;
            if (!encryptFileTo(key, a.value(QStringLiteral("path")).toString(),
                               encPath)) {
                for (const QString& p : encWritten) QFile::remove(p);
                notecrypto::cleanse(key);
                return errResult(QStringLiteral(
                    "Could not encrypt an attachment, so the note was not locked."));
            }
            encWritten << encPath;
            payloadAtts << QVariantMap{
                {QStringLiteral("id"), a.value(QStringLiteral("id"))},
                {QStringLiteral("name"), a.value(QStringLiteral("name"))},
                {QStringLiteral("mime"), a.value(QStringLiteral("mime"))},
                {QStringLiteral("size"), a.value(QStringLiteral("size"))},
                {QStringLiteral("enc"), encName}};
        }
        SessionUnlock session;
        session.key = key;
        session.body = m.value(QStringLiteral("body")).toString();
        session.attachments = payloadAtts;
        m_session.insert(id, session);
        const QVariant original = v;
        m[QStringLiteral("lock")] = QVariantMap{
            {QStringLiteral("salt"), b64(salt)},
            {QStringLiteral("iter"), notecrypto::kIterations}};
        m[QStringLiteral("updated")] = nowIso();
        v = m;
        if (!sealSession(id)) {
            v = original; // leave the plaintext note exactly as it was
            dropSession(id);
            for (const QString& p : encWritten) QFile::remove(p);
            return errResult(QStringLiteral("Could not encrypt this note."));
        }
        // Ciphertext is persisted; now the plaintext attachment files go.
        for (const QVariant& av : m.value(QStringLiteral("attachments")).toList())
            QFile::remove(av.toMap().value(QStringLiteral("path")).toString());
        persist();
        // Decrypted copies for the still-open session (temp, 0700).
        QDir().mkpath(sessionTempDir(id));
        QFile::setPermissions(sessionTempDir(id),
            QFileDevice::ReadOwner | QFileDevice::WriteOwner
            | QFileDevice::ExeOwner);
        QString warning;
        for (const QVariant& av : payloadAtts) {
            const QVariantMap a = av.toMap();
            if (!decryptFileTo(key,
                    attachmentDir(id) + QLatin1Char('/')
                        + a.value(QStringLiteral("enc")).toString(),
                    sessionTempDir(id) + QLatin1Char('/')
                        + a.value(QStringLiteral("id")).toString()
                        + QLatin1Char('-')
                        + a.value(QStringLiteral("name")).toString()))
                warning = QStringLiteral(
                    "Locked, but an attachment could not be reopened for this session.");
        }
        QVariantMap r = okResult();
        if (!warning.isEmpty()) r[QStringLiteral("warning")] = warning;
        return r;
    }
    return errResult(QStringLiteral("Note not found."));
}

QVariantMap NotesBackend::unlockNote(const QString& id, const QString& password) {
    for (const QVariant& v : m_notes) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != id) continue;
        if (!isLocked(m)) return errResult(QStringLiteral("This note is not locked."));
        if (m_session.contains(id)) return okResult();
        const QVariantMap lock = m.value(QStringLiteral("lock")).toMap();
        QByteArray key = notecrypto::deriveKey(
            password, unb64(lock.value(QStringLiteral("salt"))),
            lock.value(QStringLiteral("iter"), notecrypto::kIterations).toInt());
        bool ok = false;
        QByteArray plain = key.isEmpty() ? QByteArray{} : notecrypto::decrypt(
            key, unb64(lock.value(QStringLiteral("iv"))),
            unb64(lock.value(QStringLiteral("tag"))),
            unb64(lock.value(QStringLiteral("data"))), ok);
        if (!ok) {
            notecrypto::cleanse(key);
            return errResult(QStringLiteral("That password does not unlock this note."));
        }
        const QJsonObject payload = QJsonDocument::fromJson(plain).object();
        notecrypto::cleanse(plain);
        SessionUnlock session;
        session.key = key;
        session.body = payload.value(QStringLiteral("body")).toString();
        session.attachments =
            payload.value(QStringLiteral("attachments")).toArray().toVariantList();
        m_session.insert(id, session);
        QDir().mkpath(sessionTempDir(id));
        QFile::setPermissions(sessionTempDir(id),
            QFileDevice::ReadOwner | QFileDevice::WriteOwner
            | QFileDevice::ExeOwner);
        QString warning;
        for (const QVariant& av : session.attachments) {
            const QVariantMap a = av.toMap();
            if (!decryptFileTo(key,
                    attachmentDir(id) + QLatin1Char('/')
                        + a.value(QStringLiteral("enc")).toString(),
                    sessionTempDir(id) + QLatin1Char('/')
                        + a.value(QStringLiteral("id")).toString()
                        + QLatin1Char('-')
                        + a.value(QStringLiteral("name")).toString()))
                warning = QStringLiteral(
                    "Unlocked, but an attachment could not be decrypted.");
        }
        emit changed();
        QVariantMap r = okResult();
        if (!warning.isEmpty()) r[QStringLiteral("warning")] = warning;
        return r;
    }
    return errResult(QStringLiteral("Note not found."));
}

QVariantMap NotesBackend::relockNote(const QString& id) {
    if (!m_session.contains(id)) return okResult();
    if (!sealSession(id))
        return errResult(QStringLiteral(
            "Could not re-encrypt this note, so it stays unlocked."));
    dropSession(id);
    persist();
    return okResult();
}

QVariantMap NotesBackend::lockAll() {
    const QStringList ids = m_session.keys();
    for (const QString& id : ids) {
        const QVariantMap r = relockNote(id);
        if (!r.value(QStringLiteral("ok")).toBool()) return r;
    }
    return okResult();
}

QVariantMap NotesBackend::removeLock(const QString& id, const QString& password) {
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != id) continue;
        if (!isLocked(m)) return errResult(QStringLiteral("This note is not locked."));
        const QVariantMap lock = m.value(QStringLiteral("lock")).toMap();
        QByteArray key = notecrypto::deriveKey(
            password, unb64(lock.value(QStringLiteral("salt"))),
            lock.value(QStringLiteral("iter"), notecrypto::kIterations).toInt());
        bool ok = false;
        QByteArray plain = key.isEmpty() ? QByteArray{} : notecrypto::decrypt(
            key, unb64(lock.value(QStringLiteral("iv"))),
            unb64(lock.value(QStringLiteral("tag"))),
            unb64(lock.value(QStringLiteral("data"))), ok);
        if (!ok) {
            notecrypto::cleanse(key);
            return errResult(QStringLiteral("That password does not unlock this note."));
        }
        const QJsonObject payload = QJsonDocument::fromJson(plain).object();
        notecrypto::cleanse(plain);
        // Session plaintext (if any) is at least as new as the payload.
        const auto sit = m_session.constFind(id);
        const QString body = sit != m_session.constEnd()
            ? sit->body : payload.value(QStringLiteral("body")).toString();
        const QVariantList payloadAtts = sit != m_session.constEnd()
            ? sit->attachments
            : payload.value(QStringLiteral("attachments")).toArray().toVariantList();
        QVariantList restored;
        for (const QVariant& av : payloadAtts) {
            const QVariantMap a = av.toMap();
            const QString dst = attachmentDir(id) + QLatin1Char('/')
                + a.value(QStringLiteral("id")).toString() + QLatin1Char('-')
                + a.value(QStringLiteral("name")).toString();
            if (!decryptFileTo(key,
                    attachmentDir(id) + QLatin1Char('/')
                        + a.value(QStringLiteral("enc")).toString(), dst)) {
                notecrypto::cleanse(key);
                return errResult(QStringLiteral(
                    "An attachment could not be decrypted, so the lock stays on."));
            }
            restored << QVariantMap{
                {QStringLiteral("id"), a.value(QStringLiteral("id"))},
                {QStringLiteral("name"), a.value(QStringLiteral("name"))},
                {QStringLiteral("mime"), a.value(QStringLiteral("mime"))},
                {QStringLiteral("size"), a.value(QStringLiteral("size"))},
                {QStringLiteral("path"), dst}};
        }
        for (const QVariant& av : payloadAtts)
            QFile::remove(attachmentDir(id) + QLatin1Char('/')
                + av.toMap().value(QStringLiteral("enc")).toString());
        notecrypto::cleanse(key);
        dropSession(id);
        m.remove(QStringLiteral("lock"));
        m[QStringLiteral("locked")] = false;
        m[QStringLiteral("body")] = body;
        m[QStringLiteral("attachments")] = restored;
        m[QStringLiteral("updated")] = nowIso();
        v = m;
        persist();
        return okResult();
    }
    return errResult(QStringLiteral("Note not found."));
}

QVariantMap NotesBackend::changeLockPassword(const QString& id,
                                             const QString& oldPassword,
                                             const QString& newPassword) {
    if (newPassword.size() < 6)
        return errResult(QStringLiteral("Use a password of at least 6 characters."));
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != id) continue;
        if (!isLocked(m)) return errResult(QStringLiteral("This note is not locked."));
        const QVariantMap lock = m.value(QStringLiteral("lock")).toMap();
        QByteArray oldKey = notecrypto::deriveKey(
            oldPassword, unb64(lock.value(QStringLiteral("salt"))),
            lock.value(QStringLiteral("iter"), notecrypto::kIterations).toInt());
        bool ok = false;
        QByteArray plain = oldKey.isEmpty() ? QByteArray{} : notecrypto::decrypt(
            oldKey, unb64(lock.value(QStringLiteral("iv"))),
            unb64(lock.value(QStringLiteral("tag"))),
            unb64(lock.value(QStringLiteral("data"))), ok);
        if (!ok) {
            notecrypto::cleanse(oldKey);
            return errResult(QStringLiteral("The current password is not correct."));
        }
        const QJsonObject payload = QJsonDocument::fromJson(plain).object();
        notecrypto::cleanse(plain);
        const QByteArray salt = notecrypto::randomBytes(notecrypto::kSaltBytes);
        QByteArray newKey = notecrypto::deriveKey(newPassword, salt,
                                                  notecrypto::kIterations);
        if (salt.isEmpty() || newKey.isEmpty()) {
            notecrypto::cleanse(oldKey);
            return errResult(QStringLiteral("Could not derive a key for this note."));
        }
        // Stage everything before committing: the new body cipher in
        // memory and .enc.new attachment files on disk. Only then
        // rename files + swap the stored lock, so a failure above the
        // commit point leaves the old password fully working.
        const QVariantList payloadAtts =
            payload.value(QStringLiteral("attachments")).toArray().toVariantList();
        const auto sit0 = m_session.constFind(id);
        const QJsonObject newPayload{
            {QStringLiteral("body"), sit0 != m_session.constEnd()
                 ? sit0->body : payload.value(QStringLiteral("body")).toString()},
            {QStringLiteral("attachments"), QJsonArray::fromVariantList(
                 sit0 != m_session.constEnd() ? sit0->attachments : payloadAtts)}};
        QByteArray iv, tag; bool sealOk = false;
        const QByteArray cipher = notecrypto::encrypt(
            newKey, QJsonDocument(newPayload).toJson(QJsonDocument::Compact),
            iv, tag, sealOk);
        if (!sealOk) {
            notecrypto::cleanse(oldKey); notecrypto::cleanse(newKey);
            return errResult(QStringLiteral(
                "Could not re-encrypt this note; password unchanged."));
        }
        QStringList staged;
        for (const QVariant& av : payloadAtts) {
            const QString encPath = attachmentDir(id) + QLatin1Char('/')
                + av.toMap().value(QStringLiteral("enc")).toString();
            const QString tmpPlain = encPath + QStringLiteral(".plain-tmp");
            const QString stagedPath = encPath + QStringLiteral(".new");
            const bool stepOk = decryptFileTo(oldKey, encPath, tmpPlain)
                && encryptFileTo(newKey, tmpPlain, stagedPath);
            QFile::remove(tmpPlain);
            if (!stepOk) {
                for (const QString& p : staged) QFile::remove(p);
                QFile::remove(stagedPath);
                notecrypto::cleanse(oldKey); notecrypto::cleanse(newKey);
                return errResult(QStringLiteral(
                    "An attachment could not be re-encrypted; password unchanged."));
            }
            staged << stagedPath;
        }
        for (const QString& stagedPath : staged) {
            const QString encPath = stagedPath.left(stagedPath.size() - 4);
            QFile::remove(encPath);
            QFile::rename(stagedPath, encPath);
        }
        notecrypto::cleanse(oldKey);
        const auto sit = m_session.find(id);
        const bool wasUnlocked = sit != m_session.end();
        SessionUnlock session;
        session.key = newKey;
        session.body = wasUnlocked
            ? sit->body : payload.value(QStringLiteral("body")).toString();
        session.attachments = wasUnlocked ? sit->attachments : payloadAtts;
        // Replace the session entry in place (NOT dropSession: that
        // would delete the decrypted temp attachment copies).
        if (wasUnlocked) notecrypto::cleanse(sit->key);
        m_session.insert(id, session);
        QVariantMap newLock = lock;
        newLock[QStringLiteral("salt")] = b64(salt);
        newLock[QStringLiteral("iter")] = notecrypto::kIterations;
        newLock[QStringLiteral("iv")] = b64(iv);
        newLock[QStringLiteral("tag")] = b64(tag);
        newLock[QStringLiteral("data")] = b64(cipher);
        m[QStringLiteral("lock")] = newLock;
        m[QStringLiteral("updated")] = nowIso();
        v = m;
        if (!wasUnlocked) dropSession(id);
        persist();
        return okResult();
    }
    return errResult(QStringLiteral("Note not found."));
}

// ---- share / export -----------------------------------------------------

namespace {
// Effective note for sharing, or empty map + error when locked shut.
QVariantMap shareableNote(const NotesBackend& backend, const QString& id,
                          QString& error) {
    const QVariantMap n = backend.noteById(id);
    if (n.isEmpty()) { error = QStringLiteral("Note not found."); return {}; }
    if (n.value(QStringLiteral("locked")).toBool()
        && !n.value(QStringLiteral("sessionUnlocked")).toBool()) {
        error = QStringLiteral("Unlock this note before sharing or exporting it.");
        return {};
    }
    return n;
}
QString noteTitle(const QVariantMap& n) {
    const QString t = n.value(QStringLiteral("title")).toString().trimmed();
    return t.isEmpty() ? QStringLiteral("Untitled") : t;
}
QString bodyHtml(const QVariantMap& n) {
    const QString body = n.value(QStringLiteral("body")).toString();
    if (body.contains(QLatin1Char('<'))) return body;
    return htmlEscaped(body).replace(QLatin1Char('\n'), QStringLiteral("<br>"));
}
bool writeTextFile(const QString& path, const QString& text) {
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(text.toUtf8());
    return f.commit();
}
bool writePdf(const QString& path, const QString& title, const QString& html) {
    QPdfWriter writer(path);
    writer.setTitle(title);
    writer.setCreator(QStringLiteral("Glass Notes"));
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setResolution(72);
    writer.setPageMargins(QMarginsF(56, 56, 56, 56), QPageLayout::Point);
    QTextDocument doc;
    doc.setHtml(QStringLiteral("<h1>%1</h1>%2").arg(htmlEscaped(title), html));
    doc.setPageSize(writer.pageLayout().paintRect(QPageLayout::Point).size());
    doc.print(&writer);
    return QFileInfo(path).size() > 0;
}
} // namespace

QString NotesBackend::suggestedExportName(const QString& id,
                                          const QString& format) const {
    const QString ext = format == QStringLiteral("md") ? QStringLiteral("md")
        : format == QStringLiteral("pdf") ? QStringLiteral("pdf")
        : QStringLiteral("txt");
    return safeFileStem(noteById(id).value(QStringLiteral("title")).toString())
        + QLatin1Char('.') + ext;
}

QString NotesBackend::suggestedExportUrl(const QString& id,
                                         const QString& format) const {
    QString dir = QStandardPaths::writableLocation(
        QStandardPaths::DocumentsLocation);
    if (dir.isEmpty())
        dir = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    return QUrl::fromLocalFile(dir + QLatin1Char('/')
                               + suggestedExportName(id, format)).toString();
}

QVariantMap NotesBackend::exportNote(const QString& id, const QString& format,
                                     const QString& url) {
    QString error;
    const QVariantMap n = shareableNote(*this, id, error);
    if (n.isEmpty()) return errResult(error);
    QString path = QUrl(url).isLocalFile() ? QUrl(url).toLocalFile() : url;
    if (path.isEmpty()) return errResult(QStringLiteral("No file was chosen."));
    const QString ext = format == QStringLiteral("md") ? QStringLiteral("md")
        : format == QStringLiteral("pdf") ? QStringLiteral("pdf")
        : QStringLiteral("txt");
    if (QFileInfo(path).suffix().compare(ext, Qt::CaseInsensitive) != 0)
        path += QLatin1Char('.') + ext;
    const QString title = noteTitle(n);
    bool ok = false;
    if (ext == QStringLiteral("pdf")) {
        ok = writePdf(path, title, bodyHtml(n));
    } else if (ext == QStringLiteral("md")) {
        QTextDocument doc;
        const QString body = n.value(QStringLiteral("body")).toString();
        if (body.contains(QLatin1Char('<'))) doc.setHtml(body);
        else doc.setPlainText(body);
        ok = writeTextFile(path, QStringLiteral("# %1\n\n%2\n")
            .arg(title, doc.toMarkdown().trimmed()));
    } else {
        const QString plain = plainText(n.value(QStringLiteral("body")).toString());
        ok = writeTextFile(path, plain.trimmed().isEmpty()
            ? title + QLatin1Char('\n')
            : title + QStringLiteral("\n\n") + plain.trimmed() + QLatin1Char('\n'));
    }
    if (!ok) return errResult(QStringLiteral("Could not write %1.").arg(path));
    QVariantMap r = okResult();
    r[QStringLiteral("path")] = path;
    return r;
}

QVariantMap NotesBackend::copyNote(const QString& id) {
    QString error;
    const QVariantMap n = shareableNote(*this, id, error);
    if (n.isEmpty()) return errResult(error);
    const QString title = noteTitle(n);
    const QString plain = plainText(n.value(QStringLiteral("body")).toString());
    auto* mime = new QMimeData;
    mime->setText(plain.trimmed().isEmpty()
        ? title : title + QStringLiteral("\n\n") + plain.trimmed());
    mime->setHtml(QStringLiteral("<h1>%1</h1>%2")
                      .arg(htmlEscaped(title), bodyHtml(n)));
    QGuiApplication::clipboard()->setMimeData(mime);
    return okResult();
}

QVariantMap NotesBackend::mailNote(const QString& id) {
    QString error;
    const QVariantMap n = shareableNote(*this, id, error);
    if (n.isEmpty()) return errResult(error);
    QString plain = plainText(n.value(QStringLiteral("body")).toString()).trimmed();
    // mailto: URLs have practical length limits in mail clients.
    if (plain.size() > 1800)
        plain = plain.left(1800)
            + QStringLiteral("\n\n[Truncated — export the note for the full text.]");
    const QUrl url(QStringLiteral("mailto:?subject=%1&body=%2")
        .arg(QString::fromLatin1(QUrl::toPercentEncoding(noteTitle(n))),
             QString::fromLatin1(QUrl::toPercentEncoding(plain))));
    if (!QDesktopServices::openUrl(url))
        return errResult(QStringLiteral(
            "No mail app answered. Copy the note or export it instead."));
    return okResult();
}

QVariantMap NotesBackend::emailNotePdf(const QString& id) {
    QString error;
    const QVariantMap n = shareableNote(*this, id, error);
    if (n.isEmpty()) return errResult(error);
    const QString dir = QStandardPaths::writableLocation(
                            QStandardPaths::TempLocation)
        + QStringLiteral("/glass-notes-share");
    QDir().mkpath(dir);
    const QString path = dir + QLatin1Char('/')
        + safeFileStem(n.value(QStringLiteral("title")).toString())
        + QStringLiteral(".pdf");
    if (!writePdf(path, noteTitle(n), bodyHtml(n)))
        return errResult(QStringLiteral("Could not create the PDF."));
    // xdg-email is the freedesktop route to the default mail client
    // with an attachment; there is no system share sheet to call.
    if (!QProcess::startDetached(QStringLiteral("xdg-email"),
            {QStringLiteral("--attach"), path,
             QStringLiteral("--subject"), noteTitle(n)}))
        return errResult(QStringLiteral(
            "xdg-email could not start a mail app. The PDF is at %1.").arg(path));
    QVariantMap r = okResult();
    r[QStringLiteral("path")] = path;
    return r;
}

void NotesBackend::formatSelection(QObject* document, int selStart,
                                   int selEnd, const QString& kind) {
    auto* quickDoc = qobject_cast<QQuickTextDocument*>(document);
    if (!quickDoc || !quickDoc->textDocument()) return;
    QTextDocument* doc = quickDoc->textDocument();
    QTextCursor cursor(doc);
    const int lo = qBound(0, qMin(selStart, selEnd), doc->characterCount());
    const int hi = qBound(0, qMax(selStart, selEnd), doc->characterCount());
    cursor.setPosition(lo);
    cursor.setPosition(hi, QTextCursor::KeepAnchor);
    const QTextCharFormat current = cursor.charFormat();

    if (kind == QStringLiteral("bold") || kind == QStringLiteral("italic")
        || kind == QStringLiteral("underline") || kind == QStringLiteral("strike")
        || kind == QStringLiteral("code")) {
        QTextCharFormat fmt;
        if (kind == QStringLiteral("bold"))
            fmt.setFontWeight(current.fontWeight() >= QFont::Bold
                              ? QFont::Normal : QFont::Bold);
        else if (kind == QStringLiteral("italic"))
            fmt.setFontItalic(!current.fontItalic());
        else if (kind == QStringLiteral("underline"))
            fmt.setFontUnderline(!current.fontUnderline());
        else if (kind == QStringLiteral("strike"))
            fmt.setFontStrikeOut(!current.fontStrikeOut());
        else
            fmt.setFontFamilies(QStringList{
                current.fontFamilies().toStringList().contains(QStringLiteral("JetBrains Mono"))
                    ? QStringLiteral("Inter")
                    : QStringLiteral("JetBrains Mono")});
        cursor.mergeCharFormat(fmt);
    } else if (kind == QStringLiteral("title")
               || kind == QStringLiteral("heading")
               || kind == QStringLiteral("body")) {
        cursor.movePosition(QTextCursor::StartOfBlock);
        cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        QTextCharFormat fmt;
        if (kind == QStringLiteral("title")) {
            fmt.setFontPointSize(20);
            fmt.setFontWeight(QFont::Bold);
            fmt.setFontFamilies(QStringList{QStringLiteral("Inter")});
        } else if (kind == QStringLiteral("heading")) {
            fmt.setFontPointSize(15);
            fmt.setFontWeight(QFont::Bold);
            fmt.setFontFamilies(QStringList{QStringLiteral("Inter")});
        } else {
            fmt.setFontPointSize(10.5); // ~14px at 96dpi, matches editor
            fmt.setFontWeight(QFont::Normal);
            fmt.setFontFamilies(QStringList{QStringLiteral("Inter")});
        }
        cursor.mergeCharFormat(fmt);
    } else if (kind == QStringLiteral("bullet")) {
        if (cursor.currentList()) {
            QTextBlockFormat blockFmt;
            blockFmt.setObjectIndex(-1);
            cursor.mergeBlockFormat(blockFmt);
        } else {
            QTextListFormat listFmt;
            listFmt.setStyle(QTextListFormat::ListDisc);
            listFmt.setIndent(1);
            cursor.createList(listFmt);
        }
    } else if (kind == QStringLiteral("quote")) {
        QTextBlockFormat blockFmt = cursor.blockFormat();
        const bool quoted = blockFmt.leftMargin() > 0;
        blockFmt.setLeftMargin(quoted ? 0 : 18);
        blockFmt.setRightMargin(quoted ? 0 : 18);
        cursor.mergeBlockFormat(blockFmt);
        QTextCharFormat fmt;
        fmt.setFontItalic(!quoted);
        cursor.movePosition(QTextCursor::StartOfBlock);
        cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        cursor.mergeCharFormat(fmt);
    } else if (kind == QStringLiteral("checklist")
               || kind == QStringLiteral("checkdone")) {
        cursor.setPosition(lo);
        cursor.movePosition(QTextCursor::StartOfBlock);
        const QString line = cursor.block().text();
        const QString open = QStringLiteral("☐ ");
        const QString done = QStringLiteral("☑ ");
        if (kind == QStringLiteral("checklist")) {
            if (line.startsWith(open) || line.startsWith(done)) {
                cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, 2);
                cursor.removeSelectedText();
            } else {
                cursor.insertText(open);
            }
        } else if (line.startsWith(open)) {
            cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, 2);
            cursor.insertText(done);
        } else if (line.startsWith(done)) {
            cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, 2);
            cursor.insertText(open);
        } else {
            cursor.insertText(done);
        }
    } else if (kind == QStringLiteral("table")) {
        // Real 2x2 table at the cursor (macOS Notes inserts a table;
        // cells are editable rich text and round-trip through HTML).
        cursor.setPosition(hi);
        cursor.insertBlock();
        QTextTableFormat tableFmt;
        tableFmt.setBorder(1);
        tableFmt.setBorderBrush(QColor(0x8e, 0x8e, 0x93, 140));
        tableFmt.setCellPadding(7);
        tableFmt.setCellSpacing(0);
        tableFmt.setWidth(QTextLength(QTextLength::PercentageLength, 100));
        tableFmt.setColumnWidthConstraints(
            {QTextLength(QTextLength::PercentageLength, 50),
             QTextLength(QTextLength::PercentageLength, 50)});
        QTextTable* table = cursor.insertTable(2, 2, tableFmt);
        if (table) {
            for (int col = 0; col < 2; ++col) {
                QTextTableCell cell = table->cellAt(0, col);
                QTextCharFormat cellFmt = cell.format();
                cellFmt.setBackground(QColor(0x8e, 0x8e, 0x93, 36));
                cell.setFormat(cellFmt);
                QTextCharFormat fmt;
                fmt.setFontWeight(QFont::Bold);
                cell.firstCursorPosition().insertText(
                    QStringLiteral("Header"), fmt);
            }
        }
        cursor.insertBlock();
    } else if (kind.startsWith(QStringLiteral("table-"))) {
        // Row/column edits act on the table under the cursor; outside a
        // table they are a no-op (the menu labels say so).
        cursor.setPosition(lo);
        QTextTable* table = cursor.currentTable();
        if (!table) return;
        const QTextTableCell cell = table->cellAt(cursor);
        if (!cell.isValid()) return;
        if (kind == QStringLiteral("table-add-row"))
            table->insertRows(cell.row() + 1, 1);
        else if (kind == QStringLiteral("table-add-col"))
            table->insertColumns(cell.column() + 1, 1);
        else if (kind == QStringLiteral("table-del-row")
                 && table->rows() > 1)
            table->removeRows(cell.row(), 1);
        else if (kind == QStringLiteral("table-del-col")
                 && table->columns() > 1)
            table->removeColumns(cell.column(), 1);
    } else if (kind == QStringLiteral("numbered")) {
        if (cursor.currentList()) {
            QTextBlockFormat blockFmt;
            blockFmt.setObjectIndex(-1);
            cursor.mergeBlockFormat(blockFmt);
        } else {
            QTextListFormat listFmt;
            listFmt.setStyle(QTextListFormat::ListDecimal);
            listFmt.setIndent(1);
            cursor.createList(listFmt);
        }
    } else if (kind == QStringLiteral("subheading")
               || kind == QStringLiteral("monospaced")) {
        cursor.movePosition(QTextCursor::StartOfBlock);
        cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        QTextCharFormat fmt;
        if (kind == QStringLiteral("subheading")) {
            fmt.setFontPointSize(13.5);
            fmt.setFontWeight(QFont::Bold);
        } else {
            fmt.setFontFamilies(QStringList{QStringLiteral("JetBrains Mono")});
            fmt.setFontPointSize(10.5);
        }
        cursor.mergeCharFormat(fmt);
    }
}

QString NotesBackend::initialState() const {
    return QString::fromLocal8Bit(qgetenv("GLASS_NOTES_STATE"));
}
