// Backend batch468: Books library scan (refresh) + reader must
// stay bounded and prompt on hostile ~/Books contents: a planted
// FIFO named *.txt must not be listed as a readable book nor hang
// readBook on open, the scan must cap how many books it loads,
// sizeKb must not wrap negative for a multi-TB (sparse) book, and
// bidi/control characters in a filename must not spoof the title
// shown in the sidebar/reader. Normal books unchanged.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static void check(const char* name, bool ok) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    std::fflush(stdout);
    if (!ok) ++failures;
}
static bool writeFile(const QString& path, const QByteArray& data) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}
static QVariantMap findBook(const QVariantList& books, const QString& suffix) {
    for (const QVariant& v : books) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("path")).toString().endsWith(suffix))
            return m;
    }
    return {};
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir home;
    if (!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    const QString books = home.path() + QStringLiteral("/Books");
    QDir().mkpath(books + QStringLiteral("/sub"));
    writeFile(books + QStringLiteral("/Real Book.txt"), "REAL BOOK\n");
    writeFile(books + QStringLiteral("/sub/nested.md"), "NESTED BOOK\n");
    writeFile(books + QStringLiteral("/Manual.pdf"), "%PDF-fake");
    // Backend batch818: library order is reading order, not
    // codepoint order -- series volumes by number, accented
    // titles with their base letter.
    for (const char* n : {"Series 1.txt", "Series 2.txt",
                          "Series 10.txt", "Zebra.txt"})
        writeFile(books + QLatin1Char('/') + QLatin1String(n), "x\n");
    writeFile(books + QStringLiteral("/\u00c9mile.txt"), "x\n");
    QDir().mkpath(books + QStringLiteral("/a"));
    QDir().mkpath(books + QStringLiteral("/z"));
    writeFile(books + QStringLiteral("/a/Same.txt"), "x\n");
    writeFile(books + QStringLiteral("/z/Same.txt"), "x\n");
    // Bidi-override + control characters in the filename.
    const QString spoofName = QStringLiteral("Safe\u202Eevil\u0007.txt");
    writeFile(books + QLatin1Char('/') + spoofName, "SPOOF\n");
    // Sparse 3 TiB book: sizeKb must stay positive and exact-ish.
    {
        QFile big(books + QStringLiteral("/Huge.txt"));
        if (big.open(QIODevice::WriteOnly))
            big.resize(qint64(3) * 1024 * 1024 * 1024 * 1024);
    }
    // Planted FIFO masquerading as a readable book.
    const QString fifo = books + QStringLiteral("/Pipe.txt");
    ::mkfifo(fifo.toUtf8().constData(), 0600);

    BooksBackend backend;
    const QVariantList listed = backend.books();
    check("normal txt book listed readable",
          findBook(listed, QStringLiteral("/Real Book.txt"))
                  .value(QStringLiteral("readable")).toBool());
    check("nested md book listed",
          !findBook(listed, QStringLiteral("/sub/nested.md")).isEmpty());
    check("pdf listed not readable",
          !findBook(listed, QStringLiteral("/Manual.pdf")).isEmpty()
              && !findBook(listed, QStringLiteral("/Manual.pdf"))
                      .value(QStringLiteral("readable")).toBool());
    check("FIFO book not listed as a book",
          findBook(listed, QStringLiteral("/Pipe.txt")).isEmpty());
    const QVariantMap huge = findBook(listed, QStringLiteral("/Huge.txt"));
    check("sizeKb does not wrap negative on 3 TiB book",
          huge.value(QStringLiteral("sizeKb")).toLongLong()
              == qint64(3) * 1024 * 1024 * 1024);
    const QVariantMap spoof = findBook(listed, spoofName);
    const QString title = spoof.value(QStringLiteral("title")).toString();
    check("title carries no bidi/control spoof characters",
          !title.contains(QChar(0x202E)) && !title.contains(QChar(0x0007))
              && title.contains(QStringLiteral("Safe")));

    auto titleIndex = [&](const QString& title) {
        for (int i = 0; i < listed.size(); ++i)
            if (listed[i].toMap().value(QStringLiteral("title"))
                    .toString() == title)
                return i;
        return -1;
    };
    check("series volumes order by number, not codepoint",
          titleIndex(QStringLiteral("Series 1")) >= 0
              && titleIndex(QStringLiteral("Series 1"))
                     < titleIndex(QStringLiteral("Series 2"))
              && titleIndex(QStringLiteral("Series 2"))
                     < titleIndex(QStringLiteral("Series 10")));
    check("accented title sorts with its base letter, not after Z",
          titleIndex(QStringLiteral("\u00c9mile")) >= 0
              && titleIndex(QStringLiteral("\u00c9mile"))
                     < titleIndex(QStringLiteral("Zebra")));
    {
        QStringList samePaths;
        for (const QVariant& v : listed)
            if (v.toMap().value(QStringLiteral("title")).toString()
                    == QStringLiteral("Same"))
                samePaths << v.toMap()
                                 .value(QStringLiteral("path"))
                                 .toString();
        check("equal titles order deterministically by path",
              samePaths.size() == 2
                  && samePaths[0].contains(QStringLiteral("/a/Same.txt"))
                  && samePaths[1].contains(QStringLiteral("/z/Same.txt")));
    }

    const QVariantMap real =
        backend.readBook(books + QStringLiteral("/Real Book.txt"));
    check("normal book still reads",
          real.value(QStringLiteral("ok")).toBool()
              && real.value(QStringLiteral("text")).toString()
                     .contains(QStringLiteral("REAL BOOK")));

    // Unbounded scan: flood the folder past the cap and refresh.
    QDir().mkpath(books + QStringLiteral("/flood"));
    for (int i = 0; i < 10050; ++i)
        writeFile(books + QStringLiteral("/flood/b%1.txt").arg(i), "x");
    backend.refresh();
    check("library scan caps loaded books at 10000",
          backend.books().size() <= 10000);
    check("cap is reported honestly in error",
          backend.error().contains(QStringLiteral("10,000"))
              || backend.error().contains(QStringLiteral("10000")));

    // Last: opening the FIFO must refuse promptly, never hang.
    const QVariantMap pipe = backend.readBook(fifo);
    check("readBook on FIFO refuses promptly",
          !pipe.value(QStringLiteral("ok")).toBool());

    std::printf(failures ? "%d FAIL\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
