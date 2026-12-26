// Security batch356: Code runBuffer wrote the buffer to the
// fixed AppData path run-buffer.py/.js with QFile WriteOnly,
// which follows a planted symlink (overwriting its target, or
// creating a dangling link's target) and blocks forever opening
// a FIFO there -- before the 5s run timeout ever starts.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>
static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QString readFile(const QString& p) {
    QFile f(p);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll())
                                        : QStringLiteral("<unreadable>");
}
static bool writeFile(const QString& p, const QString& s) {
    QFile f(p);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && f.write(s.toUtf8()) == s.toUtf8().size();
}
int main(int argc, char* argv[]) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    QCoreApplication app(argc, argv);
    app.setOrganizationName("GlassOS");
    app.setApplicationName("glass-code-test");
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 1;
    QDir().mkpath(tmp.path() + "/home");
    qputenv("HOME", (tmp.path() + "/home").toLocal8Bit());
    qputenv("XDG_DATA_HOME", (tmp.path() + "/data").toLocal8Bit());
    qputenv("XDG_CONFIG_HOME", (tmp.path() + "/config").toLocal8Bit());
    CodeBackend code;
    if (code.interpreterFor("python").isEmpty()) {
        std::printf("SKIP no python interpreter\n");
        return 0;
    }
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QString fixed = dir + "/run-buffer.py";

    QVariantMap r = code.runBuffer("python", "print('hello356')\n")
                        .toMap();
    check(r.value("ok").toBool()
              && r.value("output").toString().contains("hello356"),
          "normal run works (" + r.value("output").toString()
              + r.value("error").toString() + ")");
    check(!QFileInfo::exists(fixed),
          "no fixed run-buffer.py left behind");

    const QString victim = tmp.path() + "/important.py";
    QFile::remove(fixed);
    check(writeFile(victim, "IMPORTANT\n"), "planted victim");
    check(::symlink(victim.toLocal8Bit().constData(),
                    fixed.toLocal8Bit().constData()) == 0,
          "planted symlink at run-buffer.py");
    r = code.runBuffer("python", "print('via-link')\n").toMap();
    check(readFile(victim) == "IMPORTANT\n",
          "symlink target byte-exact, not overwritten");
    check(QFileInfo(fixed).isSymLink(), "planted link left in place");
    check(r.value("ok").toBool()
              && r.value("output").toString().contains("via-link"),
          "run still succeeds beside planted link");
    QFile::remove(fixed);

    const QString danglingTarget = tmp.path() + "/created.py";
    check(::symlink(danglingTarget.toLocal8Bit().constData(),
                    fixed.toLocal8Bit().constData()) == 0,
          "planted dangling symlink");
    r = code.runBuffer("python", "print('dangle')\n").toMap();
    check(!QFileInfo::exists(danglingTarget),
          "dangling link target not created");
    check(r.value("ok").toBool(), "run succeeds beside dangling link");
    QFile::remove(fixed);

    check(::mkfifo(fixed.toLocal8Bit().constData(), 0600) == 0,
          "planted FIFO at run-buffer.py");
    r = code.runBuffer("python", "print('fifo')\n").toMap();
    check(r.value("ok").toBool()
              && r.value("output").toString().contains("fifo"),
          "FIFO at fixed path does not block run");
    QFile::remove(fixed);

    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
