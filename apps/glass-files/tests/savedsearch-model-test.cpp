// Integration harness: FilesModel saved searches end to end —
// save (scoped to the shown folder), duplicate refusal, live
// evaluation (recursion, hidden files), edit, tag criterion,
// delete fallback, and a vanished scope. Runs against a throwaway
// HOME/XDG_CONFIG_HOME (the run script sets them) so QSettings
// never touches the real profile.
#include "filesmodel.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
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
static QStringList names(FilesModel& m) {
    QStringList out;
    for (int i = 0; i < m.rowCount(); ++i)
        out.append(m.data(m.index(i), FilesModel::NameRole).toString());
    out.sort();
    return out;
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("no temp dir\n"); return 1; }
    const QDir root(tmp.path());
    root.mkpath("scope/sub");
    root.mkpath("scope/.hidden-dir");
    touch(root.filePath("scope/top.png"));
    touch(root.filePath("scope/sub/inner.png"));
    touch(root.filePath("scope/.hidden.png"));
    touch(root.filePath("scope/.hidden-dir/secret.png"));
    touch(root.filePath("scope/report.pdf"), 2048);
    touch(root.filePath("scope/notes.txt"));

    FilesModel model;
    QString lastError;
    QObject::connect(&model, &FilesModel::error,
                     [&](const QString& e) { lastError = e; });
    model.navigate(root.filePath("scope"));
    check(model.rowCount() == 4, "folder listing (hidden excluded)");

    // Save an Images search scoped to the shown folder.
    check(model.saveSearch("Images", "", "image", 0, 0, "", true),
          "saveSearch ok");
    check(model.savedSearches().size() == 1, "sidebar list has it");
    check(model.savedSearch("images").value("scope").toString()
              == root.filePath("scope"),
          "scope is the shown folder");
    check(!model.saveSearch("IMAGES", "", "audio", 0, 0, "", true),
          "duplicate name refused");
    check(lastError.contains("already exists"), "duplicate error exact");
    check(!model.saveSearch("Empty", "", "", 0, 0, "", true),
          "criterion-less search refused");

    // Live evaluation: recursive, hidden file + hidden dir excluded.
    check(model.showSavedSearch("Images"), "showSavedSearch ok");
    check(model.specialMode() == "saved"
          && model.activeSavedSearch() == "Images", "saved mode active");
    check(names(model) == QStringList{"inner.png", "top.png"},
          "recursive images, hidden excluded");
    check(!model.savedSearchTruncated(), "not truncated");

    // A file created after saving matches on the next reload.
    touch(root.filePath("scope/sub/new.jpg"));
    model.refresh();
    check(names(model)
              == QStringList{"inner.png", "new.jpg", "top.png"},
          "live: new file appears");

    // Edit to non-recursive documents; the open pane re-runs.
    check(model.updateSavedSearch("Images", "Docs", "", "document",
                                  0, 0, "", false),
          "updateSavedSearch ok");
    check(model.activeSavedSearch() == "Docs", "rename followed");
    check(names(model) == QStringList{"notes.txt", "report.pdf"},
          "edited criteria re-run");

    // Tag criterion (xattr); skipped honestly where unsupported.
    model.navigate(root.filePath("scope"));
    if (model.setTagsForPath(root.filePath("scope/report.pdf"),
                             {"Work"})) {
        check(model.saveSearch("Work files", "", "", 0, 0, "Work",
                               true),
              "save tag search");
        check(model.showSavedSearch("Work files"), "show tag search");
        check(names(model) == QStringList{"report.pdf"},
              "tag criterion matches xattr");
    } else {
        std::printf("SKIP: tag xattr unsupported here\n");
    }

    // Delete the open search: pane falls back to its folder.
    check(model.showSavedSearch("Docs"), "reopen Docs");
    check(model.deleteSavedSearch("Docs"), "deleteSavedSearch ok");
    check(model.specialMode().isEmpty()
          && model.activeSavedSearch().isEmpty(),
          "delete falls back to folder");
    check(!model.deleteSavedSearch("Docs"), "double delete refused");

    // Vanished scope: exact error, current view untouched.
    root.mkpath("gone");
    touch(root.filePath("gone/a.png"));
    model.navigate(root.filePath("gone"));
    check(model.saveSearch("Gone", "", "image", 0, 0, "", true),
          "save soon-vanished search");
    model.navigate(root.filePath("scope"));
    QDir(root.filePath("gone")).removeRecursively();
    lastError.clear();
    check(!model.showSavedSearch("Gone"), "vanished scope refused");
    check(lastError.contains("no longer exists"),
          "vanished scope error exact");
    check(model.path() == root.filePath("scope")
          && model.specialMode().isEmpty(), "view untouched");

    std::printf("%s: %d/%d checks passed\n",
                failures ? "FAIL" : "PASS", checks - failures, checks);
    return failures ? 1 : 0;
}
