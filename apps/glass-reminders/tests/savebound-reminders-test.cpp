// Backend batch1153 (remind1153): the loader refuses a store
// past 8 MiB whole (batch401, moved aside as .corrupt-*), but
// addItem/updateItem had no intake bound -- one pasted 9 MiB
// notes value saved "successfully" into a store the loader
// then refused, taking every existing reminder with it on
// the next launch. Never persist a store the loader refuses:
// the oversize add is refused before mutating, an oversize
// edit leaves the previous store byte-exact, and existing
// reminders still load afterwards.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QByteArray readAll(const QString& p) {
    QFile f(p);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName("glass-reminders-savebound-test");
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QString itemsPath = dir + QStringLiteral("/reminders.json");
    const QString huge(9 * 1024 * 1024, QLatin1Char('x'));

    QString keepId;
    {
        RemindersBackend rem;
        keepId = rem.addItem(QStringLiteral("Keep me"), QString(), 0,
                             QString(), false, QStringLiteral("small"));
        check(!keepId.isEmpty(), "batch1153 normal add saved");
        const QByteArray before = readAll(itemsPath);
        check(!before.isEmpty()
                  && before.size() <= 8 * 1024 * 1024,
              "batch1153 normal store within loader bound");

        const QString hugeId = rem.addItem(
            QStringLiteral("Huge"), QString(), 0, QString(), false, huge);
        check(hugeId.isEmpty(),
              "batch1153 oversize add refused, no fake id");
        check(!rem.error().isEmpty(),
              "batch1153 oversize add names an error");
        check(readAll(itemsPath) == before,
              "batch1153 oversize add left store byte-exact");
        check(rem.items().size() == 1,
              "batch1153 oversize add not kept in memory");

        rem.updateItem(keepId, QStringLiteral("Keep me"), QString(), 0,
                       QString(), false, huge);
        check(!rem.error().isEmpty(),
              "batch1153 oversize edit names an error");
        check(readAll(itemsPath) == before,
              "batch1153 oversize edit left store byte-exact");

        const QString afterId = rem.addItem(
            QStringLiteral("After"), QString(), 0, QString(), false,
            QString());
        check(!afterId.isEmpty(),
              "batch1153 normal add still works after refusals");
    }
    {
        RemindersBackend rem;
        check(rem.items().size() == 2,
              "batch1153 existing reminders survive relaunch");
        bool keepFound = false;
        for (const QVariant& v : rem.items())
            if (v.toMap().value(QStringLiteral("title")).toString()
                == QStringLiteral("Keep me"))
                keepFound = true;
        check(keepFound, "batch1153 kept reminder intact after relaunch");
        const QStringList corrupt = QDir(dir).entryList(
            {QStringLiteral("reminders.json.corrupt-*")}, QDir::Files);
        check(corrupt.isEmpty(),
              "batch1153 store never moved aside as corrupt");
    }
    std::printf(failures ? "%d failure(s)\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
