// Security batch721: sync-folder symlinks must never be followed
// into local files. The sync folder is untrusted input (another
// device / shared folder): a planted symlink must not let sync
// overwrite a local file (note JSON via QSaveFile), delete a local
// directory's contents (attachment-dir prune), or import a local
// file's contents as an attachment (pull copy that a later push
// would upload). Real backend, temp XDG, no fakes.
// Run via tests/run-syncsymlink-test.sh.
#include "backend.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QUrl>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QByteArray slurp(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static void writeFile(const QString& path, const QByteArray& data) {
    QFile f(path);
    if (f.open(QIODevice::WriteOnly)) f.write(data);
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName("glass-notes-syncsymlink-test");
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QString base = QFileInfo(dir).dir().path();
    const QString syncDir = base + "/sync-symlink-test";
    const QString victimDir = base + "/victim-dir";
    QDir().mkpath(syncDir);
    QDir().mkpath(victimDir);

    NotesBackend b;
    const QString alpha = b.createNote("Notes");
    b.updateNote(alpha, "Alpha", "first body");
    const QString beta = b.createNote("Notes");
    b.updateNote(beta, "Beta", "second body");
    check(b.setSyncFolder(syncDir), "set sync folder");
    QVariantMap r = b.syncNow();
    check(r.value("ok").toBool(), "initial sync pushes");
    const QString remoteAlpha = syncDir + "/notes/" + alpha + ".json";
    check(QFileInfo(remoteAlpha).isFile(), "remote alpha note exists");

    // 1. Remote note file replaced by a symlink to a local JSON
    // file (content identical, so the hash guard passes): a local
    // edit + sync must not overwrite the link target.
    const QString victimJson = base + "/victim.json";
    const QByteArray victimBytes = slurp(remoteAlpha);
    writeFile(victimJson, victimBytes);
    QFile::remove(remoteAlpha);
    check(QFile::link(victimJson, remoteAlpha),
          "plant note-file symlink");
    b.updateNote(alpha, "Alpha edited", "first body edited");
    r = b.syncNow();
    check(slurp(victimJson) == victimBytes,
          "sync does not overwrite symlink target (note JSON)");
    check(!QFileInfo(remoteAlpha).isSymLink()
              && slurp(remoteAlpha).contains("Alpha edited"),
          "edited note lands as a real file in the sync folder");

    // 2. Remote attachment dir replaced by a symlink to a local
    // directory: a local edit + sync (push prune) must not delete
    // the target directory's files.
    writeFile(victimDir + "/keep.txt", "KEEP");
    const QString remoteBetaAtt = syncDir + "/attachments/" + beta;
    QDir(remoteBetaAtt).removeRecursively();
    check(QFile::link(victimDir, remoteBetaAtt),
          "plant attachment-dir symlink");
    b.updateNote(beta, "Beta edited", "second body edited");
    r = b.syncNow();
    check(slurp(victimDir + "/keep.txt") == "KEEP",
          "sync prune does not delete through attachment-dir symlink");

    // 3. Remote note whose attachment is a symlink to a local
    // secret: pulling must not import the secret's contents.
    const QString secret = base + "/secret.txt";
    writeFile(secret, "SECRET-KEY-MATERIAL");
    const QString gammaId = "12345678-1234-1234-1234-123456789abc";
    QJsonObject att{{"id", "87654321-4321-4321-4321-cba987654321"},
                    {"name", "key.txt"},
                    {"file", "key.txt"},
                    {"size", 19}};
    QJsonObject gamma{{"id", gammaId},
                      {"title", "Gamma"},
                      {"body", "from other device"},
                      {"folder", "Notes"},
                      {"created", "2026-12-19T00:00:00.000"},
                      {"updated", "2026-12-19T00:00:00.000"},
                      {"attachments", QJsonArray{att}}};
    QDir().mkpath(syncDir + "/notes");
    QDir().mkpath(syncDir + "/attachments/" + gammaId);
    writeFile(syncDir + "/notes/" + gammaId + ".json",
              QJsonDocument(gamma).toJson());
    check(QFile::link(secret,
                      syncDir + "/attachments/" + gammaId + "/key.txt"),
          "plant attachment-file symlink");
    r = b.syncNow();
    const QString localKey = dir + "/attachments/" + gammaId + "/key.txt";
    check(!slurp(localKey).contains("SECRET-KEY-MATERIAL"),
          "pull does not import symlink target as attachment");

    // 4. Normal attachment sync still works end to end.
    const QString srcFile = base + "/photo.txt";
    writeFile(srcFile, "ATTACHMENT-BYTES");
    const QVariantMap added = b.addAttachment(
        alpha, QUrl::fromLocalFile(srcFile).toString());
    check(added.value("ok").toBool(), "add normal attachment");
    r = b.syncNow();
    bool pushed = false;
    for (const QString& f :
         QDir(syncDir + "/attachments/" + alpha).entryList(QDir::Files))
        if (slurp(syncDir + "/attachments/" + alpha + "/" + f)
                .contains("ATTACHMENT-BYTES"))
            pushed = true;
    check(pushed, "normal attachment pushes to sync folder");

    std::printf(failures ? "%d FAILURE(S)\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
