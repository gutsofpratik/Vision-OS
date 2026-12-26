// Backend batch358: stored contacts.json load normalization.
// Drifted rows (missing/duplicate/non-string ids, blank or
// non-string names, wrong-typed fields, non-object rows) must
// not reach QML raw: a missing/empty id renders but can never
// be selected for edit/delete (selectedId stays ""), duplicate
// ids shadow every copy after the first, and the next persist
// writes the junk back canonically. A FIFO/oversize store must
// not block or stream unbounded into the constructor.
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
    return dir + QStringLiteral("/contacts.json");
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
static QVariantMap byName(const QVariantList& list, const QString& name) {
    for (const QVariant& v : list) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("name")).toString() == name) return m;
    }
    return {};
}
static bool allStrings(const QVariantMap& m) {
    for (const QString& k : {QStringLiteral("id"), QStringLiteral("name"),
                             QStringLiteral("email"), QStringLiteral("phone"),
                             QStringLiteral("org"), QStringLiteral("notes")})
        if (m.value(k).typeId() != QMetaType::QString) return false;
    return true;
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-contacts"));

    // Normal store: exact rows, canonical (persist) sort order.
    seed("[{\"id\":\"b1\",\"name\":\"Bea\",\"email\":\"bea@x\",\"phone\":\"2\","
         "\"org\":\"Org\",\"notes\":\"n2\"},"
         "{\"id\":\"a1\",\"name\":\"Ada\",\"email\":\"ada@x\",\"phone\":\"1\","
         "\"org\":\"\",\"notes\":\"n1\"}]");
    {
        ContactsBackend b;
        const QVariantList c = b.contacts();
        check(c.size() == 2 && byName(c, "Ada").value("id") == "a1"
                  && byName(c, "Bea").value("email") == "bea@x",
              "normal store loads exact");
        check(c.size() == 2
                  && c[0].toMap().value("name") == "Ada"
                  && c[1].toMap().value("name") == "Bea",
              "normal store loads in canonical sorted order");
    }

    // Drifted store.
    seed("[{\"id\":\"a1\",\"name\":\" Ada \",\"email\":\" ada@x \","
         "\"phone\":\"1\",\"org\":\"\",\"notes\":\"keep\",\"extra\":true},"
         "{\"id\":\"a1\",\"name\":\"Ada Clone\",\"email\":\"clone@x\","
         "\"phone\":\"\",\"org\":\"\",\"notes\":\"\"},"
         "{\"name\":\"No Id\",\"email\":\"noid@x\"},"
         "{\"id\":\"\",\"name\":\"Empty Id\"},"
         "{\"id\":123,\"name\":\"Numeric Id\",\"email\":42,\"phone\":true,"
         "\"org\":[],\"notes\":{}},"
         "{\"id\":\"blank\",\"name\":\"   \"},"
         "{\"id\":\"noname\"},"
         "{\"id\":\"numname\",\"name\":123},"
         "null,\"string\",42,[]]");
    QString cloneId, noIdId;
    {
        ContactsBackend b;
        const QVariantList c = b.contacts();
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
            if (!allStrings(m)) stringsOk = false;
        }
        check(idsOk, "every loaded contact has a distinct non-empty id");
        check(stringsOk, "every loaded field is a string for QML");
        const QVariantMap ada = byName(c, "Ada");
        check(ada.value("id") == "a1" && ada.value("email") == "ada@x"
                  && !ada.contains("extra"),
              "well-formed row kept, trimmed, extra keys dropped");
        const QVariantMap numeric = byName(c, "Numeric Id");
        check(numeric.value("email") == "" && numeric.value("phone") == ""
                  && numeric.value("org") == "" && numeric.value("notes") == "",
              "wrong-typed fields read empty, not raw");
        cloneId = byName(c, "Ada Clone").value("id").toString();
        noIdId = byName(c, "No Id").value("id").toString();
        check(!cloneId.isEmpty() && cloneId != "a1" && !noIdId.isEmpty(),
              "duplicate/missing ids healed to fresh ids");

        // Healed rows are addressable: edit hits only that row.
        b.saveContact(cloneId, "Ada Renamed", "clone@x", "", "", "");
        const QVariantList after = b.contacts();
        check(byName(after, "Ada").value("email") == "ada@x"
                  && byName(after, "Ada Renamed").value("id") == cloneId
                  && byName(after, "Ada Clone").isEmpty(),
              "editing healed duplicate touches only that contact");
        b.removeContact(noIdId);
        check(b.contacts().size() == 4
                  && byName(b.contacts(), "No Id").isEmpty(),
              "deleting healed missing-id contact works");
        const QByteArray persisted = readStore();
        check(!persisted.contains("extra") && !persisted.contains("blank")
                  && !persisted.contains("numname"),
              "persist after heal writes only canonical rows");
    }

    // Empty-id remove is a no-op (no rewrite of the store).
    seed("[ { \"id\" : \"a1\" , \"name\" : \"Ada\" } ]");
    {
        ContactsBackend b;
        const QByteArray before = readStore();
        b.removeContact(QString());
        check(b.contacts().size() == 1 && readStore() == before,
              "empty-id removeContact is a no-op, store untouched");
        b.removeContact(QStringLiteral("unknown-id"));
        check(b.contacts().size() == 1 && readStore() == before,
              "unknown-id removeContact is a no-op, store untouched");
    }

    // Wrong shapes load empty.
    seed("{\"id\":\"a1\",\"name\":\"Ada\"}");
    { ContactsBackend b; check(b.contacts().isEmpty(), "object root loads empty"); }
    seed("not json");
    { ContactsBackend b; check(b.contacts().isEmpty(), "invalid JSON loads empty"); }

    // Oversize store (>8 MiB) refused, not streamed whole.
    {
        QByteArray big = "[{\"id\":\"a1\",\"name\":\"Ada\",\"notes\":\"";
        big += QByteArray(9 * 1024 * 1024, 'x');
        big += "\"}]";
        seed(big);
        ContactsBackend b;
        check(b.contacts().isEmpty(), "oversize store refused");
    }

    // Normal create/edit/search/remove/reload regression.
    seed("[]");
    QString newId;
    {
        ContactsBackend b;
        newId = b.saveContact("", "Grace", "grace@x", "3", "Org", "hi");
        check(!newId.isEmpty() && b.contacts().size() == 1,
              "create contact works");
        check(b.search("grace").size() == 1 && b.search("zzz").isEmpty()
                  && b.search("").size() == 1,
              "search works");
        check(b.saveContact("", "   ", "", "", "", "").isEmpty()
                  && b.contacts().size() == 1,
              "blank-name create still rejected");
    }
    {
        ContactsBackend b;
        check(b.contacts().size() == 1
                  && byName(b.contacts(), "Grace").value("id") == newId,
              "reload exact after create");
        b.removeContact(newId);
        check(b.contacts().isEmpty(), "remove created contact works");
    }

    // Backend batch813: phone search must ignore formatting.
    // A number saved as "+91 98765 43210" / "+1 (555) 010-1234"
    // was unfindable by the plain digits people actually type
    // ("9876543210", "5550101234"), and a plain-stored number was
    // unfindable by its formatted spelling.
    seed("[]");
    {
        ContactsBackend b;
        b.saveContact("", "Priya", "", "+91 98765 43210", "", "");
        b.saveContact("", "Sam", "", "+1 (555) 010-1234", "", "");
        b.saveContact("", "Plain", "", "08047191234", "", "");
        b.saveContact("", "Other", "", "+44 20 7946 0958", "", "");
        check(b.search("9876543210").size() == 1
                  && byName(b.search("9876543210"), "Priya").value("name") == "Priya",
              "plain digits find space-formatted phone");
        check(b.search("5550101234").size() == 1
                  && byName(b.search("5550101234"), "Sam").value("name") == "Sam",
              "plain digits find parenthesised phone");
        check(b.search("(080) 4719-1234").size() == 1
                  && byName(b.search("(080) 4719-1234"), "Plain").value("name") == "Plain",
              "formatted query finds plain-stored phone");
        check(b.search("+91 98765").size() == 1,
              "partial formatted phone still matches");
        check(b.search("98765 43210").size() == 1,
              "regrouped phone digits match");
        check(b.search(QString::fromUtf8("९८७६५४३२१०")).size() == 1,
              "Devanagari digits find ASCII phone");
        check(b.search("1234567890").isEmpty(),
              "absent digit sequence matches nobody");
        check(b.search("Priya").size() == 1 && b.search("zzz").isEmpty(),
              "name search unchanged by phone matching");
    }

    // FIFO store must not block the constructor (last: red hangs).
    QFile::remove(storePath());
    ::mkfifo(QFile::encodeName(storePath()).constData(), 0600);
    {
        ContactsBackend b;
        check(b.contacts().isEmpty(), "FIFO store refused promptly");
    }
    QFile::remove(storePath());

    std::printf(failures ? "\n%d failure(s)\n" : "\nALL PASS\n", failures);
    return failures ? 1 : 0;
}
