#include "backend.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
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
    std::sort(m_books.begin(), m_books.end(), [](const QVariant& a, const QVariant& b) {
        return a.toMap().value(QStringLiteral("title")).toString().toLower()
             < b.toMap().value(QStringLiteral("title")).toString().toLower();
    });
    emit changed();
}
QVariantList BooksBackend::search(const QString& query) const {
    if (query.trimmed().isEmpty()) return m_books;
    QVariantList out;
    for (const QVariant& v : m_books)
        if (v.toMap().value(QStringLiteral("title")).toString()
                .contains(query.trimmed(), Qt::CaseInsensitive)) out << v;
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
    QByteArray data = f.read(512 * 1024);
    QString text = QString::fromUtf8(data);
    if (fi.size() > data.size())
        text += QStringLiteral("\n\n[Showing the first 512 KB only.]");
    return {{QStringLiteral("ok"), true}, {QStringLiteral("text"), text}};
}
