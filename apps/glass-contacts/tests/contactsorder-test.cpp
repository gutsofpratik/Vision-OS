// Backend batch968: Contacts list order was codepoint order.
// sortContacts compared names with
// QString::compare(Qt::CaseInsensitive), so every accented
// name sorted after Z (Álvarez, Émile and Åsa all below
// Zebra), numbered names read 10 before 2, and contacts
// sharing a name kept whatever order the store happened to
// hold. The list must collate in reading order (user locale,
// numeric runs by value), with a deterministic tie-break.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <cstdio>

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
static int indexOf(const QVariantList& list, const QString& name) {
    for (int i = 0; i < list.size(); ++i)
        if (list[i].toMap().value(QStringLiteral("name")).toString() == name)
            return i;
    return -1;
}
static QStringList names(const QVariantList& list) {
    QStringList out;
    for (const QVariant& v : list)
        out << v.toMap().value(QStringLiteral("name")).toString();
    return out;
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-contacts"));

    // Store deliberately in codepoint-hostile order.
    seed("[{\"id\":\"z1\",\"name\":\"Zebra\"},"
         "{\"id\":\"e1\",\"name\":\"\\u00c9mile\"},"
         "{\"id\":\"s10\",\"name\":\"Studio 10\"},"
         "{\"id\":\"a2\",\"name\":\"\\u00c5sa\"},"
         "{\"id\":\"b1\",\"name\":\"bob\"},"
         "{\"id\":\"s2\",\"name\":\"Studio 2\"},"
         "{\"id\":\"a1\",\"name\":\"\\u00c1lvarez\"},"
         "{\"id\":\"al\",\"name\":\"Alice\"},"
         "{\"id\":\"samz\",\"name\":\"Sam\",\"org\":\"Zeta\"},"
         "{\"id\":\"sama\",\"name\":\"Sam\",\"org\":\"Alpha\"}]");
    {
        ContactsBackend b;
        const QVariantList c = b.contacts();
        check(c.size() == 10, "all contacts load");
        check(indexOf(c, QStringLiteral("\u00c1lvarez")) >= 0
                  && indexOf(c, QStringLiteral("\u00c1lvarez"))
                         < indexOf(c, QStringLiteral("bob")),
              "Álvarez sorts with A, not after Z");
        check(indexOf(c, QStringLiteral("\u00c5sa")) >= 0
                  && indexOf(c, QStringLiteral("\u00c5sa"))
                         < indexOf(c, QStringLiteral("bob")),
              "Åsa sorts with A, not after Z");
        check(indexOf(c, QStringLiteral("\u00c9mile")) >= 0
                  && indexOf(c, QStringLiteral("\u00c9mile"))
                         > indexOf(c, QStringLiteral("bob"))
                  && indexOf(c, QStringLiteral("\u00c9mile"))
                         < indexOf(c, QStringLiteral("Zebra")),
              "Émile sorts with E, between bob and Zebra");
        check(indexOf(c, QStringLiteral("Studio 2")) >= 0
                  && indexOf(c, QStringLiteral("Studio 2"))
                         < indexOf(c, QStringLiteral("Studio 10")),
              "numbered names order by number (2 before 10)");
        check(indexOf(c, QStringLiteral("Alice"))
                  < indexOf(c, QStringLiteral("bob")),
              "plain ASCII order unchanged, case-insensitive");
        QStringList samOrgs;
        for (const QVariant& v : c)
            if (v.toMap().value(QStringLiteral("name")).toString()
                == QStringLiteral("Sam"))
                samOrgs << v.toMap().value(QStringLiteral("org")).toString();
        check(samOrgs == QStringList({QStringLiteral("Alpha"),
                                      QStringLiteral("Zeta")}),
              "equal names order deterministically by org");
        check(names(b.search(QString())) == names(c),
              "empty search keeps reading order");

        // A newly saved accented contact lands in place, and
        // the persisted store reloads in the same order.
        b.saveContact(QString(), QStringLiteral("\u00d8yvind"),
                      QString(), QString(), QString(), QString());
        const QVariantList after = b.contacts();
        check(indexOf(after, QStringLiteral("\u00d8yvind"))
                  > indexOf(after, QStringLiteral("bob"))
                  && indexOf(after, QStringLiteral("\u00d8yvind"))
                         < indexOf(after, QStringLiteral("Zebra")),
              "saved Øyvind sorts with O, not after Z");
    }
    {
        ContactsBackend b;
        const QVariantList c = b.contacts();
        check(c.size() == 11
                  && indexOf(c, QStringLiteral("\u00c1lvarez"))
                         < indexOf(c, QStringLiteral("Zebra"))
                  && indexOf(c, QStringLiteral("Studio 2"))
                         < indexOf(c, QStringLiteral("Studio 10")),
              "reload keeps reading order");
        check(b.search(QStringLiteral("studio")).size() == 2,
              "search still works");
    }

    std::printf(failures ? "\n%d failure(s)\n" : "\nALL PASS\n", failures);
    return failures ? 1 : 0;
}
