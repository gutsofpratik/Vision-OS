// Backend batch878: a bare loopback address typed in the address
// field (localhost:5173, 127.0.0.1:8000, [::1]:8080 -- the local
// dev server the user just started) was normalised to https://,
// which the plain-http dev server cannot answer, or ([::1]) sent
// to web search. Browsers open bare loopback hosts over http;
// remote bare hosts stay https, and lookalikes (127.evil.example,
// localhost.evil.example) must never be downgraded.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
#include <sys/stat.h>
static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-browser-test"));
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 1;
    const QString fakeDir = tmp.path() + QStringLiteral("/fakebin");
    QDir().mkpath(fakeDir);
    QDir().mkpath(tmp.path() + QStringLiteral("/home"));
    qputenv("HOME", (tmp.path() + "/home").toLocal8Bit());
    qputenv("XDG_DATA_HOME", (tmp.path() + "/data").toLocal8Bit());
    qputenv("XDG_CONFIG_HOME", (tmp.path() + "/config").toLocal8Bit());
    {
        QFile f(fakeDir + QStringLiteral("/xdg-open"));
        if (!f.open(QIODevice::WriteOnly)) return 1;
        f.write("#!/bin/sh\nexit 0\n");
        f.close();
        ::chmod(QFile::encodeName(fakeDir + QStringLiteral("/xdg-open")).constData(), 0755);
    }
    qputenv("PATH", (fakeDir + ":/usr/bin:/bin").toLocal8Bit());
    qputenv("GLASS_BROWSER_TEST_HARNESS", "1");

    BrowserBackend b;
    auto opens = [&b](const QString& in, const QString& want) {
        const QString got = b.openInput(in);
        check(got == want, QStringLiteral("openInput %1 -> %2 (got %3)")
                               .arg(in, want, got));
    };
    opens(QStringLiteral("localhost:5173"), QStringLiteral("http://localhost:5173"));
    opens(QStringLiteral("localhost"), QStringLiteral("http://localhost"));
    opens(QStringLiteral("app.localhost:3000/path"), QStringLiteral("http://app.localhost:3000/path"));
    opens(QStringLiteral("127.0.0.1:8000"), QStringLiteral("http://127.0.0.1:8000"));
    opens(QStringLiteral("127.5.0.9:8000/x"), QStringLiteral("http://127.5.0.9:8000/x"));
    opens(QStringLiteral("[::1]:8080"), QStringLiteral("http://[::1]:8080"));
    opens(QStringLiteral("example.com"), QStringLiteral("https://example.com"));
    opens(QStringLiteral("127.evil.example"), QStringLiteral("https://127.evil.example"));
    opens(QStringLiteral("localhost.evil.example"), QStringLiteral("https://localhost.evil.example"));
    opens(QStringLiteral("https://localhost:8443"), QStringLiteral("https://localhost:8443"));
    opens(QStringLiteral("http://example.com"), QStringLiteral("http://example.com"));
    check(b.openInput(QStringLiteral("hello world"))
              .startsWith(QStringLiteral("https://duckduckgo.com/?q=")),
          QStringLiteral("plain words still search"));
    check(!b.openInput(QStringLiteral("127.999.0.1")).startsWith(QStringLiteral("http://")),
          QStringLiteral("invalid 127.999.0.1 never downgraded to http"));

    auto bookmarks = [&b](const QString& in, const QString& want) {
        b.addBookmark(in, in);
        const QString got = b.bookmarks().isEmpty()
            ? QString()
            : b.bookmarks().last().toMap().value(QStringLiteral("url")).toString();
        check(got == want, QStringLiteral("addBookmark %1 -> %2 (got %3)")
                               .arg(in, want, got));
    };
    bookmarks(QStringLiteral("localhost:5173"), QStringLiteral("http://localhost:5173"));
    bookmarks(QStringLiteral("[::1]:8080"), QStringLiteral("http://[::1]:8080"));
    bookmarks(QStringLiteral("example.net/page"), QStringLiteral("https://example.net/page"));

    std::printf(failures ? "\n%d failure(s)\n" : "\nALL PASS\n", failures);
    return failures ? 1 : 0;
}
