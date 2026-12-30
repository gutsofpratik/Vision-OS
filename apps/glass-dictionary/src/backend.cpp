#include "backend.h"
#include <QFile>
#include <QTextStream>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include "../../../common/glassprivatestore.h"
#include <QSet>
#include <QStandardPaths>
#include <QUuid>
namespace {
QString dataFile(const QString& name) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
// Backend batch363: the stored list was loaded raw. Drifted rows
// reached QML/search unchecked -- search() QVariant-coerced a
// stored numeric word 123 into a searchable "123", blank and
// non-object rows inflated the "Your words" count, wrong-typed
// definitions went to QML raw, duplicate/missing ids shadowed
// removeWord, the user-word search loop had no cap (the system
// loop caps at 60, so 200 matches built 200 QML rows), and the
// next persist wrote it all back canonically. The unbounded
// readAll() also blocked the constructor on a FIFO/device and
// streamed a huge store whole. Load only a regular file within
// a generous bound, and keep only canonical rows: distinct
// non-empty ids (healed when missing/duplicate/non-string), a
// real word (addWord has always required one), string fields
// trimmed like addWord.
constexpr qint64 kMaxUserWordsBytes = 8 * 1024 * 1024;
constexpr int kMaxUserWords = 10000;
constexpr int kMaxSearchRows = 60;
QString storedString(const QVariantMap& row, const QString& key) {
    const QVariant v = row.value(key);
    return v.typeId() == QMetaType::QString ? v.toString().trimmed()
                                             : QString();
}
QVariantList normalizeStoredUserWords(const QVariantList& stored) {
    QVariantList out;
    QSet<QString> seenIds;
    for (const QVariant& v : stored) {
        if (out.size() >= kMaxUserWords) break;
        if (v.typeId() != QMetaType::QVariantMap) continue;
        const QVariantMap row = v.toMap();
        const QString word = storedString(row, QStringLiteral("word"));
        if (word.isEmpty()) continue;
        QString id = storedString(row, QStringLiteral("id"));
        if (id.isEmpty() || seenIds.contains(id)) {
            do { id = newId(); } while (seenIds.contains(id));
        }
        seenIds.insert(id);
        out << QVariantMap{
            {QStringLiteral("id"), id},
            {QStringLiteral("word"), word},
            {QStringLiteral("definition"),
             storedString(row, QStringLiteral("definition"))}};
    }
    return out;
}
QVariantList loadList(const QString& name) {
    const QString path = dataFile(name);
    const QFileInfo info(path);
    if (!info.isFile() || info.size() > kMaxUserWordsBytes) return {};
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray raw = f.read(kMaxUserWordsBytes + 1);
    if (raw.size() > kMaxUserWordsBytes) return {};
    QJsonParseError e; auto doc = QJsonDocument::fromJson(raw, &e);
    if (e.error != QJsonParseError::NoError || !doc.isArray()) return {};
    return normalizeStoredUserWords(doc.array().toVariantList());
}
// Backend batch643: the loader refuses a store past
// kMaxUserWordsBytes whole, but addWord had no size check --
// one pasted definition past 8 MiB saved "successfully" and
// every user word vanished on the next launch. The invariant
// belongs at write time: never persist a store the loader
// would refuse. Serialise compact (the indented form could
// also expand a near-bound store past the bound on re-save).
QByteArray serializeList(const QVariantList& list) {
    return QJsonDocument(QJsonArray::fromVariantList(list))
        .toJson(QJsonDocument::Compact);
}
bool saveList(const QString& name, const QVariantList& list) {
    const QByteArray raw = serializeList(list);
    if (raw.size() > kMaxUserWordsBytes) return false;
    // Security batch1155: dictionary.json is the user's own
    // words and definitions. A bare QFile WriteOnly|Truncate
    // landed default-umask 0644 (other local accounts could
    // read them wherever the home directory is traversable;
    // Passwords/Notes/Messages/Contacts/Calendar/Mail/Browser/
    // Reminders/Stickies save 0600), Truncate followed a
    // planted symlink at the store path and overwrote its
    // target outside AppData (a dangling link created its
    // target), a FIFO store blocked addWord on open, and the
    // previous store was destroyed before the write. Drop the
    // link first so the save lands as a regular file here,
    // write via QSaveFile checked (write + flush, so a short
    // write never commits a truncated temp over the previous
    // store), and set 0600 on the open temp so the renamed
    // store is owner-only from birth (a pre-existing loose
    // store tightens on this save; the rename also replaces a
    // FIFO entry instead of blocking on it).
    const QString path = dataFile(name);
    if (!GlassPrivateStore::prepareSave(path)) return false;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    if (f.write(raw) != raw.size() || !f.flush()) {
        f.cancelWriting();
        return false;
    }
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    if (!f.commit()) return false;
    QFile::setPermissions(path,
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}

// Backend batch828: search compared toLower() only, so an
// unaccented query never found an accented word -- "cafe"
// missed the user's own "café" and the system wordlist's
// café/résumé/naïve alike. Fold both sides the way macOS
// Dictionary lookup does: case-fold, decompose (NFD) and drop
// combining marks, and expand the letters that have no
// decomposition (æ/œ/ß/ø/đ/ł/þ/ð). Prefix semantics, the
// 60-row cap and result order are unchanged.
QString dictionarySearchKey(const QString& in) {
    // Backend batch1168 (searchkey1168): the fold above got
    // equivalence wrong both ways. (1) Punctuation variants were
    // distinct letters: a user word pasted from the web carries
    // a curly apostrophe (don\u2019t) / non-breaking hyphen
    // (well\u2011known) while the system list and the keyboard
    // carry ASCII, so "don't" never found the user's own word
    // and a curly query never found the system's. Fold
    // apostrophe and dash variants to ASCII before decomposing
    // (U+00B4 would otherwise decompose to space + mark).
    // (2) Every combining mark was dropped, so a Hindi vowel
    // sign -- part of the word, never an accent -- folded away
    // and "\u0915\u0924" matched "\u0915\u093f\u0924\u093e\u092c".
    // Drop marks after Latin letters only, as Contacts
    // (batch863) and Books (batch894) already do.
    QString folded = in.trimmed();
    for (QChar& c : folded) {
        switch (c.unicode()) {
        case 0x2018: case 0x2019: case 0x02bc: case 0x2032:
        case 0x0060: case 0x00b4:
            c = QLatin1Char('\''); break;
        case 0x2010: case 0x2011: case 0x2012: case 0x2013:
        case 0x2014: case 0x2212:
            c = QLatin1Char('-'); break;
        default: break;
        }
    }
    const QString decomposed =
        folded.toCaseFolded().normalized(QString::NormalizationForm_D);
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
} // namespace

DictionaryBackend::DictionaryBackend(QObject* parent) : QObject(parent) {
    const QStringList candidates = {
        QStringLiteral("/usr/share/dict/words"),
        QStringLiteral("/usr/share/dict/american-english"),
        QStringLiteral("/usr/share/dict/british-english"),
        QStringLiteral("/usr/share/hunspell/en_US.dic")};
    for (const QString& path : candidates) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) continue;
        QTextStream in(&f);
        while (!in.atEnd() && m_words.size() < 300000) {
            QString w = in.readLine().trimmed();
            int slash = w.indexOf(QLatin1Char('/')); // hunspell flags
            if (slash > 0) w = w.left(slash);
            if (!w.isEmpty() && !w[0].isDigit()) m_words << w;
        }
        if (!m_words.isEmpty()) { m_wordlistPath = path; break; }
    }
    m_userWords = loadList(QStringLiteral("dictionary.json"));
}
QVariantList DictionaryBackend::search(const QString& query) const {
    const QString q = dictionarySearchKey(query);
    QVariantList out;
    if (q.isEmpty()) return out;
    for (const QVariant& v : m_userWords) {
        if (out.size() >= kMaxSearchRows) break;
        QVariantMap m = v.toMap();
        if (dictionarySearchKey(
                m.value(QStringLiteral("word")).toString()).startsWith(q))
            out << QVariantMap{{QStringLiteral("word"), m.value(QStringLiteral("word"))},
                {QStringLiteral("definition"), m.value(QStringLiteral("definition"))},
                {QStringLiteral("source"), QStringLiteral("Your word")}};
    }
    for (const QString& w : m_words) {
        if (out.size() >= kMaxSearchRows) break;
        if (dictionarySearchKey(w).startsWith(q))
            out << QVariantMap{{QStringLiteral("word"), w},
                {QStringLiteral("definition"), QString()},
                {QStringLiteral("source"), QStringLiteral("System wordlist")}};
    }
    return out;
}
void DictionaryBackend::persist() {
    m_error = saveList(QStringLiteral("dictionary.json"), m_userWords) ? QString()
        : QStringLiteral("Could not write dictionary.json in the app data folder.");
    emit changed();
}
void DictionaryBackend::addWord(const QString& word, const QString& definition) {
    if (word.trimmed().isEmpty()) return;
    if (m_userWords.size() >= kMaxUserWords) {
        m_error = QStringLiteral("Your word list is full.");
        emit changed(); return;
    }
    QVariantList candidate = m_userWords;
    candidate.prepend(QVariantMap{{QStringLiteral("id"), newId()},
        {QStringLiteral("word"), word.trimmed()},
        {QStringLiteral("definition"), definition.trimmed()}});
    if (serializeList(candidate).size() > kMaxUserWordsBytes) {
        m_error = QStringLiteral(
            "That word or definition is too long to save.");
        emit changed(); return;
    }
    m_userWords = candidate;
    persist();
}
void DictionaryBackend::removeWord(const QString& id) {
    // Empty/unknown id removes nothing; do not rewrite the store
    // (batch363: it used to persist -- and could delete a
    // blank-id row the user never selected).
    const QString useId = id.trimmed();
    if (useId.isEmpty()) return;
    for (int i = 0; i < m_userWords.size(); ++i)
        if (m_userWords[i].toMap().value(QStringLiteral("id")).toString() == useId) {
            m_userWords.removeAt(i); persist(); return; }
}
