// Backend batch363: stored dictionary.json load normalization.
// Drifted rows (missing/duplicate/non-string ids, blank or
// non-string words, wrong-typed definitions, non-object rows)
// must not reach QML/search raw: search() QVariant-coerced a
// stored numeric word 123 into a "123" match, blank rows
// inflated the "Your words" count, duplicate ids shadowed
// removeWord, the user-word search loop had no 60 cap (the
// system loop does), and the next persist wrote the junk back
// canonically. A FIFO/oversize store must not block or stream
// unbounded into the constructor.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSet>
#include <QStandardPaths>
#include <cstdio>
#include <sys/stat.h>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    std::fflush(stdout);
    if (!ok) ++failures;
}
static QString storePath() {
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/dictionary.json");
}
static void seed(const QByteArray& bytes) {
    QFile::remove(storePath());
    QFile f(storePath());
    if (f.open(QIODevice::WriteOnly)) { f.write(bytes); f.close(); }
}
static QByteArray readStore() {
    QFile f(storePath());
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static QVariantMap byWord(const QVariantList& list, const QString& word) {
    for (const QVariant& v : list) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("word")).toString() == word) return m;
    }
    return {};
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-dictionary"));

    // Normal store: exact rows, stored (newest-first) order kept.
    seed("[{\"id\":\"b1\",\"word\":\"beta\",\"definition\":\"second\"},"
         "{\"id\":\"a1\",\"word\":\"alpha\",\"definition\":\"first\"}]");
    {
        DictionaryBackend b;
        const QVariantList c = b.userWords();
        check(c.size() == 2 && byWord(c, "alpha").value("id") == "a1"
                  && byWord(c, "beta").value("definition") == "second",
              "normal store loads exact");
        check(c.size() == 2
                  && c[0].toMap().value("word") == "beta"
                  && c[1].toMap().value("word") == "alpha",
              "normal store keeps stored order");
        const QVariantList hits = b.search("alp");
        check(hits.size() >= 1
                  && hits[0].toMap().value("word") == "alpha"
                  && hits[0].toMap().value("definition") == "first"
                  && hits[0].toMap().value("source") == "Your word",
              "search finds user word with definition");
    }

    // Drifted store.
    seed("[{\"id\":\"a1\",\"word\":\" alpha \",\"definition\":\" first \","
         "\"extra\":true},"
         "{\"id\":\"a1\",\"word\":\"alpha clone\",\"definition\":\"clone\"},"
         "{\"word\":\"noid\",\"definition\":\"no id\"},"
         "{\"id\":\"\",\"word\":\"emptyid\"},"
         "{\"id\":123,\"word\":\"numericid\",\"definition\":42},"
         "{\"id\":\"blank\",\"word\":\"   \"},"
         "{\"id\":\"noword\"},"
         "{\"id\":\"numword\",\"word\":123,\"definition\":\"junk\"},"
         "{\"id\":\"boolword\",\"word\":true},"
         "null,\"string\",42,[]]");
    QString cloneId, noIdId;
    {
        DictionaryBackend b;
        const QVariantList c = b.userWords();
        check(c.size() == 5,
              QStringLiteral("drifted rows dropped/healed to 5 (got %1)")
                  .arg(c.size()));
        QSet<QString> ids;
        bool idsOk = true, stringsOk = true;
        for (const QVariant& v : c) {
            const QVariantMap m = v.toMap();
            const QString id = m.value("id").toString();
            if (id.isEmpty() || ids.contains(id)) idsOk = false;
            ids.insert(id);
            for (const QString& k : {QStringLiteral("id"),
                                     QStringLiteral("word"),
                                     QStringLiteral("definition")})
                if (m.value(k).typeId() != QMetaType::QString)
                    stringsOk = false;
        }
        check(idsOk, "every loaded word has a distinct non-empty id");
        check(stringsOk, "every loaded field is a string for QML");
        const QVariantMap alpha = byWord(c, "alpha");
        check(alpha.value("id") == "a1"
                  && alpha.value("definition") == "first"
                  && !alpha.contains("extra"),
              "well-formed row kept, trimmed, extra keys dropped");
        check(byWord(c, "numericid").value("definition") == "",
              "wrong-typed definition reads empty, not raw");
        cloneId = byWord(c, "alpha clone").value("id").toString();
        noIdId = byWord(c, "noid").value("id").toString();
        check(!cloneId.isEmpty() && cloneId != "a1" && !noIdId.isEmpty(),
              "duplicate/missing ids healed to fresh ids");
        // Invented rows must not be searchable.
        check(b.search("123").isEmpty()
                  || byWord(b.search("123"), "123").isEmpty(),
              "numeric stored word not invented as searchable 123");
        check(byWord(b.search("alp"), "alpha").value("definition")
                  == "first",
              "search still finds healed alpha");

        // Healed rows are addressable: remove hits only that row.
        b.removeWord(cloneId);
        check(byWord(b.userWords(), "alpha").value("id") == "a1"
                  && byWord(b.userWords(), "alpha clone").isEmpty(),
              "removing healed duplicate touches only that word");
        b.removeWord(noIdId);
        check(byWord(b.userWords(), "noid").isEmpty(),
              "removing healed missing-id word works");
        const QByteArray persisted = readStore();
        check(!persisted.contains("extra") && !persisted.contains("123")
                  && !persisted.contains("blank"),
              "persist after heal writes only canonical rows");

        // Empty/unknown id: no-op, store untouched byte-exact.
        const QByteArray before = readStore();
        b.removeWord(QString());
        check(readStore() == before,
              "empty-id removeWord is a no-op, store untouched");
        b.removeWord("no-such-id");
        check(readStore() == before,
              "unknown-id removeWord is a no-op, store untouched");
    }

    // Wrong shapes load empty.
    seed("{\"word\":\"alpha\"}");
    { DictionaryBackend b; check(b.userWords().isEmpty(),
                                 "object root loads empty"); }
    seed("not json");
    { DictionaryBackend b; check(b.userWords().isEmpty(),
                                 "invalid JSON loads empty"); }

    // Oversize store refused whole (valid JSON, > 8 MiB).
    {
        QByteArray big = "[{\"id\":\"a\",\"word\":\"alpha\",\"definition\":\"";
        big += QByteArray(9 * 1024 * 1024, 'x');
        big += "\"}]";
        seed(big);
        DictionaryBackend b;
        check(b.userWords().isEmpty(), "oversize store refused");
    }

    // Search cap: 200 user words sharing a prefix -> at most 60
    // rows handed to the QML Repeater, like the system loop.
    {
        QByteArray rows = "[";
        for (int i = 0; i < 200; ++i) {
            if (i) rows += ",";
            rows += "{\"id\":\"id" + QByteArray::number(i)
                + "\",\"word\":\"match" + QByteArray::number(i)
                + "\",\"definition\":\"d\"}";
        }
        rows += "]";
        seed(rows);
        DictionaryBackend b;
        check(b.userWords().size() == 200, "200 user words load");
        check(b.search("match").size() == 60,
              QStringLiteral("user-word search capped at 60 (got %1)")
                  .arg(b.search("match").size()));
    }

    // Normal add/remove still work and persist.
    seed("[]");
    {
        DictionaryBackend b;
        b.addWord("  gamma ", " third ");
        check(b.userWords().size() == 1
                  && byWord(b.userWords(), "gamma")
                         .value("definition") == "third",
              "add word works trimmed");
        b.addWord("   ", "blank");
        check(b.userWords().size() == 1, "blank add still rejected");
        const QString id =
            b.userWords()[0].toMap().value("id").toString();
        DictionaryBackend b2;
        check(b2.userWords().size() == 1
                  && byWord(b2.userWords(), "gamma").value("id") == id,
              "reload exact after add");
        b.removeWord(id);
        check(b.userWords().isEmpty(), "remove added word works");
    }

    // Backend batch643: addWord must never persist a store the
    // loader would refuse whole. One pasted definition past the
    // 8 MiB load bound used to save "successfully", then every
    // user word vanished on the next launch.
    seed("[{\"id\":\"a1\",\"word\":\"alpha\",\"definition\":\"first\"}]");
    {
        DictionaryBackend b;
        const QByteArray before = readStore();
        b.addWord("huge", QString(9 * 1024 * 1024, QLatin1Char('x')));
        check(b.userWords().size() == 1
                  && byWord(b.userWords(), "alpha").value("id") == "a1",
              "batch643 oversize definition rejected, words kept");
        check(!b.error().isEmpty(),
              "batch643 oversize add surfaces an honest error");
        check(readStore() == before,
              "batch643 oversize add leaves store byte-exact");
        b.addWord(QString(9 * 1024 * 1024, QLatin1Char('w')), "def");
        check(b.userWords().size() == 1 && readStore() == before,
              "batch643 oversize word rejected, store byte-exact");
        // A large but loadable definition still saves + reloads.
        b.addWord("longword", QString(100000, QLatin1Char('y')));
        check(b.userWords().size() == 2 && b.error().isEmpty(),
              "batch643 large loadable definition accepted");
        DictionaryBackend b2;
        check(b2.userWords().size() == 2
                  && byWord(b2.userWords(), "longword")
                             .value("definition").toString().size()
                         == 100000,
              "batch643 large definition reloads exact");
    }

    // FIFO store: constructor must refuse promptly, not block
    // (runner timeout catches a hang).
    QFile::remove(storePath());
    if (::mkfifo(qPrintable(storePath()), 0600) == 0) {
        DictionaryBackend b;
        check(b.userWords().isEmpty(), "FIFO store refused promptly");
        QFile::remove(storePath());
    }

    std::printf(failures ? "\n%d FAILURES\n" : "\nALL PASS\n", failures);
    return failures ? 1 : 0;
}
