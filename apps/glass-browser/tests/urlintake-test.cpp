// Security batch446: scheme-handler argv intake (initialUrl) must
// not persist attacker URLs verbatim: credentials, bidi/control
// spoofing, oversize bloat, unbounded history growth. Bookmarks
// likewise only store cleaned http/https/file addresses.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QString readAll(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}
static bool hasSpoof(const QString& s) {
    for (QChar c : s)
        if (c.category() == QChar::Other_Control
            || c.category() == QChar::Other_Format)
            return true;
    return false;
}

int main(int argc, char* argv[]) {
    Q_UNUSED(argc); Q_UNUSED(argv);
    const QString scenario = qEnvironmentVariable("URLINTAKE_SCENARIO");
    // Build the argv a scheme-handler launch would carry.
    std::string arg;
    if (scenario == QStringLiteral("legit"))
        arg = "https://example.com/path?q=vision%20os#top";
    else if (scenario == QStringLiteral("oversize"))
        arg = "https://example.com/" + std::string(100000, 'a');
    else // hostile: credentials + bidi override + CR/LF in one URL
        arg = "https://alice:secretpass@example.com/\xe2\x80\xae"
              "moc.elpmaxe\r\nSet-Cookie:x";
    std::vector<char*> fakeArgv;
    std::string prog = "glass-browser";
    fakeArgv.push_back(prog.data());
    fakeArgv.push_back(arg.data());
    fakeArgv.push_back(nullptr);
    int fakeArgc = 2;
    QCoreApplication app(fakeArgc, fakeArgv.data());
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-browser-test"));

    QTemporaryDir tmp;
    if (!tmp.isValid()) return 1;
    qputenv("HOME", (tmp.path() + "/home").toLocal8Bit());
    QDir().mkpath(tmp.path() + "/home");
    qputenv("XDG_DATA_HOME", (tmp.path() + "/data").toLocal8Bit());
    qputenv("XDG_CONFIG_HOME", (tmp.path() + "/config").toLocal8Bit());
    // Seed 250 history rows: intake must trim to the 200 cap that
    // openInput already enforces, not grow without bound.
    const QString dataDir = tmp.path() + "/data/GlassOS/glass-browser-test";
    QDir().mkpath(dataDir);
    QJsonArray seed;
    for (int i = 0; i < 250; ++i)
        seed << QJsonObject{{QStringLiteral("id"), QString::number(i)},
                            {QStringLiteral("input"), QStringLiteral("https://old.example/")},
                            {QStringLiteral("url"), QStringLiteral("https://old.example/")},
                            {QStringLiteral("when"), QStringLiteral("2026-01-01T00:00:00")}};
    {
        QFile f(dataDir + "/history.json");
        if (!f.open(QIODevice::WriteOnly)) return 1;
        f.write(QJsonDocument(seed).toJson());
    }

    BrowserBackend b;
    const QString histFile = readAll(dataDir + "/history.json");
    if (scenario == QStringLiteral("legit")) {
        check(b.initialUrl() == QStringLiteral("https://example.com/path?q=vision%20os#top"),
              "legit intake URL preserved verbatim");
        check(!b.history().isEmpty()
                  && b.history().first().toMap().value(QStringLiteral("url")).toString()
                         == b.initialUrl(),
              "legit intake recorded in history");
    } else if (scenario == QStringLiteral("oversize")) {
        check(b.initialUrl().size() <= 8192,
              QStringLiteral("oversize intake capped/rejected (initialUrl %1 chars)")
                  .arg(b.initialUrl().size()));
        check(histFile.size() < 200000,
              QStringLiteral("history.json not bloated by oversize intake (%1 bytes)")
                  .arg(histFile.size()));
    } else {
        check(!b.initialUrl().contains(QStringLiteral("secretpass"))
                  && !b.initialUrl().contains(QStringLiteral("alice")),
              "intake credentials stripped from initialUrl");
        check(!histFile.contains(QStringLiteral("secretpass"))
                  && !histFile.contains(QStringLiteral("alice")),
              "intake credentials never persisted to history.json");
        check(!hasSpoof(b.initialUrl()) && !histFile.contains(QStringLiteral("\u202E")) && !histFile.contains(QLatin1Char('\r')),
              "bidi/control spoof chars stripped from intake + history");
        check(b.initialUrl().startsWith(QStringLiteral("https://example.com/")),
              "cleaned intake still names the real host");
    }
    check(b.history().size() <= 200,
          QStringLiteral("history trimmed to 200 on intake (got %1)")
              .arg(b.history().size()));

    // Bookmarks: only cleaned http/https/file, no credentials,
    // no spoofed/oversize titles.
    const int before = b.bookmarks().size();
    b.addBookmark(QStringLiteral("evil"), QStringLiteral("javascript:alert(1)"));
    check(b.bookmarks().size() == before, "javascript: bookmark rejected");
    b.addBookmark(QStringLiteral("data"), QStringLiteral("data:text/html,<script>1</script>"));
    check(b.bookmarks().size() == before, "data: bookmark rejected");
    b.addBookmark(QStringLiteral("ok\u202Etitle"),
                  QStringLiteral("https://bob:hunter2@example.org/page"));
    check(b.bookmarks().size() == before + 1, "https bookmark accepted");
    if (b.bookmarks().size() == before + 1) {
        const QVariantMap bm = b.bookmarks().last().toMap();
        check(bm.value(QStringLiteral("url")).toString()
                  == QStringLiteral("https://example.org/page"),
              "bookmark credentials stripped");
        check(!hasSpoof(bm.value(QStringLiteral("title")).toString()),
              "bookmark title spoof chars stripped");
    }
    b.addBookmark(QStringLiteral("example.net"), QStringLiteral("example.net/page"));
    check(b.bookmarks().size() == before + 2
              && b.bookmarks().last().toMap().value(QStringLiteral("url")).toString()
                     == QStringLiteral("https://example.net/page"),
          "bare-host bookmark still works as https");
    const QString bmFile = readAll(dataDir + "/bookmarks.json");
    check(!bmFile.contains(QStringLiteral("hunter2"))
              && !bmFile.contains(QStringLiteral("javascript:")),
          "bookmarks.json carries no credentials or script scheme");

    std::printf(failures ? "\n%d failure(s)\n" : "\nALL PASS\n", failures);
    return failures ? 1 : 0;
}
