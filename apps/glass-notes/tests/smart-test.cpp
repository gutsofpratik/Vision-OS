// Backend harness: smart folders (saved searches). Real JSON files
// in a temp XDG_DATA_HOME (runner sets it), real backend, no fakes:
// validation, AND-matching of every rule, deleted/locked exclusion,
// compose-from-view, folder/tag rename+delete rewriting criteria,
// persistence + hand-edited-file normalisation, folder sync merge.
// Run via tests/run-smart-test.sh.
#include "backend.h"
#include <QDateTime>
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
static bool hasTitle(const QVariantList& rows, const QString& title) {
    for (const QVariant& v : rows)
        if (v.toMap().value("title").toString() == title) return true;
    return false;
}
static QVariantMap smartByName(NotesBackend& b, const QString& name) {
    for (const QVariant& v : b.smartFolders())
        if (v.toMap().value("name").toString() == name) return v.toMap();
    return {};
}
static QString view(NotesBackend& b, const QString& name) {
    return QStringLiteral("smart:")
        + smartByName(b, name).value("id").toString();
}
// Synced smartfolders.json entries: live rule sets plus
// {id, deleted:true, updated} tombstones.
static QJsonArray readRemote(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly)
        ? QJsonDocument::fromJson(f.readAll()).array() : QJsonArray();
}
static void writeRemote(const QString& path, const QJsonArray& arr) {
    QFile f(path);
    if (f.open(QIODevice::WriteOnly))
        f.write(QJsonDocument(arr).toJson());
}
static bool remoteHas(const QJsonArray& arr, const QString& id,
                      bool deleted) {
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();
        if (o.value("id").toString() == id
            && o.value("deleted").toBool() == deleted)
            return true;
    }
    return false;
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName("glass-notes-smart-test");
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);

    QString alpha, beta, gamma, workId;
    {
        NotesBackend b;
        check(b.createFolder("Projects"), "create folder");
        alpha = b.createNote("Projects");
        b.updateNote(alpha, "Alpha report", "quarterly numbers inside");
        b.addTag(alpha, "Work");
        beta = b.createNote("Notes");
        b.updateNote(beta, "Beta report", "quarterly numbers too");
        b.addTag(beta, "work");
        gamma = b.createNote("Projects");
        b.updateNote(gamma, "Gamma", "nothing relevant");
        b.togglePin(gamma);

        // Validation.
        check(!b.createSmartFolder("", {{"query", "x"}})
                   .value("ok").toBool(), "empty name rejected");
        check(!b.createSmartFolder("All Notes", {{"query", "x"}})
                   .value("ok").toBool(), "pseudo name rejected");
        check(!b.createSmartFolder("Empty", {}).value("ok").toBool(),
              "no rules rejected");
        check(!b.createSmartFolder("BadTag", {{"tag", "two words"}})
                   .value("ok").toBool(), "invalid tag rejected");
        check(!b.createSmartFolder("BadFolder", {{"folder", "Nope"}})
                   .value("ok").toBool(), "unknown folder rejected");
        check(!b.createSmartFolder("BadDays",
                                   {{"modifiedWithinDays", 3}})
                   .value("ok").toBool(), "unsupported days rejected");
        check(!b.createSmartFolder("Long",
                                   {{"query", QString(201, 'x')}})
                   .value("ok").toBool(), "over-long query rejected");

        // AND-matching: query + tag + folder.
        QVariantMap r = b.createSmartFolder(
            "Work reports",
            {{"query", "quarterly"}, {"tag", "#work"},
             {"folder", "projects"}}); // folder canonicalised
        check(r.value("ok").toBool(), "create smart folder");
        workId = r.value("id").toString();
        check(!b.createSmartFolder("work REPORTS", {{"query", "x"}})
                   .value("ok").toBool(),
              "duplicate name (any casing) rejected");
        QVariantList rows = b.search("", view(b, "Work reports"));
        check(rows.size() == 1 && hasTitle(rows, "Alpha report"),
              "query+tag+folder all must match");
        check(b.smartFolderCount(workId) == 1
                  && b.folderCount(view(b, "Work reports")) == 1,
              "counts agree");
        check(smartByName(b, "Work reports").value("folder").toString()
                  == "Projects", "folder criterion canonicalised");
        check(b.describeSmartFolder(workId).contains("#work")
                  && b.describeSmartFolder(workId).contains("Projects"),
              "describe summarises rules");
        // Toolbar search narrows the smart view further.
        check(b.search("Alpha", view(b, "Work reports")).size() == 1
                  && b.search("Beta", view(b, "Work reports")).isEmpty(),
              "search narrows smart view");
        check(b.search("", "smart:no-such-id").isEmpty(),
              "unknown smart id is an empty view");

        // Tag-colour rule: specific colour, "any", invalid refused,
        // clearing the colour empties the view live.
        check(!b.createSmartFolder("Bad colour",
                                   {{"tagColor", "magenta"}})
                   .value("ok").toBool(),
              "unknown tag colour rejected");
        check(b.setTagColor("work", "Red").value("ok").toBool(),
              "colour the work tag red");
        r = b.createSmartFolder("Red tags", {{"tagColor", "RED"}});
        check(r.value("ok").toBool(), "tag-colour-only rule is a rule");
        rows = b.search("", view(b, "Red tags"));
        check(rows.size() == 2 && hasTitle(rows, "Alpha report")
                  && hasTitle(rows, "Beta report"),
              "red-tag rule matches both work notes");
        check(b.describeSmartFolder(r.value("id").toString())
                  .contains("red tag"),
              "describe names the colour rule");
        r = b.createSmartFolder("Coloured", {{"tagColor", "any"}});
        check(b.search("", view(b, "Coloured")).size() == 2,
              "any-colour rule matches coloured tags only");
        r = b.createSmartFolder("Blue tags", {{"tagColor", "blue"}});
        check(b.search("", view(b, "Blue tags")).isEmpty(),
              "other colour matches nothing");
        // A locked-and-shut note still matches: tags/colours are
        // visible metadata, never ciphertext.
        const QString delta = b.createNote("Notes");
        b.updateNote(delta, "Delta secret", "hidden body");
        b.addTag(delta, "work");
        check(b.lockNote(delta, "hunter22").value("ok").toBool()
                  && b.relockNote(delta).value("ok").toBool(),
              "lock + relock delta");
        check(hasTitle(b.search("", view(b, "Red tags")), "Delta secret"),
              "locked note matches colour rule on visible tags");
        check(b.setTagColor("work", "").value("ok").toBool()
                  && b.search("", view(b, "Red tags")).isEmpty()
                  && b.search("", view(b, "Coloured")).isEmpty(),
              "clearing the colour empties colour views live");

        // Pinned-only + live updates as notes change.
        r = b.createSmartFolder("Pinned notes", {{"pinnedOnly", true}});
        check(r.value("ok").toBool()
                  && hasTitle(b.search("", view(b, "Pinned notes")), "Gamma"),
              "pinned-only matches pinned");
        b.togglePin(beta);
        check(b.search("", view(b, "Pinned notes")).size() == 2,
              "view updates live on pin");
        b.togglePin(beta);

        // Deleted notes never match; restore brings them back.
        b.removeNote(alpha);
        check(b.search("", view(b, "Work reports")).isEmpty(),
              "deleted note leaves smart view");
        b.restoreNote(alpha);
        check(b.search("", view(b, "Work reports")).size() == 1,
              "restore returns to smart view");

        // Compose from the view applies folder + tag + pin.
        r = b.createSmartFolder("Fresh work",
                                {{"tag", "work"}, {"folder", "Projects"},
                                 {"pinnedOnly", true}});
        const QString fresh = b.createNote(view(b, "Fresh work"));
        const QVariantMap freshNote = b.noteById(fresh);
        check(freshNote.value("folder").toString() == "Projects"
                  && freshNote.value("pinned").toBool()
                  && freshNote.value("tags").toList().contains("work"),
              "compose from smart view carries folder/tag/pin");
        b.purgeNote(fresh);
        check(b.deleteSmartFolder(
                      smartByName(b, "Fresh work").value("id").toString())
                  .value("ok").toBool(), "delete smart folder");
        check(!b.deleteSmartFolder("nope").value("ok").toBool(),
              "delete unknown smart folder errors");

        // Update: rename + change rules; name collision refused.
        r = b.updateSmartFolder(workId, "Quarterly",
                                {{"query", "quarterly"}});
        check(r.value("ok").toBool()
                  && b.search("", view(b, "Quarterly")).size() == 2,
              "update widens rules");
        check(!b.updateSmartFolder(workId, "Pinned notes",
                                   {{"query", "x"}}).value("ok").toBool(),
              "update onto existing name refused");
        check(!b.updateSmartFolder("nope", "X", {{"query", "x"}})
                   .value("ok").toBool(), "update unknown id errors");
        r = b.updateSmartFolder(workId, "Work reports",
                                {{"query", "quarterly"}, {"tag", "work"},
                                 {"folder", "Projects"}});
        check(r.value("ok").toBool(), "update back to original rules");

        // Attachments rule + locked-note visibility.
        const QString attPath = dir + "/receipt.txt";
        QFile att(attPath);
        if (att.open(QIODevice::WriteOnly)) att.write("receipt-bytes");
        att.close();
        check(b.addAttachment(gamma, attPath).value("ok").toBool(),
              "add attachment");
        r = b.createSmartFolder("With files",
                                {{"hasAttachments", true}});
        check(hasTitle(b.search("", view(b, "With files")), "Gamma"),
              "has-attachments matches");
        r = b.createSmartFolder("Receipt hunt",
                                {{"query", "receipt.txt"}});
        check(hasTitle(b.search("", view(b, "Receipt hunt")), "Gamma"),
              "query matches attachment name");
        check(b.lockNote(gamma, "hunter22").value("ok").toBool()
                  && b.relockNote(gamma).value("ok").toBool(),
              "lock + relock gamma");
        check(b.search("", view(b, "With files")).isEmpty()
                  && b.search("", view(b, "Receipt hunt")).isEmpty(),
              "locked-shut note hides attachments from rules");
        check(hasTitle(b.search("", view(b, "Pinned notes")), "Gamma"),
              "locked-shut note still matches visible metadata");
        check(b.unlockNote(gamma, "hunter22").value("ok").toBool()
                  && hasTitle(b.search("", view(b, "With files")),
                              "Gamma"),
              "unlocked note matches attachment rule again");
        check(b.removeLock(gamma, "hunter22").value("ok").toBool(),
              "remove lock");

        // Folder rename rewrites the criterion; folder delete clears
        // it (the remaining rules keep the smart folder alive).
        check(b.renameFolder("Projects", "Work Projects"),
              "rename folder");
        check(smartByName(b, "Work reports").value("folder").toString()
                  == "Work Projects"
                  && b.search("", view(b, "Work reports")).size() == 1,
              "folder criterion follows rename");
        b.removeFolder("Work Projects");
        check(smartByName(b, "Work reports").value("folder").toString()
                  .isEmpty()
                  && b.search("", view(b, "Work reports")).size() == 2,
              "folder delete clears criterion, view widens");

        // Tag rename follows; deleting the sole-rule tag removes
        // the smart folder instead of matching everything.
        r = b.createSmartFolder("Only work", {{"tag", "work"}});
        check(r.value("ok").toBool(), "tag-only smart folder");
        check(b.renameTag("work", "job").value("ok").toBool()
                  && smartByName(b, "Only work").value("tag").toString()
                         == "job",
              "tag criterion follows rename");
        check(b.deleteTag("job").value("ok").toBool()
                  && smartByName(b, "Only work").isEmpty()
                  && smartByName(b, "Work reports").value("tag")
                         .toString().isEmpty(),
              "tag delete clears criterion / removes rule-less folder");
    }

    // Modified-within: backdate beta in the stored file, reload.
    {
        QFile f(dir + "/notes.json");
        QJsonArray arr = f.open(QIODevice::ReadOnly)
            ? QJsonDocument::fromJson(f.readAll()).array() : QJsonArray();
        f.close();
        for (int i = 0; i < arr.size(); ++i) {
            QJsonObject o = arr[i].toObject();
            if (o.value("id").toString() == beta) {
                o["updated"] = QDateTime::currentDateTime()
                                   .addDays(-40)
                                   .toString(Qt::ISODateWithMs);
                arr[i] = o;
            }
        }
        QFile wf(dir + "/notes.json");
        if (wf.open(QIODevice::WriteOnly))
            wf.write(QJsonDocument(arr).toJson());
        wf.close();

        NotesBackend b;
        check(smartByName(b, "Work reports").value("id").toString()
                  == workId, "smart folders persist across reload");
        QVariantMap r = b.createSmartFolder(
            "Recent reports",
            {{"query", "report"}, {"modifiedWithinDays", 7}});
        check(r.value("ok").toBool(), "create recent-reports");
        QVariantList rows = b.search("", view(b, "Recent reports"));
        check(hasTitle(rows, "Alpha report")
                  && !hasTitle(rows, "Beta report"),
              "modified-within excludes the 40-day-old note");

        // Folder sync: push, remote-new pull, newer-wins, corrupt.
        const QString syncDir =
            QFileInfo(dir).dir().filePath("sync-smart-test");
        QDir().mkpath(syncDir);
        check(b.setSyncFolder(syncDir), "set sync folder");
        r = b.syncNow();
        check(r.value("ok").toBool(), "sync pushes");
        const QString remoteFile = syncDir + "/smartfolders.json";
        QJsonArray remote = readRemote(remoteFile);
        int remoteLive = 0, remoteTombs = 0;
        for (const QJsonValue& v : remote)
            (v.toObject().value("deleted").toBool() ? remoteTombs
                                                    : remoteLive)++;
        check(remoteLive == b.smartFolders().size() && remoteLive > 0,
              "synced file carries smart folders");
        // "Fresh work" was deleted and the tag-only folder was
        // removed rule-less before sync was configured: both
        // deletions were recorded and push as tombstones.
        check(remoteTombs == 2,
              "pre-sync deletions push as tombstones");
        // A new remote entry pulls; a name collision is skipped; a
        // newer remote edit of an existing id wins.
        QJsonObject added{
            {"id", "remote-added-1"}, {"name", "From other device"},
            {"query", "Gamma"}, {"tag", ""}, {"folder", ""},
            {"pinnedOnly", false}, {"hasAttachments", false},
            {"modifiedWithinDays", 0},
            {"created", "2026-12-19T00:00:00.000"},
            {"updated", "2026-12-19T00:00:00.000"}};
        QJsonObject collision = added;
        collision["id"] = "remote-collision-1";
        collision["name"] = "Pinned notes";
        remote << added << collision;
        for (int i = 0; i < remote.size(); ++i) {
            QJsonObject o = remote[i].toObject();
            if (o.value("id").toString() == workId) {
                o["name"] = "Work reports (renamed remotely)";
                o["updated"] = QDateTime::currentDateTime()
                                   .addDays(1)
                                   .toString(Qt::ISODateWithMs);
                remote[i] = o;
            }
        }
        QFile wf2(remoteFile);
        if (wf2.open(QIODevice::WriteOnly))
            wf2.write(QJsonDocument(remote).toJson());
        wf2.close();
        r = b.syncNow();
        check(r.value("ok").toBool()
                  && !smartByName(b, "From other device").isEmpty(),
              "remote smart folder pulls");
        check(smartByName(b, "Work reports").isEmpty()
                  && !smartByName(b, "Work reports (renamed remotely)")
                          .isEmpty(),
              "newer remote edit wins, name collision skipped");

        // Deletion propagation: delete here, the synced file
        // carries a tombstone instead of the live entry, and a
        // later sync does not resurrect it.
        r = b.createSmartFolder("Ephemeral", {{"query", "Gamma"}});
        const QString ephemeralId = r.value("id").toString();
        check(r.value("ok").toBool(), "create ephemeral smart folder");
        b.syncNow();
        check(remoteHas(readRemote(remoteFile), ephemeralId, false),
              "ephemeral smart folder pushed live");
        check(b.deleteSmartFolder(ephemeralId).value("ok").toBool(),
              "delete ephemeral smart folder");
        b.syncNow();
        remote = readRemote(remoteFile);
        check(!remoteHas(remote, ephemeralId, false)
                  && remoteHas(remote, ephemeralId, true),
              "deletion pushes a tombstone, live entry gone");
        b.syncNow();
        check(smartByName(b, "Ephemeral").isEmpty(),
              "deleted smart folder does not resurrect");

        // A tombstone from another device deletes the local copy.
        r = b.createSmartFolder("Doomed remotely",
                                {{"query", "Alpha"}});
        const QString doomedId = r.value("id").toString();
        b.syncNow();
        remote = readRemote(remoteFile);
        QJsonArray doomedRemote;
        for (const QJsonValue& v : remote)
            if (v.toObject().value("id").toString() != doomedId)
                doomedRemote << v;
        doomedRemote << QJsonObject{
            {"id", doomedId}, {"deleted", true},
            {"updated", QDateTime::currentDateTime().addDays(1)
                            .toString(Qt::ISODateWithMs)}};
        writeRemote(remoteFile, doomedRemote);
        r = b.syncNow();
        check(smartByName(b, "Doomed remotely").isEmpty()
                  && r.value("smartDeleted").toInt() == 1,
              "remote tombstone deletes local smart folder");

        // An edit after the deletion wins over the tombstone and
        // clears it from the pushed file.
        remote = readRemote(remoteFile);
        const QString revivedUpdated =
            QDateTime::currentDateTime().addDays(2)
                .toString(Qt::ISODateWithMs);
        remote << QJsonObject{
            {"id", "revived-1234"}, {"deleted", true},
            {"updated", QDateTime::currentDateTime().addDays(1)
                            .toString(Qt::ISODateWithMs)}};
        remote << QJsonObject{
            {"id", "revived-1234"}, {"name", "Revived"},
            {"query", "Gamma"}, {"tag", ""}, {"folder", ""},
            {"pinnedOnly", false}, {"hasAttachments", false},
            {"modifiedWithinDays", 0},
            {"created", revivedUpdated}, {"updated", revivedUpdated}};
        writeRemote(remoteFile, remote);
        b.syncNow();
        remote = readRemote(remoteFile);
        check(!smartByName(b, "Revived").isEmpty()
                  && remoteHas(remote, "revived-1234", false)
                  && !remoteHas(remote, "revived-1234", true),
              "edit after deletion revives, tombstone cleared");

        // An invalid tombstone (unparseable time) deletes nothing.
        remote << QJsonObject{{"id", "revived-1234"},
                              {"deleted", true},
                              {"updated", "not-a-date"}};
        writeRemote(remoteFile, remote);
        b.syncNow();
        check(!smartByName(b, "Revived").isEmpty(),
              "invalid tombstone is ignored");

        // Corrupt remote file: reported, left byte-for-byte alone.
        QFile cf(remoteFile);
        if (cf.open(QIODevice::WriteOnly)) cf.write("{not json");
        cf.close();
        r = b.syncNow();
        QFile cf2(remoteFile);
        const QByteArray after = cf2.open(QIODevice::ReadOnly)
            ? cf2.readAll() : QByteArray();
        check(after == "{not json"
                  && r.value("problems").toStringList().join(" ")
                         .contains("smartfolders.json"),
              "corrupt synced smartfolders.json left untouched");
    }

    // Hand-edited local file: invalid/duplicate entries dropped.
    {
        QFile f(dir + "/smartfolders.json");
        QJsonArray arr = f.open(QIODevice::ReadOnly)
            ? QJsonDocument::fromJson(f.readAll()).array() : QJsonArray();
        f.close();
        const int before = arr.size();
        arr << QJsonObject{{"id", "hand-1"}, {"name", "No rules"}};
        arr << QJsonObject{{"id", "hand-2"}, {"name", "Bad days"},
                           {"modifiedWithinDays", 3}};
        if (!arr.isEmpty()) arr << arr.first(); // duplicate id+name
        QFile wf(dir + "/smartfolders.json");
        if (wf.open(QIODevice::WriteOnly))
            wf.write(QJsonDocument(arr).toJson());
        wf.close();
        NotesBackend b;
        check(b.smartFolders().size() == before,
              "hand-edited invalid/duplicate smart folders dropped");
    }

    std::printf("%s\n", failures == 0 ? "ALL PASS" : "FAILURES PRESENT");
    return failures == 0 ? 0 : 1;
}
