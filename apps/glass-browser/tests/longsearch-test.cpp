// Backend batch718: a long search must open truncated to the
// URL cap, not fail outright. openInput percent-encoded
// text.left(8192) and then cleanIntakeUrl rejected the result
// for exceeding 8192 chars -- any search whose encoding expands
// past the cap (spaces, Hindi, emoji) returned "could not be
// opened" with no history row, however ordinary the text was.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QUrl>
#include <QUrlQuery>
#include <cstdio>
#include <sys/stat.h>
static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static bool writeExe(const QString& path, const QString& text) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(text.toUtf8());
    f.close();
    ::chmod(QFile::encodeName(path).constData(), 0755);
    return true;
}
static QString decodedQuery(const QString& url) {
    return QUrlQuery(QUrl(url)).queryItemValue(
        QStringLiteral("q"), QUrl::FullyDecoded);
}
static bool wellFormed(const QString& s) {
    for (int i = 0; i < s.size(); ++i) {
        if (s.at(i).isHighSurrogate()) {
            if (i + 1 >= s.size() || !s.at(i + 1).isLowSurrogate())
                return false;
            ++i;
        } else if (s.at(i).isLowSurrogate()
                   || s.at(i) == QChar(0xfffd)) {
            return false;
        }
    }
    return true;
}
static void checkLongSearch(BrowserBackend& b, const QString& input,
                            const QString& label) {
    const QString url = b.openInput(input);
    check(!url.isEmpty(), label + " long search opens (not refused)");
    check(url.startsWith(QStringLiteral("https://duckduckgo.com/?q=")),
          label + " search goes to DuckDuckGo");
    check(url.size() <= 8192,
          QStringLiteral("%1 URL within 8192 cap (got %2)")
              .arg(label).arg(url.size()));
    const QString query = decodedQuery(url);
    check(input.trimmed().startsWith(query) && query.size() > 500,
          QStringLiteral("%1 query is a substantial prefix (%2 chars)")
              .arg(label).arg(query.size()));
    check(wellFormed(query), label + " query has no split surrogate/FFFD");
    check(!b.history().isEmpty()
              && b.history().first().toMap()
                         .value(QStringLiteral("url")).toString() == url,
          label + " history records the opened search URL");
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-browser-test"));
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 1;
    const QString fakeDir = tmp.path() + "/fakebin";
    QDir().mkpath(fakeDir);
    QDir().mkpath(tmp.path() + "/home");
    qputenv("HOME", (tmp.path() + "/home").toLocal8Bit());
    qputenv("XDG_DATA_HOME", (tmp.path() + "/data").toLocal8Bit());
    qputenv("XDG_CONFIG_HOME", (tmp.path() + "/config").toLocal8Bit());
    writeExe(fakeDir + "/xdg-open", "#!/bin/sh\nexit 0\n");
    qputenv("PATH", (fakeDir + ":/usr/bin:/bin").toLocal8Bit());
    qputenv("GLASS_BROWSER_TEST_HARNESS", "1");

    BrowserBackend b;
    // Short search and bare host are unchanged.
    check(b.openInput(QStringLiteral("zebra trains"))
              == QStringLiteral("https://duckduckgo.com/?q=zebra%20trains"),
          "short search unchanged");
    check(b.openInput(QStringLiteral("example.com"))
              == QStringLiteral("https://example.com"),
          "bare host unchanged");
    // Long searches whose percent-encoding expands past the cap.
    checkLongSearch(b, QStringLiteral("vision os liquid glass ").repeated(600),
                    "ascii");
    checkLongSearch(b, QStringLiteral("दिल्ली मौसम ").repeated(400),
                    "hindi");
    checkLongSearch(b, QStringLiteral("😀 smile ").repeated(1500),
                    "emoji");
    checkLongSearch(b, QStringLiteral("a").repeated(20000),
                    "single-token");

    std::printf(failures ? "\n%d failure(s)\n" : "\nALL PASS\n", failures);
    return failures ? 1 : 0;
}
