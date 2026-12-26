// Backend batch353: stored recent.json load validation.
// Drifted entries must not invent blank Recent rows (non-strings
// via QJsonValue::toString()), duplicate a file, or ignore the
// 12-entry cap remember() enforces, then get persisted canonically
// on the next open/save. Real CodeBackend, temp XDG, harness only.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static void check(const char* name, bool ok) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    std::fflush(stdout);
    if (!ok) ++failures;
}
static QString storePath() {
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/recent.json");
}
static bool writeStore(const QByteArray& data) {
    QFile f(storePath());
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && f.write(data) == data.size();
}
static QByteArray readStore() {
    QFile f(storePath());
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("GlassOS"));
    QCoreApplication::setApplicationName(QStringLiteral("glass-code"));
    QTemporaryDir home;
    if (!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/data")).toUtf8());

    // Normal stored list: order and entries exact.
    writeStore(R"({"recent":["/tmp/a.py","/tmp/b.md"]})");
    {
        CodeBackend b;
        check("normal recent preserved exact",
              b.recent() == QStringList({"/tmp/a.py", "/tmp/b.md"}));
    }

    // Drifted list: non-strings invented "" rows, blanks, a padded
    // duplicate of a real entry, an exact duplicate, wrong-typed
    // containers. Only the real distinct paths may survive.
    writeStore(R"({"recent":["/tmp/a.py",123,null,true,["/tmp/x"],)"
               R"({"p":"/tmp/y"},"","   "," /tmp/a.py ","/tmp/b.md",)"
               R"("/tmp/b.md"]})");
    {
        CodeBackend b;
        check("drifted entries invent no blank/duplicate rows",
              b.recent() == QStringList({"/tmp/a.py", "/tmp/b.md"}));
        // Next real open/save persists only the cleaned list.
        const QString fresh = home.path() + QStringLiteral("/fresh.py");
        const QVariant r = b.writeFile(fresh, QStringLiteral("x = 1\n"));
        check("write still works after drifted load",
              r.toMap().value(QStringLiteral("ok")).toBool());
        const QByteArray stored = readStore();
        check("persisted store has no invented blank entries",
              !stored.contains("\"\"") && stored.contains("/tmp/a.py")
                  && stored.count("/tmp/b.md") == 1);
    }

    // Cap: remember() keeps 12; load must not resurrect more
    // (the QML Repeater builds a row per entry).
    {
        QByteArray json = "{\"recent\":[";
        for (int i = 0; i < 40; ++i) {
            if (i) json += ',';
            json += "\"/tmp/f" + QByteArray::number(i) + ".py\"";
        }
        json += "]}";
        writeStore(json);
        CodeBackend b;
        check("load honours the 12-entry cap, newest first kept",
              b.recent().size() == 12
                  && b.recent().first() == QStringLiteral("/tmp/f0.py")
                  && b.recent().last() == QStringLiteral("/tmp/f11.py"));
    }

    // Wrong top-level / recent shapes load as empty, never crash.
    for (const QByteArray& bad : {QByteArray(R"(["/tmp/a.py"])"),
                                  QByteArray(R"({"recent":"/tmp/a.py"})"),
                                  QByteArray(R"({"recent":42})"),
                                  QByteArray("not json")}) {
        writeStore(bad);
        CodeBackend b;
        check("wrong-shaped store loads empty", b.recent().isEmpty());
    }

    // A FIFO planted at the store path must not block the
    // constructor forever on open/read.
    {
        QFile::remove(storePath());
        ::mkfifo(storePath().toUtf8().constData(), 0600);
        alarm(10);
        CodeBackend b;
        alarm(0);
        check("FIFO store refused promptly, loads empty",
              b.recent().isEmpty());
        QFile::remove(storePath());
    }

    // Regression: open/save remember() flow + reload exact.
    writeStore(R"({"recent":[]})");
    const QString one = home.path() + QStringLiteral("/one.py");
    const QString two = home.path() + QStringLiteral("/two.py");
    {
        CodeBackend b;
        b.writeFile(one, QStringLiteral("a\n"));
        b.writeFile(two, QStringLiteral("b\n"));
        b.readFile(one);
        check("remember moves reopened file to front, no dup",
              b.recent() == QStringList({one, two}));
    }
    {
        CodeBackend b;
        check("reload after normal use exact",
              b.recent() == QStringList({one, two}));
    }

    std::printf(failures ? "%d FAIL\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
