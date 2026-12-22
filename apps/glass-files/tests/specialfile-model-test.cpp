// Regression harness: special files reached through symlinks
// (FIFO/device named *.png / *.txt) must never be treated as
// images or opened for preview/checksum/compress -- opening a
// FIFO blocks forever, which froze Files (gallery thumbnails,
// Quick Look, exit) in the Dec 22 crash hunt. Regular files keep
// working. Throwaway HOME/XDG via the run script.
#include "filesmodel.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    ++checks;
    if (!ok) { ++failures; std::printf("FAIL: %s\n", what); }
}
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 1;
    const QDir root(tmp.path());
    QFile png(root.filePath("real.png"));
    png.open(QIODevice::WriteOnly); png.write("not really png"); png.close();
    QFile txt(root.filePath("real.txt"));
    txt.open(QIODevice::WriteOnly); txt.write("hello"); txt.close();
    ::mkfifo(qPrintable(root.filePath("pipe")), 0600);
    ::symlink("pipe", qPrintable(root.filePath("fifolink.png")));
    ::symlink("pipe", qPrintable(root.filePath("fifolink.txt")));
    ::symlink("/dev/null", qPrintable(root.filePath("null.png")));
    ::symlink("/nonexistent-xyz", qPrintable(root.filePath("broken.png")));

    FilesModel model;
    model.navigate(root.path());
    auto isImage = [&](const QString& name) {
        for (int i = 0; i < model.rowCount(); ++i)
            if (model.data(model.index(i), FilesModel::NameRole).toString() == name)
                return model.data(model.index(i), FilesModel::IsImageRole).toBool();
        return false;
    };
    check(isImage("real.png"), "regular .png is image");
    check(!isImage("fifolink.png"), "FIFO symlink .png is NOT image");
    check(!isImage("null.png"), "device symlink .png is NOT image");
    check(model.previewText(root.filePath("real.txt")) == "hello",
          "previewText regular file");
    check(model.previewText(root.filePath("fifolink.txt")).isEmpty(),
          "previewText FIFO symlink returns empty, no block");
    check(model.checksumPath(root.filePath("fifolink.txt"))
              .contains("error"),
          "checksum FIFO symlink errors, no block");
    check(model.checksumPath(root.filePath("real.txt")).contains("sha256"),
          "checksum regular file ok");
    std::printf("%s (%d checks, %d failures)\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
