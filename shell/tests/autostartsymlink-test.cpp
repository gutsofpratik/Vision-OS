// Security batch1150: Dock Open at Login (AppsModel::
// setOpensAtLogin, batch1017) wrote the autostart entry with a
// bare QFile WriteOnly|Truncate. A planted symlink at
// ~/.config/autostart/<id>.desktop was followed, so toggling
// one app truncated/overwrote the link target outside the
// autostart folder (a dangling link created its target), and
// a FIFO entry blocked opensAtLogin/setOpensAtLogin on open.
// Settings login items got the rename-over-entry fix in
// batch626; the shell twin never did.
#include "appsmodel.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QThread>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int checks = 0, failures = 0;
static void expect(bool cond, const char* what) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", what); std::fflush(stdout); }
}
static bool writeFile(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && f.write(data) == data.size();
}
static QByteArray readFile(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-shell"));
    const QString data = QStandardPaths::writableLocation(
        QStandardPaths::GenericDataLocation);
    const QString conf = qEnvironmentVariable("XDG_CONFIG_HOME");
    const QString desktop = data
        + QStringLiteral("/applications/batch1150-test.desktop");
    expect(writeFile(desktop,
        "[Desktop Entry]\nType=Application\nName=Batch1150\n"
        "Exec=batch1150-test-app\n"),
        "seed desktop entry");
    AppsModel apps;
    apps.reload();
    for (int i = 0; i < 1000 && apps.loading(); ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
    const QString exec = QStringLiteral("batch1150-test-app");
    const QString entry = conf
        + QStringLiteral("/autostart/batch1150-test.desktop");
    QDir().mkpath(QFileInfo(entry).absolutePath());

    // Normal toggle still works both ways.
    expect(apps.setOpensAtLogin(exec, true), "normal on");
    expect(apps.opensAtLogin(exec), "normal reads on");
    expect(QFileInfo(entry).isFile() && !QFileInfo(entry).isSymLink(),
           "normal entry regular");
    expect(apps.setOpensAtLogin(exec, false), "normal off");
    expect(!apps.opensAtLogin(exec), "normal reads off");

    // Symlink to an existing victim outside autostart: the
    // toggle must replace the link itself, never the target.
    const QString victim = conf + QStringLiteral("/victim.txt");
    expect(writeFile(victim, "[Desktop Entry]\nName=Victim\nExec=victim\n"), "seed victim");
    QFile::remove(entry);
    expect(::symlink(victim.toUtf8().constData(),
                     entry.toUtf8().constData()) == 0,
           "plant symlink");
    expect(apps.setOpensAtLogin(exec, true), "symlink toggle on");
    expect(readFile(victim) == "[Desktop Entry]\nName=Victim\nExec=victim\n",
           "victim target untouched");
    expect(!QFileInfo(entry).isSymLink() && QFileInfo(entry).isFile(),
           "entry replaced as regular file");
    expect(apps.opensAtLogin(exec), "symlink case reads on");

    // Dangling symlink: its target must not be created.
    const QString ghost = conf + QStringLiteral("/ghost-target.txt");
    QFile::remove(entry);
    QFile::remove(ghost);
    expect(::symlink(ghost.toUtf8().constData(),
                     entry.toUtf8().constData()) == 0,
           "plant dangling symlink");
    expect(apps.setOpensAtLogin(exec, false), "dangling toggle off");
    expect(!QFileInfo::exists(ghost), "dangling target not created");
    expect(!QFileInfo(entry).isSymLink() && QFileInfo(entry).isFile(),
           "dangling entry replaced as regular file");
    expect(!apps.opensAtLogin(exec), "dangling case reads off");

    // FIFO entry: reads must not block, toggle replaces it.
    QFile::remove(entry);
    expect(::mkfifo(entry.toUtf8().constData(), 0600) == 0,
           "plant fifo");
    expect(!apps.opensAtLogin(exec), "fifo reads off without blocking");
    expect(apps.setOpensAtLogin(exec, true), "fifo toggle on");
    expect(QFileInfo(entry).isFile() && apps.opensAtLogin(exec),
           "fifo replaced, reads on");

    std::printf("%d/%d %s\n", checks - failures, checks,
                failures ? "FAILURES" : "ALL PASS");
    return failures ? 1 : 0;
}
