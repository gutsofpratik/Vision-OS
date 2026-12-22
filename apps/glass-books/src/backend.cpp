#include "backend.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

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
    while (it.hasNext()) {
        QFileInfo fi(it.next());
        if (!exts.contains(fi.suffix().toLower())) continue;
        bool readable = fi.suffix().toLower() == QStringLiteral("txt")
                     || fi.suffix().toLower() == QStringLiteral("md");
        m_books << QVariantMap{
            {QStringLiteral("title"), fi.completeBaseName()},
            {QStringLiteral("path"), fi.absoluteFilePath()},
            {QStringLiteral("format"), fi.suffix().toUpper()},
            {QStringLiteral("sizeKb"), int(fi.size() / 1024)},
            {QStringLiteral("readable"), readable}};
    }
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
