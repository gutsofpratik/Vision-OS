// Harness for Finder Kind words (src/filekind.*).
#include "filekind.h"
#include <QCoreApplication>
#include <cstdio>

static int checks = 0, failures = 0;
static void expectKind(const char* name, const char* suffix,
                       bool isDir, const char* want) {
    ++checks;
    const QString got = FileKind::kindFor(
        QString::fromLatin1(name), QString::fromLatin1(suffix),
        isDir);
    if (got != QString::fromLatin1(want)) {
        ++failures;
        std::printf("FAIL %s: got %s want %s\n", name,
                    qPrintable(got), want);
    }
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    expectKind("Photos", "", true, "Folder");
    expectKind("v1.2", "2", true, "Folder");
    // Pre-existing kinds stay stable.
    expectKind("a.png", "png", false, "Image");
    expectKind("a.PDF", "PDF", false, "PDF Document");
    expectKind("a.mp3", "mp3", false, "Audio");
    expectKind("a.mkv", "mkv", false, "Video");
    expectKind("a.zip", "zip", false, "Archive");
    expectKind("a.md", "md", false, "Text");
    expectKind("a.qml", "qml", false, "Code");
    expectKind("a.docx", "docx", false, "Document");
    expectKind("a.csv", "csv", false, "Spreadsheet");
    expectKind("a.pptx", "pptx", false, "Presentation");
    expectKind("a.deb", "deb", false, "Application");
    expectKind("a.xyz", "xyz", false, "XYZ File");
    expectKind("noext", "", false, "File");
    // New coverage.
    expectKind("IMG_1.HEIC", "HEIC", false, "Image");
    expectKind("scan.tiff", "tiff", false, "Image");
    expectKind("cover.psd", "psd", false, "Design");
    expectKind("Inter.ttf", "ttf", false, "Font");
    expectKind("Inter.woff2", "woff2", false, "Font");
    expectKind("novel.epub", "epub", false, "Book");
    expectKind("comic.cbz", "cbz", false, "Book");
    expectKind("song.opus", "opus", false, "Audio");
    expectKind("book.m4b", "m4b", false, "Audio");
    expectKind("clip.m4v", "m4v", false, "Video");
    expectKind("backup.tgz", "tgz", false, "Archive");
    expectKind("vision.iso", "iso", false, "Disk Image");
    expectKind("vision.dmg", "dmg", false, "Disk Image");
    expectKind("main.tsx", "tsx", false, "Code");
    expectKind("config.yaml", "yaml", false, "Code");
    expectKind("data.tsv", "tsv", false, "Spreadsheet");
    // Well-known extensionless names.
    expectKind("Makefile", "", false, "Code");
    expectKind("Dockerfile", "", false, "Code");
    expectKind("CMakeLists.txt", "txt", false, "Code");
    expectKind(".gitignore", "gitignore", false, "Code");
    expectKind("LICENSE", "", false, "Text");
    expectKind("README", "", false, "Text");
    expectKind("makefile", "", false, "File"); // exact names only
    std::printf("%s (%d/%d checks)\n",
                failures == 0 ? "ALL PASS" : "FAILURES",
                checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
