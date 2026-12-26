// Backend harness: sync attachment copy bounded (security batch326).
// copyAttachments/atomicCopyFile streamed whatever the sync folder
// held with no regular-file or size check: a planted FIFO symlink
// blocks sync forever on open, /dev/zero or an oversize file fills
// the disk past the 25 MB attachment cap addAttachment enforces.
#include "backend.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <cstdio>
#include <csignal>
#include <sys/stat.h>
#include <unistd.h>
static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    std::fflush(stdout);
    if (!ok) ++failures;
}
static void writeRemoteNote(const QString& syncDir, const QString& id,
                            const QString& file) {
    QDir().mkpath(syncDir + "/notes");
    QDir().mkpath(syncDir + "/attachments/" + id);
    QJsonObject att{{"id", "att-12345678"},
                    {"name", file},
                    {"file", file}};
    QJsonObject note{
        {"id", id},
        {"title", "Remote " + id},
        {"body", "body"},
        {"folder", "Notes"},
        {"created", "2026-12-23T00:00:00.000"},
        {"updated", "2026-12-23T00:00:00.000"},
        {"deleted", false},
        {"pinned", false},
        {"attachments", QJsonArray{att}}};
    QFile f(syncDir + "/notes/" + id + ".json");
    f.open(QIODevice::WriteOnly | QIODevice::Truncate);
    f.write(QJsonDocument(note).toJson());
}
static QString localAtt(const QString& dataDir, const QString& id,
                        const QString& file) {
    return dataDir + "/attachments/" + id + "/" + file;
}
int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName("glass-notes-syncattach-test");
    const QString dataDir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dataDir);
    const QString syncDir =
        QFileInfo(dataDir).dir().filePath("sync-syncattach-test");
    QDir(syncDir).removeRecursively();
    QDir().mkpath(syncDir);

    NotesBackend b;
    check(b.setSyncFolder(syncDir), "set sync folder");

    // Normal small attachment pulls exact.
    writeRemoteNote(syncDir, "note-small-1", "small.txt");
    { QFile f(syncDir + "/attachments/note-small-1/small.txt");
      f.open(QIODevice::WriteOnly); f.write("hello"); }
    QVariantMap r = b.syncNow();
    check(r.value("ok").toBool()
              && QFileInfo(localAtt(dataDir, "note-small-1", "small.txt"))
                         .size() == 5,
          "small remote attachment pulls");

    // Oversize (30 MiB sparse, past the 25 MB cap) must be refused
    // with a problem, never copied in.
    writeRemoteNote(syncDir, "note-big-001", "big.bin");
    { QFile f(syncDir + "/attachments/note-big-001/big.bin");
      f.open(QIODevice::WriteOnly);
      f.resize(30 * 1024 * 1024); }
    r = b.syncNow();
    check(!QFileInfo::exists(localAtt(dataDir, "note-big-001", "big.bin")),
          "oversize remote attachment not copied");
    check(b.noteById("note-big-001").isEmpty(),
          "oversize note not imported half-way");

    // FIFO symlink must be refused promptly, never opened.
    writeRemoteNote(syncDir, "note-fifo-01", "fifo.bin");
    const QString fifo = syncDir + "/fifo-target";
    ::mkfifo(qPrintable(fifo), 0600);
    QFile::link(fifo, syncDir + "/attachments/note-fifo-01/fifo.bin");
    std::signal(SIGALRM, [](int) {
        std::printf("FAIL fifo sync returned promptly (alarm)\n");
        std::fflush(stdout);
        ::_exit(2);
    });
    ::alarm(15);
    r = b.syncNow();
    ::alarm(0);
    check(!QFileInfo::exists(localAtt(dataDir, "note-fifo-01", "fifo.bin")),
          "fifo remote attachment not copied");
    check(b.noteById("note-fifo-01").isEmpty(),
          "fifo note not imported half-way");

    // /dev/zero symlink likewise (size-0 character device).
    writeRemoteNote(syncDir, "note-zero-01", "zero.bin");
    QFile::link("/dev/zero",
                syncDir + "/attachments/note-zero-01/zero.bin");
    ::alarm(15);
    r = b.syncNow();
    ::alarm(0);
    check(!QFileInfo::exists(localAtt(dataDir, "note-zero-01", "zero.bin")),
          "dev-zero remote attachment not copied");

    std::printf(failures ? "FAILURES: %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
