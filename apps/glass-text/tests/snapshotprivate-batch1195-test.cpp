// Security batch1195: recovery.json holds the full unsaved text
// (and saved text) of every dirty document, session.json the
// open paths/cursors. writeRecovery/writeSession used a bare
// QSaveFile: snapshots landed default-umask 0644 (readable by
// other local accounts wherever home is traversable), a loose
// pre-existing snapshot stayed loose, and commit wrote through
// a planted symlink at the snapshot path, overwriting its
// target outside AppData. Load was bounded in batch461; the
// save side was not. Snapshots must land regular 0600, symlink
// targets byte-exact, FIFO entries replaced not blocked on.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QVariantMap>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0, checks = 0;
static void check(bool ok, const char* label) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", label);
    std::fflush(stdout);
    if (!ok) ++failures;
}
static mode_t modeOf(const QString& p) {
    struct stat st {};
    return ::lstat(p.toUtf8().constData(), &st) == 0
        ? (st.st_mode & 0777) : mode_t(0);
}
static bool isRegular(const QString& p) {
    struct stat st {};
    return ::lstat(p.toUtf8().constData(), &st) == 0
        && S_ISREG(st.st_mode);
}
static QByteArray readAll(const QString& p) {
    QFile f(p);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static QVariantList dirtyDoc() {
    return {QVariantMap{
        {QStringLiteral("path"), QStringLiteral("/home/u/secret.txt")},
        {QStringLiteral("text"), QStringLiteral("unsaved secret draft")},
        {QStringLiteral("savedText"), QStringLiteral("old")},
        {QStringLiteral("format"), QStringLiteral("UTF-8")},
        {QStringLiteral("savedFormat"), QStringLiteral("UTF-8")}}};
}
static QVariantList sessionTabs() {
    return {QVariantMap{
        {QStringLiteral("path"), QStringLiteral("/home/u/secret.txt")},
        {QStringLiteral("cursor"), 7},
        {QStringLiteral("current"), true}}};
}

int main(int argc, char** argv) {
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 2;
    qputenv("XDG_DATA_HOME", (tmp.path() + "/data").toUtf8());
    qputenv("HOME", tmp.path().toUtf8());
    ::umask(0022);
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("GlassOS"));
    QCoreApplication::setApplicationName(QStringLiteral("glass-text"));
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QString rec = dir + QStringLiteral("/recovery.json");
    const QString ses = dir + QStringLiteral("/session.json");
    TextBackend doc;

    // Fresh snapshots: owner-only from birth, content intact.
    doc.writeRecovery(dirtyDoc());
    check(isRegular(rec) && modeOf(rec) == 0600,
          "fresh recovery.json regular 0600");
    check(readAll(rec).contains("unsaved secret draft"),
          "fresh recovery.json content intact");
    doc.writeSession(sessionTabs());
    check(isRegular(ses) && modeOf(ses) == 0600,
          "fresh session.json regular 0600");
    check(doc.readRecovery().size() == 1
              && doc.readSession().size() == 1,
          "snapshots still load exactly");

    // Loose pre-existing snapshots tighten on next save.
    ::chmod(rec.toUtf8().constData(), 0644);
    ::chmod(ses.toUtf8().constData(), 0666);
    doc.writeRecovery(dirtyDoc());
    doc.writeSession(sessionTabs());
    check(modeOf(rec) == 0600, "loose recovery.json tightens to 0600");
    check(modeOf(ses) == 0600, "loose session.json tightens to 0600");

    // Planted symlink: target byte-exact, snapshot regular 0600.
    const QString victim = tmp.path() + QStringLiteral("/victim.txt");
    { QFile v(victim); v.open(QIODevice::WriteOnly); v.write("victim"); }
    QFile::remove(rec);
    check(::symlink(victim.toUtf8().constData(),
                    rec.toUtf8().constData()) == 0,
          "recovery symlink planted");
    doc.writeRecovery(dirtyDoc());
    check(readAll(victim) == "victim",
          "recovery symlink target byte-exact");
    check(isRegular(rec) && modeOf(rec) == 0600
              && !QFileInfo(rec).isSymLink(),
          "recovery.json replaced regular 0600");
    QFile::remove(ses);
    check(::symlink(victim.toUtf8().constData(),
                    ses.toUtf8().constData()) == 0,
          "session symlink planted");
    doc.writeSession(sessionTabs());
    check(readAll(victim) == "victim",
          "session symlink target byte-exact");
    check(isRegular(ses) && modeOf(ses) == 0600
              && !QFileInfo(ses).isSymLink(),
          "session.json replaced regular 0600");

    // FIFO entry: save must not block (runner timeout bounds it)
    // and must replace it with a regular 0600 snapshot.
    QFile::remove(rec);
    check(::mkfifo(rec.toUtf8().constData(), 0600) == 0,
          "recovery FIFO planted");
    doc.writeRecovery(dirtyDoc());
    check(isRegular(rec) && modeOf(rec) == 0600,
          "recovery FIFO replaced regular 0600");

    std::printf("snapshotprivate-batch1195: %d/%d %s\n",
                checks - failures, checks,
                failures ? "FAIL" : "ALL PASS");
    return failures ? 1 : 0;
}
