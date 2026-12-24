// Security batch401: Reminders store load must be bounded and
// regular-file-only. A planted FIFO at reminder-lists.json must
// not hang the constructor, a /dev/zero symlink at reminders.json
// must not stream forever, an oversize smart-lists store must be
// moved aside (not read whole, not destroyed), drifted list rows
// must not become blank lists, and a valid store still loads.
// One scenario per process (argv[1]); XDG dirs are throwaway.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static bool isFifo(const QString& p) {
    struct stat st {};
    return ::lstat(p.toUtf8().constData(), &st) == 0 && S_ISFIFO(st.st_mode);
}
static bool isLink(const QString& p) {
    struct stat st {};
    return ::lstat(p.toUtf8().constData(), &st) == 0 && S_ISLNK(st.st_mode);
}
static void writeFile(const QString& p, const QByteArray& b) {
    QFile f(p);
    if (f.open(QIODevice::WriteOnly)) f.write(b);
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName("glass-reminders-loadbound-test");
    const QString scenario = argc > 1 ? QString::fromUtf8(argv[1]) : QString();
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QString lists = dir + QStringLiteral("/reminder-lists.json");
    const QString items = dir + QStringLiteral("/reminders.json");
    const QString smart = dir + QStringLiteral("/reminder-smartlists.json");

    if (scenario == QStringLiteral("fifo")) {
        check(::mkfifo(lists.toUtf8().constData(), 0600) == 0, "fifo planted");
        RemindersBackend rem; // must return, not block on open
        check(rem.lists().size() == 1, "fifo lists: default list seeded in memory");
        check(isFifo(lists), "fifo left exactly in place, never renamed/replaced");
    } else if (scenario == QStringLiteral("devzero")) {
        check(::symlink("/dev/zero", items.toUtf8().constData()) == 0,
              "devzero symlink planted");
        RemindersBackend rem; // must return, not stream forever
        check(rem.items().isEmpty(), "devzero items: no rows invented");
        check(isLink(items), "devzero symlink left in place");
    } else if (scenario == QStringLiteral("oversize")) {
        writeFile(smart, QByteArray(9 * 1024 * 1024, 'x'));
        RemindersBackend rem;
        check(rem.smartLists().isEmpty(), "oversize smartlists: no rows");
        const QStringList aside = QDir(dir).entryList(
            {QStringLiteral("reminder-smartlists.json.corrupt-*")}, QDir::Files);
        check(aside.size() == 1, "oversize store moved aside, not destroyed");
        if (!aside.isEmpty())
            check(QFileInfo(dir + QLatin1Char('/') + aside.first()).size()
                      == 9 * 1024 * 1024,
                  "moved-aside store byte-size preserved");
    } else if (scenario == QStringLiteral("drift")) {
        writeFile(lists, QByteArray(
            "[{\"id\":\"\",\"name\":\"Blank id\"},"
            "{\"id\":\"a\",\"name\":\"  \"},"
            "{\"id\":\"b\",\"name\":\"Work\",\"color\":\"#30d158\"},"
            "{\"id\":\"b\",\"name\":\"Dupe\",\"color\":\"#ff453a\"},"
            "\"junk\",42]"));
        RemindersBackend rem;
        check(rem.lists().size() == 1, "drifted list rows dropped, one real list");
        if (rem.lists().size() == 1)
            check(rem.lists().first().toMap()
                          .value(QStringLiteral("name")).toString()
                      == QStringLiteral("Work"),
                  "surviving list is the valid row");
    } else if (scenario == QStringLiteral("valid")) {
        writeFile(lists, QByteArray(
            "[{\"id\":\"b\",\"name\":\"Work\",\"color\":\"#30d158\"}]"));
        writeFile(items, QByteArray(
            "[{\"id\":\"i1\",\"title\":\"Ship it\",\"listId\":\"b\","
            "\"flagged\":false,\"priority\":0,\"sortOrder\":0}]"));
        RemindersBackend rem;
        check(rem.lists().size() == 1, "valid lists load");
        check(rem.items().size() == 1, "valid items load");
    } else {
        std::printf("FAIL unknown scenario\n");
        return 2;
    }
    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
