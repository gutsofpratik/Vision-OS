// Integration harness: FilesModel Group by end to end — real
// files, group-first ordering with the active sort inside each
// group, fixed group order under descending sort, invalid-key
// normalisation, and QSettings persistence across instances.
// Runs against a throwaway HOME/XDG_CONFIG_HOME (the run script
// sets them) so QSettings never touches the real profile.
#include "filesmodel.h"
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QGuiApplication>
#include <QSettings>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    ++checks;
    if (!ok) { ++failures; std::printf("FAIL: %s\n", what); }
}
static void touch(const QString& path, int size = 16) {
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write(QByteArray(size, 'x'));
    f.close();
}
static QStringList column(FilesModel& m, int role) {
    QStringList out;
    for (int i = 0; i < m.rowCount(); ++i)
        out.append(m.data(m.index(i), role).toString());
    return out;
}
static QStringList names(FilesModel& m) {
    return column(m, FilesModel::NameRole);
}
static QStringList labels(FilesModel& m) {
    return column(m, FilesModel::GroupRole);
}
// groupSections() as "label@start+count" strings, the shape the
// Icons/Gallery grouped layout consumes.
static QStringList sections(FilesModel& m) {
    QStringList out;
    for (const QVariant& v : m.groupSections()) {
        const QVariantMap s = v.toMap();
        out << QStringLiteral("%1@%2+%3")
                   .arg(s.value("label").toString())
                   .arg(s.value("start").toInt())
                   .arg(s.value("count").toInt());
    }
    return out;
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("no temp dir\n"); return 1; }
    const QDir root(tmp.path());
    root.mkpath("scope/Zeta Folder");
    touch(root.filePath("scope/banana.png"), 300 * 1024); // Medium
    touch(root.filePath("scope/apple.png"), 10);          // Small
    touch(root.filePath("scope/notes.txt"), 10);          // Small
    touch(root.filePath("scope/2026.log"), 0);            // Zero Bytes
    // notes.txt is old; everything else is fresh.
    {
        QFile f(root.filePath("scope/notes.txt"));
        f.open(QIODevice::ReadWrite);
        f.setFileTime(QDateTime(QDate(2020, 1, 1), QTime(12, 0)),
                      QFileDevice::FileModificationTime);
        f.close();
    }

    FilesModel model;
    model.navigate(root.filePath("scope"));
    check(model.rowCount() == 5, "folder listing");
    check(model.groupBy() == "none", "ungrouped by default");
    check(column(model, FilesModel::GroupStartRole)
              == QStringList(5, "false"), "no group starts ungrouped");
    check(labels(model) == QStringList(5, ""), "no labels ungrouped");
    check(sections(model) == QStringList({"@0+5"}),
          "ungrouped: one empty-label section");

    // Kind: Folder first, then alphabetical kinds; name sort
    // inside the Image group.
    model.setGroupBy("kind");
    check(labels(model) == QStringList({"Folder", "Image", "Image",
                                        "Text", "Text"}),
          "kind labels in order");
    check(names(model) == QStringList({"Zeta Folder", "apple.png",
                                       "banana.png", "2026.log",
                                       "notes.txt"}),
          "kind ordering, name sort within group");

    check(column(model, FilesModel::GroupStartRole)
              == QStringList({"true", "true", "false", "true", "false"}),
          "groupStart on each kind group's first row");
    check(sections(model)
              == QStringList({"Folder@0+1", "Image@1+2", "Text@3+2"}),
          "kind sections for grid headers");
    {
        const QVariantMap e = model.entryForRow(1);
        check(e.value("name") == "apple.png"
                  && e.value("isImage").toBool()
                  && !e.value("isDir").toBool()
                  && e.value("suffix") == "png"
                  && e.value("kind") == "Image",
              "entryForRow map for grouped cells");
        check(model.entryForRow(99).isEmpty()
                  && model.entryForRow(-1).isEmpty(),
              "entryForRow out of range -> empty");
    }

    // Size: Folders, Zero, Small, Medium; descending name sort
    // applies within Small but must not flip the group order.
    model.setSortKey("name");
    model.setSortAscending(false);
    model.setGroupBy("size");
    check(labels(model) == QStringList({"Folders", "Zero Bytes",
                                        "Small (< 100 KB)",
                                        "Small (< 100 KB)",
                                        "Medium (< 10 MB)"}),
          "size group order fixed under descending sort");
    check(names(model).mid(2, 2)
              == QStringList({"notes.txt", "apple.png"}),
          "descending sort inside the group");
    model.setSortAscending(true);

    // Modified: Today before Earlier even though the old file
    // would win an ascending name sort against some fresh ones.
    model.setGroupBy("modified");
    check(labels(model).first() == "Today"
              && labels(model).last() == "Earlier",
          "date groups newest first");
    check(names(model).last() == "notes.txt", "old file in Earlier");

    // Added: birth time, not mtime — notes.txt was modified in
    // 2020 but created just now, so it groups with the fresh
    // files (or Unknown Date where the filesystem keeps no birth
    // time; never Earlier from its old mtime).
    model.setGroupBy("added");
    check(model.groupBy() == "added", "added key accepted");
    {
        const bool haveBirth =
            QFileInfo(root.filePath("scope/notes.txt"))
                .birthTime().isValid();
        check(labels(model)
                  == QStringList(5, haveBirth ? "Today"
                                              : "Unknown Date"),
              "added groups by birth time, not mtime");
        check(column(model, FilesModel::GroupStartRole)
                  == QStringList({"true", "false", "false", "false",
                                  "false"}),
              "one added group, one header");
    }

    // Name: A-Z with the digit-led name in "#" last.
    model.setGroupBy("name");
    check(labels(model) == QStringList({"A", "B", "N", "Z", "#"}),
          "name groups A-Z, # last");

    // Invalid keys normalise to none and clear the labels.
    model.setGroupBy("bogus");
    check(model.groupBy() == "none", "invalid key -> none");
    check(labels(model) == QStringList(5, ""), "labels cleared");

    // Tags: real xattrs. apple carries Red+Blue (earliest preset
    // wins), folder Green, notes Blue, banana a custom tag,
    // 2026.log untagged. Preset order, then custom, No Tags last.
    check(model.setTagsForPath(root.filePath("scope/apple.png"),
                               {"Blue", "Red"}), "tag apple");
    check(model.setTagsForPath(root.filePath("scope/Zeta Folder"),
                               {"Green"}), "tag folder");
    check(model.setTagsForPath(root.filePath("scope/notes.txt"),
                               {"Blue"}), "tag notes");
    check(model.setTagsForPath(root.filePath("scope/banana.png"),
                               {"Work"}), "tag banana");
    model.setGroupBy("tags");
    check(labels(model) == QStringList({"Red", "Green", "Blue",
                                        "Work", "No Tags"}),
          "tag groups in Finder order");
    check(names(model) == QStringList({"apple.png", "Zeta Folder",
                                       "notes.txt", "banana.png",
                                       "2026.log"}),
          "tag ordering");
    check(column(model, FilesModel::GroupStartRole)
              == QStringList(5, "true"), "each tag group starts a header");

    // Tag edit while grouped: rows reorder in place (no reload),
    // the reorder signals fire for selection remapping, and
    // rowForPath finds the moved file in its new group.
    int willReorder = 0, reordered = 0;
    QObject::connect(&model, &FilesModel::entriesWillReorder,
                     [&] { ++willReorder; });
    QObject::connect(&model, &FilesModel::entriesReordered,
                     [&] { ++reordered; });
    check(model.setTagsForPath(root.filePath("scope/banana.png"),
                               {"Red"}), "retag banana Red");
    check(willReorder == 1 && reordered == 1, "reorder signals fired");
    check(labels(model) == QStringList({"Red", "Red", "Green",
                                        "Blue", "No Tags"}),
          "banana moved into Red group");
    check(sections(model)
              == QStringList({"Red@0+2", "Green@2+1", "Blue@3+1",
                              "No Tags@4+1"}),
          "sections follow in-place tag reorder");
    check(names(model).mid(0, 2)
              == QStringList({"apple.png", "banana.png"}),
          "name sort inside Red group after edit");
    check(model.rowForPath(root.filePath("scope/banana.png")) == 1,
          "rowForPath after reorder");
    check(model.rowForPath(root.filePath("scope/missing")) == -1,
          "rowForPath missing -> -1");
    // Untagging moves it to No Tags, still in place.
    check(model.setTagsForPath(root.filePath("scope/banana.png"), {}),
          "untag banana");
    check(labels(model).last() == "No Tags"
              && names(model).last() == "banana.png",
          "untagged banana last in No Tags");

    // batch523: custom tags differing only by case are distinct
    // tags (the sidebar/filter treat them so), so their groups
    // must stay contiguous — a case-insensitive group compare
    // with no tie-break interleaved them by filename and the
    // headers repeated (banana / Banana / banana).
    root.mkpath("scope2");
    touch(root.filePath("scope2/a.txt"));
    touch(root.filePath("scope2/b.txt"));
    touch(root.filePath("scope2/c.txt"));
    check(model.setTagsForPath(root.filePath("scope2/a.txt"),
                               {"banana"}), "batch523 tag a banana");
    check(model.setTagsForPath(root.filePath("scope2/b.txt"),
                               {"Banana"}), "batch523 tag b Banana");
    check(model.setTagsForPath(root.filePath("scope2/c.txt"),
                               {"banana"}), "batch523 tag c banana");
    model.setSortKey("name");
    model.setSortAscending(true);
    model.setGroupBy("tags");
    model.navigate(root.filePath("scope2"));
    check(labels(model)
              == QStringList({"Banana", "banana", "banana"}),
          "batch523 case-variant tag groups contiguous");
    check(names(model) == QStringList({"b.txt", "a.txt", "c.txt"}),
          "batch523 case-variant tag order");
    check(sections(model)
              == QStringList({"Banana@0+1", "banana@1+2"}),
          "batch523 case-variant sections not repeated");

    // Persistence: a fresh instance reads the stored grouping.
    model.setGroupBy("kind");
    QSettings(QStringLiteral("GlassOS"), QStringLiteral("glass-files"))
        .sync();
    FilesModel second;
    check(second.groupBy() == "kind", "groupBy persists");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
