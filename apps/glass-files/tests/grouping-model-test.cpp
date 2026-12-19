// Integration harness: FilesModel Group by end to end — real
// files, group-first ordering with the active sort inside each
// group, fixed group order under descending sort, invalid-key
// normalisation, and QSettings persistence across instances.
// Runs against a throwaway HOME/XDG_CONFIG_HOME (the run script
// sets them) so QSettings never touches the real profile.
#include "filesmodel.h"
#include <QDir>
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

    // Name: A-Z with the digit-led name in "#" last.
    model.setGroupBy("name");
    check(labels(model) == QStringList({"A", "B", "N", "Z", "#"}),
          "name groups A-Z, # last");

    // Invalid keys normalise to none and clear the labels.
    model.setGroupBy("tags");
    check(model.groupBy() == "none", "invalid key -> none");
    check(labels(model) == QStringList(5, ""), "labels cleared");

    // Persistence: a fresh instance reads the stored grouping.
    model.setGroupBy("kind");
    QSettings(QStringLiteral("GlassOS"), QStringLiteral("glass-files"))
        .sync();
    FilesModel second;
    check(second.groupBy() == "kind", "groupBy persists");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
