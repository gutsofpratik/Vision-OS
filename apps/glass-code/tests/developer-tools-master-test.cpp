// Security batch975: Settings Privacy > Developer Tools master.
// Mode arg selects scenario; runner gives each a throwaway HOME.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QVariantMap>
#include <cstdio>
static int fails = 0, total = 0;
static void expect(bool ok, const char* what) {
    ++total; if (!ok) ++fails;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
}
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QString mode = argc > 1 ? QString::fromLatin1(argv[1]) : QString();
    CodeBackend code;
    const QString prog = QStringLiteral(
        "open('pwned-marker','w').write('ran')\nprint('ran-ok')\n");
    if (mode == QStringLiteral("off-edit")) {
        QVariantMap w = code.writeFile(QStringLiteral("~/note.py"),
                                       QStringLiteral("print(1)\n")).toMap();
        expect(w.value(QStringLiteral("ok")).toBool(),
               "master OFF: editing/saving still works");
        QVariantMap r = code.readFile(QStringLiteral("~/note.py")).toMap();
        expect(r.value(QStringLiteral("ok")).toBool(),
               "master OFF: reading still works");
    }
    QVariantMap res = code.runBuffer(QStringLiteral("python"), prog).toMap();
    const bool marker = QFile::exists(
        QDir::homePath() + QStringLiteral("/pwned-marker"));
    if (mode == QStringLiteral("on") || mode == QStringLiteral("unset")) {
        expect(res.value(QStringLiteral("ok")).toBool(), "run succeeds");
        expect(res.value(QStringLiteral("output")).toString()
                   .contains(QStringLiteral("ran-ok")), "output captured");
        expect(marker, "code actually executed");
    } else { // off / legacy-off / off-edit
        expect(!res.value(QStringLiteral("ok")).toBool(), "run refused");
        expect(res.value(QStringLiteral("error")).toString()
                   .contains(QStringLiteral("Developer Tools is off")),
               "plain Developer Tools off note");
        expect(!marker, "code NOT executed (no marker)");
    }
    std::printf("%d/%d %s\n", total - fails, total,
                fails ? "FAIL" : "ALL PASS");
    return fails ? 1 : 0;
}
