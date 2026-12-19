// Integration harness: FilesModel::findTagsOnThisComputer end to
// end — a file tagged behind the model's back (xattr written
// directly, index empty) is discovered by the background scan,
// merged into the sidebar index, and listed by showTag; a second
// scan adds nothing; known index entries survive a scan that
// cannot see them. Runs against a throwaway HOME/XDG_CONFIG_HOME
// (the run script sets them); the scan roots at that HOME.
#include "filesmodel.h"
#include "tagscan.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <cstdio>
#include <sys/xattr.h>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    ++checks;
    if (!ok) { ++failures; std::printf("FAIL: %s\n", what); }
}
static void touch(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write("x");
    f.close();
}
static void tagRaw(const QString& path, const QByteArray& value) {
    const QByteArray p = QFile::encodeName(path);
    ::setxattr(p.constData(), TagScan::kTagXattr, value.constData(),
               size_t(value.size()), 0);
}
// Pump the event loop until the scan reports finished (or 10 s).
static bool waitScan(FilesModel& model, int* found, int* added,
                     bool* truncated) {
    bool done = false;
    const auto conn = QObject::connect(
        &model, &FilesModel::tagScanFinished,
        [&](int f, int a, bool t) {
            *found = f; *added = a; *truncated = t; done = true;
        });
    QElapsedTimer timer;
    timer.start();
    while (!done && timer.elapsed() < 10000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    QObject::disconnect(conn);
    return done;
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    const QString home = QDir::homePath();
    QDir(home).mkpath("papers");
    QDir(home).mkpath(".local/share/Trash/files");
    QDir(home).mkpath(".cache");
    touch(home + "/papers/thesis.txt");
    touch(home + "/papers/untagged.txt");
    touch(home + "/.local/share/Trash/files/old.txt");
    touch(home + "/.cache/junk.txt");
    // Tagged outside the app: the index has never seen these.
    tagRaw(home + "/papers/thesis.txt", "Research");
    tagRaw(home + "/.local/share/Trash/files/old.txt", "Research");
    tagRaw(home + "/.cache/junk.txt", "Research");

    FilesModel model;
    QString lastNotice;
    QObject::connect(&model, &FilesModel::notice,
                     [&](const QString& n) { lastNotice = n; });
    check(model.allTags().isEmpty(),
          "index starts blind to externally tagged files");
    check(!model.tagScanRunning(), "no scan running at start");

    int found = -1, added = -1;
    bool truncated = true;
    check(model.findTagsOnThisComputer(), "scan starts");
    check(model.tagScanRunning(), "scan reports running");
    check(!model.findTagsOnThisComputer(),
          "second concurrent scan refused");
    check(waitScan(model, &found, &added, &truncated),
          "scan finishes");
    check(!model.tagScanRunning(), "scan no longer running");
    check(found == 1 && added == 1,
          "only the home file found (Trash/cache excluded)");
    check(!truncated, "small home not truncated");
    check(model.allTags() == QStringList{"Research"},
          "sidebar gains the discovered tag");
    check(lastNotice.contains("newly added"),
          "completion notice reports the merge");

    model.showTag("Research");
    check(model.rowCount() == 1
              && model.data(model.index(0), FilesModel::NameRole)
                         .toString()
                     == "thesis.txt",
          "tag view lists the discovered file");

    // Re-scan: found again, nothing new, index unchanged.
    found = added = -1;
    check(model.findTagsOnThisComputer(), "re-scan starts");
    check(waitScan(model, &found, &added, &truncated),
          "re-scan finishes");
    check(found == 1 && added == 0, "re-scan adds nothing twice");

    // A known entry the scan cannot see (tagged through the app,
    // then its xattr removed behind its back is pruned by the
    // verified index — but a still-tagged file outside the scan
    // roots must survive): tag via the model in a temp folder
    // outside HOME, re-scan, and confirm it stays indexed.
    const QString outside =
        QDir::tempPath() + "/glass-files-tagscan-outside.txt";
    touch(outside);
    check(model.setTagsForPath(outside, {"Outside"}),
          "tag outside file through the model");
    check(model.allTags().contains("Outside"),
          "outside tag indexed before scan");
    found = added = -1;
    check(model.findTagsOnThisComputer(), "third scan starts");
    check(waitScan(model, &found, &added, &truncated),
          "third scan finishes");
    check(model.allTags().contains("Outside")
              && model.allTags().contains("Research"),
          "scan never prunes known tags it cannot see");
    QFile::remove(outside);

    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
