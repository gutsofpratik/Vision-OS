// Security batch1025: conversations.json holds private message
// text, but save() used a bare QSaveFile: the store landed with
// default-umask permissions (other local accounts could read it
// wherever the home directory is traversable -- Passwords and
// Notes already save 0600), and QSaveFile commit follows a
// planted symlink at the store path, writing the message store
// over the link target outside AppData (batch463 pattern).
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <cstdio>
#include <sys/stat.h>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QByteArray readAll(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static mode_t modeOf(const QString& path) {
    struct stat st {};
    return ::stat(qPrintable(path), &st) == 0
        ? (st.st_mode & 0777) : mode_t(0);
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName(
        "glass-messages-storeprivate-test");

    MessagesBackend b;
    const QString store = b.storagePath();
    const QString dir = QFileInfo(store).absolutePath();
    QDir().mkpath(dir);
    const QString victim = dir + QStringLiteral("/victim.txt");
    {
        QFile v(victim);
        check(v.open(QIODevice::WriteOnly), "victim planted");
        v.write("do not overwrite\n");
    }
    check(QFile::link(victim, store), "store symlink planted");

    const QString id = b.createConversation(QStringLiteral("Alice"));
    check(!id.isEmpty(), "conversation created");
    check(b.sendMessage(id, QStringLiteral("secret hello")),
          "send succeeds");
    check(readAll(victim) == "do not overwrite\n",
          "symlink target untouched by save");
    check(!QFileInfo(store).isSymLink(),
          "store is a regular file, not the planted link");
    check(readAll(store).contains("secret hello"),
          "store contents saved");
    check(modeOf(store) == 0600, "store saved owner-only (0600)");

    // A pre-existing loose store tightens on the next save.
    QFile::setPermissions(store, QFileDevice::ReadOwner
        | QFileDevice::WriteOwner | QFileDevice::ReadGroup
        | QFileDevice::ReadOther);
    check(modeOf(store) == 0644, "store loosened to 0644");
    check(b.sendMessage(id, QStringLiteral("again")),
          "second send succeeds");
    check(modeOf(store) == 0600,
          "loose store tightened to 0600 on save");
    check(readAll(store).contains("again"),
          "second save contents exact");

    std::printf("%s (%d failures)\n",
                failures ? "FAILURES" : "ALL PASS", failures);
    return failures ? 1 : 0;
}
