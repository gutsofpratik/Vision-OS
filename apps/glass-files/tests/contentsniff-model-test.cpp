// Integration harness: content identification through FilesModel.
// Extensionless / unknown-extension files take their Kind (and
// image-ness) from magic bytes in listings; a known extension
// keeps its Kind in listings but Get Info (infoMap) reports the
// contents and keeps the name's claim beside it. Real files,
// throwaway HOME/XDG via the run script.
#include "filesmodel.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static bool writeBytes(const QString& path, const QByteArray& data) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) >= 0;
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QDir root(tmp.path());
    const QByteArray png("\x89PNG\r\n\x1a\n....", 12);
    writeBytes(root.filePath("photo"), png);          // no extension
    writeBytes(root.filePath("download.bin"),
               QByteArray("PK\x03\x04....", 8));      // zip in .bin
    writeBytes(root.filePath("misnamed.txt"), png);   // png in .txt
    writeBytes(root.filePath("notes"), "plain text\n");
    writeBytes(root.filePath("real.png"), png);
    root.mkpath("folder");

    FilesModel model;
    model.navigate(tmp.path());
    auto rowOf = [&](const char* name) {
        return model.entryForRow(
            model.rowForPath(root.filePath(name)));
    };
    auto infoOf = [&](const char* name) {
        return model.infoMap(model.rowForPath(root.filePath(name)));
    };

    QVariantMap row = rowOf("photo");
    check(row.value("kind").toString() == "Image"
              && row.value("isImage").toBool(),
          "extensionless PNG lists as Image, isImage");
    row = rowOf("download.bin");
    check(row.value("kind").toString() == "Archive",
          ".bin zip lists as Archive: "
              + row.value("kind").toString());
    row = rowOf("misnamed.txt");
    check(row.value("kind").toString() == "Text"
              && !row.value("isImage").toBool(),
          "known extension keeps its Kind in the listing");
    row = rowOf("notes");
    check(row.value("kind").toString() == "File",
          "extensionless text stays File (no guessing)");
    row = rowOf("real.png");
    check(row.value("kind").toString() == "Image",
          "real .png unchanged");

    QVariantMap info = infoOf("misnamed.txt");
    check(info.value("kind").toString() == "Image"
              && info.value("contentKind").toString() == "Image"
              && info.value("extensionKind").toString() == "Text"
              && info.value("contentMime").toString() == "image/png"
              && info.value("isImage").toBool(),
          "Get Info: contents win, name's claim kept beside it");
    info = infoOf("photo");
    check(info.value("kind").toString() == "Image"
              && info.value("contentKind").toString().isEmpty(),
          "Get Info: extensionless PNG, no false mismatch note");
    info = infoOf("notes");
    check(info.value("kind").toString() == "File"
              && info.value("contentMime").toString().isEmpty(),
          "Get Info: plain text unidentified, honestly");

    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
