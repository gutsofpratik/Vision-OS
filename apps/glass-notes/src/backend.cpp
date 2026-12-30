#include "backend.h"
#include "notecrypto.h"
#include <QDateTime>
#include <algorithm>
#include <iterator>

#include <QClipboard>
#include <QCollator>
#include <QColor>
#include <QGuiApplication>
#include <QMimeData>
#include <QPageSize>
#include <QPdfWriter>
#include <QProcess>
#include <QProcessEnvironment>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include "../../../common/glassprivatestore.h"
#include <QFont>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QQuickTextDocument>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QtQuick/qquicktextdocument.h>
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
#include <QCryptographicHash>
#include <QSet>
#include <cerrno>
#include <fcntl.h>
#include <cstdlib>
#include <sys/stat.h>
#include <unistd.h>
namespace {
QString dataFile(const QString& name) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}
// batch453: smart-folder / tag-colour stores are small named
// rule sets, not documents. Their load readAll()ed any path
// with no regular-file or size check: a planted FIFO (or a
// symlink to /dev/zero) hung Notes in its constructor, a huge
// store streamed whole into memory, and unbounded entry counts
// froze the O(n^2) load dedupe (and, for smart folders, the
// per-folder count scan on every sidebar refresh). Generous
// physical bounds: 4 MiB / 1024 smart folders / 4096 tag
// colours are far past any hand-made set. The shared loader
// gains the regular-file check for every store (a store is a
// regular file or it is not a store) with a 1 GiB ceiling so
// notes.json keeps its document-sized headroom.
constexpr qint64 kMaxRuleStoreBytes = 4LL * 1024 * 1024;
constexpr int kMaxSmartFolders = 1024;
constexpr int kMaxTagColors = 4096;
bool readBoundedStoreFile(const QString& path, qint64 maxBytes,
                          QByteArray& out) {
    const QFileInfo info(path);
    if (!info.isFile() || info.size() > maxBytes) return false;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    out = f.read(maxBytes + 1);
    return out.size() <= maxBytes;
}
QVariantList loadList(const QString& name,
                      qint64 maxBytes = 1024LL * 1024 * 1024) {
    const QString path = dataFile(name);
    if (!QFileInfo::exists(path)) return {};
    QByteArray raw;
    if (!readBoundedStoreFile(path, maxBytes, raw)) {
        // Oversize regular file: preserve it aside like a
        // corrupt store, never silently destroy it. A FIFO /
        // device / directory is left in place (the next save's
        // atomic rename replaces it) and loads empty promptly.
        if (QFileInfo(path).isFile())
            QFile::rename(path, path + QStringLiteral(".corrupt-")
                + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
        return {};
    }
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
    // Security batch1185: these stores are private -- notes.json
    // holds plaintext titles/bodies/tags of unlocked notes
    // (locked notes: ciphertext + plaintext metadata),
    // folders/smartfolders/tagcolors the user's organisation.
    // A bare QSaveFile landed them default-umask 0644 (readable
    // by other local accounts wherever home is traversable; the
    // attachment/session copies already save 0600), a
    // pre-existing loose store stayed loose, and the write
    // result went unchecked, so a short write could commit a
    // truncated temp over the previous store and report
    // success. Drop a planted symlink first so the save lands
    // as a regular file here (the rename also replaces a FIFO
    // entry instead of blocking on it), write checked (write +
    // flush), and set 0600 on the open temp so the renamed
    // store is owner-only from birth. Atomic replace: a
    // crash/power loss mid-write keeps the old file.
    const QString path = dataFile(name);
    if (!GlassPrivateStore::prepareSave(path)) return false;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    const QByteArray bytes =
        QJsonDocument(QJsonArray::fromVariantList(list)).toJson();
    if (f.write(bytes) != bytes.size() || !f.flush()) {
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
// Millisecond precision: folder sync compares `updated` against
// purge tombstones, and second resolution loses same-second races.
QString nowIso() {
    return QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
}
const QString kHome = QStringLiteral("Notes");
QString sessionComponent(const QString& id);
QString attachmentDir(const QString& noteId) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/attachments/") + sessionComponent(noteId);
    QDir().mkpath(dir); return dir;
}
void removeTreeNoFollow(const QString& path);
void deleteAttachments(const QVariantMap& m) {
    // batch721: never follow a symlinked attachment dir into
    // removeRecursively (deletes the target's contents).
    removeTreeNoFollow(
        attachmentDir(m.value(QStringLiteral("id")).toString()));
}
// ---- private temp dirs -------------------------------------------
// Decrypted attachment copies and share PDFs must never land
// in a predictable temp path: another local user could
// pre-plant /tmp/glass-notes-unlocked as a symlink and have
// plaintext written through it (or have the startup cleanup
// delete through it). Every such dir is mkdtemp-created
// 0700 under a verified temp base, and any pre-existing
// path is lstat-checked -- a symlink is refused, never
// followed.
bool tempBaseUsable(const QString& base) {
    if (base.isEmpty() || !base.startsWith(QLatin1Char('/')))
        return false;
    struct stat st {};
    if (::lstat(QFile::encodeName(base).constData(), &st) != 0
        || !S_ISDIR(st.st_mode))
        return false; // symlink or missing: refuse
    if (st.st_uid != ::getuid() && st.st_uid != 0) return false;
    // World-writable without the sticky bit lets another user
    // rename our fresh dir away and plant a symlink in its
    // place; /tmp (1777) and a private runtime dir pass.
    if ((st.st_mode & S_IWOTH) != 0 && (st.st_mode & S_ISVTX) == 0)
        return false;
    return ::access(QFile::encodeName(base).constData(),
                    W_OK | X_OK) == 0;
}
QString makePrivateTempDir(const QString& prefix) {
    QStringList bases{
        QStandardPaths::writableLocation(
            QStandardPaths::TempLocation),
        QStringLiteral("/tmp")};
    bases.removeDuplicates();
    for (const QString& base : bases) {
        if (!tempBaseUsable(base)) continue;
        QByteArray tmpl = QFile::encodeName(
            base + QLatin1Char('/') + prefix
            + QStringLiteral("-XXXXXX"));
        if (!::mkdtemp(tmpl.data())) continue;
        const QString dir = QFile::decodeName(tmpl);
        struct stat st {};
        // mkdtemp already creates 0700; verify rather than
        // trust, and tighten in case of a strange umask/libc.
        if (::lstat(tmpl.constData(), &st) != 0
            || !S_ISDIR(st.st_mode) || st.st_uid != ::getuid()
            || ::chmod(tmpl.constData(), 0700) != 0) {
            ::rmdir(tmpl.constData());
            continue;
        }
        return dir;
    }
    return QString();
}
// Create path as a private dir, or verify the existing one
// is a real directory owned by this user (never a symlink).
bool ensurePrivateDir(const QString& path) {
    if (path.isEmpty()) return false;
    const QByteArray bytes = QFile::encodeName(path);
    if (::mkdir(bytes.constData(), 0700) == 0) return true;
    if (errno != EEXIST) return false;
    struct stat st {};
    if (::lstat(bytes.constData(), &st) != 0
        || !S_ISDIR(st.st_mode) || st.st_uid != ::getuid())
        return false; // symlink squat or foreign dir: refuse
    return ::chmod(bytes.constData(), 0700) == 0;
}
// Remove a tree without following a top-level symlink: a
// symlink is unlinked itself, its target is never touched;
// a foreign-owned directory is left alone entirely.
void removeTreeNoFollow(const QString& path) {
    struct stat st {};
    if (::lstat(QFile::encodeName(path).constData(), &st) != 0)
        return;
    if (!S_ISDIR(st.st_mode)) {
        QFile::remove(path); // unlinks the link/file itself
        return;
    }
    if (st.st_uid != ::getuid()) return;
    QDir(path).removeRecursively();
}
// A note id as one safe path component. Ids are uuids we
// minted, but a hand-edited/synced id must not steer the
// session dir with "/" or "..": anything outside the uuid
// alphabet is hashed instead.
QString sessionComponent(const QString& id) {
    static const QRegularExpression safe(
        QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_-]*$"));
    if (safe.match(id).hasMatch()) return id;
    return QString::fromLatin1(QCryptographicHash::hash(
               id.toUtf8(), QCryptographicHash::Sha256).toHex());
}
// One safe stored-file component from untrusted metadata
// (hand-edited/synced attachment name or enc name): basename
// only, no separators or control characters, never "."/"..".
// A name like "../../x" must not steer a decrypted plaintext
// write out of the private session dir.
QString safeStoredFileName(const QString& name) {
    QString base = QFileInfo(name).fileName().trimmed();
    base.replace(QRegularExpression(
                     QStringLiteral("[\\x00-\\x1f\\x7f]")),
                 QStringLiteral("-"));
    if (base.isEmpty() || base == QStringLiteral(".")
        || base == QStringLiteral(".."))
        return QStringLiteral("attachment");
    return base;
}
QString attachmentFileName(const QString& attId,
                           const QString& name) {
    return sessionComponent(attId) + QLatin1Char('-')
        + safeStoredFileName(name);
}
// Write data to dst without ever following a symlink: bytes go
// to an mkstemp sibling (O_EXCL, 0600) in the destination
// directory and are renamed over dst -- rename replaces a
// planted symlink itself, never its target. Plaintext session
// copies and .enc files both use this; QSaveFile/QFile::copy to a
// predictable name would follow a pre-planted link.
bool writeFileNoFollow(const QString& dst,
                       const QByteArray& data) {
    const QString dir = QFileInfo(dst).absolutePath();
    if (dir.isEmpty() || !QDir().mkpath(dir)) return false;
    QByteArray tmpl = QFile::encodeName(
        dir + QStringLiteral("/.glass-notes-XXXXXX"));
    const int fd = ::mkstemp(tmpl.data());
    if (fd < 0) return false;
    bool ok = ::fchmod(fd, 0600) == 0;
    qint64 off = 0;
    while (ok && off < data.size()) {
        const ssize_t n = ::write(fd, data.constData() + off,
                                  data.size() - off);
        if (n <= 0) { ok = false; break; }
        off += n;
    }
    if (::close(fd) != 0) ok = false;
    if (!ok || ::rename(tmpl.constData(),
                        QFile::encodeName(dst).constData()) != 0) {
        ::unlink(tmpl.constData());
        return false;
    }
    return true;
}
// Attachments are capped at 25 MB on add; every later copy /
// encrypt / decrypt of a stored attachment path (hand-edited or
// synced metadata, planted .enc) must enforce the same bound --
// an unbounded readAll() of a huge file OOMs and a path symlinked
// to /dev/zero never ends. Slack covers the .enc iv+tag overhead
// on a max-size attachment. Regular files only, bounded read so
// growth after the size check cannot run away.
constexpr qint64 kMaxAttachmentBytes = 25 * 1024 * 1024;
constexpr qint64 kMaxStoredAttachmentBytes =
    kMaxAttachmentBytes + 4096;
bool readBoundedAttachment(const QString& src, QByteArray& out) {
    const QFileInfo info(src);
    if (!info.isFile() || info.size() > kMaxStoredAttachmentBytes)
        return false;
    QFile in(src);
    if (!in.open(QIODevice::ReadOnly)) return false;
    out = in.read(kMaxStoredAttachmentBytes + 1);
    return out.size() <= kMaxStoredAttachmentBytes;
}
bool copyFileNoFollow(const QString& src, const QString& dst) {
    QByteArray data;
    if (!readBoundedAttachment(src, data)) return false;
    return writeFileNoFollow(dst, data);
}
bool isPseudo(const QString& f) {
    return f == QStringLiteral("All Notes") || f == QStringLiteral("Pinned")
        || f == QStringLiteral("Recently Deleted");
}
// A folder name that may carry sync records (metadata, tombstone,
// rename endpoint): the createFolder rules, minus the home folder,
// which can be neither renamed nor deleted. Empty = invalid;
// hand-edited/remote entries failing this are dropped, never
// trusted. Identity is case-insensitive throughout.
QString cleanFolderName(const QString& raw) {
    const QString name = raw.trimmed();
    if (name.isEmpty() || name.size() > 40 || isPseudo(name)
        || name.compare(kHome, Qt::CaseInsensitive) == 0)
        return QString();
    return name;
}
// Sync timestamps are nowIso() (ISO with milliseconds); accept the
// no-milliseconds spelling too, reject anything unparseable -- an
// invalid marker must never delete or rename anything.
bool validSyncTime(const QString& s) {
    return QDateTime::fromString(s, Qt::ISODateWithMs).isValid()
        || QDateTime::fromString(s, Qt::ISODate).isValid();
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
    QByteArray plain;
    if (!readBoundedAttachment(src, plain)) return false;
    QByteArray iv, tag; bool ok = false;
    const QByteArray cipher = notecrypto::encrypt(key, plain, iv, tag, ok);
    if (!ok) return false;
    return writeFileNoFollow(dst, iv + tag + cipher);
}
bool decryptFileTo(const QByteArray& key, const QString& src, const QString& dst) {
    QByteArray raw;
    if (!readBoundedAttachment(src, raw)) return false;
    if (raw.size() < notecrypto::kIvBytes + 16) return false;
    bool ok = false;
    QByteArray plain = notecrypto::decrypt(
        key, raw.left(notecrypto::kIvBytes),
        raw.mid(notecrypto::kIvBytes, 16),
        raw.mid(notecrypto::kIvBytes + 16), ok);
    if (!ok) return false;
    const bool written = writeFileNoFollow(dst, plain);
    notecrypto::cleanse(plain);
    return written;
}
QString safeFileStem(const QString& title) {
    QString s = title.trimmed();
    s.replace(QRegularExpression(QStringLiteral("[/\\\\:*?\"<>|\\x00-\\x1f]")),
              QStringLiteral("-"));
    s = s.left(60).trimmed();
    return s.isEmpty() ? QStringLiteral("Untitled") : s;
}
QString htmlEscaped(const QString& s) { return s.toHtmlEscaped(); }
// Plain-text view of a stored body (HTML from the editor; plain text
// from older builds passes through). Free function so load and sync
// import can use it before/without a backend instance method call.
QString plainTextOf(const QString& body) {
    if (!body.contains(QLatin1Char('<'))) return body;
    QTextDocument doc;
    doc.setHtml(body);
    return doc.toPlainText();
}
// ---- tags ---------------------------------------------------------------
// One canonical rule everywhere (UI entry, load, sync import): strip
// leading '#', 1-40 chars of letters/digits/'-'/'_', at least one
// letter. Returns empty for anything else. Casing is preserved;
// identity is case-insensitive.
// Backend batch1033: a letter may carry its combining marks
// (Devanagari vowel signs/virama in "हिंदी"/"मराठी", a decomposed
// accent in "cafe\u0301") and joiners between letters, and the
// result is NFC -- the old per-QChar letter/digit rule rejected
// every such manual tag, body hashtags truncated at the first
// mark ("#हिंदी" tagged "ह", "#cafe\u0301" tagged "cafe"), and
// composed vs decomposed spellings were different tags. Marks and
// joiners never lead or trail; astral letters count whole.
constexpr int kMaxTagsPerNote = 20;
bool isTagMark(char32_t cp) {
    const QChar::Category cat = QChar::category(cp);
    return cat == QChar::Mark_NonSpacing
        || cat == QChar::Mark_SpacingCombining
        || cat == QChar::Mark_Enclosing;
}
QString cleanTag(const QString& raw) {
    QString t = raw.trimmed();
    while (t.startsWith(QLatin1Char('#'))) t.remove(0, 1);
    t = t.trimmed().normalized(QString::NormalizationForm_C);
    if (t.isEmpty() || t.size() > 40) return QString();
    bool hasLetter = false;
    bool prevLetterOrMark = false;
    for (int i = 0; i < t.size();) {
        char32_t cp = t[i].unicode();
        int step = 1;
        if (t[i].isHighSurrogate() && i + 1 < t.size()
                && t[i + 1].isLowSurrogate()) {
            cp = QChar::surrogateToUcs4(t[i], t[i + 1]);
            step = 2;
        }
        const bool letter = QChar::isLetter(cp);
        const bool mark = isTagMark(cp);
        const bool joiner = cp == 0x200C || cp == 0x200D;
        if (letter) {
            hasLetter = true;
        } else if (mark || joiner) {
            // A mark/joiner joins a preceding letter; it is never
            // a tag start (and a trailing joiner is rejected by
            // the last-character check below).
            if (!prevLetterOrMark) return QString();
        } else if (!QChar::isDigit(cp) && cp != '-'
                   && cp != '_') {
            return QString();
        }
        prevLetterOrMark = letter || mark;
        i += step;
    }
    const QChar last = t.back();
    if (last.unicode() == 0x200C || last.unicode() == 0x200D)
        return QString();
    return hasLetter ? t : QString();
}
QStringList noteTags(const QVariantMap& m) {
    QStringList out;
    for (const QVariant& v : m.value(QStringLiteral("tags")).toList()) {
        const QString t = cleanTag(v.toString());
        if (t.isEmpty()) continue;
        bool dup = false;
        for (const QString& e : out)
            dup = dup || e.compare(t, Qt::CaseInsensitive) == 0;
        if (!dup) out << t;
        if (out.size() >= kMaxTagsPerNote) break;
    }
    return out;
}
QVariantList tagsVariant(const QStringList& tags) {
    QVariantList out;
    for (const QString& t : tags) out << t;
    return out;
}
bool hasTag(const QVariantMap& m, const QString& name) {
    // batch1033: judge the name by the same canonical rule, so a
    // decomposed or '#'-led lookup finds the stored NFC tag.
    const QString clean = cleanTag(name);
    if (clean.isEmpty()) return false;
    for (const QString& t : noteTags(m))
        if (t.compare(clean, Qt::CaseInsensitive) == 0) return true;
    return false;
}
// Body hashtags auto-tag an unlocked note. A '#' counts only at the
// start of the plain-text body or after whitespace/opening
// punctuation, immediately followed by a run of tag characters
// (letters -- Unicode included -- digits, '-' and '_'); the run is
// then judged by cleanTag, so "#123" (digits only) and over-long
// runs never tag, and trailing punctuation is simply not part of
// the run ("#work," -> work). The boundary rule is what keeps a
// markdown heading ("# Title": space after '#'), a URL fragment
// ("example.com/#frag": '/' before '#') and "##double" ('#' before
// the second '#', no tag char after the first) from tagging.
// Returns the tags in body order, case-insensitively deduped,
// first-seen casing kept.
bool isTagChar(QChar c) {
    // batch1033: the run must carry a letter's combining marks,
    // joiners and astral-letter surrogate halves whole; cleanTag
    // then judges the sequence (leading mark/joiner still fails).
    return c.isLetter() || c.isDigit() || c == QLatin1Char('-')
        || c == QLatin1Char('_') || isTagMark(c.unicode())
        || c.unicode() == 0x200C || c.unicode() == 0x200D
        || c.isSurrogate();
}
bool isHashtagBoundary(QChar c) {
    if (c.isSpace()) return true;
    switch (c.unicode()) {
    case '(': case '[': case '{': case '<': case '"': case '\'':
    case '`': case '*': case '~':
    case 0x2018: case 0x201C: case 0x00AB: case 0x2039: // ‘ “ « ‹
        return true;
    default:
        return false;
    }
}
QStringList bodyHashtags(const QString& plain) {
    QStringList out;
    for (int i = 0; i < plain.size(); ++i) {
        if (plain[i] != QLatin1Char('#')) continue;
        if (i > 0 && !isHashtagBoundary(plain[i - 1])) continue;
        int j = i + 1;
        while (j < plain.size() && isTagChar(plain[j])) ++j;
        if (j == i + 1) continue; // '#' with no tag chars after it
        const QString t = cleanTag(plain.mid(i + 1, j - i - 1));
        if (!t.isEmpty()) {
            bool dup = false;
            for (const QString& e : out)
                dup = dup || e.compare(t, Qt::CaseInsensitive) == 0;
            if (!dup) out << t;
        }
        i = j - 1; // the run is consumed either way
    }
    return out;
}
// Merge body hashtags into a note's tags, existing (manual) tags
// first and keeping their casing, up to the per-note cap. Additive
// only: a hashtag later removed from the body does NOT remove the
// tag -- removing the chip does, and a chip removed while its
// hashtag is still in the body reappears at the next merge (save,
// load or sync import). Callers must never pass a locked note's
// body: tags are plaintext metadata, so extracting there would
// leak decrypted body content into them (and into folder sync).
QStringList mergeBodyTags(QStringList tags, const QString& plain) {
    for (const QString& t : bodyHashtags(plain)) {
        if (tags.size() >= kMaxTagsPerNote) break;
        bool dup = false;
        for (const QString& e : tags)
            dup = dup || e.compare(t, Qt::CaseInsensitive) == 0;
        if (!dup) tags << t;
    }
    return tags;
}
// "tag:<name>" pseudo-folder -> tag name, empty for anything else.
QString tagFolderName(const QString& folder) {
    if (!folder.startsWith(QStringLiteral("tag:"))) return QString();
    return cleanTag(folder.mid(4));
}
// ---- tag colours --------------------------------------------------------
// Fixed palette (Finder grammar); the stored value is the name, the
// hex is derived, so a palette tweak never strands stored data.
const QVector<QPair<QString, QString>>& tagPalettePairs() {
    static const QVector<QPair<QString, QString>> palette = {
        {QStringLiteral("red"), QStringLiteral("#ff3b30")},
        {QStringLiteral("orange"), QStringLiteral("#ff9500")},
        {QStringLiteral("yellow"), QStringLiteral("#ffcc00")},
        {QStringLiteral("green"), QStringLiteral("#34c759")},
        {QStringLiteral("blue"), QStringLiteral("#007aff")},
        {QStringLiteral("purple"), QStringLiteral("#af52de")},
        {QStringLiteral("pink"), QStringLiteral("#ff2d55")},
        {QStringLiteral("gray"), QStringLiteral("#8e8e93")}};
    return palette;
}
// Canonical palette name for user/file input; empty for ""/"none"
// (an explicit clear) and for anything unknown -- callers that must
// tell those apart check the raw input first.
QString cleanTagColor(const QString& raw) {
    const QString name = raw.trimmed().toLower();
    for (const auto& pair : tagPalettePairs())
        if (pair.first == name) return name;
    return QString();
}
QString tagColorHex(const QString& colorName) {
    for (const auto& pair : tagPalettePairs())
        if (pair.first == colorName) return pair.second;
    return QString();
}
// Validate + canonicalise one stored tagcolors entry (load and sync
// import share this: hand-edited/remote data is never trusted).
// Empty map = drop the entry. A cleared colour ("") is a real
// entry -- it is how a clear propagates through folder sync.
QVariantMap cleanTagColorEntry(const QVariantMap& in) {
    // batch453: strict field types -- a numeric/bool stamp or
    // colour coerced through toString() invented merge-winning
    // data; an unbounded stamp string did the same by size.
    for (const char* key : {"tag", "color", "updated"})
        if (in.contains(QLatin1String(key))
            && in.value(QLatin1String(key)).typeId()
                   != QMetaType::QString)
            return {};
    const QString stamp =
        in.value(QStringLiteral("updated")).toString();
    if (!stamp.isEmpty() && !validSyncTime(stamp)) return {};
    const QString tag = cleanTag(in.value(QStringLiteral("tag")).toString());
    if (tag.isEmpty()) return {};
    const QString rawColor =
        in.value(QStringLiteral("color")).toString().trimmed();
    const QString color = cleanTagColor(rawColor);
    if (!rawColor.isEmpty() && color.isEmpty()
        && rawColor.compare(QStringLiteral("none"),
                            Qt::CaseInsensitive) != 0)
        return {}; // unknown colour name: drop, never guess
    return {{QStringLiteral("tag"), tag},
            {QStringLiteral("color"), color},
            {QStringLiteral("updated"), stamp}};
}
// ---- smart folders ------------------------------------------------------
// "smart:<id>" pseudo-folder -> smart-folder id, empty otherwise.
QString smartFolderId(const QString& folder) {
    if (!folder.startsWith(QStringLiteral("smart:"))) return QString();
    return folder.mid(6).trimmed();
}
bool hasSmartCriteria(const QVariantMap& sf) {
    return !sf.value(QStringLiteral("query")).toString().isEmpty()
        || !sf.value(QStringLiteral("tag")).toString().isEmpty()
        || !sf.value(QStringLiteral("folder")).toString().isEmpty()
        || sf.value(QStringLiteral("pinnedOnly")).toBool()
        || sf.value(QStringLiteral("hasAttachments")).toBool()
        || !sf.value(QStringLiteral("tagColor")).toString().isEmpty()
        || sf.value(QStringLiteral("modifiedWithinDays")).toInt() > 0;
}
} // namespace

// ---- folder rename/deletion records -------------------------------------
QString NotesBackend::folderCanonical(const QString& name) const {
    for (const QString& f : m_folders)
        if (f.compare(name, Qt::CaseInsensitive) == 0) return f;
    return QString();
}
QString NotesBackend::folderUpdatedAt(const QString& name) const {
    for (auto it = m_folderUpdated.constBegin();
         it != m_folderUpdated.constEnd(); ++it)
        if (it.key().compare(name, Qt::CaseInsensitive) == 0)
            return it.value();
    return QString();
}
QString NotesBackend::folderTombstoneAt(const QString& name) const {
    for (auto it = m_folderTombstones.constBegin();
         it != m_folderTombstones.constEnd(); ++it)
        if (it.key().compare(name, Qt::CaseInsensitive) == 0)
            return it.value();
    return QString();
}
void NotesBackend::setFolderUpdated(const QString& name,
                                    const QString& at) {
    for (auto it = m_folderUpdated.begin();
         it != m_folderUpdated.end();)
        it = it.key().compare(name, Qt::CaseInsensitive) == 0
            ? m_folderUpdated.erase(it) : std::next(it);
    if (!at.isEmpty()) m_folderUpdated[name] = at;
}
void NotesBackend::setFolderTombstone(const QString& name,
                                      const QString& at) {
    clearFolderTombstone(name);
    if (!at.isEmpty()) m_folderTombstones[name] = at;
}
void NotesBackend::clearFolderTombstone(const QString& name) {
    for (auto it = m_folderTombstones.begin();
         it != m_folderTombstones.end();)
        it = it.key().compare(name, Qt::CaseInsensitive) == 0
            ? m_folderTombstones.erase(it) : std::next(it);
}
QString NotesBackend::resolveFolderName(const QString& name) const {
    QString current = name.trimmed();
    if (current.isEmpty() || isPseudo(current)
        || current.compare(kHome, Qt::CaseInsensitive) == 0)
        return kHome;
    QSet<QString> seen;
    while (true) {
        const QString canonical = folderCanonical(current);
        if (!canonical.isEmpty()) return canonical;
        const QString key = current.toLower();
        if (seen.contains(key)) return kHome; // rename cycle: home
        seen.insert(key);
        const auto it = m_folderRenames.constFind(key);
        if (it != m_folderRenames.constEnd()) {
            current = it->to;
            continue;
        }
        // Deleted folder: its notes belong in Notes, never in a
        // resurrected empty folder.
        if (!folderTombstoneAt(current).isEmpty()) return kHome;
        return current; // unknown here; caller decides
    }
}
bool NotesBackend::applyFolderRename(const QString& from,
                                     const QString& to,
                                     const QString& at) {
    const QString canonicalFrom = folderCanonical(from);
    const QString targetName = cleanFolderName(to);
    if (canonicalFrom.isEmpty()
        || canonicalFrom.compare(kHome, Qt::CaseInsensitive) == 0
        || targetName.isEmpty())
        return false;
    const QString canonicalTo = folderCanonical(targetName);
    if (canonicalTo == canonicalFrom) return false;
    const QString target =
        canonicalTo.isEmpty() ? targetName : canonicalTo;
    const QString previousUpdated = folderUpdatedAt(canonicalFrom);
    const QString targetUpdated = folderUpdatedAt(target);
    if (canonicalTo.isEmpty())
        m_folders[m_folders.indexOf(canonicalFrom)] = target;
    else
        m_folders.removeAll(canonicalFrom); // merge into the target
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("folder")).toString().compare(
                canonicalFrom, Qt::CaseInsensitive) == 0) {
            m[QStringLiteral("folder")] = target;
            v = m;
        }
    }
    setFolderUpdated(canonicalFrom, QString());
    // Never regress the target's stamp: merging into a folder
    // recreated after this rename must not make it look older
    // than a tombstone it already survived.
    setFolderUpdated(target,
                     qMax(at, qMax(previousUpdated, targetUpdated)));
    rewriteSmartCriteria(QStringLiteral("folder"), canonicalFrom,
                         target);
    return true;
}
bool NotesBackend::applyFolderDelete(const QString& name) {
    const QString canonical = folderCanonical(name);
    if (canonical.isEmpty()
        || canonical.compare(kHome, Qt::CaseInsensitive) == 0)
        return false;
    m_folders.removeAll(canonical);
    // Notes are never deleted with their folder: they move home,
    // exactly as a local folder deletion has always done.
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("folder")).toString().compare(
                canonical, Qt::CaseInsensitive) == 0) {
            m[QStringLiteral("folder")] = kHome;
            v = m;
        }
    }
    setFolderUpdated(canonical, QString());
    rewriteSmartCriteria(QStringLiteral("folder"), canonical,
                         QString());
    return true;
}
void NotesBackend::reconcileFolderRecords(int* renamed, int* deleted) {
    bool recordsChanged = false;
    QList<FolderRename> renames = m_folderRenames.values();
    std::sort(renames.begin(), renames.end(),
              [](const FolderRename& a, const FolderRename& b) {
                  return a.updated < b.updated;
              });
    for (const FolderRename& rename : renames) {
        const QString tombFrom = folderTombstoneAt(rename.from);
        // A deletion at/after the rename wins over it (the
        // tombstone step below removes the lineage target too).
        if (!tombFrom.isEmpty() && tombFrom >= rename.updated)
            continue;
        if (!folderCanonical(rename.from).isEmpty()
            && folderUpdatedAt(rename.from) <= rename.updated
            && applyFolderRename(rename.from, rename.to,
                                 rename.updated)
            && renamed)
            ++*renamed;
        // A rename after a deletion revives the lineage: the
        // tombstones on both names are spent. (A folder recreated
        // after the rename has a newer folderUpdated and was not
        // renamed above; its own tombstone was cleared when it
        // was recreated.)
        if (!tombFrom.isEmpty() && rename.updated > tombFrom) {
            clearFolderTombstone(rename.from);
            recordsChanged = true;
        }
        const QString tombTo = folderTombstoneAt(rename.to);
        if (!tombTo.isEmpty() && rename.updated > tombTo) {
            clearFolderTombstone(rename.to);
            recordsChanged = true;
        }
    }
    QList<QPair<QString, QString>> tombstones;
    for (auto it = m_folderTombstones.constBegin();
         it != m_folderTombstones.constEnd(); ++it)
        tombstones << qMakePair(it.key(), it.value());
    std::sort(tombstones.begin(), tombstones.end(),
              [](const QPair<QString, QString>& a,
                 const QPair<QString, QString>& b) {
                  return a.second < b.second;
              });
    for (const auto& tomb : tombstones) {
        if (folderTombstoneAt(tomb.first) != tomb.second)
            continue; // cleared or superseded while reconciling
        // Recreated/renamed-into after the deletion: the folder
        // wins and the tombstone is spent, like a smart folder
        // edited after its deletion.
        if (folderUpdatedAt(tomb.first) > tomb.second) {
            clearFolderTombstone(tomb.first);
            recordsChanged = true;
            continue;
        }
        if (applyFolderDelete(tomb.first)) {
            if (deleted) ++*deleted;
            continue;
        }
        // The folder is not here under the deleted name, but it
        // may be here under a name it was renamed to before the
        // deletion (the deleter had not seen the rename). Delete
        // that lineage target too -- unless it was touched after
        // the rename (recreated, renamed on), in which case it
        // is no longer the folder that was deleted.
        const auto it =
            m_folderRenames.constFind(tomb.first.toLower());
        if (it != m_folderRenames.constEnd()
            && it->updated < tomb.second) {
            const QString target = folderCanonical(it->to);
            if (!target.isEmpty()
                && folderUpdatedAt(target) <= it->updated) {
                setFolderTombstone(target, tomb.second);
                recordsChanged = true;
                if (applyFolderDelete(target) && deleted)
                    ++*deleted;
            }
        }
    }
    if (recordsChanged) saveSyncState();
}

NotesBackend::NotesBackend(QObject* parent) : QObject(parent) {
    // Decrypted attachment copies from a crashed/killed previous run
    // must not linger in temp: a fresh process starts fully locked.
    // The legacy predictable path is only ever removed without
    // following a symlink planted on it (removeTreeNoFollow);
    // new session copies live under a per-process mkdtemp root.
    removeTreeNoFollow(
        QStandardPaths::writableLocation(QStandardPaths::TempLocation)
        + QStringLiteral("/glass-notes-unlocked"));
    removeTreeNoFollow(QStringLiteral("/tmp/glass-notes-unlocked"));
    // Sync state first: the folder rename/deletion records in it
    // decide where folders, notes and smart criteria pointing at
    // an old name belong (a crash between recording a rename and
    // persisting folders/notes must not strand notes in "Notes").
    loadSyncState();
    for (const QVariant& v : loadList(QStringLiteral("folders.json"))) {
        QString name = v.toString().trimmed();
        if (name.compare(kHome, Qt::CaseInsensitive) == 0) name = kHome;
        if (!name.isEmpty() && !isPseudo(name)
            && folderCanonical(name).isEmpty())
            m_folders << name;
    }
    if (!m_folders.contains(kHome)) m_folders.prepend(kHome);
    {
        const QStringList before = m_folders;
        reconcileFolderRecords(nullptr, nullptr);
        if (m_folders != before) persistFolders();
    }
    for (const QVariant& v : loadList(QStringLiteral("notes.json"))) {
        QVariantMap m = v.toMap();
        // Through rename records to the folder's current name;
        // a deleted or unknown folder lands the note in "Notes".
        const QString resolved = resolveFolderName(
            m.value(QStringLiteral("folder")).toString());
        const QString canonical = folderCanonical(resolved);
        m[QStringLiteral("folder")] =
            canonical.isEmpty() ? kHome : canonical;
        if (!m.contains(QStringLiteral("deleted"))) m[QStringLiteral("deleted")] = false;
        if (!m.contains(QStringLiteral("created")))
            m[QStringLiteral("created")] = m.value(QStringLiteral("updated"));
        // Hand-edited tags are normalised, never trusted as-is.
        // An unlocked note's body hashtags merge in here too, so a
        // pre-existing note (older build, hand-edited file) gains
        // its auto-tags without waiting for the next edit; like the
        // normalisation this is in-memory only -- `updated` is not
        // bumped and the merged tags reach disk on the next save.
        // A locked note has no plaintext body to read, and must
        // never gain tags from one (see mergeBodyTags).
        QStringList tags = noteTags(m);
        if (!isLocked(m))
            tags = mergeBodyTags(
                tags, plainTextOf(m.value(QStringLiteral("body")).toString()));
        m[QStringLiteral("tags")] = tagsVariant(tags);
        m_notes << m;
    }
    sortNotes(); // pinned first even before the first save
    // Hand-edited smart folders are normalised like tags: invalid
    // entries, duplicate ids and duplicate names are dropped, a
    // criterion pointing at a vanished folder is cleared.
    for (const QVariant& v : loadList(QStringLiteral("smartfolders.json"),
                                      kMaxRuleStoreBytes)) {
        if (m_smartFolders.size() >= kMaxSmartFolders) break;
        QString error;
        const QVariantMap sf = cleanSmartFolder(v.toMap(), &error, true);
        if (sf.isEmpty()) continue;
        bool dup = false;
        for (const QVariant& e : m_smartFolders) {
            const QVariantMap em = e.toMap();
            dup = dup
                || em.value(QStringLiteral("id")).toString()
                       == sf.value(QStringLiteral("id")).toString()
                || em.value(QStringLiteral("name")).toString().compare(
                       sf.value(QStringLiteral("name")).toString(),
                       Qt::CaseInsensitive) == 0;
        }
        if (!dup) m_smartFolders << sf;
    }
    // Tag colours, normalised like tags/smart folders: invalid
    // entries dropped, duplicates (case-insensitive) keep the
    // newest `updated` so a hand-merged file cannot flip-flop.
    for (const QVariant& v : loadList(QStringLiteral("tagcolors.json"),
                                      kMaxRuleStoreBytes)) {
        const QVariantMap entry = cleanTagColorEntry(v.toMap());
        if (entry.isEmpty()) continue;
        const QString key =
            entry.value(QStringLiteral("tag")).toString().toLower();
        bool replaced = false;
        for (QVariant& e : m_tagColors) {
            const QVariantMap em = e.toMap();
            if (em.value(QStringLiteral("tag")).toString().toLower()
                != key)
                continue;
            if (entry.value(QStringLiteral("updated")).toString()
                >= em.value(QStringLiteral("updated")).toString())
                e = entry;
            replaced = true;
            break;
        }
        if (!replaced && m_tagColors.size() < kMaxTagColors)
            m_tagColors << entry;
    }
    // A deletion records its tombstone before persisting the
    // removal, so a crash in between leaves the smart folder in
    // smartfolders.json with a tombstone against it: honour the
    // deletion here too (an edit newer than the tombstone wins
    // and clears it, as in sync).
    bool smartChanged = false;
    QVariantList keptSmart;
    for (const QVariant& v : m_smartFolders) {
        const QVariantMap sf = v.toMap();
        const QString id = sf.value(QStringLiteral("id")).toString();
        const QString tomb = m_smartTombstones.value(id);
        if (!tomb.isEmpty()
            && sf.value(QStringLiteral("updated")).toString() <= tomb) {
            smartChanged = true;
            continue;
        }
        if (!tomb.isEmpty()) m_smartTombstones.remove(id);
        keptSmart << sf;
    }
    if (smartChanged) {
        m_smartFolders = keptSmart;
        persistSmartFolders();
    }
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
    return plainTextOf(body);
}
bool NotesBackend::isLocked(const QVariantMap& m) {
    return m.value(QStringLiteral("locked")).toBool()
        && m.contains(QStringLiteral("lock"));
}
NotesBackend::~NotesBackend() {
    // Session plaintext copies die with the process; the
    // root is our own mkdtemp dir, removed without ever
    // following a symlink swapped onto its path.
    if (!m_sessionTempRoot.isEmpty())
        removeTreeNoFollow(m_sessionTempRoot);
}
QString NotesBackend::sessionTempRoot() const {
    if (!m_sessionTempRoot.isEmpty()) {
        // Still ours? A vanished or swapped root (symlink
        // squat included) is abandoned for a fresh mkdtemp
        // rather than written through.
        struct stat st {};
        if (::lstat(QFile::encodeName(m_sessionTempRoot)
                        .constData(), &st) != 0
            || !S_ISDIR(st.st_mode) || st.st_uid != ::getuid())
            m_sessionTempRoot.clear();
    }
    if (m_sessionTempRoot.isEmpty())
        m_sessionTempRoot =
            makePrivateTempDir(QStringLiteral("glass-notes-unlocked"));
    return m_sessionTempRoot;
}
QString NotesBackend::sessionTempDir(const QString& id) const {
    const QString root = sessionTempRoot();
    if (root.isEmpty()) return QString();
    return root + QLatin1Char('/') + sessionComponent(id);
}
bool NotesBackend::ensureSessionTempDir(const QString& id) const {
    return ensurePrivateDir(sessionTempDir(id));
}
void NotesBackend::dropSession(const QString& id) {
    auto it = m_session.find(id);
    if (it == m_session.end()) return;
    notecrypto::cleanse(it->key);
    it->body.clear();
    m_session.erase(it);
    const QString dir = sessionTempDir(id);
    if (!dir.isEmpty()) removeTreeNoFollow(dir);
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
    // Tags are visible metadata (like the title), even locked-shut.
    out[QStringLiteral("tags")] = tagsVariant(noteTags(m));
    if (locked && !unlocked) {
        out[QStringLiteral("body")] = QString();
        out[QStringLiteral("attachments")] = QVariantList{};
        out[QStringLiteral("preview")] = QString();
        return out;
    }
    if (unlocked) {
        out[QStringLiteral("body")] = sit->body;
        QVariantList atts;
        const QString sessionDir = sessionTempDir(id);
        for (const QVariant& av : sit->attachments) {
            QVariantMap a = av.toMap();
            a[QStringLiteral("path")] = sessionDir.isEmpty()
                ? QString()
                : sessionDir + QLatin1Char('/')
                      + attachmentFileName(
                            a.value(QStringLiteral("id")).toString(),
                            a.value(QStringLiteral("name")).toString());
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
void NotesBackend::persistSmartFolders() {
    if (!saveList(QStringLiteral("smartfolders.json"), m_smartFolders))
        m_error = QStringLiteral(
            "Could not write smartfolders.json in the app data folder.");
    else
        m_error.clear();
    emit changed();
}
void NotesBackend::persistTagColors() {
    if (!saveList(QStringLiteral("tagcolors.json"), m_tagColors))
        m_error = QStringLiteral(
            "Could not write tagcolors.json in the app data folder.");
    else
        m_error.clear();
    emit changed();
}
void NotesBackend::storeTagColor(const QString& tag,
                                 const QString& colorName) {
    const QVariantMap entry{{QStringLiteral("tag"), tag},
                            {QStringLiteral("color"), colorName},
                            {QStringLiteral("updated"), nowIso()}};
    for (QVariant& e : m_tagColors) {
        if (e.toMap().value(QStringLiteral("tag")).toString().compare(
                tag, Qt::CaseInsensitive) == 0) {
            e = entry;
            persistTagColors();
            return;
        }
    }
    if (m_tagColors.size() >= kMaxTagColors) return;
    m_tagColors << entry;
    persistTagColors();
}
QString NotesBackend::createNote(const QString& folder) {
    const QString id = newId();
    // Composing from a tag view: the note lands in "Notes" already
    // carrying the tag, so it stays in the view it was created from.
    // From a smart folder it takes the criteria a new note can
    // carry (folder, tag, pin) for the same reason.
    QString tag = tagFolderName(folder);
    // A stale view name (the folder was renamed/deleted by sync)
    // resolves to where its notes live now.
    const QString resolvedHome =
        folderCanonical(resolveFolderName(folder));
    QString home = resolvedHome.isEmpty() ? kHome : resolvedHome;
    bool pinned = false;
    const QVariantMap sf = smartFolderById(smartFolderId(folder));
    if (!sf.isEmpty()) {
        const QString sfFolder =
            sf.value(QStringLiteral("folder")).toString();
        if (m_folders.contains(sfFolder)) home = sfFolder;
        tag = sf.value(QStringLiteral("tag")).toString();
        pinned = sf.value(QStringLiteral("pinnedOnly")).toBool();
    }
    QVariantMap m{{QStringLiteral("id"), id}, {QStringLiteral("title"), QString()},
        {QStringLiteral("body"), QString()},
        {QStringLiteral("folder"), home},
        {QStringLiteral("pinned"), pinned}, {QStringLiteral("deleted"), false},
        {QStringLiteral("created"), nowIso()}, {QStringLiteral("updated"), nowIso()}};
    m[QStringLiteral("tags")] = tag.isEmpty() ? QVariantList{}
                                              : QVariantList{tag};
    m_notes.prepend(m);
    persist();
    return id;
}
void NotesBackend::updateNote(const QString& id, const QString& title, const QString& body) {
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != id) continue;
        if (isLocked(m)) {
            // No body-hashtag extraction here, even session-unlocked:
            // tags are plaintext metadata (visible locked-shut and
            // synced as-is), so auto-tagging would leak decrypted
            // body content into them. Tags already on the note stay
            // visible, as with manual tags; new hashtags in a locked
            // body tag only once the lock is removed and the note is
            // next saved/loaded.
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
        // Hashtags in the (unlocked) body auto-tag the note,
        // additive only -- see mergeBodyTags. The no-op return
        // above is safe: tags were merged when this body was set,
        // and load merges for bodies that predate the feature.
        m[QStringLiteral("tags")] = tagsVariant(
            mergeBodyTags(noteTags(m), plainTextOf(body)));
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
    // Follow a rename record to the folder's current name; a
    // deleted/unknown folder refuses rather than silently
    // landing the note in "Notes".
    const QString target = folderCanonical(resolveFolderName(folder));
    if (target.isEmpty()
        || (target == kHome
            && folder.compare(kHome, Qt::CaseInsensitive) != 0))
        return;
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            m[QStringLiteral("folder")] = target;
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
                copyFileNoFollow(srcDir.filePath(f),
                            attachmentDir(newNoteId) + QLatin1Char('/')
                                + safeStoredFileName(f));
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
            if (copyFileNoFollow(src, dst)) { a[QStringLiteral("path")] = dst; copied << a; }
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
            // A restore is a real edit: bump `updated` so folder sync
            // sees it as newer than a purge tombstone from elsewhere.
            m[QStringLiteral("updated")] = nowIso();
            const QString restored = folderCanonical(resolveFolderName(
                m.value(QStringLiteral("folder")).toString()));
            m[QStringLiteral("folder")] =
                restored.isEmpty() ? kHome : restored;
            v = m; break;
        }
    }
    persist();
}
void NotesBackend::purgeNote(const QString& id) {
    dropSession(id);
    for (int i = 0; i < m_notes.size(); ++i)
        if (m_notes[i].toMap().value(QStringLiteral("id")).toString() == id) {
            deleteAttachments(m_notes[i].toMap()); m_notes.removeAt(i);
            recordTombstone(id); // so folder sync propagates the purge
            break;
        }
    persist();
}
void NotesBackend::emptyTrash() {
    for (const QVariant& v : m_notes)
        if (v.toMap().value(QStringLiteral("deleted")).toBool()) {
            dropSession(v.toMap().value(QStringLiteral("id")).toString());
            deleteAttachments(v.toMap());
            recordTombstone(v.toMap().value(QStringLiteral("id")).toString());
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
    // Stamp the creation before persisting the folder list: a
    // crash in between leaves folderUpdated newer than any
    // tombstone for this name, so load-time reconciliation
    // revives the folder instead of deleting the new one. The
    // tombstone/rename records for the name are cleared only
    // once the folder itself is safely on disk -- recreating a
    // deleted name is the newer action and wins in sync.
    setFolderUpdated(clean, nowIso());
    saveSyncState();
    persistFolders();
    if (m_error.isEmpty()) {
        clearFolderTombstone(clean);
        m_folderRenames.remove(clean.toLower());
        saveSyncState();
    }
    return m_error.isEmpty();
}
bool NotesBackend::renameFolder(const QString& oldName, const QString& newName) {
    const QString clean = newName.trimmed().left(40);
    const QString canonicalOld = folderCanonical(oldName);
    if (canonicalOld.isEmpty()
        || canonicalOld.compare(kHome, Qt::CaseInsensitive) == 0
        || clean.isEmpty() || isPseudo(clean)) {
        m_error = QStringLiteral("That folder cannot be renamed to that name.");
        emit changed(); return false;
    }
    if (clean == canonicalOld) {
        m_error.clear();
        emit changed();
        return true; // no-op: never record a rename onto itself
    }
    for (const QString& f : m_folders)
        if (f != canonicalOld && f.compare(clean, Qt::CaseInsensitive) == 0) {
            m_error = QStringLiteral("A folder with that name already exists.");
            emit changed(); return false;
        }
    // Record the rename before persisting anything (even with
    // sync off, like a note purge): folder sync carries it to
    // other devices, and a crash in between is reconciled at
    // load. Earlier renames into the old name are retargeted so
    // the chain stays one hop; a stale rename out of the new
    // name (a previous folder that held it) is spent, as is a
    // tombstone on the new name -- renaming into it revives it.
    const QString at = nowIso();
    for (auto it = m_folderRenames.begin();
         it != m_folderRenames.end(); ++it)
        if (it->to.compare(canonicalOld, Qt::CaseInsensitive) == 0) {
            it->to = clean;
            it->updated = at;
        }
    m_folderRenames.remove(clean.toLower());
    m_folderRenames[canonicalOld.toLower()] =
        FolderRename{canonicalOld, clean, at};
    clearFolderTombstone(clean);
    saveSyncState();
    // Moves the folder, its notes and smart-folder criteria.
    m_error.clear();
    applyFolderRename(canonicalOld, clean, at);
    const QString smartError = m_error;
    persistFolders();
    const QString folderError = m_error;
    persist();
    if (!folderError.isEmpty()) m_error = folderError;
    else if (!smartError.isEmpty() && m_error.isEmpty())
        m_error = smartError;
    emit changed();
    return m_error.isEmpty();
}
void NotesBackend::removeFolder(const QString& name) {
    const QString canonical = folderCanonical(name);
    if (canonical.isEmpty()
        || canonical.compare(kHome, Qt::CaseInsensitive) == 0)
        return;
    // Tombstone first (even with sync off, like a note purge):
    // folder sync deletes the folder on other devices instead
    // of the union resurrecting it, and a crash before the
    // folder list persists is reconciled at load. Notes move
    // to "Notes" here and there -- never deleted with it.
    setFolderTombstone(canonical, nowIso());
    setFolderUpdated(canonical, QString());
    saveSyncState();
    m_error.clear();
    applyFolderDelete(canonical);
    const QString smartError = m_error;
    persistFolders();
    const QString folderError = m_error;
    persist();
    if (!folderError.isEmpty()) m_error = folderError;
    else if (!smartError.isEmpty() && m_error.isEmpty())
        m_error = smartError;
    emit changed();
}
int NotesBackend::folderCount(const QString& folder) const {
    const QString tag = tagFolderName(folder);
    if (!tag.isEmpty()) return tagCount(tag);
    const QString smartId = smartFolderId(folder);
    if (!smartId.isEmpty()) return smartFolderCount(smartId);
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
QVariantList NotesBackend::tags() const {
    // Count over non-deleted notes. Display casing is the most-used
    // one (notes may carry #Work and #work; the sidebar shows one
    // name), ties broken deterministically so it never flip-flops
    // with list order.
    QStringList names;
    QHash<QString, int> counts;       // lower-cased name -> count
    QHash<QString, QHash<QString, int>> casings;
    for (const QVariant& v : m_notes) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("deleted")).toBool()) continue;
        for (const QString& t : noteTags(m)) {
            const QString key = t.toLower();
            counts[key] = counts.value(key) + 1;
            casings[key][t] = casings[key].value(t) + 1;
        }
    }
    for (auto it = casings.constBegin(); it != casings.constEnd(); ++it) {
        QString best;
        int bestCount = -1;
        for (auto c = it.value().constBegin(); c != it.value().constEnd();
             ++c) {
            if (c.value() > bestCount
                || (c.value() == bestCount && c.key() < best)) {
                best = c.key();
                bestCount = c.value();
            }
        }
        names << best;
    }
    // Backend batch1088: reading order, not codepoint order.
    // compare(CaseInsensitive) put every accented tag
    // (Álvarez, Émile, Åsa, Øyvind) after "zebra" in the
    // sidebar and numbered tags read studio10 before
    // studio2. Collate in the user's locale with numeric
    // runs by value (Contacts 968 / People 978 / Font Book
    // 988 pattern); a C/POSIX locale has no collation rules
    // (Qt falls back to codepoints, numeric mode included),
    // so fall back to en_US there. Exact-string tie-break
    // keeps the order deterministic.
    QLocale locale = QLocale::system();
    if (locale.language() == QLocale::C)
        locale = QLocale(QStringLiteral("en_US"));
    QCollator collator(locale);
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(names.begin(), names.end(),
              [&collator](const QString& a, const QString& b) {
                  const int byName = collator.compare(a, b);
                  return byName != 0 ? byName < 0 : a < b;
              });
    QVariantList out;
    for (const QString& t : names)
        out << QVariantMap{
            {QStringLiteral("name"), t},
            {QStringLiteral("count"), counts.value(t.toLower())},
            {QStringLiteral("color"), tagColor(t)},
            {QStringLiteral("colorName"), tagColorName(t)}};
    return out;
}
QVariantList NotesBackend::tagPalette() const {
    QVariantList out;
    for (const auto& pair : tagPalettePairs())
        out << QVariantMap{{QStringLiteral("name"), pair.first},
                           {QStringLiteral("hex"), pair.second}};
    return out;
}
QString NotesBackend::tagColorName(const QString& name) const {
    const QString clean = cleanTag(name);
    if (clean.isEmpty()) return QString();
    for (const QVariant& e : m_tagColors) {
        const QVariantMap em = e.toMap();
        if (em.value(QStringLiteral("tag")).toString().compare(
                clean, Qt::CaseInsensitive) == 0)
            return em.value(QStringLiteral("color")).toString();
    }
    return QString();
}
QString NotesBackend::tagColor(const QString& name) const {
    return tagColorHex(tagColorName(name));
}
QVariantMap NotesBackend::setTagColor(const QString& name,
                                      const QString& color) {
    const QString clean = cleanTag(name);
    if (clean.isEmpty())
        return errResult(QStringLiteral("That tag is not valid."));
    const QString raw = color.trimmed();
    const QString colorName = cleanTagColor(raw);
    if (!raw.isEmpty() && colorName.isEmpty()
        && raw.compare(QStringLiteral("none"), Qt::CaseInsensitive) != 0)
        return errResult(QStringLiteral(
            "Tag colours are red, orange, yellow, green, blue, "
            "purple, pink or gray."));
    bool exists = false;
    for (const QVariant& v : m_notes)
        exists = exists || hasTag(v.toMap(), clean);
    if (!exists)
        return errResult(
            QStringLiteral("No note has the tag #%1.").arg(clean));
    storeTagColor(clean, colorName);
    if (!colorName.isEmpty() && tagColorName(clean) != colorName)
        return errResult(QStringLiteral(
            "There are already %1 tag colours; clear one first.")
                             .arg(kMaxTagColors));
    QVariantMap r = okResult();
    r[QStringLiteral("color")] = tagColorHex(colorName);
    r[QStringLiteral("colorName")] = colorName;
    return r;
}
int NotesBackend::tagCount(const QString& name) const {
    const QString clean = cleanTag(name);
    if (clean.isEmpty()) return 0;
    int n = 0;
    for (const QVariant& v : m_notes) {
        const QVariantMap m = v.toMap();
        if (!m.value(QStringLiteral("deleted")).toBool() && hasTag(m, clean))
            ++n;
    }
    return n;
}
QVariantMap NotesBackend::addTag(const QString& id, const QString& tag) {
    const QString clean = cleanTag(tag);
    if (clean.isEmpty())
        return errResult(QStringLiteral(
            "Tags are one word: letters, numbers, - or _, up to 40 characters."));
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != id) continue;
        QStringList tags = noteTags(m);
        for (const QString& t : tags)
            if (t.compare(clean, Qt::CaseInsensitive) == 0) {
                QVariantMap r = okResult(); // already there: no-op
                r[QStringLiteral("tag")] = t;
                return r;
            }
        if (tags.size() >= kMaxTagsPerNote)
            return errResult(QStringLiteral(
                "A note can have at most %1 tags.").arg(kMaxTagsPerNote));
        tags << clean;
        m[QStringLiteral("tags")] = tagsVariant(tags);
        v = m;
        persist();
        QVariantMap r = okResult();
        r[QStringLiteral("tag")] = clean;
        return r;
    }
    return errResult(QStringLiteral("That note no longer exists."));
}
QVariantMap NotesBackend::removeTag(const QString& id, const QString& tag) {
    const QString clean = cleanTag(tag);
    if (clean.isEmpty()) return errResult(QStringLiteral("That tag is not valid."));
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != id) continue;
        QStringList tags = noteTags(m);
        const int before = tags.size();
        tags.erase(std::remove_if(tags.begin(), tags.end(),
            [&clean](const QString& t) {
                return t.compare(clean, Qt::CaseInsensitive) == 0; }),
            tags.end());
        if (tags.size() == before) return okResult(); // was not there
        m[QStringLiteral("tags")] = tagsVariant(tags);
        v = m;
        persist();
        return okResult();
    }
    return errResult(QStringLiteral("That note no longer exists."));
}
QVariantMap NotesBackend::renameTag(const QString& oldName,
                                    const QString& newName) {
    const QString from = cleanTag(oldName);
    const QString to = cleanTag(newName);
    if (from.isEmpty() || to.isEmpty())
        return errResult(QStringLiteral(
            "Tags are one word: letters, numbers, - or _, up to 40 characters."));
    int changed = 0; bool anyChanged = false;
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (!hasTag(m, from)) continue;
        anyChanged = true;
        // Rebuild through noteTags' dedupe: renaming onto a tag the
        // note already carries merges instead of duplicating.
        QStringList tags;
        for (const QString& t : noteTags(m))
            tags << (t.compare(from, Qt::CaseInsensitive) == 0 ? to : t);
        QVariantMap probe;
        probe[QStringLiteral("tags")] = tagsVariant(tags);
        m[QStringLiteral("tags")] = tagsVariant(noteTags(probe));
        v = m;
        if (!m.value(QStringLiteral("deleted")).toBool()) ++changed;
    }
    if (!anyChanged)
        return errResult(QStringLiteral("No note has the tag #%1.").arg(from));
    persist();
    // The colour follows the tag: merging onto an already-coloured
    // tag keeps the target's colour, otherwise the source colour
    // moves. The source entry is cleared (not dropped) so the move
    // propagates through folder sync instead of resurrecting.
    if (from.compare(to, Qt::CaseInsensitive) != 0) {
        const QString sourceColor = tagColorName(from);
        const QString targetColor = tagColorName(to);
        storeTagColor(from, QString());
        if (!sourceColor.isEmpty() && targetColor.isEmpty())
            storeTagColor(to, sourceColor);
    } else if (!tagColorName(from).isEmpty()) {
        storeTagColor(to, tagColorName(from)); // casing-only rename
    }
    rewriteSmartCriteria(QStringLiteral("tag"), from, to);
    QVariantMap r = okResult();
    r[QStringLiteral("count")] = changed;
    r[QStringLiteral("tag")] = to;
    return r;
}
QVariantMap NotesBackend::deleteTag(const QString& name) {
    const QString clean = cleanTag(name);
    if (clean.isEmpty()) return errResult(QStringLiteral("That tag is not valid."));
    int changed = 0; bool anyChanged = false;
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (!hasTag(m, clean)) continue;
        anyChanged = true;
        QStringList tags = noteTags(m);
        tags.erase(std::remove_if(tags.begin(), tags.end(),
            [&clean](const QString& t) {
                return t.compare(clean, Qt::CaseInsensitive) == 0; }),
            tags.end());
        m[QStringLiteral("tags")] = tagsVariant(tags);
        v = m;
        if (!m.value(QStringLiteral("deleted")).toBool()) ++changed;
    }
    if (!anyChanged)
        return errResult(QStringLiteral("No note has the tag #%1.").arg(clean));
    persist();
    // Deleting the tag clears its colour too (kept as a cleared
    // entry so folder sync propagates the clear).
    if (!tagColorName(clean).isEmpty())
        storeTagColor(clean, QString());
    rewriteSmartCriteria(QStringLiteral("tag"), clean, QString());
    QVariantMap r = okResult();
    r[QStringLiteral("count")] = changed;
    return r;
}
// ---- smart folders --------------------------------------------------------
// batch453: a smart-folder name/query is sidebar display text;
// bidi overrides/isolates and C0/C1 controls in a drifted or
// synced entry spoof what the rule appears to match. Reject
// the entry, never strip-and-keep a rewritten rule.
static bool hasSpoofingChars(const QString& s) {
    for (const QChar c : s) {
        const ushort u = c.unicode();
        if (u < 0x20 || (u >= 0x7F && u <= 0x9F)
            || (u >= 0x202A && u <= 0x202E)
            || (u >= 0x2066 && u <= 0x2069)
            || u == 0x200E || u == 0x200F || u == 0x061C
            || u == 0xFEFF)
            return true;
    }
    return false;
}
QVariantMap NotesBackend::cleanSmartFolder(const QVariantMap& in,
                                           QString* error,
                                           bool lenient) const {
    const auto fail = [&](const QString& e) {
        if (error) *error = e;
        return QVariantMap{};
    };
    // batch453: strict field types -- string "7" / "false" or
    // a numeric name coerced through toInt()/toBool()/
    // toString() invented criteria the file never stated.
    for (const char* key : {"id", "name", "query", "tag",
                            "folder", "tagColor", "created",
                            "updated"})
        if (in.contains(QLatin1String(key))
            && in.value(QLatin1String(key)).typeId()
                   != QMetaType::QString)
            return fail(QStringLiteral(
                "That smart folder entry is not readable."));
    for (const char* key : {"pinnedOnly", "hasAttachments"})
        if (in.contains(QLatin1String(key))
            && in.value(QLatin1String(key)).typeId()
                   != QMetaType::Bool)
            return fail(QStringLiteral(
                "That smart folder entry is not readable."));
    if (in.contains(QStringLiteral("modifiedWithinDays"))) {
        const QVariant daysVar =
            in.value(QStringLiteral("modifiedWithinDays"));
        const int daysType = daysVar.typeId();
        bool integral = daysType == QMetaType::Int
            || daysType == QMetaType::UInt
            || daysType == QMetaType::LongLong
            || daysType == QMetaType::ULongLong
            || daysType == QMetaType::Double
            || daysType == QMetaType::Float;
        const double daysNum =
            integral ? daysVar.toDouble() : 0.0;
        if (!integral || daysNum != int(daysNum))
            return fail(QStringLiteral(
                "Modified-within must be any time, 1, 7, 30, 90 or 365 days."));
    }
    const QString id =
        in.value(QStringLiteral("id")).toString().trimmed();
    static const QRegularExpression idRe(
        QStringLiteral("^[A-Za-z0-9][A-Za-z0-9-]{0,63}$"));
    if (!idRe.match(id).hasMatch())
        return fail(QStringLiteral(
            "That smart folder entry is not readable."));
    for (const char* key : {"created", "updated"}) {
        const QString stamp =
            in.value(QLatin1String(key)).toString();
        if (!stamp.isEmpty() && !validSyncTime(stamp))
            return fail(QStringLiteral(
                "That smart folder entry is not readable."));
    }
    const QString name = in.value(QStringLiteral("name")).toString().trimmed();
    if (hasSpoofingChars(name)
        || hasSpoofingChars(
               in.value(QStringLiteral("query")).toString()))
        return fail(QStringLiteral(
            "That smart folder name cannot be used."));
    if (name.isEmpty() || name.size() > 60)
        return fail(QStringLiteral(
            "A smart folder name is 1 to 60 characters."));
    if (isPseudo(name) || name.startsWith(QStringLiteral("tag:"))
        || name.startsWith(QStringLiteral("smart:")))
        return fail(QStringLiteral("That smart folder name cannot be used."));
    const QString query =
        in.value(QStringLiteral("query")).toString().trimmed();
    if (query.size() > 200)
        return fail(QStringLiteral("That search text is too long."));
    const QString rawTag =
        in.value(QStringLiteral("tag")).toString().trimmed();
    const QString tag = rawTag.isEmpty() ? QString() : cleanTag(rawTag);
    if (!rawTag.isEmpty() && tag.isEmpty())
        return fail(QStringLiteral(
            "Tags are one word: letters, numbers, - or _, up to 40 characters."));
    QString folder = in.value(QStringLiteral("folder")).toString().trimmed();
    if (!folder.isEmpty()) {
        QString canonical;
        for (const QString& f : m_folders)
            if (f.compare(folder, Qt::CaseInsensitive) == 0) canonical = f;
        if (canonical.isEmpty()) {
            if (!lenient)
                return fail(QStringLiteral(
                    "The folder “%1” does not exist.").arg(folder));
            // A criterion pointing at a folder's old name follows
            // its rename record; a deleted/vanished folder clears,
            // never dangles.
            const QString resolved =
                folderCanonical(resolveFolderName(folder));
            folder = resolved == kHome ? QString() : resolved;
        } else {
            folder = canonical;
        }
    }
    // Tag-colour rule: "" = any, "any" = has a coloured tag, else a
    // palette name. Unknown names are refused (or, lenient load/sync,
    // cleared like a vanished folder -- never guessed at).
    const QString rawTagColor =
        in.value(QStringLiteral("tagColor")).toString().trimmed().toLower();
    QString tagColor;
    if (rawTagColor == QStringLiteral("any"))
        tagColor = rawTagColor;
    else if (!rawTagColor.isEmpty()) {
        tagColor = cleanTagColor(rawTagColor);
        if (tagColor.isEmpty() && !lenient)
            return fail(QStringLiteral(
                "Tag colour must be a palette colour or any colour."));
    }
    const int days = in.value(QStringLiteral("modifiedWithinDays")).toInt();
    if (days != 0 && days != 1 && days != 7 && days != 30 && days != 90
        && days != 365)
        return fail(QStringLiteral(
            "Modified-within must be any time, 1, 7, 30, 90 or 365 days."));
    QVariantMap sf{
        {QStringLiteral("id"), id},
        {QStringLiteral("name"), name},
        {QStringLiteral("query"), query},
        {QStringLiteral("tag"), tag},
        {QStringLiteral("folder"), folder},
        {QStringLiteral("pinnedOnly"),
         in.value(QStringLiteral("pinnedOnly")).toBool()},
        {QStringLiteral("hasAttachments"),
         in.value(QStringLiteral("hasAttachments")).toBool()},
        {QStringLiteral("tagColor"), tagColor},
        {QStringLiteral("modifiedWithinDays"), days},
        {QStringLiteral("created"),
         in.value(QStringLiteral("created")).toString()},
        {QStringLiteral("updated"),
         in.value(QStringLiteral("updated")).toString()}};
    if (!hasSmartCriteria(sf))
        return fail(QStringLiteral(
            "Choose at least one rule for this smart folder."));
    if (error) error->clear();
    return sf;
}
QVariantMap NotesBackend::smartFolderById(const QString& id) const {
    if (id.isEmpty()) return {};
    for (const QVariant& v : m_smartFolders)
        if (v.toMap().value(QStringLiteral("id")).toString() == id)
            return v.toMap();
    return {};
}
// Backend batch929: search matched the whole query as one
// substring of one field, case-insensitively only -- "cafe" never
// found "Café", "budget report" (title + body) found nothing.
// Fold case + Latin diacritics (combining marks after Latin bases
// only, so Hindi/Thai marks survive) and require every query word
// to match some visible field, in any order.
static QString noteSearchKey(const QString& in) {
    const QString decomposed =
        in.toCaseFolded().normalized(QString::NormalizationForm_D);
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
            if (!latinBase) out += c;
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
bool NotesBackend::matchesQuery(const QVariantMap& stored,
                                const QString& q) const {
    const QStringList tokens = noteSearchKey(q).split(
        QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    if (tokens.isEmpty()) return q.trimmed().isEmpty();
    // Match against the effective (visible) content only: a locked
    // note that is not session-unlocked matches on title/tags alone
    // -- its body and attachment names are ciphertext, not searchable.
    const QVariantMap eff = enriched(stored);
    QStringList fields{
        noteSearchKey(eff.value(QStringLiteral("title")).toString()),
        noteSearchKey(plainText(
            eff.value(QStringLiteral("body")).toString()))};
    for (const QVariant& av :
         eff.value(QStringLiteral("attachments")).toList())
        fields << noteSearchKey(
            av.toMap().value(QStringLiteral("name")).toString());
    QStringList tags;
    for (const QString& t : noteTags(stored)) tags << noteSearchKey(t);
    for (const QString& token : tokens) {
        bool hit = false;
        for (const QString& f : fields)
            if (f.contains(token)) { hit = true; break; }
        if (!hit) {
            // "#work" and "work" both find the #work tag.
            const QString qTag = token.startsWith(QLatin1Char('#'))
                ? token.mid(1) : token;
            if (!qTag.isEmpty())
                for (const QString& t : tags)
                    if (t.contains(qTag)) { hit = true; break; }
        }
        if (!hit) return false;
    }
    return true;
}
bool NotesBackend::matchesSmartFolder(const QVariantMap& sf,
                                      const QVariantMap& stored) const {
    if (stored.value(QStringLiteral("deleted")).toBool()) return false;
    const QString folder = sf.value(QStringLiteral("folder")).toString();
    if (!folder.isEmpty()
        && stored.value(QStringLiteral("folder")).toString() != folder)
        return false;
    const QString tag = sf.value(QStringLiteral("tag")).toString();
    if (!tag.isEmpty() && !hasTag(stored, tag)) return false;
    if (sf.value(QStringLiteral("pinnedOnly")).toBool()
        && !stored.value(QStringLiteral("pinned")).toBool())
        return false;
    if (sf.value(QStringLiteral("hasAttachments")).toBool()
        && enriched(stored).value(QStringLiteral("attachments"))
               .toList().isEmpty())
        return false; // locked-and-shut: attachments are ciphertext
    // Tag colours are visible metadata (like tags), so a locked-and-
    // shut note matches this rule on its tags alone.
    const QString wantColor =
        sf.value(QStringLiteral("tagColor")).toString();
    if (!wantColor.isEmpty()) {
        bool coloured = false;
        for (const QString& t : noteTags(stored)) {
            const QString c = tagColorName(t);
            if (!c.isEmpty()
                && (wantColor == QStringLiteral("any") || c == wantColor))
                coloured = true;
        }
        if (!coloured) return false;
    }
    const int days = sf.value(QStringLiteral("modifiedWithinDays")).toInt();
    if (days > 0) {
        const QDateTime updated = QDateTime::fromString(
            stored.value(QStringLiteral("updated")).toString(),
            Qt::ISODateWithMs);
        if (!updated.isValid()
            || updated < QDateTime::currentDateTime().addDays(-days))
            return false;
    }
    return matchesQuery(stored,
                        sf.value(QStringLiteral("query")).toString());
}
QVariantList NotesBackend::smartFolders() const {
    QVariantList out;
    for (const QVariant& v : m_smartFolders) {
        QVariantMap sf = v.toMap();
        sf[QStringLiteral("count")] =
            smartFolderCount(sf.value(QStringLiteral("id")).toString());
        out << sf;
    }
    return out;
}
int NotesBackend::smartFolderCount(const QString& id) const {
    const QVariantMap sf = smartFolderById(id);
    if (sf.isEmpty()) return 0;
    int n = 0;
    for (const QVariant& v : m_notes)
        if (matchesSmartFolder(sf, v.toMap())) ++n;
    return n;
}
QString NotesBackend::describeSmartFolder(const QString& id) const {
    const QVariantMap sf = smartFolderById(id);
    if (sf.isEmpty()) return QString();
    QStringList parts;
    const QString query = sf.value(QStringLiteral("query")).toString();
    if (!query.isEmpty())
        parts << QStringLiteral("contains “%1”").arg(query);
    const QString tag = sf.value(QStringLiteral("tag")).toString();
    if (!tag.isEmpty()) parts << QStringLiteral("#%1").arg(tag);
    const QString folder = sf.value(QStringLiteral("folder")).toString();
    if (!folder.isEmpty())
        parts << QStringLiteral("in %1").arg(folder);
    if (sf.value(QStringLiteral("pinnedOnly")).toBool())
        parts << QStringLiteral("pinned");
    if (sf.value(QStringLiteral("hasAttachments")).toBool())
        parts << QStringLiteral("with attachments");
    const QString tagColor =
        sf.value(QStringLiteral("tagColor")).toString();
    if (tagColor == QStringLiteral("any"))
        parts << QStringLiteral("with a coloured tag");
    else if (!tagColor.isEmpty())
        parts << QStringLiteral("with a %1 tag").arg(tagColor);
    const int days = sf.value(QStringLiteral("modifiedWithinDays")).toInt();
    if (days == 1) parts << QStringLiteral("edited today");
    else if (days > 0)
        parts << QStringLiteral("edited in the last %1 days").arg(days);
    return parts.join(QStringLiteral(" · "));
}
QVariantMap NotesBackend::createSmartFolder(const QString& name,
                                            const QVariantMap& criteria) {
    QVariantMap in = criteria;
    in[QStringLiteral("name")] = name;
    in[QStringLiteral("id")] = newId();
    in[QStringLiteral("created")] = nowIso();
    in[QStringLiteral("updated")] = nowIso();
    QString error;
    const QVariantMap sf = cleanSmartFolder(in, &error, false);
    if (sf.isEmpty()) return errResult(error);
    for (const QVariant& v : m_smartFolders)
        if (v.toMap().value(QStringLiteral("name")).toString().compare(
                sf.value(QStringLiteral("name")).toString(),
                Qt::CaseInsensitive) == 0)
            return errResult(QStringLiteral(
                "A smart folder with that name already exists."));
    if (m_smartFolders.size() >= kMaxSmartFolders)
        return errResult(QStringLiteral(
            "There are already %1 smart folders; delete one first.")
                             .arg(kMaxSmartFolders));
    m_smartFolders << sf;
    persistSmartFolders();
    if (!m_error.isEmpty()) return errResult(m_error);
    QVariantMap r = okResult();
    r[QStringLiteral("id")] = sf.value(QStringLiteral("id"));
    return r;
}
QVariantMap NotesBackend::updateSmartFolder(const QString& id,
                                            const QString& name,
                                            const QVariantMap& criteria) {
    for (QVariant& v : m_smartFolders) {
        const QVariantMap old = v.toMap();
        if (old.value(QStringLiteral("id")).toString() != id) continue;
        QVariantMap in = criteria;
        in[QStringLiteral("name")] = name;
        in[QStringLiteral("id")] = id;
        in[QStringLiteral("created")] =
            old.value(QStringLiteral("created"));
        in[QStringLiteral("updated")] = nowIso();
        QString error;
        const QVariantMap sf = cleanSmartFolder(in, &error, false);
        if (sf.isEmpty()) return errResult(error);
        for (const QVariant& e : m_smartFolders) {
            const QVariantMap em = e.toMap();
            if (em.value(QStringLiteral("id")).toString() != id
                && em.value(QStringLiteral("name")).toString().compare(
                       sf.value(QStringLiteral("name")).toString(),
                       Qt::CaseInsensitive) == 0)
                return errResult(QStringLiteral(
                    "A smart folder with that name already exists."));
        }
        v = sf;
        // A live edit supersedes any deletion marker for this id
        // (there should be none while it exists locally, but a
        // hand-merged sync state must not delete it next sync).
        if (m_smartTombstones.remove(id) > 0) saveSyncState();
        persistSmartFolders();
        return m_error.isEmpty() ? okResult() : errResult(m_error);
    }
    return errResult(QStringLiteral("That smart folder no longer exists."));
}
QVariantMap NotesBackend::deleteSmartFolder(const QString& id) {
    const int before = m_smartFolders.size();
    m_smartFolders.erase(
        std::remove_if(m_smartFolders.begin(), m_smartFolders.end(),
            [&id](const QVariant& v) {
                return v.toMap().value(QStringLiteral("id")).toString()
                    == id; }),
        m_smartFolders.end());
    if (m_smartFolders.size() == before)
        return errResult(
            QStringLiteral("That smart folder no longer exists."));
    // Recorded even with sync off, like a note purge tombstone:
    // if sync is set up later the deletion still propagates
    // instead of the folder resurrecting from another device.
    recordSmartFolderTombstone(id);
    persistSmartFolders();
    return m_error.isEmpty() ? okResult() : errResult(m_error);
}
void NotesBackend::rewriteSmartCriteria(const QString& key,
                                        const QString& from,
                                        const QString& to) {
    bool changed = false;
    QVariantList kept;
    for (const QVariant& v : m_smartFolders) {
        QVariantMap sf = v.toMap();
        if (sf.value(key).toString().compare(from, Qt::CaseInsensitive)
            == 0) {
            sf[key] = to;
            sf[QStringLiteral("updated")] = nowIso();
            changed = true;
            // Left with no rules it would match everything: remove
            // it instead of silently widening a saved search. The
            // removal is a deletion like any other, so it gets a
            // tombstone and propagates through folder sync.
            if (!hasSmartCriteria(sf)) {
                recordSmartFolderTombstone(
                    sf.value(QStringLiteral("id")).toString());
                continue;
            }
        }
        kept << sf;
    }
    if (!changed) return;
    m_smartFolders = kept;
    persistSmartFolders();
}
QVariantList NotesBackend::search(const QString& query, const QString& folder) const {
    const QString q = query.trimmed();
    const QString tag = tagFolderName(folder);
    const QVariantMap sf = smartFolderById(smartFolderId(folder));
    const bool smartView = folder.startsWith(QStringLiteral("smart:"));
    QVariantList out;
    if (smartView && sf.isEmpty()) return out; // deleted smart folder
    for (const QVariant& v : m_notes) {
        const QVariantMap m = v.toMap();
        const bool deleted = m.value(QStringLiteral("deleted")).toBool();
        if (folder == QStringLiteral("Recently Deleted")) { if (!deleted) continue; }
        else if (deleted) continue;
        else if (smartView) {
            if (!matchesSmartFolder(sf, m)) continue;
        } else if (!tag.isEmpty()) {
            if (!hasTag(m, tag)) continue;
        } else if (folder == QStringLiteral("Pinned")) {
            if (!m.value(QStringLiteral("pinned")).toBool()) continue;
        } else if (folder != QStringLiteral("All Notes")
                   && m.value(QStringLiteral("folder")).toString() != folder) continue;
        if (!matchesQuery(m, q)) continue;
        out << enriched(m);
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
    if (info.size() > kMaxAttachmentBytes) return {{QStringLiteral("ok"), false},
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
            if (!ensureSessionTempDir(id)) return errResult(
                QStringLiteral("Could not create a private temporary "
                               "folder for the attachment."));
            const QString tmp = sessionTempDir(id) + QLatin1Char('/')
                + attachmentFileName(aid, info.fileName());
            const QString enc = attachmentDir(id) + QLatin1Char('/') + aid
                + QStringLiteral(".enc");
            if (!copyFileNoFollow(src, tmp) || !encryptFileTo(sit->key, tmp, enc)) {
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
        const QString dst = attachmentDir(id) + QLatin1Char('/')
            + attachmentFileName(aid, info.fileName());
        if (!copyFileNoFollow(src, dst)) return {{QStringLiteral("ok"), false},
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
                        + safeStoredFileName(
                            a.value(QStringLiteral("enc")).toString()));
                    const QString sessionDir = sessionTempDir(id);
                    if (!sessionDir.isEmpty())
                        QFile::remove(sessionDir + QLatin1Char('/')
                            + attachmentFileName(
                                  attachmentId,
                                  a.value(QStringLiteral("name"))
                                      .toString()));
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
            const QString encName = sessionComponent(
                    a.value(QStringLiteral("id")).toString())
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
        // Decrypted copies for the still-open session, in the
        // private mkdtemp session dir (0700, symlink-refusing).
        const bool sessionDirOk = ensureSessionTempDir(id);
        QString warning;
        for (const QVariant& av : payloadAtts) {
            const QVariantMap a = av.toMap();
            if (!sessionDirOk || !decryptFileTo(key,
                    attachmentDir(id) + QLatin1Char('/')
                        + safeStoredFileName(
                            a.value(QStringLiteral("enc")).toString()),
                    sessionTempDir(id) + QLatin1Char('/')
                        + attachmentFileName(
                              a.value(QStringLiteral("id")).toString(),
                              a.value(QStringLiteral("name")).toString())))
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
        const bool sessionDirOk = ensureSessionTempDir(id);
        QString warning;
        for (const QVariant& av : session.attachments) {
            const QVariantMap a = av.toMap();
            if (!sessionDirOk || !decryptFileTo(key,
                    attachmentDir(id) + QLatin1Char('/')
                        + safeStoredFileName(
                            a.value(QStringLiteral("enc")).toString()),
                    sessionTempDir(id) + QLatin1Char('/')
                        + attachmentFileName(
                              a.value(QStringLiteral("id")).toString(),
                              a.value(QStringLiteral("name")).toString())))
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
                + attachmentFileName(
                      a.value(QStringLiteral("id")).toString(),
                      a.value(QStringLiteral("name")).toString());
            if (!decryptFileTo(key,
                    attachmentDir(id) + QLatin1Char('/')
                        + safeStoredFileName(
                            a.value(QStringLiteral("enc")).toString()), dst)) {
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
                + safeStoredFileName(
                    av.toMap().value(QStringLiteral("enc")).toString()));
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
                + safeStoredFileName(
                    av.toMap().value(QStringLiteral("enc")).toString());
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
bool writePdf(const QString& path, const QString& title,
              const QString& html, bool exclusive = false) {
    if (exclusive) {
        // Share PDF in a fresh mkdtemp dir: create O_EXCL|0600
        // first so a planted symlink at the predictable name is
        // refused, never written through. (User-chosen export
        // paths keep overwrite semantics.)
        const int fd = ::open(QFile::encodeName(path).constData(),
                              O_WRONLY | O_CREAT | O_EXCL
                                  | O_NOFOLLOW | O_CLOEXEC,
                              0600);
        if (fd < 0) return false;
        ::close(fd);
    }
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
// xdg-email is never PATH-resolved (backend batch53): it is
// handed the note PDF path + subject, so a ~/.local/bin shadow
// first on PATH could run instead, keep the PDF and fake a
// successful share. Trusted system dirs only; a temp-dir fake
// is accepted ONLY under explicit GLASS_NOTES_TEST_HARNESS=1
// (harnesses cannot write /usr/bin); a home shadow never is.
// Absent from trusted dirs = honest unavailable, PDF path kept.
QString trustedXdgTool(const QString& name) {
    if (qEnvironmentVariable("GLASS_NOTES_TEST_HARNESS")
        == QStringLiteral("1")) {
        const QString found =
            QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) {
            const QString canon = QFileInfo(found).canonicalFilePath();
            if (canon.startsWith(QStringLiteral("/tmp/"))
                || canon.startsWith(QStringLiteral("/var/tmp/"))
                || canon.startsWith(QStringLiteral("/dev/shm/")))
                return canon;
        }
    }
    for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                          "/usr/sbin", "/usr/bin", "/sbin", "/bin"}) {
        const QString cand = QLatin1String(d)
            + QLatin1Char('/') + name;
        if (QFileInfo(cand).isExecutable()) return cand;
    }
    return QString();
}
QString trustedXdgEmail() {
    return trustedXdgTool(QStringLiteral("xdg-email"));
}
QProcessEnvironment scrubbedMailEnv() {
    QProcessEnvironment env =
        QProcessEnvironment::systemEnvironment();
    for (const QString& key : env.keys())
        if (key.startsWith(QStringLiteral("LD_"))
            || key.startsWith(QStringLiteral("DYLD_")))
            env.remove(key);
    for (const char* key : {"BASH_ENV", "ENV", "SHELLOPTS",
                            "BASHOPTS", "IFS", "CDPATH",
                            "PYTHONPATH", "PYTHONHOME",
                            "PYTHONSTARTUP", "PERL5LIB",
                            "PERL5OPT", "RUBYLIB", "RUBYOPT",
                            "NODE_OPTIONS", "GIT_SSH",
                            "GIT_SSH_COMMAND", "SUDO_ASKPASS",
                            "SSH_ASKPASS",
                            "QT_PLUGIN_PATH", "QML_IMPORT_PATH",
                            "QML2_IMPORT_PATH",
                            "QT_QPA_PLATFORM_PLUGIN_PATH",
                            "GLIBC_TUNABLES",
                            "OPENSSL_CONF", "OPENSSL_MODULES",
                            "OPENSSL_ENGINES", "GIO_EXTRA_MODULES",
                            "GTK_MODULES", "GTK_PATH",
                            "GST_PLUGIN_PATH", "GST_PLUGIN_SYSTEM_PATH",
                            "SPA_PLUGIN_DIR", "ALSA_PLUGIN_DIR",
                            "GCONV_PATH", "LOCPATH",
                            "LIBGL_DRIVERS_PATH", "VK_ICD_FILENAMES",
                            "VK_LAYER_PATH",
                            "GLIBC_TUNABLES", "FONTCONFIG_FILE",
                            "FONTCONFIG_PATH", "SSL_CERT_FILE",
                            "SSL_CERT_DIR"})
        env.remove(QLatin1String(key));
    env.insert(QStringLiteral("PATH"), QStringLiteral(
        "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:"
        "/sbin:/bin"));
    return env;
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
    // Tags ride along in text exports as a hashtag line under the
    // title (the PDF keeps the note body only, as before).
    QStringList hashTags;
    for (const QString& t : noteTags(n)) hashTags << QLatin1Char('#') + t;
    const QString tagLine = hashTags.join(QLatin1Char(' '));
    bool ok = false;
    if (ext == QStringLiteral("pdf")) {
        ok = writePdf(path, title, bodyHtml(n));
    } else if (ext == QStringLiteral("md")) {
        QTextDocument doc;
        const QString body = n.value(QStringLiteral("body")).toString();
        if (body.contains(QLatin1Char('<'))) doc.setHtml(body);
        else doc.setPlainText(body);
        ok = writeTextFile(path, QStringLiteral("# %1\n\n%2%3\n")
            .arg(title,
                 tagLine.isEmpty() ? QString() : tagLine + QStringLiteral("\n\n"),
                 doc.toMarkdown().trimmed()));
    } else {
        const QString plain = plainText(n.value(QStringLiteral("body")).toString());
        QString text = title + QLatin1Char('\n');
        if (!tagLine.isEmpty()) text += QLatin1Char('\n') + tagLine + QLatin1Char('\n');
        if (!plain.trimmed().isEmpty())
            text += QLatin1Char('\n') + plain.trimmed() + QLatin1Char('\n');
        ok = writeTextFile(path, text);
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
    // Batch65: openUrl handed the mailto (note subject+body) to
    // the user's chosen mail handler with the full inherited
    // env (LD_PRELOAD/BASH_ENV, shadow-first PATH). Trusted
    // xdg-open resolves the same mimeapps mailto handler and
    // spawns it scrubbed, like emailNotePdf's xdg-email above;
    // absent/unstartable (xdg-utils is a declared dependency)
    // is the honest error, never an env-inheriting fallback.
    const QString exe =
        trustedXdgTool(QStringLiteral("xdg-open"));
    QProcess proc;
    proc.setProgram(exe);
    proc.setArguments({url.toString(QUrl::FullyEncoded)});
    proc.setProcessEnvironment(scrubbedMailEnv());
    if (exe.isEmpty() || !proc.startDetached())
        return errResult(QStringLiteral(
            "No mail app answered. Copy the note or export it instead."));
    return okResult();
}

QVariantMap NotesBackend::emailNotePdf(const QString& id) {
    QString error;
    const QVariantMap n = shareableNote(*this, id, error);
    if (n.isEmpty()) return errResult(error);
    // Fresh mkdtemp dir per share: a predictable
    // /tmp/glass-notes-share could be pre-planted as a
    // symlink and the PDF written through it.
    const QString dir =
        makePrivateTempDir(QStringLiteral("glass-notes-share"));
    if (dir.isEmpty())
        return errResult(QStringLiteral(
            "Could not create a private temporary folder "
            "for the PDF."));
    const QString path = dir + QLatin1Char('/')
        + safeFileStem(n.value(QStringLiteral("title")).toString())
        + QStringLiteral(".pdf");
    if (!writePdf(path, noteTitle(n), bodyHtml(n), true))
        return errResult(QStringLiteral("Could not create the PDF."));
    // xdg-email is the freedesktop route to the default mail client
    // with an attachment; there is no system share sheet to call.
    // Trusted dirs + scrubbed env only (see trustedXdgEmail): the
    // child receives the note PDF, so a PATH shadow must never be
    // the thing that runs. Session env (display/bus) is kept so
    // the mail client opens in this session.
    const QString exe = trustedXdgEmail();
    if (exe.isEmpty())
        return errResult(QStringLiteral(
            "xdg-email is not installed, so no mail app could be "
            "started. The PDF is at %1.").arg(path));
    QProcess proc;
    proc.setProgram(exe);
    proc.setArguments({QStringLiteral("--attach"), path,
                       QStringLiteral("--subject"), noteTitle(n)});
    proc.setProcessEnvironment(scrubbedMailEnv());
    if (!proc.startDetached())
        return errResult(QStringLiteral(
            "xdg-email could not start a mail app. The PDF is at %1.").arg(path));
    QVariantMap r = okResult();
    r[QStringLiteral("path")] = path;
    return r;
}

QVariantMap NotesBackend::openAttachment(const QString& path) {
    if (path.trimmed().isEmpty())
        return errResult(QStringLiteral("That attachment has no file to open."));
    // Batch66: the chip used Qt.openUrlExternally("file://" +
    // path), so the user's chosen handler inherited
    // LD_PRELOAD/BASH_ENV and a shadow-first PATH (and spaces/#
    // in the name broke the hand-built URL). Trusted xdg-open
    // resolves the same mimeapps handler and spawns it
    // scrubbed, like mailNote above; absent/unstartable
    // (xdg-utils is a declared dependency) is the honest
    // error, never an env-inheriting fallback.
    const QString exe =
        trustedXdgTool(QStringLiteral("xdg-open"));
    QProcess proc;
    proc.setProgram(exe);
    proc.setArguments({QUrl::fromLocalFile(path)
                           .toString(QUrl::FullyEncoded)});
    proc.setProcessEnvironment(scrubbedMailEnv());
    if (exe.isEmpty() || !proc.startDetached())
        return errResult(QStringLiteral(
            "No app answered for that attachment."));
    return okResult();
}

// ---- folder sync --------------------------------------------------------
//
// Layout in the user-chosen folder:
//   notes/<id>.json          one stored note map per file
//   attachments/<id>/<file>  attachment files (.enc when locked)
//   folders.json             live folder names (strings) plus
//                            {name, updated} metadata, folder
//                            tombstones and rename records
//                            (union by name, newer wins)
//   smartfolders.json        smart folders (union by id, newer wins;
//                            {id, deleted:true, updated} tombstone
//                            entries propagate deletions)
//   tagcolors.json           tag colours (union by tag, newer wins;
//                            a cleared colour is an entry, so clears
//                            propagate instead of resurrecting)
//   tombstones/<id>.json     {id, deletedAt} permanent deletions
// The merge is three-way against m_syncBase (last-synced hash per
// note): only-local-changed pushes, only-remote-changed pulls, both
// changed preserves the remote version as a conflict-copy note before
// the local version takes the canonical file. A corrupt or invalid
// remote file is reported and left byte-for-byte untouched.
namespace {
// Canonical JSON for hashing: sorted keys, integral doubles printed
// as integers (a size stored as qint64 here parses back as double
// from JSON there; both must hash the same).
QString canonicalJson(const QVariant& v) {
    switch (v.typeId()) {
    case QMetaType::QVariantMap: {
        const QVariantMap m = v.toMap();
        QStringList keys = m.keys();
        keys.sort();
        QStringList parts;
        for (const QString& k : keys)
            parts << canonicalJson(k) + QLatin1Char(':')
                         + canonicalJson(m.value(k));
        return QLatin1Char('{') + parts.join(QLatin1Char(',')) + QLatin1Char('}');
    }
    case QMetaType::QVariantList: {
        QStringList parts;
        for (const QVariant& e : v.toList()) parts << canonicalJson(e);
        return QLatin1Char('[') + parts.join(QLatin1Char(',')) + QLatin1Char(']');
    }
    case QMetaType::QString: {
        const QByteArray raw = QJsonDocument(
            QJsonArray{v.toString()}).toJson(QJsonDocument::Compact);
        return QString::fromUtf8(raw.mid(1, raw.size() - 2));
    }
    case QMetaType::Bool:
        return v.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    case QMetaType::Double: {
        const double d = v.toDouble();
        if (d == qFloor(d) && qAbs(d) < 9.0e15)
            return QString::number(static_cast<qint64>(d));
        return QString::number(d, 'g', 17);
    }
    default:
        if (!v.isValid() || v.isNull()) return QStringLiteral("null");
        if (v.canConvert<qint64>()) return QString::number(v.toLongLong());
        return canonicalJson(v.toString());
    }
}
QString syncHash(const QVariantMap& m) {
    return QString::fromLatin1(QCryptographicHash::hash(
        canonicalJson(m).toUtf8(), QCryptographicHash::Sha256).toHex());
}
bool safeId(const QString& id) {
    static const QRegularExpression re(
        QStringLiteral("^[A-Za-z0-9][A-Za-z0-9-]{7,63}$"));
    return re.match(id).hasMatch();
}
// A bare file name, never a path: sync-folder content is untrusted
// input (another device, a shared folder), so "../" must not escape.
QString safeBaseName(const QString& name) {
    const QString base = QFileInfo(name).fileName().trimmed();
    if (base.isEmpty() || base == QStringLiteral(".")
        || base == QStringLiteral(".."))
        return QString();
    return base;
}
// batch721: sync-folder content is untrusted (another device /
// shared folder, and sync tools preserve symlinks). A planted
// symlink must never be followed: QSaveFile commit overwrites the
// link target, copy imports the target's contents (a later push
// would upload them), and prune/removeRecursively on a linked
// attachment dir deletes the target directory's files.
bool isSymlinkPath(const QString& path) {
    struct stat st {};
    return ::lstat(QFile::encodeName(path).constData(), &st) == 0
        && S_ISLNK(st.st_mode);
}
bool isRealDirPath(const QString& path) {
    struct stat st {};
    return ::lstat(QFile::encodeName(path).constData(), &st) == 0
        && S_ISDIR(st.st_mode);
}
bool atomicWriteFile(const QString& path, const QByteArray& data,
                     bool ownerOnly = false) {
    // Unlink a planted symlink itself; the target is never touched
    // and the sync file lands as a real file.
    if (isSymlinkPath(path) && !QFile::remove(path)) return false;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    if (f.write(data) != data.size() || !f.flush()) {
        f.cancelWriting(); return false;
    }
    // batch1185: owner-only from birth -- set 0600 on the open
    // temp, not only after commit (a loose window on the
    // renamed sync-state.json otherwise).
    if (ownerOnly)
        f.setPermissions(QFileDevice::ReadOwner
                         | QFileDevice::WriteOwner);
    if (!f.commit()) return false;
    if (ownerOnly)
        QFile::setPermissions(path, QFileDevice::ReadOwner
                                        | QFileDevice::WriteOwner);
    return true;
}
// Sync-folder content is untrusted: an attachment entry may be a
// symlink to a FIFO (open blocks sync forever), /dev/zero (copy
// never ends) or a file far past the 25 MB attachment cap. Only a
// regular file within the stored-attachment bound may be hashed
// or copied; anything else is a named problem, never opened.
bool syncAttachmentOk(const QString& path) {
    const QFileInfo info(path);
    return info.isFile() && info.size() <= kMaxStoredAttachmentBytes;
}
bool atomicCopyFile(const QString& src, const QString& dst) {
    if (isSymlinkPath(src)) return false; // never import a target
    if (isSymlinkPath(dst) && !QFile::remove(dst)) return false;
    if (!syncAttachmentOk(src)) return false;
    if (QFileInfo(src).canonicalFilePath()
        == QFileInfo(dst).canonicalFilePath()
        && QFileInfo::exists(dst))
        return true;
    QFile in(src);
    if (!in.open(QIODevice::ReadOnly)) return false;
    QSaveFile out(dst);
    if (!out.open(QIODevice::WriteOnly)) return false;
    char buf[65536];
    qint64 n;
    qint64 total = 0;
    while ((n = in.read(buf, sizeof(buf))) > 0) {
        total += n;
        if (total > kMaxStoredAttachmentBytes
            || out.write(buf, n) != n) {
            out.cancelWriting(); return false;
        }
    }
    if (n < 0) { out.cancelWriting(); return false; }
    return out.commit();
}
QString fileHash(const QString& path) {
    if (isSymlinkPath(path)) return QString();
    if (!syncAttachmentOk(path)) return QString();
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return QString();
    QCryptographicHash h(QCryptographicHash::Sha256);
    if (!h.addData(&f)) return QString();
    return QString::fromLatin1(h.result().toHex());
}
// The note as it travels: attachment paths are device-local and are
// replaced by bare file names; a locked note carries NO body and NO
// attachment metadata -- only its ciphertext lock map. Session
// plaintext is never consulted here, unlocked or not.
QVariantMap syncMapFor(const QVariantMap& stored) {
    QVariantMap m = stored;
    m.remove(QStringLiteral("preview"));
    m.remove(QStringLiteral("sessionUnlocked"));
    if (m.value(QStringLiteral("locked")).toBool()) {
        m.remove(QStringLiteral("body"));
        m.remove(QStringLiteral("attachments"));
        return m;
    }
    QVariantList atts;
    for (const QVariant& av : m.value(QStringLiteral("attachments")).toList()) {
        QVariantMap a = av.toMap();
        QString file = safeBaseName(a.value(QStringLiteral("path")).toString());
        if (file.isEmpty())
            file = a.value(QStringLiteral("id")).toString() + QLatin1Char('-')
                 + safeBaseName(a.value(QStringLiteral("name")).toString());
        a.remove(QStringLiteral("path"));
        a[QStringLiteral("file")] = file;
        atts << a;
    }
    if (m.contains(QStringLiteral("attachments")))
        m[QStringLiteral("attachments")] = atts;
    return m;
}
// Inverse of syncMapFor for an incoming remote map. Returns empty +
// error when the map is not safe/valid to import.
QVariantMap storedMapFor(const QVariantMap& remote, QString& error) {
    const QString id = remote.value(QStringLiteral("id")).toString();
    if (!safeId(id)) { error = QStringLiteral("bad note id"); return {}; }
    QVariantMap m = remote;
    // Tags travel as plain metadata (also on locked notes); a remote
    // writer's invalid/duplicate tags are dropped, never trusted.
    m[QStringLiteral("tags")] = tagsVariant(noteTags(m));
    const bool locked = m.value(QStringLiteral("locked")).toBool();
    if (locked) {
        // A locked note arriving with a plaintext body means a broken
        // or hostile writer; refuse it rather than import plaintext
        // under a lock flag.
        if (m.contains(QStringLiteral("body"))
            || m.contains(QStringLiteral("attachments"))) {
            error = QStringLiteral("locked note carries plaintext");
            return {};
        }
        if (!m.value(QStringLiteral("lock")).toMap()
                 .contains(QStringLiteral("data"))) {
            error = QStringLiteral("locked note has no ciphertext");
            return {};
        }
        return m;
    }
    m.remove(QStringLiteral("lock"));
    // Unlocked import is a load: body hashtags merge into tags the
    // same way (the merged tags push back on the next sync, like
    // any local change; no conflict -- the remote hash is the
    // merge base). Locked imports returned above, unextracted.
    m[QStringLiteral("tags")] = tagsVariant(mergeBodyTags(
        noteTags(m), plainTextOf(m.value(QStringLiteral("body")).toString())));
    QVariantList atts;
    for (const QVariant& av : m.value(QStringLiteral("attachments")).toList()) {
        QVariantMap a = av.toMap();
        const QString aid = a.value(QStringLiteral("id")).toString();
        QString file = safeBaseName(a.value(QStringLiteral("file")).toString());
        if (file.isEmpty())
            file = aid + QLatin1Char('-')
                 + safeBaseName(a.value(QStringLiteral("name")).toString());
        if (!safeId(aid) || file.isEmpty() || file == aid + QLatin1Char('-')) {
            error = QStringLiteral("bad attachment entry");
            return {};
        }
        a.remove(QStringLiteral("file"));
        a[QStringLiteral("name")] =
            safeBaseName(a.value(QStringLiteral("name")).toString());
        if (a.value(QStringLiteral("name")).toString().isEmpty())
            a[QStringLiteral("name")] = file;
        a[QStringLiteral("path")] =
            attachmentDir(id) + QLatin1Char('/') + file;
        atts << a;
    }
    if (m.contains(QStringLiteral("attachments")))
        m[QStringLiteral("attachments")] = atts;
    return m;
}
// Attachment file names (same basename on both sides) for a note.
// Unlocked: from metadata. Locked: the .enc files present in the
// given directory (metadata is inside the ciphertext).
QStringList attachmentFileNames(const QVariantMap& syncMap,
                                const QString& encDir) {
    QStringList names;
    if (syncMap.value(QStringLiteral("locked")).toBool()) {
        static const QRegularExpression encRe(
            QStringLiteral("^[A-Za-z0-9][A-Za-z0-9-]{7,63}\\.enc$"));
        for (const QString& f : QDir(encDir).entryList(
                 {QStringLiteral("*.enc")}, QDir::Files))
            if (encRe.match(f).hasMatch()) names << f;
        return names;
    }
    for (const QVariant& av : syncMap.value(QStringLiteral("attachments")).toList()) {
        const QString file =
            safeBaseName(av.toMap().value(QStringLiteral("file")).toString());
        if (!file.isEmpty() && !names.contains(file)) names << file;
    }
    return names;
}
// Copy attachment files srcDir -> dstDir. Missing source or a failed
// copy is a problem, never a silent skip. With overwrite=false an
// existing differing file is reported and left alone (attachment ids
// are write-once; a difference means corruption or a race).
bool copyAttachments(const QString& id, const QStringList& names,
                     const QString& srcDir, const QString& dstDir,
                     bool overwrite, QStringList& problems) {
    bool allOk = true;
    if (isSymlinkPath(srcDir) || isSymlinkPath(dstDir)) {
        problems << QStringLiteral(
            "Attachments of note %1 were not synced: a linked "
            "attachment folder is never followed.").arg(id.left(8));
        return false;
    }
    QDir().mkpath(dstDir);
    if (!isRealDirPath(dstDir)) return false;
    for (const QString& name : names) {
        const QString src = srcDir + QLatin1Char('/') + name;
        const QString dst = dstDir + QLatin1Char('/') + name;
        if (isSymlinkPath(src)) {
            problems << QStringLiteral(
                "Attachment %1 of note %2 is a link and was not "
                "synced.").arg(name, id.left(8));
            allOk = false;
            continue;
        }
        if (!QFileInfo::exists(src)) {
            problems << QStringLiteral("Attachment %1 of note %2 is missing.")
                            .arg(name, id.left(8));
            allOk = false;
            continue;
        }
        if (!syncAttachmentOk(src)) {
            problems << QStringLiteral(
                "Attachment %1 of note %2 is not a regular file "
                "within the size limit; it was not copied.")
                            .arg(name, id.left(8));
            allOk = false;
            continue;
        }
        if (QFileInfo::exists(dst) && syncAttachmentOk(dst)) {
            if (fileHash(src) == fileHash(dst)) continue;
            if (!overwrite) {
                problems << QStringLiteral(
                    "Attachment %1 of note %2 differs on both sides; "
                    "neither copy was overwritten.").arg(name, id.left(8));
                allOk = false;
                continue;
            }
        }
        if (!atomicCopyFile(src, dst)) {
            problems << QStringLiteral("Could not copy attachment %1.")
                            .arg(name);
            allOk = false;
        }
    }
    return allOk;
}
// After one side wins a note, its attachment set is authoritative:
// files the winner no longer references are removed on the loser
// side (this is how attachment removal propagates).
void pruneAttachmentDir(const QString& dir, const QStringList& keep) {
    if (!isRealDirPath(dir)) return; // linked dir: never prune target
    for (const QString& f : QDir(dir).entryList(QDir::Files))
        if (!keep.contains(f)) QFile::remove(dir + QLatin1Char('/') + f);
}
} // namespace

// Security batch1185: sync-state.json load was a bare QFile
// ReadOnly + readAll() in the constructor -- a planted FIFO
// (or symlink to one/device) hung Notes on open forever and
// an oversize store streamed whole into memory. Judge the
// opened fd itself (symlink-swap-proof): regular file only,
// bounded read (16 MiB is far above any real sync state);
// anything else reads as unreadable, never a hang. A regular
// oversize store is preserved aside like a corrupt one; a
// FIFO/device is left exactly in place for the next save's
// atomic rename to replace. Mirrors Weather batch1175 /
// Photos batch1180.
static bool readBoundedSyncState(const QString& path,
                                 QByteArray* out,
                                 bool* moveAside) {
    *moveAside = false;
    constexpr qint64 kMaxSyncStateBytes = 16 * 1024 * 1024;
    const int fd = ::open(path.toUtf8().constData(),
                          O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return false;
    struct stat st {};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        ::close(fd);
        return false;
    }
    if (st.st_size > kMaxSyncStateBytes) {
        ::close(fd);
        *moveAside = true;
        return false;
    }
    QByteArray data;
    bool ok = true;
    while (ok) {
        char buf[16384];
        const ssize_t n = ::read(fd, buf, sizeof buf);
        if (n > 0) {
            data.append(buf, int(n));
            if (data.size() > kMaxSyncStateBytes) ok = false;
        } else if (n == 0) {
            break;
        } else if (errno != EINTR) {
            ok = false;
        }
    }
    ::close(fd);
    if (!ok) {
        *moveAside = true;
        return false;
    }
    *out = data;
    return true;
}

void NotesBackend::loadSyncState() {
    const QString path = dataFile(QStringLiteral("sync-state.json"));
    QByteArray raw;
    bool moveAside = false;
    if (!readBoundedSyncState(path, &raw, &moveAside)) {
        // First run (missing): silent, as before. Anything
        // present but unreadable (FIFO/device/oversize) is
        // named, never a hang; oversize regular preserved.
        if (moveAside)
            QFile::rename(path, path + QStringLiteral(".corrupt-")
                + QDateTime::currentDateTime().toString(
                      QStringLiteral("yyyyMMdd-HHmmss")));
        if (moveAside || QFileInfo::exists(path))
            m_syncError = QStringLiteral(
                "Sync settings were unreadable and were moved aside; "
                "choose the sync folder again.");
        return;
    }
    QJsonParseError e;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &e);
    if (e.error != QJsonParseError::NoError || !doc.isObject()) {
        if (!raw.trimmed().isEmpty())
            QFile::rename(path, path + QStringLiteral(".corrupt-")
                + QDateTime::currentDateTime().toString(
                      QStringLiteral("yyyyMMdd-HHmmss")));
        m_syncError = QStringLiteral(
            "Sync settings were unreadable and were moved aside; "
            "choose the sync folder again.");
        return;
    }
    const QVariantMap s = doc.object().toVariantMap();
    m_syncFolder = s.value(QStringLiteral("folder")).toString();
    m_lastSync = s.value(QStringLiteral("lastSync")).toString();
    m_lastSummary = s.value(QStringLiteral("lastSummary")).toString();
    const QVariantMap base = s.value(QStringLiteral("base")).toMap();
    for (auto it = base.constBegin(); it != base.constEnd(); ++it)
        if (safeId(it.key())) m_syncBase[it.key()] = it.value().toString();
    const QVariantMap tombs = s.value(QStringLiteral("tombstones")).toMap();
    for (auto it = tombs.constBegin(); it != tombs.constEnd(); ++it)
        if (safeId(it.key())) m_tombstones[it.key()] = it.value().toString();
    const QVariantMap smartTombs =
        s.value(QStringLiteral("smartTombstones")).toMap();
    for (auto it = smartTombs.constBegin(); it != smartTombs.constEnd();
         ++it)
        if (safeId(it.key())
            && QDateTime::fromString(it.value().toString(),
                                     Qt::ISODateWithMs).isValid())
            m_smartTombstones[it.key()] = it.value().toString();
    // Folder records: invalid names/times dropped, never trusted;
    // case variants of one name keep the newest entry.
    const QVariantMap folderUpdated =
        s.value(QStringLiteral("folderUpdated")).toMap();
    for (auto it = folderUpdated.constBegin();
         it != folderUpdated.constEnd(); ++it) {
        const QString name = cleanFolderName(it.key());
        const QString at = it.value().toString();
        if (!name.isEmpty() && validSyncTime(at)
            && at > folderUpdatedAt(name))
            setFolderUpdated(name, at);
    }
    const QVariantMap folderTombs =
        s.value(QStringLiteral("folderTombstones")).toMap();
    for (auto it = folderTombs.constBegin();
         it != folderTombs.constEnd(); ++it) {
        const QString name = cleanFolderName(it.key());
        const QString at = it.value().toString();
        if (!name.isEmpty() && validSyncTime(at)
            && at > folderTombstoneAt(name))
            setFolderTombstone(name, at);
    }
    for (const QVariant& v :
         s.value(QStringLiteral("folderRenames")).toList()) {
        const QVariantMap entry = v.toMap();
        const QString from =
            cleanFolderName(entry.value(QStringLiteral("from")).toString());
        const QString to =
            cleanFolderName(entry.value(QStringLiteral("to")).toString());
        const QString at =
            entry.value(QStringLiteral("updated")).toString();
        if (from.isEmpty() || to.isEmpty()
            || from.compare(to, Qt::CaseInsensitive) == 0
            || !validSyncTime(at))
            continue;
        const auto existing = m_folderRenames.constFind(from.toLower());
        if (existing == m_folderRenames.constEnd()
            || at > existing->updated)
            m_folderRenames[from.toLower()] =
                FolderRename{from, to, at};
    }
}
bool NotesBackend::saveSyncState() {
    QVariantMap base, tombs, smartTombs, folderUpdated, folderTombs;
    QVariantList folderRenames;
    for (auto it = m_syncBase.constBegin(); it != m_syncBase.constEnd(); ++it)
        base[it.key()] = it.value();
    for (auto it = m_tombstones.constBegin(); it != m_tombstones.constEnd(); ++it)
        tombs[it.key()] = it.value();
    for (auto it = m_smartTombstones.constBegin();
         it != m_smartTombstones.constEnd(); ++it)
        smartTombs[it.key()] = it.value();
    for (auto it = m_folderUpdated.constBegin();
         it != m_folderUpdated.constEnd(); ++it)
        folderUpdated[it.key()] = it.value();
    for (auto it = m_folderTombstones.constBegin();
         it != m_folderTombstones.constEnd(); ++it)
        folderTombs[it.key()] = it.value();
    QStringList renameKeys = m_folderRenames.keys();
    renameKeys.sort();
    for (const QString& key : renameKeys) {
        const FolderRename& rename = m_folderRenames[key];
        folderRenames << QVariantMap{
            {QStringLiteral("from"), rename.from},
            {QStringLiteral("to"), rename.to},
            {QStringLiteral("updated"), rename.updated}};
    }
    const QVariantMap s{{QStringLiteral("folder"), m_syncFolder},
                        {QStringLiteral("lastSync"), m_lastSync},
                        {QStringLiteral("lastSummary"), m_lastSummary},
                        {QStringLiteral("base"), base},
                        {QStringLiteral("tombstones"), tombs},
                        {QStringLiteral("smartTombstones"), smartTombs},
                        {QStringLiteral("folderUpdated"), folderUpdated},
                        {QStringLiteral("folderTombstones"), folderTombs},
                        {QStringLiteral("folderRenames"), folderRenames}};
    const QString stateFile = dataFile(QStringLiteral("sync-state.json"));
    if (!GlassPrivateStore::prepareSave(stateFile)) return false;
    return atomicWriteFile(stateFile,
        QJsonDocument(QJsonObject::fromVariantMap(s)).toJson(), true);
}
void NotesBackend::recordTombstone(const QString& id) {
    if (!safeId(id)) return;
    m_tombstones[id] = nowIso();
    saveSyncState();
}
void NotesBackend::recordSmartFolderTombstone(const QString& id) {
    if (!safeId(id)) return;
    m_smartTombstones[id] = nowIso();
    saveSyncState();
}
QString NotesBackend::syncStatus() const {
    if (m_syncFolder.isEmpty())
        // Short form: the sidebar footer elides at ~180px; the
        // long explainer truncated mid-word ("this devi…").
        return QStringLiteral("Sync off — on this device");
    QString s = QStringLiteral("Folder: %1").arg(m_syncFolder);
    if (m_lastSync.isEmpty())
        s += QStringLiteral(" · not synced yet");
    else
        s += QStringLiteral(" · last synced %1")
                 .arg(QDateTime::fromString(m_lastSync, Qt::ISODate)
                          .toString(QStringLiteral("d MMM, HH:mm")));
    if (!m_lastSummary.isEmpty()) s += QStringLiteral(" · ") + m_lastSummary;
    return s;
}
bool NotesBackend::setSyncFolder(const QString& url) {
    QString path = QUrl(url).isLocalFile() ? QUrl(url).toLocalFile() : url;
    path = QDir::cleanPath(path);
    const auto fail = [this](const QString& message) {
        m_syncError = message;
        emit changed();
        return false;
    };
    if (path.isEmpty() || path == QStringLiteral("/"))
        return fail(QStringLiteral("Choose a folder for sync."));
    QString appData = QDir::cleanPath(
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    // Resolve symlinks so a link into the app data folder is caught.
    const QString canon = QFileInfo(path).canonicalFilePath();
    if (!canon.isEmpty()) path = canon;
    const QString appCanon = QFileInfo(appData).canonicalFilePath();
    if (!appCanon.isEmpty()) appData = appCanon;
    if (path == appData || path.startsWith(appData + QLatin1Char('/')))
        return fail(QStringLiteral(
            "That is the app's own data folder; choose a different folder."));
    if (QFileInfo::exists(path) && !QFileInfo(path).isDir())
        return fail(QStringLiteral("That path is not a folder."));
    if (!QDir().mkpath(path + QStringLiteral("/notes"))
        || !QDir().mkpath(path + QStringLiteral("/attachments"))
        || !QDir().mkpath(path + QStringLiteral("/tombstones")))
        return fail(QStringLiteral("That folder could not be written to."));
    if (path != m_syncFolder) {
        // A new folder is a new merge partner: forget the old base
        // (and, when switching between folders, old tombstones) so
        // the first sync merges instead of overwriting or deleting.
        if (!m_syncFolder.isEmpty()) {
            m_tombstones.clear();
            m_smartTombstones.clear();
            m_folderTombstones.clear();
            m_folderRenames.clear();
        }
        m_syncBase.clear();
        m_lastSync.clear();
        m_lastSummary.clear();
        m_syncFolder = path;
    }
    m_syncError.clear();
    if (!saveSyncState())
        return fail(QStringLiteral("Could not save sync settings."));
    emit changed();
    return true;
}
bool NotesBackend::clearSyncFolder() {
    m_syncFolder.clear();
    m_syncBase.clear();
    m_lastSync.clear();
    m_lastSummary.clear();
    m_syncError.clear();
    // Tombstones stay (note purges, smart-folder and folder
    // deletions, folder renames): they are this device's record
    // of permanent deletions/renames if
    // sync is set up again. Nothing is deleted here or in the
    // folder.
    if (!saveSyncState()) {
        m_syncError = QStringLiteral("Could not save sync settings.");
        emit changed();
        return false;
    }
    emit changed();
    return true;
}
QVariantMap NotesBackend::syncNow() {
    if (m_syncing)
        return errResult(QStringLiteral("A sync is already running."));
    if (m_syncFolder.isEmpty())
        return errResult(QStringLiteral("Choose a sync folder first."));
    if (!QFileInfo(m_syncFolder).isDir()) {
        // Never recreate a missing folder: an unmounted drive or a
        // not-yet-synced directory must not look like an empty library.
        m_syncError = QStringLiteral(
            "The sync folder is not available: %1").arg(m_syncFolder);
        emit changed();
        return errResult(m_syncError);
    }
    const QString notesDir = m_syncFolder + QStringLiteral("/notes");
    const QString attsDir = m_syncFolder + QStringLiteral("/attachments");
    const QString tombsDir = m_syncFolder + QStringLiteral("/tombstones");
    if (!QDir().mkpath(notesDir) || !QDir().mkpath(attsDir)
        || !QDir().mkpath(tombsDir)) {
        m_syncError = QStringLiteral(
            "The sync folder could not be written to: %1").arg(m_syncFolder);
        emit changed();
        return errResult(m_syncError);
    }
    m_syncing = true;
    QStringList problems;
    int pushed = 0, pulled = 0, conflicts = 0, deleted = 0, unchanged = 0;
    int foldersAdded = 0, foldersDeleted = 0, foldersRenamed = 0;
    int smartDeleted = 0;
    const auto remoteNotePath = [&](const QString& id) {
        return notesDir + QLatin1Char('/') + id + QStringLiteral(".json");
    };
    const auto remoteAttDir = [&](const QString& id) {
        return attsDir + QLatin1Char('/') + id;
    };
    // Re-read before overwriting/deleting: if the file changed since
    // we read it (the mirroring service delivered a newer version
    // mid-sync), abort this note instead of clobbering unseen work.
    const auto remoteHashNow = [&](const QString& id, bool& exists) {
        exists = QFileInfo::exists(remoteNotePath(id));
        if (!exists) return QString();
        QFile f(remoteNotePath(id));
        if (!f.open(QIODevice::ReadOnly)) return QStringLiteral("?");
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (!doc.isObject()) return QStringLiteral("?");
        return syncHash(doc.object().toVariantMap());
    };
    const auto writeRemoteNote = [&](const QString& id,
                                     const QVariantMap& syncMap,
                                     const QString& expectedHash) {
        bool exists = false;
        const QString now = remoteHashNow(id, exists);
        if (exists != !expectedHash.isEmpty() || now != expectedHash) {
            problems << QStringLiteral(
                "Note %1 changed in the sync folder during sync; "
                "it was left untouched. Sync again.").arg(id.left(8));
            return false;
        }
        if (!atomicWriteFile(remoteNotePath(id),
                QJsonDocument(QJsonObject::fromVariantMap(syncMap)).toJson(),
                true)) {
            problems << QStringLiteral(
                "Could not write note %1 to the sync folder.")
                            .arg(id.left(8));
            return false;
        }
        return true;
    };
    const auto deleteRemoteNote = [&](const QString& id,
                                      const QString& expectedHash) {
        bool exists = false;
        const QString now = remoteHashNow(id, exists);
        if (!exists) return true;
        if (now != expectedHash) {
            problems << QStringLiteral(
                "Note %1 changed in the sync folder during sync; "
                "it was not deleted. Sync again.").arg(id.left(8));
            return false;
        }
        const bool ok = QFile::remove(remoteNotePath(id));
        removeTreeNoFollow(remoteAttDir(id)); // batch721
        if (!ok)
            problems << QStringLiteral(
                "Could not delete note %1 from the sync folder.")
                            .arg(id.left(8));
        return ok;
    };
    // Attachments first, note file last (the commit point): a failed
    // attachment copy leaves the previous consistent version in place.
    const auto pushNote = [&](const QString& id, const QVariantMap& stored,
                              const QString& expectedHash) {
        const QVariantMap syncMap = syncMapFor(stored);
        QStringList names =
            attachmentFileNames(syncMap, attachmentDir(id));
        // While a locked note is unlocked here we know its attachment
        // list, so a missing .enc is a loud problem instead of a
        // silently incomplete push. (Shut locked notes cannot be
        // checked this way; their metadata is ciphertext.)
        const auto sit = m_session.constFind(id);
        if (sit != m_session.constEnd())
            for (const QVariant& av : sit->attachments) {
                const QString enc = safeBaseName(
                    av.toMap().value(QStringLiteral("enc")).toString());
                if (!enc.isEmpty() && !names.contains(enc)) names << enc;
            }
        if (!copyAttachments(id, names, attachmentDir(id),
                             remoteAttDir(id), true, problems))
            return false;
        if (!writeRemoteNote(id, syncMap, expectedHash)) return false;
        pruneAttachmentDir(remoteAttDir(id), names);
        return true;
    };
    // Where an incoming note's folder belongs: through rename
    // records to the current name, "Notes" for a deleted folder
    // (never resurrect it for one note), or a newly added folder
    // for a name this device has simply not seen yet.
    const auto ensureFolder = [&](const QString& name) {
        const QString resolved = resolveFolderName(name);
        const QString canonical = folderCanonical(resolved);
        if (!canonical.isEmpty()) return canonical;
        if (cleanFolderName(resolved).isEmpty()) return kHome;
        m_folders << resolved;
        ++foldersAdded;
        return resolved;
    };
    const auto pullNote = [&](const QString& id,
                              const QVariantMap& remoteSyncMap) {
        QString error;
        QVariantMap stored = storedMapFor(remoteSyncMap, error);
        if (stored.isEmpty()) {
            problems << QStringLiteral("Note %1 was not imported: %2.")
                            .arg(id.left(8), error);
            return false;
        }
        const QStringList names =
            attachmentFileNames(remoteSyncMap, remoteAttDir(id));
        if (!copyAttachments(id, names, remoteAttDir(id),
                             attachmentDir(id), true, problems))
            return false;
        if (!stored.contains(QStringLiteral("title")))
            stored[QStringLiteral("title")] = QString();
        if (!stored.value(QStringLiteral("locked")).toBool()
            && !stored.contains(QStringLiteral("body")))
            stored[QStringLiteral("body")] = QString();
        if (!stored.contains(QStringLiteral("deleted")))
            stored[QStringLiteral("deleted")] = false;
        if (!stored.contains(QStringLiteral("pinned")))
            stored[QStringLiteral("pinned")] = false;
        if (!stored.contains(QStringLiteral("created")))
            stored[QStringLiteral("created")] =
                stored.value(QStringLiteral("updated"));
        stored[QStringLiteral("folder")] = ensureFolder(
            stored.value(QStringLiteral("folder")).toString());
        bool replaced = false;
        for (QVariant& v : m_notes)
            if (v.toMap().value(QStringLiteral("id")).toString() == id) {
                v = stored; replaced = true; break;
            }
        if (!replaced) m_notes << stored;
        pruneAttachmentDir(attachmentDir(id), names);
        return true;
    };
    // Preserve the incoming version as a visible conflict copy (and
    // push that copy) before the local version may take the
    // canonical file. Idempotent via conflictOf/conflictHash.
    const auto makeConflictCopy = [&](const QVariantMap& remoteSyncMap,
                                      const QString& remoteHash) {
        const QString id = remoteSyncMap.value(QStringLiteral("id")).toString();
        for (const QVariant& v : m_notes) {
            const QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("conflictOf")).toString() == id
                && m.value(QStringLiteral("conflictHash")).toString()
                       == remoteHash) {
                const QString copyId =
                    m.value(QStringLiteral("id")).toString();
                if (m_syncBase.contains(copyId)) return true;
                bool exists = false;
                const QString now = remoteHashNow(copyId, exists);
                if (exists && now == syncHash(syncMapFor(m))) {
                    m_syncBase[copyId] = now;
                    return true;
                }
                if (exists) {
                    // The copy itself diverged in the folder; never
                    // overwrite it to resolve the original conflict.
                    problems << QStringLiteral(
                        "Conflict copy %1 also changed in the sync "
                        "folder; nothing was overwritten.")
                                    .arg(copyId.left(8));
                    return false;
                }
                if (!pushNote(copyId, m, QString())) return false;
                m_syncBase[copyId] = syncHash(syncMapFor(m));
                return true;
            }
        }
        QString error;
        QVariantMap copy = storedMapFor(remoteSyncMap, error);
        if (copy.isEmpty()) {
            problems << QStringLiteral(
                "A conflicting version of note %1 could not be "
                "preserved: %2. Nothing was overwritten.")
                            .arg(id.left(8), error);
            return false;
        }
        const QString copyId = newId();
        const QString title =
            copy.value(QStringLiteral("title")).toString().trimmed();
        copy[QStringLiteral("id")] = copyId;
        copy[QStringLiteral("title")] = (title.isEmpty()
            ? QStringLiteral("Untitled") : title)
            + QStringLiteral(" (conflict copy)");
        copy[QStringLiteral("deleted")] = false;
        copy[QStringLiteral("pinned")] = false;
        copy[QStringLiteral("created")] = nowIso();
        copy[QStringLiteral("updated")] = nowIso();
        copy[QStringLiteral("conflictOf")] = id;
        copy[QStringLiteral("conflictHash")] = remoteHash;
        // Attachment metadata paths were built for the original id;
        // point them at the copy's own attachment directory.
        QVariantList atts;
        for (const QVariant& av :
             copy.value(QStringLiteral("attachments")).toList()) {
            QVariantMap a = av.toMap();
            a[QStringLiteral("path")] = attachmentDir(copyId)
                + QLatin1Char('/')
                + QFileInfo(a.value(QStringLiteral("path")).toString())
                      .fileName();
            atts << a;
        }
        if (copy.contains(QStringLiteral("attachments")))
            copy[QStringLiteral("attachments")] = atts;
        copy[QStringLiteral("folder")] = ensureFolder(
            copy.value(QStringLiteral("folder")).toString());
        const QStringList names =
            attachmentFileNames(remoteSyncMap, remoteAttDir(id));
        if (!copyAttachments(copyId, names, remoteAttDir(id),
                             attachmentDir(copyId), true, problems)) {
            removeTreeNoFollow(attachmentDir(copyId)); // batch721
            return false;
        }
        m_notes << copy;
        if (!pushNote(copyId, copy, QString())) return false;
        m_syncBase[copyId] = syncHash(syncMapFor(copy));
        return true;
    };

    // Folders: live names union-merge, and renames/deletions
    // propagate as records in the same folders.json (newer wins,
    // like smart folders):
    //   "Projects"                                  live name
    //   {name, updated}                             live metadata
    //   {name, deleted:true, updated}               tombstone
    //   {from, to, renamed:true, updated}           rename
    // Live names stay plain strings so an older build still reads
    // the folder list (it ignores the records; if it rewrites the
    // file it drops them and a deleted folder can reappear until
    // an updated client syncs again -- same caveat as smart
    // folders). A rename moves the folder, its notes and smart
    // criteria here; a deletion removes the folder and moves its
    // notes to "Notes" -- content is never deleted with a
    // folder. Recreating/renaming into a name after its deletion
    // revives it. Invalid records are dropped, never trusted; a
    // corrupt file is left byte-for-byte untouched and local
    // records push on a later sync. Runs before smart folders
    // and notes so criteria and note folder fields resolve
    // against the merged names.
    {
        const QString path = m_syncFolder + QStringLiteral("/folders.json");
        // name (as listed) -> updated ("" when only a legacy
        // string entry lists it)
        QMap<QString, QString> remoteLive;
        QList<QPair<QString, QString>> remoteTombs;
        QList<FolderRename> remoteRenames;
        QByteArray remoteRaw;
        bool remoteExists = QFileInfo::exists(path);
        bool remoteOk = true;
        if (remoteExists) {
            QFile f(path);
            const bool opened = f.open(QIODevice::ReadOnly);
            if (opened) remoteRaw = f.readAll();
            const QJsonDocument doc = opened
                ? QJsonDocument::fromJson(remoteRaw) : QJsonDocument();
            if (!doc.isArray()) {
                remoteOk = false;
                problems << QStringLiteral(
                    "folders.json in the sync folder is unreadable; "
                    "it was left untouched.");
            } else {
                const auto noteLive = [&](const QString& name,
                                          const QString& updated) {
                    // One entry per name, case-insensitively,
                    // keeping the newest metadata.
                    for (auto it = remoteLive.begin();
                         it != remoteLive.end(); ++it)
                        if (it.key().compare(
                                name, Qt::CaseInsensitive) == 0) {
                            if (updated > it.value())
                                it.value() = updated;
                            return;
                        }
                    remoteLive[name] = updated;
                };
                for (const QJsonValue& v : doc.array()) {
                    if (v.isString()) {
                        const QString name = v.toString().trimmed();
                        if (!name.isEmpty() && name.size() <= 40
                            && !isPseudo(name))
                            noteLive(name, QString());
                        continue;
                    }
                    if (!v.isObject()) continue;
                    const QVariantMap entry = v.toVariant().toMap();
                    const QString updated =
                        entry.value(QStringLiteral("updated"))
                            .toString();
                    if (entry.value(QStringLiteral("renamed"))
                            .toBool()) {
                        const QString from = cleanFolderName(
                            entry.value(QStringLiteral("from"))
                                .toString());
                        const QString to = cleanFolderName(
                            entry.value(QStringLiteral("to"))
                                .toString());
                        if (!from.isEmpty() && !to.isEmpty()
                            && from.compare(to,
                                            Qt::CaseInsensitive) != 0
                            && validSyncTime(updated))
                            remoteRenames << FolderRename{
                                from, to, updated};
                        continue;
                    }
                    const QString name = cleanFolderName(
                        entry.value(QStringLiteral("name")).toString());
                    if (name.isEmpty() || !validSyncTime(updated))
                        continue; // invalid marker: deletes nothing
                    if (entry.value(QStringLiteral("deleted"))
                            .toBool())
                        remoteTombs << qMakePair(name, updated);
                    else
                        noteLive(name, updated);
                }
            }
        }
        if (remoteOk) {
            // Merge tombstones (newest per name wins).
            for (const auto& tomb : remoteTombs)
                if (tomb.second > folderTombstoneAt(tomb.first))
                    setFolderTombstone(tomb.first, tomb.second);
            // Merge renames (newest per old name wins). A rename
            // that supersedes a different local rename of the
            // same folder renames the local target on to the
            // winning name, when that target has not been
            // touched since the losing rename; a losing remote
            // rename's target is remembered so its stale live
            // listing is not added as a second empty folder.
            QList<QPair<QString, QString>> supersededTargets;
            std::sort(remoteRenames.begin(), remoteRenames.end(),
                      [](const FolderRename& a,
                         const FolderRename& b) {
                          return a.updated < b.updated;
                      });
            for (const FolderRename& rename : remoteRenames) {
                const QString key = rename.from.toLower();
                const auto local = m_folderRenames.constFind(key);
                if (local == m_folderRenames.constEnd()
                    || rename.updated > local->updated) {
                    const FolderRename previous =
                        local == m_folderRenames.constEnd()
                            ? FolderRename{} : *local;
                    m_folderRenames[key] = rename;
                    if (!previous.to.isEmpty()
                        && previous.to.compare(
                               rename.to, Qt::CaseInsensitive) != 0) {
                        const QString target =
                            folderCanonical(previous.to);
                        if (!target.isEmpty()
                            && folderUpdatedAt(target)
                                   <= previous.updated
                            && applyFolderRename(target, rename.to,
                                                 rename.updated))
                            ++foldersRenamed;
                    }
                } else if (rename.to.compare(local->to,
                                             Qt::CaseInsensitive)
                           != 0) {
                    supersededTargets << qMakePair(rename.to,
                                                   rename.updated);
                }
            }
            // Live metadata for folders already here is their
            // last create/rename/revival time; merge it before
            // reconciling so a revival newer than a tombstone
            // is honoured instead of deleted.
            for (auto it = remoteLive.constBegin();
                 it != remoteLive.constEnd(); ++it) {
                const QString canonical = folderCanonical(it.key());
                if (!canonical.isEmpty()
                    && it.value() > folderUpdatedAt(canonical))
                    setFolderUpdated(canonical, it.value());
            }
            reconcileFolderRecords(&foldersRenamed,
                                   &foldersDeleted);
            // Add live folders this device has not seen, unless
            // a newer tombstone/rename says the listing is stale.
            for (auto it = remoteLive.constBegin();
                 it != remoteLive.constEnd(); ++it) {
                const QString name = it.key();
                const QString updated = it.value();
                if (name.compare(kHome, Qt::CaseInsensitive) == 0
                    || !folderCanonical(name).isEmpty())
                    continue;
                const QString tomb = folderTombstoneAt(name);
                if (!tomb.isEmpty()) {
                    if (updated <= tomb) continue; // deleted
                    clearFolderTombstone(name);    // revived newer
                }
                const auto rename =
                    m_folderRenames.constFind(name.toLower());
                if (rename != m_folderRenames.constEnd()
                    && rename->updated >= updated)
                    continue; // stale listing of the old name
                bool superseded = false;
                for (const auto& target : supersededTargets)
                    superseded = superseded
                        || (target.first.compare(
                                name, Qt::CaseInsensitive) == 0
                            && updated <= target.second);
                if (superseded) continue;
                if (cleanFolderName(name).isEmpty()) continue;
                m_folders << name;
                if (!updated.isEmpty())
                    setFolderUpdated(name, updated);
                ++foldersAdded;
            }
            // Push the merged set when it differs from the
            // folder's: live strings first (older builds read
            // those), then metadata/tombstones/renames sorted
            // so an unchanged set compares equal next sync.
            QVariantList mergedList;
            for (const QString& name : m_folders) mergedList << name;
            QStringList metaNames;
            for (const QString& name : m_folders)
                if (!folderUpdatedAt(name).isEmpty())
                    metaNames << name;
            metaNames.sort(Qt::CaseInsensitive);
            for (const QString& name : metaNames)
                mergedList << QVariantMap{
                    {QStringLiteral("name"), name},
                    {QStringLiteral("updated"),
                     folderUpdatedAt(name)}};
            QStringList tombNames = m_folderTombstones.keys();
            tombNames.sort(Qt::CaseInsensitive);
            for (const QString& name : tombNames)
                mergedList << QVariantMap{
                    {QStringLiteral("name"), name},
                    {QStringLiteral("deleted"), true},
                    {QStringLiteral("updated"),
                     m_folderTombstones.value(name)}};
            QStringList renameKeys = m_folderRenames.keys();
            renameKeys.sort();
            for (const QString& key : renameKeys) {
                const FolderRename& rename = m_folderRenames[key];
                mergedList << QVariantMap{
                    {QStringLiteral("from"), rename.from},
                    {QStringLiteral("to"), rename.to},
                    {QStringLiteral("renamed"), true},
                    {QStringLiteral("updated"), rename.updated}};
            }
            const QJsonArray mergedArray =
                QJsonArray::fromVariantList(mergedList);
            const QJsonDocument currentDoc =
                QJsonDocument::fromJson(remoteRaw);
            if (!remoteExists || !currentDoc.isArray()
                || currentDoc.array() != mergedArray) {
                // Re-read before overwriting: a version delivered
                // mid-sync is left untouched and merged next time.
                QFile rf(path);
                const QByteArray nowRaw =
                    rf.open(QIODevice::ReadOnly) ? rf.readAll()
                                                 : QByteArray();
                if (QFileInfo::exists(path) != remoteExists
                    || nowRaw != remoteRaw) {
                    problems << QStringLiteral(
                        "folders.json changed in the sync folder "
                        "during sync; it was left untouched. "
                        "Sync again.");
                } else if (!atomicWriteFile(
                               path,
                               QJsonDocument(mergedArray).toJson(),
                               true)) {
                    problems << QStringLiteral(
                        "Could not write folders.json to the sync "
                        "folder.");
                }
            }
        }
    }

    // Smart folders: union by id, the newer `updated` wins (they
    // are small named rule sets, not documents; a same-id edit on
    // both sides keeps the later one and says so in the summary
    // only via the merged result). Deletions propagate as
    // {id, deleted:true, updated} tombstone entries in the same
    // file: a tombstone at or after a copy's `updated` removes
    // that copy (here or, via the pushed file, on the other
    // device); an edit after the deletion wins and clears the
    // tombstone, like a note edited after a purge. A corrupt
    // file is left untouched (local tombstones stay recorded and
    // push on a later sync). Runs after the folders merge so
    // folder criteria validate against merged names.
    {
        const QString path =
            m_syncFolder + QStringLiteral("/smartfolders.json");
        QVariantList remoteSmart;
        bool remoteOk = true;
        if (QFileInfo::exists(path)) {
            QByteArray raw;
            const QJsonDocument doc =
                readBoundedStoreFile(path, kMaxRuleStoreBytes, raw)
                    ? QJsonDocument::fromJson(raw) : QJsonDocument();
            if (!doc.isArray()) {
                remoteOk = false;
                problems << QStringLiteral(
                    "smartfolders.json in the sync folder is "
                    "unreadable; it was left untouched.");
            } else {
                remoteSmart = doc.array().toVariantList();
            }
        }
        if (remoteOk) {
            bool localChanged = false;
            // Tombstones first, so a file carrying both a live
            // entry and its deletion marker (hand-merged, or an
            // older client re-pushed the live copy) resolves by
            // timestamp, never by entry order. Invalid markers
            // (unsafe id, unparseable time) are dropped, not
            // trusted -- they must not delete anything.
            for (const QVariant& v : remoteSmart) {
                const QVariantMap entry = v.toMap();
                if (!entry.value(QStringLiteral("deleted")).toBool())
                    continue;
                const QString id =
                    entry.value(QStringLiteral("id")).toString();
                const QString at =
                    entry.value(QStringLiteral("updated")).toString();
                if (safeId(id)
                    && QDateTime::fromString(at, Qt::ISODateWithMs)
                           .isValid()
                    && at > m_smartTombstones.value(id))
                    m_smartTombstones[id] = at;
            }
            // A tombstone removes the local copy unless this
            // device edited it after the deletion.
            QVariantList keptSmart;
            for (const QVariant& v : m_smartFolders) {
                const QVariantMap sf = v.toMap();
                const QString id =
                    sf.value(QStringLiteral("id")).toString();
                const QString tomb = m_smartTombstones.value(id);
                if (!tomb.isEmpty()
                    && sf.value(QStringLiteral("updated")).toString()
                           <= tomb) {
                    ++smartDeleted;
                    localChanged = true;
                    continue;
                }
                if (!tomb.isEmpty()) m_smartTombstones.remove(id);
                keptSmart << sf;
            }
            m_smartFolders = keptSmart;
            for (const QVariant& v : remoteSmart) {
                if (v.toMap().value(QStringLiteral("deleted")).toBool())
                    continue; // tombstone, handled above
                QString error;
                const QVariantMap sf =
                    cleanSmartFolder(v.toMap(), &error, true);
                if (sf.isEmpty()
                    || sf.value(QStringLiteral("id")).toString().isEmpty())
                    continue; // invalid remote entry: dropped, not trusted
                const QString sfId =
                    sf.value(QStringLiteral("id")).toString();
                const QString tomb = m_smartTombstones.value(sfId);
                if (!tomb.isEmpty()
                    && sf.value(QStringLiteral("updated")).toString()
                           <= tomb)
                    continue; // deleted here/elsewhere, not revived
                bool found = false;
                for (QVariant& e : m_smartFolders) {
                    QVariantMap em = e.toMap();
                    if (em.value(QStringLiteral("id")).toString()
                        != sf.value(QStringLiteral("id")).toString())
                        continue;
                    found = true;
                    if (sf.value(QStringLiteral("updated")).toString()
                        > em.value(QStringLiteral("updated")).toString()) {
                        e = sf;
                        localChanged = true;
                    }
                    break;
                }
                if (!found) {
                    // A name already used by a different id here
                    // would break the unique-name rule: keep ours.
                    bool nameTaken = false;
                    for (const QVariant& e : m_smartFolders)
                        nameTaken = nameTaken
                            || e.toMap().value(QStringLiteral("name"))
                                       .toString().compare(
                                       sf.value(QStringLiteral("name"))
                                           .toString(),
                                       Qt::CaseInsensitive) == 0;
                    if (!nameTaken
                        && m_smartFolders.size() < kMaxSmartFolders) {
                        m_smartFolders << sf;
                        localChanged = true;
                        // Edited after the deletion elsewhere: the
                        // edit wins and the marker is spent. (If
                        // the name was taken the marker stays, so
                        // the entry is not silently dropped from
                        // the pushed file without a trace.)
                        m_smartTombstones.remove(sfId);
                    }
                }
            }
            if (localChanged) persistSmartFolders();
            // Push the merged set when it differs from the
            // folder's: live entries plus tombstones (sorted by
            // id, so an unchanged set compares equal next sync
            // and is not rewritten).
            QVariantList mergedList = m_smartFolders;
            QStringList tombIds = m_smartTombstones.keys();
            tombIds.sort();
            for (const QString& id : tombIds)
                mergedList << QVariantMap{
                    {QStringLiteral("id"), id},
                    {QStringLiteral("deleted"), true},
                    {QStringLiteral("updated"),
                     m_smartTombstones.value(id)}};
            const QJsonArray mergedArray =
                QJsonArray::fromVariantList(mergedList);
            const QByteArray merged =
                QJsonDocument(mergedArray).toJson();
            QByteArray current;
            readBoundedStoreFile(path, kMaxRuleStoreBytes, current);
            const QJsonDocument currentDoc =
                QJsonDocument::fromJson(current);
            if (!currentDoc.isArray()
                || currentDoc.array() != mergedArray) {
                if (!atomicWriteFile(path, merged, true))
                    problems << QStringLiteral(
                        "Could not write smartfolders.json to the "
                        "sync folder.");
            }
        }
    }

    // Tag colours: union by tag name, newer `updated` wins (same
    // shape as smart folders). A corrupt file is left untouched.
    {
        const QString path = m_syncFolder + QStringLiteral("/tagcolors.json");
        QVariantList remoteColors;
        bool remoteOk = true;
        if (QFileInfo::exists(path)) {
            QByteArray raw;
            const QJsonDocument doc =
                readBoundedStoreFile(path, kMaxRuleStoreBytes, raw)
                    ? QJsonDocument::fromJson(raw) : QJsonDocument();
            if (!doc.isArray()) {
                remoteOk = false;
                problems << QStringLiteral(
                    "tagcolors.json in the sync folder is unreadable; "
                    "it was left untouched.");
            } else {
                remoteColors = doc.array().toVariantList();
            }
        }
        if (remoteOk) {
            bool localChanged = false;
            for (const QVariant& v : remoteColors) {
                const QVariantMap entry = cleanTagColorEntry(v.toMap());
                if (entry.isEmpty()) continue; // invalid: dropped
                const QString key = entry.value(QStringLiteral("tag"))
                                        .toString().toLower();
                bool found = false;
                for (QVariant& e : m_tagColors) {
                    const QVariantMap em = e.toMap();
                    if (em.value(QStringLiteral("tag")).toString().toLower()
                        != key)
                        continue;
                    found = true;
                    if (entry.value(QStringLiteral("updated")).toString()
                        > em.value(QStringLiteral("updated")).toString()) {
                        e = entry;
                        localChanged = true;
                    }
                    break;
                }
                if (!found && m_tagColors.size() < kMaxTagColors) {
                    m_tagColors << entry;
                    localChanged = true;
                }
            }
            if (localChanged) persistTagColors();
            const QByteArray merged = QJsonDocument(
                QJsonArray::fromVariantList(m_tagColors)).toJson();
            QByteArray current;
            readBoundedStoreFile(path, kMaxRuleStoreBytes, current);
            const QJsonDocument currentDoc =
                QJsonDocument::fromJson(current);
            if (!currentDoc.isArray()
                || currentDoc.array()
                       != QJsonArray::fromVariantList(m_tagColors)) {
                if (!atomicWriteFile(path, merged, true))
                    problems << QStringLiteral(
                        "Could not write tagcolors.json to the "
                        "sync folder.");
            }
        }
    }

    // Read the remote side. Invalid files are blocked: reported,
    // never overwritten, and their local counterpart is skipped.
    QMap<QString, QVariantMap> remote;
    QSet<QString> blocked;
    for (const QString& file : QDir(notesDir).entryList(
             {QStringLiteral("*.json")}, QDir::Files)) {
        const QString stem = file.left(file.size() - 5);
        if (!safeId(stem)) {
            problems << QStringLiteral(
                "Ignored %1 in the sync folder (unexpected name).").arg(file);
            continue;
        }
        QFile f(notesDir + QLatin1Char('/') + file);
        const QJsonDocument doc = f.open(QIODevice::ReadOnly)
            ? QJsonDocument::fromJson(f.readAll()) : QJsonDocument();
        if (!doc.isObject()) {
            blocked << stem;
            problems << QStringLiteral(
                "Note file %1 in the sync folder is unreadable; "
                "it was left untouched.").arg(file);
            continue;
        }
        const QVariantMap m = doc.object().toVariantMap();
        QString error;
        if (m.value(QStringLiteral("id")).toString() != stem)
            error = QStringLiteral("id does not match the file name");
        else if ((m.contains(QStringLiteral("title"))
                  && m.value(QStringLiteral("title")).typeId()
                         != QMetaType::QString)
                 || (m.contains(QStringLiteral("body"))
                     && m.value(QStringLiteral("body")).typeId()
                            != QMetaType::QString)
                 || (m.contains(QStringLiteral("folder"))
                     && m.value(QStringLiteral("folder")).typeId()
                            != QMetaType::QString))
            error = QStringLiteral("bad field types");
        else
            storedMapFor(m, error); // validation only
        if (!error.isEmpty()) {
            blocked << stem;
            problems << QStringLiteral(
                "Note file %1 in the sync folder was refused (%2); "
                "it was left untouched.").arg(file, error);
            continue;
        }
        remote[stem] = m;
    }
    QSet<QString> remoteTombs;
    for (const QString& file : QDir(tombsDir).entryList(
             {QStringLiteral("*.json")}, QDir::Files)) {
        const QString stem = file.left(file.size() - 5);
        QFile f(tombsDir + QLatin1Char('/') + file);
        const QJsonDocument doc = f.open(QIODevice::ReadOnly)
            ? QJsonDocument::fromJson(f.readAll()) : QJsonDocument();
        const QVariantMap m = doc.isObject()
            ? doc.object().toVariantMap() : QVariantMap{};
        const QString at = m.value(QStringLiteral("deletedAt")).toString();
        if (!safeId(stem)
            || m.value(QStringLiteral("id")).toString() != stem
            || !QDateTime::fromString(at, Qt::ISODate).isValid()) {
            problems << QStringLiteral(
                "Ignored %1 in the sync folder (bad tombstone).").arg(file);
            continue;
        }
        remoteTombs << stem;
        if (at > m_tombstones.value(stem)) m_tombstones[stem] = at;
    }

    QMap<QString, QVariantMap> local;
    for (const QVariant& v : m_notes)
        local[v.toMap().value(QStringLiteral("id")).toString()] = v.toMap();
    QSet<QString> allIds;
    for (auto it = local.constBegin(); it != local.constEnd(); ++it)
        allIds << it.key();
    for (auto it = remote.constBegin(); it != remote.constEnd(); ++it)
        allIds << it.key();
    for (auto it = m_syncBase.constBegin(); it != m_syncBase.constEnd(); ++it)
        allIds << it.key();
    for (auto it = m_tombstones.constBegin(); it != m_tombstones.constEnd(); ++it)
        allIds << it.key();
    QStringList sortedIds(allIds.constBegin(), allIds.constEnd());
    sortedIds.sort();
    QSet<QString> removedTombs;

    for (const QString& id : sortedIds) {
        if (blocked.contains(id)) continue;
        const bool hasLocal = local.contains(id);
        const bool hasRemote = remote.contains(id);
        const QString base = m_syncBase.value(id);
        QVariantMap localMap = local.value(id);
        const QVariantMap remoteMap = remote.value(id);
        if (hasLocal && !safeId(id)) {
            problems << QStringLiteral(
                "A local note has an unexpected id and was not synced.");
            continue;
        }
        if (hasLocal && localMap.value(QStringLiteral("locked")).toBool()
            && !localMap.value(QStringLiteral("lock")).toMap()
                    .contains(QStringLiteral("data"))) {
            // Locked flag without ciphertext is corrupt; syncing it
            // could leak or destroy the body. Skip, loudly.
            problems << QStringLiteral(
                "Note %1 is marked locked but has no ciphertext; "
                "it was not synced.").arg(id.left(8));
            continue;
        }
        QString hl = hasLocal ? syncHash(syncMapFor(localMap)) : QString();
        const QString hr = hasRemote ? syncHash(remoteMap) : QString();

        if (m_tombstones.contains(id)) {
            const QString at = m_tombstones.value(id);
            const auto changed = [&](bool present, const QString& hash,
                                     const QVariantMap& m) {
                if (!present) return false;
                if (!base.isEmpty()) return hash != base;
                return m.value(QStringLiteral("updated")).toString() > at;
            };
            const bool localChanged = changed(hasLocal, hl, localMap)
                || m_session.contains(id);
            const bool remoteChanged = changed(hasRemote, hr, remoteMap);
            if (!localChanged && !remoteChanged) {
                bool didDelete = false;
                if (hasLocal) {
                    deleteAttachments(localMap);
                    for (int i = 0; i < m_notes.size(); ++i)
                        if (m_notes[i].toMap()
                                .value(QStringLiteral("id")).toString() == id) {
                            m_notes.removeAt(i);
                            break;
                        }
                    didDelete = true;
                }
                if (hasRemote && deleteRemoteNote(id, hr)) didDelete = true;
                if (didDelete) ++deleted;
                m_syncBase.remove(id);
                continue;
            }
            // Edited since the deletion: the edit wins, the tombstone
            // is withdrawn everywhere, and the merge below proceeds.
            m_tombstones.remove(id);
            removedTombs << id;
            ++conflicts;
            if (hasLocal && localChanged) {
                // The edit may predate the purge (made offline), so
                // stamp the resurrection: other devices compare
                // `updated` against their tombstone and must see
                // this version as newer, not re-delete it.
                QDateTime stamp = QDateTime::currentDateTime();
                const QDateTime tombAt =
                    QDateTime::fromString(at, Qt::ISODate);
                if (tombAt.isValid() && stamp <= tombAt)
                    stamp = tombAt.addMSecs(1);
                localMap[QStringLiteral("updated")] =
                    stamp.toString(Qt::ISODateWithMs);
                for (QVariant& v : m_notes)
                    if (v.toMap().value(QStringLiteral("id")).toString() == id) {
                        v = localMap;
                        break;
                    }
                local[id] = localMap;
                hl = syncHash(syncMapFor(localMap));
            }
        }

        if (hasLocal && hasRemote) {
            if (hl == hr) {
                // Same version: heal missing attachment files either
                // way; differing files are reported, never clobbered.
                QStringList names = attachmentFileNames(
                    remoteMap, remoteAttDir(id));
                for (const QString& n : attachmentFileNames(
                         syncMapFor(localMap), attachmentDir(id)))
                    if (!names.contains(n)) names << n;
                bool ok = true;
                QDir().mkpath(attachmentDir(id));
                QDir().mkpath(remoteAttDir(id));
                for (const QString& name : names) {
                    const QString lp = attachmentDir(id)
                        + QLatin1Char('/') + name;
                    const QString rp = remoteAttDir(id)
                        + QLatin1Char('/') + name;
                    const bool le = QFileInfo::exists(lp);
                    const bool re = QFileInfo::exists(rp);
                    if ((le && !syncAttachmentOk(lp))
                        || (re && !syncAttachmentOk(rp))) {
                        problems << QStringLiteral(
                            "Attachment %1 of note %2 is not a "
                            "regular file within the size limit; "
                            "it was not copied.")
                                        .arg(name, id.left(8));
                        ok = false;
                    } else if (le && re) {
                        if (fileHash(lp) != fileHash(rp)) {
                            problems << QStringLiteral(
                                "Attachment %1 of note %2 differs on "
                                "both sides; neither copy was "
                                "overwritten.").arg(name, id.left(8));
                            ok = false;
                        }
                    } else if (le || re) {
                        if (!atomicCopyFile(le ? lp : rp, le ? rp : lp)) {
                            problems << QStringLiteral(
                                "Could not copy attachment %1.").arg(name);
                            ok = false;
                        }
                    } else {
                        problems << QStringLiteral(
                            "Attachment %1 of note %2 is missing on "
                            "both sides.").arg(name, id.left(8));
                        ok = false;
                    }
                }
                if (ok) { m_syncBase[id] = hl; ++unchanged; }
            } else if (!base.isEmpty() && hl == base
                       && !m_session.contains(id)) {
                if (pullNote(id, remoteMap)) {
                    m_syncBase[id] = hr; ++pulled;
                }
            } else if (!base.isEmpty() && hr == base) {
                if (pushNote(id, localMap, hr)) {
                    m_syncBase[id] = hl; ++pushed;
                }
            } else {
                // Both changed (or first sync with differing copies,
                // or the note is open unlocked here): preserve the
                // incoming version as a conflict copy first.
                ++conflicts;
                if (makeConflictCopy(remoteMap, hr)
                    && pushNote(id, localMap, hr)) {
                    m_syncBase[id] = hl; ++pushed;
                }
            }
        } else if (hasLocal) {
            // No remote file and no tombstone: new here, or the file
            // has not arrived yet. Push (re-create) -- a missing file
            // alone never deletes a local note.
            if (pushNote(id, localMap, QString())) {
                m_syncBase[id] = hl; ++pushed;
            }
        } else if (hasRemote) {
            if (!base.isEmpty() && hr == base) {
                // Deleted here since the last sync; propagate and
                // leave a tombstone for other devices.
                if (deleteRemoteNote(id, hr)) {
                    m_tombstones[id] = nowIso();
                    m_syncBase.remove(id);
                    ++deleted;
                }
            } else {
                if (!base.isEmpty()) ++conflicts; // delete-vs-edit
                if (pullNote(id, remoteMap)) {
                    m_syncBase[id] = hr; ++pulled;
                }
            }
        } else {
            m_syncBase.remove(id);
        }
    }

    // Tombstone files: publish surviving ones, withdraw overridden.
    for (auto it = m_tombstones.constBegin();
         it != m_tombstones.constEnd(); ++it) {
        const QString path = tombsDir + QLatin1Char('/') + it.key()
            + QStringLiteral(".json");
        bool current = false;
        if (QFileInfo::exists(path)) {
            QFile f(path);
            const QJsonDocument doc = f.open(QIODevice::ReadOnly)
                ? QJsonDocument::fromJson(f.readAll()) : QJsonDocument();
            current = doc.isObject()
                && doc.object().value(QStringLiteral("deletedAt")).toString()
                       == it.value();
        }
        if (!current) {
            const QVariantMap t{{QStringLiteral("id"), it.key()},
                                {QStringLiteral("deletedAt"), it.value()}};
            if (!atomicWriteFile(path, QJsonDocument(
                    QJsonObject::fromVariantMap(t)).toJson(), true))
                problems << QStringLiteral(
                    "Could not write a deletion marker to the sync folder.");
        }
    }
    for (const QString& id : removedTombs)
        if (remoteTombs.contains(id))
            QFile::remove(tombsDir + QLatin1Char('/') + id
                          + QStringLiteral(".json"));

    QStringList parts;
    if (pushed) parts << QStringLiteral("%1 sent").arg(pushed);
    if (pulled) parts << QStringLiteral("%1 received").arg(pulled);
    if (conflicts)
        parts << QStringLiteral("%1 conflict cop%2")
                     .arg(conflicts)
                     .arg(conflicts == 1 ? QStringLiteral("y")
                                         : QStringLiteral("ies"));
    if (deleted) parts << QStringLiteral("%1 deleted").arg(deleted);
    if (smartDeleted)
        parts << QStringLiteral("%1 smart folder%2 deleted")
                     .arg(smartDeleted)
                     .arg(smartDeleted == 1 ? QString()
                                            : QStringLiteral("s"));
    if (foldersAdded)
        parts << QStringLiteral("%1 folder%2 added")
                     .arg(foldersAdded)
                     .arg(foldersAdded == 1 ? QString() : QStringLiteral("s"));
    if (foldersRenamed)
        parts << QStringLiteral("%1 folder%2 renamed")
                     .arg(foldersRenamed)
                     .arg(foldersRenamed == 1 ? QString()
                                              : QStringLiteral("s"));
    if (foldersDeleted)
        parts << QStringLiteral("%1 folder%2 deleted")
                     .arg(foldersDeleted)
                     .arg(foldersDeleted == 1 ? QString()
                                              : QStringLiteral("s"));
    m_lastSync = nowIso();
    m_lastSummary = parts.isEmpty() ? QStringLiteral("already up to date")
                                    : parts.join(QStringLiteral(" · "));
    if (!saveSyncState())
        problems << QStringLiteral("Could not save sync settings.");
    persistFolders();
    persist();
    if (!m_error.isEmpty()) problems << m_error;
    m_syncError = problems.join(QLatin1Char('\n'));
    m_syncing = false;
    emit changed();
    QVariantMap r{{QStringLiteral("ok"), problems.isEmpty()},
                  {QStringLiteral("pushed"), pushed},
                  {QStringLiteral("pulled"), pulled},
                  {QStringLiteral("conflicts"), conflicts},
                  {QStringLiteral("deleted"), deleted},
                  {QStringLiteral("smartDeleted"), smartDeleted},
                  {QStringLiteral("unchanged"), unchanged},
                  {QStringLiteral("foldersAdded"), foldersAdded},
                  {QStringLiteral("foldersDeleted"), foldersDeleted},
                  {QStringLiteral("foldersRenamed"), foldersRenamed},
                  {QStringLiteral("problems"), problems}};
    if (!problems.isEmpty()) r[QStringLiteral("error")] = problems.first();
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
    // batch586: screenshot QA state is armed only offscreen
    // with GLASS_SCREENSHOT (scripts/screenshots.sh); a leaked
    // session env must never preselect a production UI state.
    if (qEnvironmentVariable("QT_QPA_PLATFORM")
            != QLatin1String("offscreen")
        || qgetenv("GLASS_SCREENSHOT").isEmpty())
        return QString();
    return QString::fromLocal8Bit(qgetenv("GLASS_NOTES_STATE"));
}

// TextEdit has no lineHeight property in QML (assigning one is a
// fatal load error -- the window never opens). Leading lives on
// the document's block formats instead: merge the proportional
// factor into every block that lacks it. No-op when already set,
// so calling this on every text change neither pollutes the undo
// stack nor flips the modified flag; a fresh paragraph inherits
// its predecessor's block format, paste/load are the cases caught.
void NotesBackend::applyLineHeight(QObject* document, qreal factor) {
    auto* quickDoc = qobject_cast<QQuickTextDocument*>(document);
    if (!quickDoc || !quickDoc->textDocument() || factor <= 0) return;
    QTextDocument* doc = quickDoc->textDocument();
    bool needed = false;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        const QTextBlockFormat f = b.blockFormat();
        if (f.lineHeightType() != QTextBlockFormat::ProportionalHeight
            || qAbs(f.lineHeight() - factor * 100.0) > 0.5) {
            needed = true; break;
        }
    }
    if (!needed) return;
    const bool wasModified = doc->isModified();
    QTextCursor cursor(doc);
    cursor.beginEditBlock();
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        QTextBlockFormat fmt;
        fmt.setLineHeight(factor * 100.0,
                          QTextBlockFormat::ProportionalHeight);
        QTextCursor bc(b);
        bc.mergeBlockFormat(fmt);
    }
    cursor.endEditBlock();
    doc->setModified(wasModified);
}
