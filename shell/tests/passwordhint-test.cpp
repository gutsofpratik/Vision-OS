// Security batch386: SystemController::passwordHint() QFile-
// opened ~/.vision-hint and read it for the (unauthenticated)
// lock screen with no type/link check. A planted FIFO blocked
// the open forever, freezing the lock surface; a planted
// symlink to any readable file showed its first 200 chars as
// the "hint" after failed attempts. The installer writes a
// regular 0600 file, never a link: only that exact shape may
// be shown, everything else reads as no hint, promptly.
#include "systemcontroller.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static void check(bool ok, const char* label) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", label);
    std::fflush(stdout);
    if (!ok) ++failures;
}
static bool writeFile(const QString& path, const QByteArray& data) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate)
           && f.write(data) == data.size();
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-shell-test386"));
    const QString phase = argc > 1 ? QString::fromUtf8(argv[1])
                                   : QStringLiteral("normal");
    const QString home = QDir::homePath();
    QDir().mkpath(home);
    const QString hint = home + QStringLiteral("/.vision-hint");
    QFile::remove(hint);

    if (phase == QStringLiteral("normal")) {
        if (!writeFile(hint, "the blue door\n")) return 2;
        QFile::setPermissions(hint, QFileDevice::ReadOwner
                                        | QFileDevice::WriteOwner);
        SystemController sys;
        check(sys.passwordHint() == QStringLiteral("the blue door"),
              "batch386 normal regular hint shown exact");
    } else if (phase == QStringLiteral("symlink")) {
        const QString secret = home + QStringLiteral("/secret.txt");
        if (!writeFile(secret, "SECRET-TAIL-386 do not show\n"))
            return 2;
        if (::symlink(secret.toUtf8().constData(),
                      hint.toUtf8().constData()) != 0)
            return 2;
        SystemController sys;
        check(sys.passwordHint().isEmpty(),
              "batch386 symlinked hint refused, secret not shown");
    } else if (phase == QStringLiteral("fifo")) {
        if (::mkfifo(hint.toUtf8().constData(), 0600) != 0)
            return 2;
        SystemController sys; // red: blocks here on open
        check(sys.passwordHint().isEmpty(),
              "batch386 FIFO hint skipped promptly, lock opens");
    } else if (phase == QStringLiteral("missing")) {
        SystemController sys;
        check(sys.passwordHint().isEmpty(),
              "batch386 missing hint reads empty");
    } else {
        return 2;
    }
    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
