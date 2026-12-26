// Backend batch338: stored bookmarks/history load must normalise
// drifted JSON instead of showing blank/duplicate rows and then
// persisting them canonically on the next write.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <cstdio>
static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static bool writeFile(const QString& path, const QByteArray& data) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}
static QJsonArray readArray(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).array();
}
int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-browser-test"));
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 1;
    qputenv("HOME", (tmp.path() + "/home").toLocal8Bit());
    qputenv("XDG_DATA_HOME", (tmp.path() + "/data").toLocal8Bit());
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const bool intake = argc > 1;

    if (intake) {
        // 200 valid history rows + a URL argument: the 200 cap
        // openInput enforces must also hold on intake.
        QJsonArray hist;
        for (int i = 0; i < 200; ++i)
            hist.append(QJsonObject{
                {"id", QStringLiteral("h%1").arg(i)},
                {"input", QStringLiteral("site%1.example").arg(i)},
                {"url", QStringLiteral("https://site%1.example/").arg(i)},
                {"when", QStringLiteral("2026-12-23T00:00:00")}});
        writeFile(dir + "/history.json",
                  QJsonDocument(hist).toJson());
        writeFile(dir + "/bookmarks.json", "[]");
        BrowserBackend b;
        check(b.history().size() == 200,
              QStringLiteral("intake keeps history capped at 200 (got %1)")
                  .arg(b.history().size()));
        check(!b.history().isEmpty()
                  && b.history().first().toMap()
                             .value(QStringLiteral("url")).toString()
                         == QStringLiteral("https://intake.example/"),
              QStringLiteral("intake row is newest"));
        check(readArray(dir + "/history.json").size() == 200,
              QStringLiteral("persisted intake history capped at 200"));
        std::printf(failures ? "\n%d failure(s)\n" : "\nALL PASS\n",
                    failures);
        return failures ? 1 : 0;
    }

    const QByteArray bookmarks = R"JSON([
      {"id":"keep1","title":"  Example  ","url":"  https://example.com/  "},
      "junk", 42, null, [], {},
      {"id":"keep1","title":"Dupe id","url":"https://dupe.example/"},
      {"title":"","url":"https://notitle.example/"},
      {"id":7,"title":9,"url":"https://wrongtypes.example/"},
      {"id":"blank","title":"Blank","url":"   "},
      {"id":"numurl","title":"Num","url":42},
      {"id":"nourl","title":"No url"}
    ])JSON";
    QJsonArray hist;
    hist.append(QJsonObject{{"id", "keep1"},
                            {"input", "  example.com "},
                            {"url", " https://example.com/ "},
                            {"when", "2026-12-23T10:00:00"}});
    hist.append(QStringLiteral("junk"));
    hist.append(QJsonObject{{"id", "keep1"},
                            {"input", 5},
                            {"url", "https://dupe.example/"},
                            {"when", 123}});
    hist.append(QJsonObject{{"id", "blank"}, {"input", "x"},
                            {"url", "  "}, {"when", "t"}});
    for (int i = 0; i < 250; ++i)
        hist.append(QJsonObject{
            {"id", QStringLiteral("h%1").arg(i)},
            {"input", QStringLiteral("site%1.example").arg(i)},
            {"url", QStringLiteral("https://site%1.example/").arg(i)},
            {"when", QStringLiteral("2026-12-23T00:00:00")}});
    writeFile(dir + "/bookmarks.json", bookmarks);
    writeFile(dir + "/history.json", QJsonDocument(hist).toJson());

    BrowserBackend b;
    check(b.bookmarks().size() == 4,
          QStringLiteral("only 4 real bookmarks load (got %1)")
              .arg(b.bookmarks().size()));
    QSet<QString> ids;
    bool idsOk = true, fieldsOk = true;
    for (const QVariant& v : b.bookmarks()) {
        const QVariantMap m = v.toMap();
        const QString id = m.value(QStringLiteral("id")).toString();
        if (id.isEmpty() || ids.contains(id)) idsOk = false;
        ids.insert(id);
        if (m.value(QStringLiteral("url")).toString().trimmed().isEmpty()
            || m.value(QStringLiteral("title")).toString().trimmed().isEmpty())
            fieldsOk = false;
    }
    check(idsOk, QStringLiteral("bookmark ids non-empty and unique"));
    check(fieldsOk, QStringLiteral("bookmark title/url non-empty"));
    check(!b.bookmarks().isEmpty()
              && b.bookmarks().first().toMap()
                         .value(QStringLiteral("title")).toString()
                     == QStringLiteral("Example")
              && b.bookmarks().first().toMap()
                         .value(QStringLiteral("url")).toString()
                     == QStringLiteral("https://example.com/"),
          QStringLiteral("bookmark title/url trimmed"));
    check(b.history().size() == 200,
          QStringLiteral("history capped at 200 on load (got %1)")
              .arg(b.history().size()));
    check(!b.history().isEmpty()
              && b.history().first().toMap()
                         .value(QStringLiteral("input")).toString()
                     == QStringLiteral("example.com"),
          QStringLiteral("history input trimmed"));

    // Removing the duplicate-id bookmark removes that row, not the
    // first row that shared its stored id.
    QString dupeId;
    for (const QVariant& v : b.bookmarks())
        if (v.toMap().value(QStringLiteral("url")).toString()
            == QStringLiteral("https://dupe.example/"))
            dupeId = v.toMap().value(QStringLiteral("id")).toString();
    b.removeBookmark(dupeId);
    bool keepStillThere = false, dupeGone = true;
    for (const QVariant& v : b.bookmarks()) {
        const QString url =
            v.toMap().value(QStringLiteral("url")).toString();
        if (url == QStringLiteral("https://example.com/"))
            keepStillThere = true;
        if (url == QStringLiteral("https://dupe.example/"))
            dupeGone = false;
    }
    check(keepStillThere && dupeGone,
          QStringLiteral("removeBookmark removes the exact row"));

    // The persist triggered above must write only normalised rows.
    const QJsonArray saved = readArray(dir + "/bookmarks.json");
    bool savedOk = saved.size() == 3;
    for (const QJsonValue& v : saved)
        savedOk = savedOk && v.isObject()
            && !v.toObject().value(QStringLiteral("url"))
                    .toString().trimmed().isEmpty();
    check(savedOk,
          QStringLiteral("persisted bookmarks are normalised only"));
    const QJsonArray savedHist = readArray(dir + "/history.json");
    check(savedHist.size() == 200,
          QStringLiteral("persisted history capped at 200 (got %1)")
              .arg(savedHist.size()));

    // Oversize bookmark store is capped, not instantiated whole.
    QJsonArray many;
    for (int i = 0; i < 10001; ++i)
        many.append(QJsonObject{
            {"id", QStringLiteral("b%1").arg(i)},
            {"title", QStringLiteral("Site %1").arg(i)},
            {"url", QStringLiteral("https://site%1.example/").arg(i)}});
    writeFile(dir + "/bookmarks.json", QJsonDocument(many).toJson());
    BrowserBackend b2;
    check(b2.bookmarks().size() == 10000,
          QStringLiteral("stored bookmarks capped at 10000 (got %1)")
              .arg(b2.bookmarks().size()));

    std::printf(failures ? "\n%d failure(s)\n" : "\nALL PASS\n", failures);
    return failures ? 1 : 0;
}
