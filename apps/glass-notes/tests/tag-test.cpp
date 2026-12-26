// Backend harness: note tags. Real JSON files in a temp
// XDG_DATA_HOME (runner sets it), real backend, no fakes: name
// rules, case-insensitive dedupe, tag views across folders, query
// matching, rename-merge, delete incl. Recently Deleted, the
// 20-tag cap, persistence + hand-edited-file normalisation,
// duplicates, locked-note visibility, Markdown export, folder sync,
// and body hashtags auto-tagging (merge/dedupe/cap, heading/URL/
// double-hash/digits-only non-matches, additive removal, HTML
// bodies, locked notes never leaking body hashtags into tags,
// load + sync-import merges). Tag colours: palette, set/clear,
// refusals, rename-move/merge-keep/delete-clear, folder-sync
// union (newer wins, clears propagate, corrupt remote untouched),
// hand-edited-file normalisation.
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
#include <sys/stat.h>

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

        // ---- tag colours ------------------------------------------
        const QVariantList palette = b.tagPalette();
        check(palette.size() == 8
                  && palette.first().toMap().value("name").toString()
                         == "red"
                  && palette.first().toMap().value("hex").toString()
                         == "#ff3b30",
              "palette is the fixed 8 Finder colours");
        r = b.setTagColor("WORK", "Blue");
        check(r.value("ok").toBool()
                  && r.value("colorName").toString() == "blue"
                  && r.value("color").toString() == "#007aff"
                  && b.tagColorName("work") == "blue"
                  && b.tagColor("#Work") == "#007aff",
              "set colour case-insensitive, hex derived");
        bool sidebarColor = false;
        for (const QVariant& v : b.tags())
            if (v.toMap().value("name").toString() == "WORK")
                sidebarColor =
                    v.toMap().value("color").toString() == "#007aff"
                    && v.toMap().value("colorName").toString() == "blue";
        check(sidebarColor, "tags() carries colour for the sidebar");
        check(!b.setTagColor("work", "teal").value("ok").toBool()
                  && b.tagColorName("work") == "blue",
              "unknown colour refused, existing kept");
        check(!b.setTagColor("no-such-tag", "red").value("ok").toBool(),
              "colour for a tag no note has refused");
        check(!b.setTagColor("bad tag", "red").value("ok").toBool(),
              "colour for an invalid tag refused");

        // Rename moves the colour; merging onto a coloured tag
        // keeps the target's; deleting clears it for good.
        const QString i = b.createNote("Notes");
        b.updateNote(i, "India", "plain");
        b.addTag(i, "alpha");
        b.addTag(i, "beta");
        b.setTagColor("alpha", "green");
        b.setTagColor("beta", "purple");
        check(b.renameTag("alpha", "gamma").value("ok").toBool()
                  && b.tagColorName("gamma") == "green"
                  && b.tagColorName("alpha").isEmpty(),
              "rename moves the colour");
        check(b.renameTag("gamma", "beta").value("ok").toBool()
                  && b.tagColorName("beta") == "purple"
                  && b.tagColorName("gamma").isEmpty(),
              "merge onto coloured tag keeps target colour");
        check(b.deleteTag("beta").value("ok").toBool()
                  && b.tagColorName("beta").isEmpty(),
              "delete tag clears its colour");
        b.addTag(i, "beta");
        check(b.tagColorName("beta").isEmpty(),
              "re-added tag does not resurrect deleted colour");

        // Explicit clear via "none".
        b.setTagColor("home", "orange");
        r = b.setTagColor("home", "none");
        check(r.value("ok").toBool() && b.tagColor("home").isEmpty(),
              "clear colour with none");

        // Folder sync: colours push, a newer remote colour wins,
        // a remote-only colour imports, invalid remote entries
        // drop, and a local clear propagates instead of the remote
        // colour resurrecting on the next sync.
        b.setTagColor("from-remote", "pink");
        r = b.syncNow();
        QFile cf(syncDir + "/tagcolors.json");
        const QJsonArray remoteColors = cf.open(QIODevice::ReadOnly)
            ? QJsonDocument::fromJson(cf.readAll()).array()
            : QJsonArray();
        bool pushedPink = false;
        for (const QJsonValue& v : remoteColors)
            pushedPink = pushedPink
                || (v.toObject().value("tag").toString() == "from-remote"
                    && v.toObject().value("color").toString() == "pink");
        check(r.value("ok").toBool() && pushedPink,
              "sync pushes tagcolors.json");
        QJsonArray edited;
        edited.append(QJsonObject{{"tag", "from-remote"},
                                  {"color", "green"},
                                  {"updated", "2027-01-01T00:00:00.000"}});
        edited.append(QJsonObject{{"tag", "synctag"},
                                  {"color", "yellow"},
                                  {"updated", "2020-01-01T00:00:00.000"}});
        edited.append(QJsonObject{{"tag", "bad tag"},
                                  {"color", "red"},
                                  {"updated", "2027-01-01T00:00:00.000"}});
        edited.append(QJsonObject{{"tag", "work"},
                                  {"color", "teal"},
                                  {"updated", "2027-01-01T00:00:00.000"}});
        QFile cw(syncDir + "/tagcolors.json");
        if (cw.open(QIODevice::WriteOnly))
            cw.write(QJsonDocument(edited).toJson());
        cw.close();
        r = b.syncNow();
        check(r.value("ok").toBool()
                  && b.tagColorName("from-remote") == "green"
                  && b.tagColorName("synctag") == "yellow"
                  && b.tagColorName("work") == "blue",
              "sync: newer wins, remote-only imports, invalid drops");
        b.setTagColor("synctag", "none");
        r = b.syncNow();
        QFile cf2(syncDir + "/tagcolors.json");
        const QJsonArray afterClear = cf2.open(QIODevice::ReadOnly)
            ? QJsonDocument::fromJson(cf2.readAll()).array()
            : QJsonArray();
        bool clearPushed = false;
        for (const QJsonValue& v : afterClear)
            clearPushed = clearPushed
                || (v.toObject().value("tag").toString() == "synctag"
                    && v.toObject().value("color").toString().isEmpty());
        check(r.value("ok").toBool() && clearPushed,
              "sync pushes the cleared colour entry");
        r = b.syncNow();
        check(r.value("ok").toBool() && b.tagColorName("synctag").isEmpty(),
              "cleared colour does not resurrect on next sync");

        // Corrupt remote tagcolors.json: reported, left untouched,
        // local colours intact.
        QFile bad(syncDir + "/tagcolors.json");
        if (bad.open(QIODevice::WriteOnly)) bad.write("not json {");
        bad.close();
        r = b.syncNow();
        QFile bad2(syncDir + "/tagcolors.json");
        const QByteArray badBytes = bad2.open(QIODevice::ReadOnly)
            ? bad2.readAll() : QByteArray();
        check(!r.value("ok").toBool()
                  && r.value("error").toString().contains("tagcolors")
                  && badBytes == "not json {"
                  && b.tagColorName("work") == "blue",
              "corrupt remote tagcolors reported + untouched");
        QFile::remove(syncDir + "/tagcolors.json");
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
        check(b.tagColorName("work") == "blue"
                  && b.tagColorName("from-remote") == "green",
              "tag colours persist across reload");
    }

    // Hand-edited tagcolors.json: invalid entries dropped,
    // duplicates keep the newest updated.
    {
        QJsonArray arr;
        arr.append(QJsonObject{{"tag", "work"}, {"color", "red"},
                               {"updated", "2020-01-01T00:00:00.000"}});
        arr.append(QJsonObject{{"tag", "WORK"}, {"color", "purple"},
                               {"updated", "2021-01-01T00:00:00.000"}});
        arr.append(QJsonObject{{"tag", "bad tag"}, {"color", "red"},
                               {"updated", "2021-01-01T00:00:00.000"}});
        arr.append(QJsonObject{{"tag", "home"}, {"color", "teal"},
                               {"updated", "2021-01-01T00:00:00.000"}});
        arr.append(QJsonObject{{"tag", "home"}, {"color", "gray"},
                               {"updated", "2021-01-01T00:00:00.000"}});
        QFile wf(dir + "/tagcolors.json");
        if (wf.open(QIODevice::WriteOnly))
            wf.write(QJsonDocument(arr).toJson());
        wf.close();
        NotesBackend b;
        check(b.tagColorName("work") == "purple"
                  && b.tagColorName("home") == "gray",
              "hand-edited tagcolors normalised, newest duplicate wins");
    }

    // Session temp: decrypted attachment copies live under a
    // per-process mkdtemp 0700 root, never the predictable
    // /tmp/glass-notes-unlocked path; a symlink planted on
    // the legacy path is unlinked, never followed/deleted
    // through.
    {
        NotesBackend b;
        const QString n = b.createNote("Notes");
        b.updateNote(n, "Session temp", "body");
        const QString attSrc =
            QDir::tempPath() + "/glass-notes-test-att.txt";
        QFile att(attSrc);
        if (att.open(QIODevice::WriteOnly)) att.write("att-bytes");
        att.close();
        check(b.addAttachment(n, attSrc).value("ok").toBool(),
              "session-temp attachment added");
        check(b.lockNote(n, "hunter22").value("ok").toBool(),
              "session-temp note locked");
        const QVariantList atts =
            b.noteById(n).value("attachments").toList();
        const QString attPath = atts.isEmpty()
            ? QString()
            : atts.first().toMap().value("path").toString();
        check(attPath.contains("glass-notes-unlocked-")
                  && !attPath.contains("/glass-notes-unlocked/"),
              "decrypted copy under mkdtemp root, not predictable path");
        check(QFileInfo(attPath).isFile(),
              "decrypted session copy exists");
        struct stat st {};
        const QString sessionDir = QFileInfo(attPath).absolutePath();
        check(::stat(QFile::encodeName(sessionDir).constData(),
                     &st) == 0
                  && (st.st_mode & 0777) == 0700,
              "session dir is 0700");
        const QString rootDir = QFileInfo(sessionDir).absolutePath();
        check(::stat(QFile::encodeName(rootDir).constData(), &st) == 0
                  && (st.st_mode & 0777) == 0700,
              "session temp root is 0700");
        check(b.relockNote(n).value("ok").toBool(),
              "session-temp relock");
        check(!QFileInfo(attPath).exists(),
              "relock removes decrypted session copy");
        QFile::remove(attSrc);
    }
    {
        const QString legacy = QStandardPaths::writableLocation(
                                   QStandardPaths::TempLocation)
            + "/glass-notes-unlocked";
        const QFileInfo legacyInfo(legacy);
        if (!legacyInfo.exists() && !legacyInfo.isSymLink()) {
            QDir sentinel;
            const QString sentinelDir =
                QDir::tempPath() + "/glass-notes-sentinel";
            sentinel.mkpath(sentinelDir);
            QFile keep(sentinelDir + "/keep.txt");
            if (keep.open(QIODevice::WriteOnly)) keep.write("keep");
            keep.close();
            check(QFile::link(sentinelDir, legacy),
                  "legacy symlink planted");
            { NotesBackend b; } // constructor cleanup
            check(QFileInfo(sentinelDir + "/keep.txt").isFile(),
                  "legacy cleanup never deletes through symlink");
            check(!QFileInfo(legacy).isSymLink(),
                  "planted legacy symlink unlinked");
            QDir(sentinelDir).removeRecursively();
        } else {
            std::printf("SKIP legacy symlink check: path in use\n");
        }
    }



    // batch1033: tags whose letters carry combining marks
    // (Devanagari vowel signs/virama, decomposed accents) were
    // rejected by addTag and truncated by body hashtags at the
    // first mark ("#हिंदी" tagged "ह", "#cafe+acute" tagged
    // "cafe"); composed/decomposed spellings also split identity.
    {
        NotesBackend b;
        const QString n = b.createNote("Notes");
        b.updateNote(n, "Marks1033", "plain");
        const QString hindi = QString::fromUtf8("हिंदी");
        const QString marathi = QString::fromUtf8("मराठी");
        const QString conjunct = QString::fromUtf8("क्षत्रिय");
        check(b.addTag(n, hindi).value("ok").toBool()
                  && tagsOf(b, n).contains(hindi),
              "batch1033 Devanagari tag accepted whole");
        check(b.addTag(n, marathi).value("ok").toBool()
                  && b.addTag(n, conjunct).value("ok").toBool(),
              "batch1033 Marathi + conjunct tags accepted");
        const QString decomposed = QStringLiteral("cafe\u0301");
        const QString composed = QStringLiteral("caf\u00e9");
        check(b.addTag(n, decomposed).value("ok").toBool()
                  && tagsOf(b, n).contains(composed)
                  && !tagsOf(b, n).contains(decomposed),
              "batch1033 decomposed tag stored composed (NFC)");
        const int before = tagsOf(b, n).size();
        check(b.addTag(n, composed).value("ok").toBool()
                  && tagsOf(b, n).size() == before
                  && b.tagCount(decomposed) == 1,
              "batch1033 composed/decomposed are one tag");
        check(!b.addTag(n, QStringLiteral("\u0301abc"))
                   .value("ok").toBool(),
              "batch1033 leading combining mark rejected");
        const QString m = b.createNote("Notes");
        b.updateNote(m, "BodyMarks1033",
                     QStringLiteral("#") + hindi
                         + QStringLiteral(" #cafe\u0301 #") + marathi);
        check(tagsOf(b, m) == QStringList{hindi, composed, marathi},
              "batch1033 body hashtags keep combining marks whole");
    }

    // batch453: drifted tagcolors.json -- unbounded count
    // freezing the O(n^2) load dedupe, huge/coerced updated
    // stamps winning merges, FIFO store hanging the ctor.
    {
        QJsonArray arr;
        arr << QJsonObject{{"tag", "legit453"}, {"color", "red"},
                           {"updated", "2026-12-24T09:45:00.000"}};
        arr << QJsonObject{{"tag", "hugestamp453"}, {"color", "blue"},
                           {"updated", QString(5000, '9')}};
        arr << QJsonObject{{"tag", "numstamp453"}, {"color", "green"},
                           {"updated", 999999999}};
        for (int i = 0; i < 9000; ++i)
            arr << QJsonObject{
                {"tag", QStringLiteral("bulk453-%1").arg(i)},
                {"color", "gray"},
                {"updated", "2026-12-24T09:45:00.000"}};
        QFile wf(dir + "/tagcolors.json");
        if (wf.open(QIODevice::WriteOnly))
            wf.write(QJsonDocument(arr).toJson());
        wf.close();
        NotesBackend b;
        check(b.tagColor("legit453") == "#ff3b30",
              "batch453 legit tag colour still loads");
        check(b.tagColor("hugestamp453").isEmpty()
                  && b.tagColor("numstamp453").isEmpty(),
              "batch453 huge/coerced tag-colour stamps dropped");
        // Cap proof: a bulk tag past the cap must not be stored.
        check(b.tagColor("bulk453-8999").isEmpty(),
              "batch453 tag colour count capped");
    }
    {
        QFile::remove(dir + "/tagcolors.json");
        check(::mkfifo(QFile::encodeName(
                           dir + "/tagcolors.json").constData(),
                       0600) == 0,
              "batch453 tag FIFO planted");
        NotesBackend b;
        check(b.tagColor("legit453").isEmpty(),
              "batch453 FIFO tag store loads empty, no hang");
        QFile::remove(dir + "/tagcolors.json");
    }

    std::printf("%s\n", failures == 0 ? "ALL PASS" : "FAILURES PRESENT");
    return failures == 0 ? 0 : 1;
}
