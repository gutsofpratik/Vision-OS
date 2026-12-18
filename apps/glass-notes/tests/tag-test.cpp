// Backend harness: note tags. Real JSON files in a temp
// XDG_DATA_HOME (runner sets it), real backend, no fakes: name
// rules, case-insensitive dedupe, tag views across folders, query
// matching, rename-merge, delete incl. Recently Deleted, the
// 20-tag cap, persistence + hand-edited-file normalisation,
// duplicates, locked-note visibility, Markdown export, folder sync.
// Run via tests/run-tag-test.sh.
#include "backend.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QStringList tagsOf(NotesBackend& b, const QString& id) {
    QStringList out;
    for (const QVariant& v : b.noteById(id).value("tags").toList())
        out << v.toString();
    return out;
}
static bool hasTitle(const QVariantList& rows, const QString& title) {
    for (const QVariant& v : rows)
        if (v.toMap().value("title").toString() == title) return true;
    return false;
}
static int tagEntryCount(NotesBackend& b, const QString& name) {
    for (const QVariant& v : b.tags())
        if (v.toMap().value("name").toString() == name)
            return v.toMap().value("count").toInt();
    return -1;
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName("glass-notes-tag-test");
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);

    QString a, c, d;
    {
        NotesBackend b;
        a = b.createNote("Notes");
        b.updateNote(a, "Alpha", "first body");
        check(b.createFolder("Projects"), "create folder");
        const QString p = b.createNote("Projects");
        b.updateNote(p, "Beta", "second body");
        c = b.createNote("Notes");
        b.updateNote(c, "Gamma", "third body");

        // Name rules + casing + dedupe.
        QVariantMap r = b.addTag(a, "#Work");
        check(r.value("ok").toBool() && r.value("tag").toString() == "Work",
              "add #Work strips # and keeps casing");
        r = b.addTag(a, "work");
        check(r.value("ok").toBool() && tagsOf(b, a) == QStringList{"Work"},
              "case-insensitive duplicate is a no-op");
        check(!b.addTag(a, "two words").value("ok").toBool(),
              "space in tag rejected");
        check(!b.addTag(a, "123").value("ok").toBool(),
              "digits-only tag rejected");
        check(!b.addTag(a, "  ").value("ok").toBool(), "empty tag rejected");
        check(!b.addTag(a, QString(41, 'x')).value("ok").toBool(),
              "41-char tag rejected");
        check(b.addTag(a, "q3-2026_plan").value("ok").toBool(),
              "digits/-/_ after a letter accepted");
        check(b.addTag(p, "work").value("ok").toBool(), "tag second note");
        check(b.addTag(c, "home").value("ok").toBool(), "tag third note");

        // Aggregate + views across folders.
        check(tagEntryCount(b, "Work") == 2, "tags() counts Work=2");
        check(b.tagCount("WORK") == 2, "tagCount case-insensitive");
        QVariantList view = b.search("", "tag:work");
        check(view.size() == 2 && hasTitle(view, "Alpha")
                  && hasTitle(view, "Beta"),
              "tag view spans folders");
        check(b.folderCount("tag:Work") == 2, "folderCount tag view");
        check(hasTitle(b.search("#work", "All Notes"), "Alpha"),
              "query #work matches tag");
        check(hasTitle(b.search("work", "All Notes"), "Beta"),
              "query work matches tag");

        // Composing from a tag view.
        d = b.createNote("tag:Work");
        b.updateNote(d, "Delta", "");
        check(tagsOf(b, d) == QStringList{"Work"}
                  && b.noteById(d).value("folder").toString() == "Notes",
              "create from tag view carries the tag");
        check(b.search("", "tag:Work").size() == 3, "new note in tag view");

        // Deleted notes leave the aggregate/view but keep the tag.
        b.removeNote(c);
        check(tagEntryCount(b, "home") == -1
                  && b.search("", "tag:home").isEmpty(),
              "deleted note leaves tag view");
        b.restoreNote(c);
        check(tagEntryCount(b, "home") == 1, "restore brings tag back");

        // Rename merges onto an existing tag.
        b.addTag(a, "job");
        r = b.renameTag("job", "WORK");
        check(r.value("ok").toBool() && r.value("count").toInt() == 1
                  && tagsOf(b, a).size() == 2,
              "rename onto existing tag merges");
        r = b.renameTag("home", "House");
        check(r.value("ok").toBool() && tagsOf(b, c) == QStringList{"House"},
              "rename re-cases");
        check(!b.renameTag("nope", "x").value("ok").toBool(),
              "rename of missing tag errors");
        check(!b.renameTag("House", "bad tag").value("ok").toBool(),
              "rename to invalid name errors");

        // Delete strips everywhere, Recently Deleted included.
        b.removeNote(d);
        r = b.deleteTag("work");
        check(r.value("ok").toBool() && r.value("count").toInt() == 2,
              "deleteTag counts non-deleted notes");
        b.restoreNote(d);
        check(tagsOf(b, d).isEmpty() && tagEntryCount(b, "Work") == -1,
              "restore does not resurrect a deleted tag");

        // Cap.
        for (int i = 0; i < 20; ++i)
            b.addTag(c, QStringLiteral("t%1").arg(i));
        check(!b.addTag(c, "one-too-many").value("ok").toBool(),
              "21st tag refused");
        // c already had House, so t0..t18 filled the cap and t19 was
        // refused along the way: 20 tags, minus T0 leaves 19.
        check(b.removeTag(c, "T0").value("ok").toBool()
                  && tagsOf(b, c).size() == 19
                  && !tagsOf(b, c).contains("t19"),
              "removeTag case-insensitive");

        // Duplicate keeps tags.
        const QString dup = b.duplicateNote(a);
        check(!dup.isEmpty() && tagsOf(b, dup) == tagsOf(b, a),
              "duplicate keeps tags");
        b.purgeNote(dup);

        // Locked note: tags stay visible/editable metadata.
        check(b.addTag(a, "secret").value("ok").toBool(), "tag before lock");
        check(b.lockNote(a, "hunter22").value("ok").toBool(), "lock note");
        check(b.relockNote(a).value("ok").toBool(), "relock note");
        const QVariantMap locked = b.noteById(a);
        check(locked.value("body").toString().isEmpty()
                  && tagsOf(b, a).contains("secret"),
              "locked-shut note shows tags, not body");
        check(hasTitle(b.search("", "tag:secret"), "Alpha"),
              "locked note found by tag view");
        check(b.addTag(a, "while-locked").value("ok").toBool(),
              "tag editable while locked (metadata)");
        check(b.unlockNote(a, "hunter22").value("ok").toBool(), "unlock");
        check(b.removeLock(a, "hunter22").value("ok").toBool(),
              "remove lock");

        // Markdown export carries a hashtag line.
        const QString mdPath = dir + "/export.md";
        r = b.exportNote(a, "md", mdPath);
        QFile md(mdPath);
        const QString mdText = md.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(md.readAll()) : QString();
        check(r.value("ok").toBool() && mdText.contains("#secret")
                  && mdText.contains("#while-locked"),
              "markdown export has hashtag line");

        // Folder sync: tags push, and a remote edit pulls normalised.
        // Beside (not inside) the app data folder: sync refuses its
        // own data folder, by design.
        const QString syncDir =
            QFileInfo(dir).dir().filePath("sync-test");
        QDir().mkpath(syncDir);
        check(b.setSyncFolder(syncDir), "set sync folder");
        r = b.syncNow();
        check(r.value("ok").toBool(), "sync pushes");
        const QString remoteFile = syncDir + "/notes/" + a + ".json";
        QFile rf(remoteFile);
        QJsonObject remote = rf.open(QIODevice::ReadOnly)
            ? QJsonDocument::fromJson(rf.readAll()).object() : QJsonObject();
        check(remote.value("tags").toArray().contains("secret"),
              "synced file carries tags");
        remote["tags"] = QJsonArray{"from-remote", "bad tag", "FROM-REMOTE"};
        QFile wf(remoteFile);
        if (wf.open(QIODevice::WriteOnly))
            wf.write(QJsonDocument(remote).toJson());
        wf.close();
        r = b.syncNow();
        check(r.value("ok").toBool()
                  && tagsOf(b, a) == QStringList{"from-remote"},
              "remote tags pull normalised (invalid/dup dropped)");
    }

    // Hand-edited local file: invalid tags normalised on load.
    {
        QFile f(dir + "/notes.json");
        QJsonArray arr = f.open(QIODevice::ReadOnly)
            ? QJsonDocument::fromJson(f.readAll()).array() : QJsonArray();
        f.close();
        for (int i = 0; i < arr.size(); ++i) {
            QJsonObject o = arr[i].toObject();
            if (o.value("id").toString() == c) {
                o["tags"] = QJsonArray{"kept", "bad tag", "KEPT", 42};
                arr[i] = o;
            }
        }
        QFile wf(dir + "/notes.json");
        if (wf.open(QIODevice::WriteOnly))
            wf.write(QJsonDocument(arr).toJson());
        wf.close();
        NotesBackend b;
        check(tagsOf(b, c) == QStringList{"kept"},
              "hand-edited tags normalised on load");
        check(tagsOf(b, a) == QStringList{"from-remote"},
              "tags persist across reload");
    }

    std::printf("%s\n", failures == 0 ? "ALL PASS" : "FAILURES PRESENT");
    return failures == 0 ? 0 : 1;
}
