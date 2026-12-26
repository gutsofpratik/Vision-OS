// Backend batch708: saveContact must never persist a store the
// loader refuses whole. loadList caps contacts.json at 8 MiB
// (batch358), but saveContact accepted unbounded fields: one
// >8 MiB pasted Notes value saved "successfully", then every
// contact vanished on next launch. An oversize save (new or
// edit) must be refused before mutating memory or disk, with
// the existing contacts and store untouched.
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
static QByteArray readStore() {
    QFile f(storePath());
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-contacts"));
    QFile::remove(storePath());

    const QString huge(9 * 1024 * 1024, QLatin1Char('x'));
    QString adaId;
    QByteArray before;
    {
        ContactsBackend b;
        adaId = b.saveContact(QString(), QStringLiteral("Ada"),
                              QStringLiteral("ada@x"), QString(),
                              QString(), QStringLiteral("keep me"));
        check(!adaId.isEmpty() && b.contacts().size() == 1,
              "normal contact saves");
        before = readStore();
        check(!before.isEmpty() && before.size() < 8 * 1024 * 1024,
              "normal store within loader bound");

        // Oversize new contact: refused, nothing changes.
        const QString id = b.saveContact(QString(), QStringLiteral("Big"),
                                         QString(), QString(), QString(),
                                         huge);
        check(id.isEmpty(), "oversize new contact refused");
        check(!b.error().isEmpty(), "oversize refusal sets error");
        check(b.contacts().size() == 1
                  && b.contacts()[0].toMap().value("name") == "Ada",
              "existing contacts unchanged after oversize new");
        check(readStore() == before,
              "store bytes unchanged after oversize new");

        // Oversize edit of the existing contact: original kept.
        const QString id2 = b.saveContact(adaId, QStringLiteral("Ada"),
                                          QStringLiteral("ada@x"),
                                          QString(), QString(), huge);
        check(id2.isEmpty(), "oversize edit refused");
        check(b.contacts().size() == 1
                  && b.contacts()[0].toMap().value("notes") == "keep me",
              "original contact unchanged after oversize edit");
        check(readStore() == before,
              "store bytes unchanged after oversize edit");

        // A large-but-legal save still works after refusals.
        const QString okId = b.saveContact(
            QString(), QStringLiteral("Bea"), QString(), QString(),
            QString(), QString(1024 * 1024, QLatin1Char('y')));
        check(!okId.isEmpty() && b.contacts().size() == 2
                  && b.error().isEmpty(),
              "large legal contact still saves");
    }
    {
        // Relaunch: everything saved is still there (the defect
        // made the whole list vanish here).
        ContactsBackend b;
        check(b.contacts().size() == 2,
              "all contacts survive relaunch");
    }
    std::printf(failures ? "%d failure(s)\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
