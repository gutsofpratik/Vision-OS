// Backend harness: attachment copy bounded (security batch121).
// addAttachment caps at 25 MB, but duplicateNote copies the stored
// attachment path (hand-edited/synced metadata) with no regular-file
// or size check -- a path to a huge file OOMs, /dev/zero never ends.
#include "backend.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <cstdio>
#include <unistd.h>
static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    std::fflush(stdout);
    if (!ok) ++failures;
}
static void setStoredPath(const QString& dir, const QString& id,
                          const QString& path) {
    QFile f(dir + "/notes.json");
    f.open(QIODevice::ReadOnly);
    QJsonArray arr = QJsonDocument::fromJson(f.readAll()).array();
    f.close();
    for (int i = 0; i < arr.size(); ++i) {
        QJsonObject o = arr[i].toObject();
        if (o.value("id").toString() != id) continue;
        QJsonArray atts = o.value("attachments").toArray();
        QJsonObject a = atts[0].toObject();
        a["path"] = path;
        atts[0] = a;
        o["attachments"] = atts;
        arr[i] = o;
    }
    QFile out(dir + "/notes.json");
    out.open(QIODevice::WriteOnly | QIODevice::Truncate);
    out.write(QJsonDocument(arr).toJson());
}
static int dupAttachCount(const QString& id) {
    NotesBackend b;
    const QString dup = b.duplicateNote(id);
    if (dup.isEmpty()) return -1;
    return b.noteById(dup).value("attachments").toList().size();
}
int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName("glass-notes-attachlimit-test");
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QString small = dir + "/small.txt";
    { QFile f(small); f.open(QIODevice::WriteOnly); f.write("hello"); }
    QString id;
    {
        NotesBackend b;
        id = b.createNote("Notes");
        b.updateNote(id, "Attach", "body");
        check(b.addAttachment(id, small).value("ok").toBool(),
              "batch121 normal attachment added");
    }
    check(dupAttachCount(id) == 1,
          "batch121 normal duplicate keeps attachment");
    const QString big = dir + "/big.bin";
    { QFile f(big); f.open(QIODevice::WriteOnly); f.resize(26 * 1024 * 1024); }
    setStoredPath(dir, id, big);
    check(dupAttachCount(id) == 0,
          "batch121 oversized stored attachment refused on duplicate");
    const QString zero = dir + "/zero.bin";
    ::symlink("/dev/zero", QFile::encodeName(zero).constData());
    setStoredPath(dir, id, zero);
    check(dupAttachCount(id) == 0,
          "batch121 non-regular stored attachment refused promptly");
    std::printf(failures ? "%d failure(s)\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
