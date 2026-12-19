// Backend harness: note tags. Real JSON files in a temp
// XDG_DATA_HOME (runner sets it), real backend, no fakes: name
// rules, case-insensitive dedupe, tag views across folders, query
// matching, rename-merge, delete incl. Recently Deleted, the
// 20-tag cap, persistence + hand-edited-file normalisation,
// duplicates, locked-note visibility, Markdown export, folder sync,
// and body hashtags auto-tagging (merge/dedupe/cap, heading/URL/
// double-hash/digits-only non-matches, additive removal, HTML
// bodies, locked notes never leaking body hashtags into tags,
// load + sync-import merges).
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

    QString a, c, d, e, g, h;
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

        // A remote-only note pulls with its body hashtags merged
        // into tags (sync import is a load), and the merged tags
        // push back on the next sync without a conflict copy.
        const QString remoteId =
            QStringLiteral("12345678-1234-1234-1234-123456789abc");
        const QJsonObject remoteNote{
            {"id", remoteId}, {"title", "RemoteHash"},
            {"body", "from elsewhere #synctag"}, {"folder", "Notes"},
            {"pinned", false}, {"deleted", false}, {"tags", QJsonArray{}},
            {"created", "2026-12-19T00:00:00.000"},
            {"updated", "2026-12-19T00:00:00.000"}};
        QFile nf(syncDir + "/notes/" + remoteId + ".json");
        if (nf.open(QIODevice::WriteOnly))
            nf.write(QJsonDocument(remoteNote).toJson());
        nf.close();
        r = b.syncNow();
        check(r.value("ok").toBool()
                  && tagsOf(b, remoteId) == QStringList{"synctag"},
              "sync import merges body hashtags");
        r = b.syncNow();
        QFile rf2(syncDir + "/notes/" + remoteId + ".json");
        const QJsonObject pushed = rf2.open(QIODevice::ReadOnly)
            ? QJsonDocument::fromJson(rf2.readAll()).object() : QJsonObject();
        check(r.value("ok").toBool()
                  && pushed.value("tags").toArray().contains("synctag")
                  && b.search("RemoteHash", "All Notes").size() == 1,
              "merged tags push back, no conflict copy");

        // ---- body hashtags auto-tag -------------------------------
        // Basic merge: manual tag first and keeps its casing, body
        // tags follow in body order, case-insensitive dedupe,
        // trailing punctuation excluded, opening punctuation and
        // start-of-body count, Unicode letters allowed.
        e = b.createNote("Notes");
        b.updateNote(e, "Echo", "plain start");
        check(b.addTag(e, "WORK").value("ok").toBool(),
              "manual tag before body hashtags");
        b.updateNote(e, "Echo",
                     "#start then #Work, and (#paren) '#quoted' "
                     "#café #日本語 #q3-2026_plan. #home!");
        check(tagsOf(b, e) == QStringList{"WORK", "start", "paren",
                                          "quoted", "café", "日本語",
                                          "q3-2026_plan", "home"},
              "body hashtags merge after manual, deduped");
        check(hasTitle(b.search("", "tag:home"), "Echo"),
              "auto-tagged note in tag view");
        // Export: the hashtag line lists each tag once; the body's
        // own #Work stays body text, not a second tag entry.
        const QString md2Path = dir + "/export2.md";
        r = b.exportNote(e, "md", md2Path);
        QFile md2(md2Path);
        const QString md2Text = md2.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(md2.readAll()) : QString();
        check(r.value("ok").toBool() && md2Text.count("#WORK") == 1
                  && md2Text.count("#home") == 2, // tag line + body
              "export hashtag line has no duplicate tags");

        // Non-matches: markdown heading, URL fragments, double
        // hash, digits-only, '#' joined to a word, title hashtags.
        const QString n = b.createNote("Notes");
        b.updateNote(n, "#titletag",
                     "# Heading\nsee example.com/#frag and "
                     "https://x.test/#anchor ##double #123 "
                     "end#joined a#b done.#afterdot");
        check(tagsOf(b, n).isEmpty(),
              "heading/URL/double-hash/digits/title never tag");
        // Digits are fine with a letter; an over-long run is
        // rejected whole, like a manual tag.
        b.updateNote(n, "November",
                     "#123abc #" + QString(41, 'x') + " end");
        check(tagsOf(b, n) == QStringList{"123abc"},
              "digits+letter tags, 41-char run rejected");

        // Additive only: removing hashtags from the body keeps
        // the tags; removing the chip removes the tag; a chip
        // removed while its hashtag remains reappears on save.
        b.updateNote(e, "Echo", "no hashtags here any more");
        check(tagsOf(b, e).contains("home")
                  && tagsOf(b, e).contains("WORK"),
              "removing body hashtag keeps the tag");
        check(b.removeTag(e, "home").value("ok").toBool(),
              "chip removal removes auto-tag");
        b.updateNote(e, "Echo", "still no hashtags, edited");
        check(!tagsOf(b, e).contains("home"),
              "removed chip stays removed without body hashtag");
        b.updateNote(e, "Echo", "back again #home");
        check(tagsOf(b, e).contains("home"),
              "hashtag back in body re-tags on save");

        // HTML body: extraction runs on the plain text, so markup
        // and link fragments never tag, formatted hashtags do.
        const QString html = b.createNote("Notes");
        b.updateNote(html, "Hotel",
                     "<h1># Heading</h1><p>Plan #htmltag</p>"
                     "<p><b>#bold</b> and <a "
                     "href=\"https://example.com/#frag\">link</a></p>");
        check(tagsOf(b, html) == QStringList{"htmltag", "bold"},
              "HTML body hashtags from plain text only");

        // Cap: existing tags first, body order after, 20 max.
        const QString f = b.createNote("Notes");
        b.updateNote(f, "Foxtrot", "plain");
        b.addTag(f, "manual");
        QString many;
        for (int i = 0; i < 25; ++i)
            many += QStringLiteral("#cap%1 ").arg(i);
        b.updateNote(f, "Foxtrot", many);
        check(tagsOf(b, f).size() == 20
                  && tagsOf(b, f).first() == "manual"
                  && tagsOf(b, f).contains("cap18")
                  && !tagsOf(b, f).contains("cap19"),
              "body hashtag merge respects 20 cap, manual first");

        // Locked notes never extract: a tag gained before locking
        // stays visible metadata, but hashtags typed while
        // session-unlocked must not leak into plaintext tags.
        g = b.createNote("Notes");
        b.updateNote(g, "Golf", "plan #visible");
        check(tagsOf(b, g) == QStringList{"visible"},
              "hashtag tags before locking");
        check(b.lockNote(g, "hunter22").value("ok").toBool()
                  && b.relockNote(g).value("ok").toBool(),
              "lock auto-tagged note");
        check(tagsOf(b, g) == QStringList{"visible"},
              "pre-lock auto-tag stays visible locked-shut");
        check(b.unlockNote(g, "hunter22").value("ok").toBool(),
              "unlock for edit");
        b.updateNote(g, "Golf", "plan #visible #leak");
        check(tagsOf(b, g) == QStringList{"visible"},
              "session-unlocked edit does not extract hashtags");
        check(b.relockNote(g).value("ok").toBool()
                  && b.search("", "tag:leak").isEmpty(),
              "locked body hashtag never reaches tag metadata");
        check(b.removeLock(g, "hunter22").value("ok").toBool()
                  && tagsOf(b, g) == QStringList{"visible"},
              "removing lock does not itself extract");
        b.updateNote(g, "Golf", "plan #visible #leak edited");
        check(tagsOf(b, g) == QStringList{"visible", "leak"},
              "unlocked save after lock removal extracts");

        // For the reload block: a locked note whose only tag was
        // removed while locked -- load must not resurrect it from
        // the (ciphertext) body.
        h = b.createNote("Notes");
        b.updateNote(h, "Hotel2", "secret plan #shut");
        check(b.lockNote(h, "hunter22").value("ok").toBool()
                  && b.relockNote(h).value("ok").toBool()
                  && b.removeTag(h, "shut").value("ok").toBool()
                  && tagsOf(b, h).isEmpty(),
              "locked note with tag removed while locked");
    }

    // Hand-edited local file: invalid tags normalised on load.
    {
        QFile f(dir + "/notes.json");
        QJsonArray arr = f.open(QIODevice::ReadOnly)
            ? QJsonDocument::fromJson(f.readAll()).array() : QJsonArray();
        f.close();
        QString eUpdated;
        for (int i = 0; i < arr.size(); ++i) {
            QJsonObject o = arr[i].toObject();
            if (o.value("id").toString() == c) {
                o["tags"] = QJsonArray{"kept", "bad tag", "KEPT", 42};
                arr[i] = o;
            }
            if (o.value("id").toString() == e) {
                // A pre-existing note (older build / hand-edited):
                // hashtags in the body, only a manual tag stored.
                eUpdated = o.value("updated").toString();
                o["body"] = "old note #fromdisk and #Manual";
                o["tags"] = QJsonArray{"manual"};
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
        check(tagsOf(b, e) == QStringList{"manual", "fromdisk"},
              "load merges body hashtags, manual first");
        check(b.noteById(e).value("updated").toString() == eUpdated,
              "load merge does not bump updated");
        check(tagsOf(b, h).isEmpty()
                  && b.noteById(h).value("locked").toBool(),
              "load never extracts from a locked note");
    }

    std::printf("%s\n", failures == 0 ? "ALL PASS" : "FAILURES PRESENT");
    return failures == 0 ? 0 : 1;
}
