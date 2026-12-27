#include "backend.h"
#include <QCollator>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QStandardPaths>
#include <QStringDecoder>
#include <sys/stat.h>

namespace {
// Backend batch468: the library scan runs on the GUI thread in
// the constructor and on every Refresh. It walked ~/Books
// recursively with no bound at all: a flooded folder loaded
// every matching file into m_books (and sorted it with per-
// comparison map lookups), freezing Books on open. Cap both
// the entries scanned and the books kept, and say so honestly
// when a cap is hit instead of silently truncating.
constexpr int kMaxBooks = 10000;
constexpr int kMaxScannedEntries = 50000;
constexpr int kMaxTitleChars = 512;

// QFileInfo::isFile() is true for character devices, and a FIFO
// named *.txt inside ~/Books passes every lexical/canonical
// check in readBook -- opening it ReadOnly then blocks forever
// waiting for a writer. Judge the real file type with stat
// (following symlinks, so a link to a regular book still lists
// and is still containment-judged in readBook).
bool isRegularFile(const QString& path) {
    struct stat st {};
    return ::stat(path.toUtf8().constData(), &st) == 0
        && S_ISREG(st.st_mode);
}

// A filename is attacker-controlled display text: bidi overrides
// and control characters in it spoof the sidebar/reader title
// (e.g. "Safe<U+202E>evil.txt"). Strip them for display only;
// the path stays byte-exact so the book still opens.
QString cleanTitle(const QFileInfo& fi) {
    QString raw = fi.completeBaseName();
    if (raw.trimmed().isEmpty()) raw = fi.fileName();
    QString out;
    out.reserve(raw.size());
    for (const QChar c : raw) {
        const QChar::Category cat = c.category();
        if (cat == QChar::Other_Control || cat == QChar::Other_Format
            || cat == QChar::Separator_Line
            || cat == QChar::Separator_Paragraph)
            continue;
        out.append(c);
        if (out.size() >= kMaxTitleChars) break;
    }
    out = out.trimmed();
    return out.isEmpty() ? QStringLiteral("Untitled") : out;
}
} // namespace

BooksBackend::BooksBackend(QObject* parent) : QObject(parent) { refresh(); }
QString BooksBackend::folder() const {
    return QStandardPaths::writableLocation(QStandardPaths::HomeLocation)
        + QStringLiteral("/Books");
}
void BooksBackend::refresh() {
    m_books.clear(); m_error.clear();
    QDir dir(folder());
    if (!dir.exists()) {
        m_error = QStringLiteral("No Books folder yet at ") + folder()
            + QStringLiteral(" — create it and add .txt or .md books, then Refresh.");
        emit changed(); return;
    }
    const QStringList exts = {QStringLiteral("txt"), QStringLiteral("md"),
        QStringLiteral("epub"), QStringLiteral("pdf"), QStringLiteral("mobi")};
    QDirIterator it(folder(), QDir::Files, QDirIterator::Subdirectories);
    int scanned = 0;
    bool truncated = false;
    while (it.hasNext()) {
        if (++scanned > kMaxScannedEntries
            || m_books.size() >= kMaxBooks) {
            truncated = true;
            break;
        }
        QFileInfo fi(it.next());
        if (!exts.contains(fi.suffix().toLower())) continue;
        if (!isRegularFile(fi.absoluteFilePath())) continue;
        bool readable = fi.suffix().toLower() == QStringLiteral("txt")
                     || fi.suffix().toLower() == QStringLiteral("md");
        m_books << QVariantMap{
            {QStringLiteral("title"), cleanTitle(fi)},
            {QStringLiteral("path"), fi.absoluteFilePath()},
            {QStringLiteral("format"), fi.suffix().toUpper()},
            // qint64, not int: a >2 TiB book wrapped sizeKb
            // negative through the int cast.
            {QStringLiteral("sizeKb"), qint64(fi.size() / 1024)},
            {QStringLiteral("readable"), readable}};
    }
    if (truncated)
        m_error = m_books.size() >= kMaxBooks
            ? QStringLiteral(
                  "Showing the first 10,000 books — your Books "
                  "folder holds more than Books can list at once.")
            : QStringLiteral(
                  "Your Books folder holds more files than Books "
                  "can scan at once — some books may be missing.");
    // Backend batch818: reading order, not codepoint order.
    // toLower() < put "Series 10" before "Series 2" and every
    // accented title (\u00c9mile) after Z, and equal titles kept
    // whatever order the directory walk happened to yield.
    // Collate in the user's locale with numeric runs by value;
    // a C/POSIX locale has no collation rules at all (Qt falls
    // back to codepoints, numeric mode included), so fall back
    // to en_US there rather than silently keeping codepoint
    // order. Ties break by title then path, so the list is
    // deterministic across refreshes.
    QLocale locale = QLocale::system();
    if (locale.language() == QLocale::C)
        locale = QLocale(QStringLiteral("en_US"));
    QCollator collator(locale);
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(m_books.begin(), m_books.end(),
              [&collator](const QVariant& a, const QVariant& b) {
        const QVariantMap ma = a.toMap(), mb = b.toMap();
        const QString ta = ma.value(QStringLiteral("title")).toString();
        const QString tb = mb.value(QStringLiteral("title")).toString();
        const int byTitle = collator.compare(ta, tb);
        if (byTitle != 0) return byTitle < 0;
        if (ta != tb) return ta < tb;
        return ma.value(QStringLiteral("path")).toString()
             < mb.value(QStringLiteral("path")).toString();
    });
    emit changed();
}
// Backend batch894: search compared contains(CaseInsensitive)
// only, so an unaccented query never found an accented title
// -- "cafe" missed "Café with Zoë", "sao paulo" missed "São
// Paulo Guide", and a composed query missed a decomposed
// filename (and vice versa). Fold both sides the way macOS
// Books search does: case-fold, decompose (NFD) and drop
// combining marks after Latin letters only (a Hindi/Thai mark
// is part of the word, never stripped), and expand the Latin
// letters that have no decomposition. Substring semantics and
// the searched field (title) are unchanged.
static QString bookSearchKey(const QString& in) {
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
        // Backend batch1193 (booksfold1193): punctuation joining
        // words defeated the match -- "sao-paulo" / "cafe,zoe" /
        // "cafe_with_zoe" found nothing. Fold punctuation and
        // symbols to a word separator on both sides.
        if (!c.isLetterOrNumber()) {
            if (!out.isEmpty() && !out.endsWith(QLatin1Char(' ')))
                out += QLatin1Char(' ');
            lastBase = 0;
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
    return out.trimmed();
}
QVariantList BooksBackend::search(const QString& query) const {
    if (query.trimmed().isEmpty()) return m_books;
    // Backend batch1193 (booksfold1193): batch894 folded
    // diacritics but still matched the whole query as one
    // substring, so "zoe cafe" (words out of title order) and
    // "soren resume" found nothing. Match every folded word
    // against the folded title, as in Help/Music search. A
    // query of only combining marks or punctuation folds to
    // no words: no hits, never everything.
    const QStringList words = bookSearchKey(query).split(
        QLatin1Char(' '), Qt::SkipEmptyParts);
    if (words.isEmpty()) return {};
    QVariantList out;
    for (const QVariant& v : m_books) {
        const QString title = bookSearchKey(
            v.toMap().value(QStringLiteral("title")).toString());
        bool all = true;
        for (const QString& word : words) {
            if (!title.contains(word)) { all = false; break; }
        }
        if (all) out << v;
    }
    return out;
}
QVariantMap BooksBackend::readBook(const QString& path) const {
    // Only files inside ~/Books, only text formats, capped at 512 KB.
    QString clean = QDir::cleanPath(path);
    if (!clean.startsWith(QDir::cleanPath(folder()) + QLatin1Char('/')))
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("text"), QStringLiteral("That file is outside your Books folder.")}};
    // Security batch115: the lexical prefix check above does not
    // stop a symlink inside ~/Books (a book file, or a subfolder)
    // pointing outside it -- the reader would happily disclose
    // e.g. a credential file renamed evil.txt by the link. Judge
    // the canonical target against the canonical Books folder,
    // and open the canonical path that was judged.
    const QString canon = QFileInfo(clean).canonicalFilePath();
    if (!canon.isEmpty()) {
        QString canonFolder = QFileInfo(folder()).canonicalFilePath();
        if (canonFolder.isEmpty())
            canonFolder = QDir::cleanPath(folder());
        if (!canon.startsWith(canonFolder + QLatin1Char('/')))
            return {{QStringLiteral("ok"), false},
                    {QStringLiteral("text"), QStringLiteral("That file is outside your Books folder.")}};
        clean = canon;
    }
    QFileInfo fi(clean);
    QString suf = fi.suffix().toLower();
    if (suf != QStringLiteral("txt") && suf != QStringLiteral("md"))
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("text"), QStringLiteral("The built-in reader opens .txt and .md only. ")
                    + fi.suffix().toUpper()
                    + QStringLiteral(" reading is not built yet — the file is listed so you can see it is there.")}};
    // Backend batch468: refuse non-regular files before opening
    // -- a FIFO/device named *.txt inside ~/Books would block
    // the open (FIFO) or stream unbounded (device) instead of
    // erroring. The 512 KB read cap below never gets a chance.
    if (!isRegularFile(clean))
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("text"), QStringLiteral("That is not a regular book file.")}};
    QFile f(clean);
    if (!f.open(QIODevice::ReadOnly))
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("text"), QStringLiteral("Could not open this file.")}};
    // Backend batch693: every book was decoded as UTF-8, so a
    // BOM-marked UTF-16 book (Windows Notepad's .txt default)
    // rendered NUL-separated garble and the 512 KB cut could
    // split a multi-byte character into U+FFFD. Sniff the BOM
    // the way Text does (UTF-16 only with one; no BOM stays
    // UTF-8), read one byte past the cap so truncation is
    // judged from the bytes actually read, and drop a partial
    // character the cut left behind instead of showing it.
    constexpr qint64 kCap = 512 * 1024;
    QByteArray data = f.read(kCap + 1);
    const bool truncated = data.size() > kCap;
    if (truncated) data.chop(data.size() - kCap);
    QStringConverter::Encoding encoding = QStringConverter::Utf8;
    int bomBytes = 0;
    if (data.startsWith(QByteArray("\xff\xfe\x00\x00", 4))
        || data.startsWith(QByteArray("\x00\x00\xfe\xff", 4)))
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("text"), QStringLiteral("UTF-32 books are not supported by the built-in reader yet.")}};
    if (data.startsWith(QByteArray("\xff\xfe", 2))) {
        encoding = QStringConverter::Utf16LE; bomBytes = 2;
    } else if (data.startsWith(QByteArray("\xfe\xff", 2))) {
        encoding = QStringConverter::Utf16BE; bomBytes = 2;
    } else if (data.startsWith(QByteArray("\xef\xbb\xbf", 3))) {
        bomBytes = 3;
    }
    QByteArray body = data.mid(bomBytes);
    if (truncated && encoding == QStringConverter::Utf8) {
        // Back off an incomplete trailing UTF-8 sequence (lead
        // byte whose continuation bytes the cut took).
        int i = body.size() - 1, cont = 0;
        while (i >= 0 && cont < 3
               && (uchar(body.at(i)) & 0xC0) == 0x80) { --i; ++cont; }
        if (i >= 0) {
            const uchar lead = uchar(body.at(i));
            const int need = lead >= 0xF0 ? 3 : lead >= 0xE0 ? 2
                             : lead >= 0xC0 ? 1 : 0;
            if (need > cont) body.chop(body.size() - i);
        }
    }
    if (encoding != QStringConverter::Utf8 && body.size() % 2 != 0)
        body.chop(1); // cut (or file) ends mid code unit
    QStringDecoder decoder(encoding);
    QString text = decoder.decode(body);
    if (truncated && !text.isEmpty()
        && text.back().isHighSurrogate())
        text.chop(1); // cut between surrogate halves
    if (truncated)
        text += QStringLiteral("\n\n[Showing the first 512 KB only.]");
    return {{QStringLiteral("ok"), true}, {QStringLiteral("text"), text}};
}
