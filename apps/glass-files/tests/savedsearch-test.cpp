// Harness for src/savedsearch.* — criteria validation, kind
// categories, matching (query/kind/date/size/tag), summary text
// and the JSON persistence shape (incl. hostile stored data).
// Real files in a temp dir; the clock is injected.
#include "savedsearch.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    ++checks;
    if (!ok) { ++failures; std::printf("FAIL: %s\n", what); }
}
static QFileInfo makeFile(const QDir& dir, const QString& name,
                          qint64 size, const QDateTime& modified) {
    QFile f(dir.filePath(name));
    f.open(QIODevice::WriteOnly);
    f.write(QByteArray(int(size), 'x'));
    f.setFileTime(modified, QFileDevice::FileModificationTime);
    f.close();
    return QFileInfo(dir.filePath(name));
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("no temp dir\n"); return 1; }
    const QDir dir(tmp.path());
    const QDateTime now(QDate(2026, 12, 19), QTime(12, 0));

    const QFileInfo png = makeFile(dir, "Holiday.PNG", 5000,
                                   now.addDays(-2));
    const QFileInfo pdf = makeFile(dir, "report.pdf", 2000000,
                                   now.addDays(-40));
    const QFileInfo mp3 = makeFile(dir, "song.mp3", 3000000, now);
    const QFileInfo future = makeFile(dir, "skew.txt", 10,
                                      now.addDays(3));
    QDir().mkpath(dir.filePath("Photos"));
    const QFileInfo folder(dir.filePath("Photos"));
    const QFileInfo noext = makeFile(dir, "LICENSE", 100, now);

    // Kind categories (extension-based, case-insensitive).
    check(SavedSearch::kindCategory(png) == "image", "png is image");
    check(SavedSearch::kindCategory(pdf) == "document", "pdf is document");
    check(SavedSearch::kindCategory(mp3) == "audio", "mp3 is audio");
    check(SavedSearch::kindCategory(folder) == "folder", "dir is folder");
    check(SavedSearch::kindCategory(noext) == "document",
          "batch858 LICENSE is document (Kind column: Text)");
    check(SavedSearch::kindCategories().size() == 8, "8 categories");

    // Backend batch858: the saved-search kind sets lagged the
    // app's own Kind column (filekind.cpp), so a search for
    // Archives missed backup.tgz, Audio missed an .m4b
    // audiobook, Images missed an iPhone .heif, Code missed
    // main.tsx -- files the same window labels Archive/Audio/
    // Image/Code. Same coarse categories, aligned extensions.
    const auto kindOf = [&](const char* name) {
        return SavedSearch::kindCategory(
            makeFile(dir, QString::fromLatin1(name), 10, now));
    };
    check(kindOf("backup.tgz") == "archive", "batch858 tgz is archive");
    check(kindOf("backup.txz") == "archive", "batch858 txz is archive");
    check(kindOf("book.m4b") == "audio", "batch858 m4b is audio");
    check(kindOf("song.wma") == "audio", "batch858 wma is audio");
    check(kindOf("photo.heif") == "image", "batch858 heif is image");
    check(kindOf("icon.ico") == "image", "batch858 ico is image");
    check(kindOf("clip.flv") == "video", "batch858 flv is video");
    check(kindOf("clip.wmv") == "video", "batch858 wmv is video");
    check(kindOf("main.tsx") == "code", "batch858 tsx is code");
    check(kindOf("App.vue") == "code", "batch858 vue is code");
    check(kindOf("script.rb") == "code", "batch858 rb is code");
    check(kindOf("notes.tex") == "document", "batch858 tex is document");
    check(kindOf("sheet.tsv") == "document", "batch858 tsv is document");
    check(kindOf("novel.mobi") == "document", "batch858 mobi is document");
    check(kindOf("Makefile") == "code", "batch858 Makefile is code");
    check(kindOf("Dockerfile") == "code", "batch858 Dockerfile is code");
    check(kindOf("mystery.xyzq") == "other", "batch858 unknown stays other");

    using SavedSearch::Criteria;
    auto base = [&] {
        Criteria c; c.name = "Test"; c.scope = dir.absolutePath();
        return c;
    };
    // Query: substring, case-insensitive.
    { Criteria c = base(); c.query = "holiday";
      check(SavedSearch::matches(png, c, now, {}), "query matches");
      check(!SavedSearch::matches(pdf, c, now, {}), "query rejects"); }
    // Kind.
    { Criteria c = base(); c.kind = "image";
      check(SavedSearch::matches(png, c, now, {}), "kind matches");
      check(!SavedSearch::matches(folder, c, now, {}), "kind rejects dir"); }
    { Criteria c = base(); c.kind = "folder";
      check(SavedSearch::matches(folder, c, now, {}), "folder kind"); }
    // Modified within: boundary inclusive, future counts as recent.
    { Criteria c = base(); c.modifiedDays = 7;
      check(SavedSearch::matches(png, c, now, {}), "2d within 7d");
      check(!SavedSearch::matches(pdf, c, now, {}), "40d outside 7d");
      check(SavedSearch::matches(future, c, now, {}), "future is recent"); }
    { Criteria c = base(); c.modifiedDays = 2;
      check(SavedSearch::matches(png, c, now, {}), "exactly 2d boundary"); }
    // Minimum size: files only, folders never match.
    { Criteria c = base(); c.minSizeBytes = 1000000;
      check(SavedSearch::matches(pdf, c, now, {}), "2MB >= 1MB");
      check(!SavedSearch::matches(png, c, now, {}), "5KB < 1MB");
      check(!SavedSearch::matches(folder, c, now, {}),
            "folder excluded by size"); }
    // Tag: exact, from the caller's list.
    { Criteria c = base(); c.tag = "Work";
      check(SavedSearch::matches(pdf, c, now, {"Work", "Blue"}),
            "tag matches");
      check(!SavedSearch::matches(pdf, c, now, {"work"}),
            "tag is case-sensitive");
      check(!SavedSearch::matches(pdf, c, now, {}), "tag missing"); }
    // Combined criteria are ANDed.
    { Criteria c = base(); c.kind = "document"; c.modifiedDays = 7;
      check(!SavedSearch::matches(pdf, c, now, {}),
            "AND: old document rejected"); }

    // Sanitize: trims, and refuses nonsense with a reason.
    { Criteria c = base(); c.name = "  Big PDFs  "; c.kind = "DOCUMENT";
      QString err;
      check(SavedSearch::sanitize(&c, &err), "sanitize ok");
      check(c.name == "Big PDFs" && c.kind == "document",
            "sanitize trims/lowercases"); }
    { Criteria c = base(); QString err;
      check(!SavedSearch::sanitize(&c, &err) && !err.isEmpty(),
            "no criterion refused"); }
    { Criteria c = base(); c.name = "a/b"; c.query = "x";
      check(!SavedSearch::sanitize(&c), "slash name refused"); }
    { Criteria c = base(); c.name = "  "; c.query = "x";
      check(!SavedSearch::sanitize(&c), "empty name refused"); }
    { Criteria c = base(); c.scope = "relative"; c.query = "x";
      check(!SavedSearch::sanitize(&c), "relative scope refused"); }
    { Criteria c = base(); c.kind = "spreadsheet";
      check(!SavedSearch::sanitize(&c), "unknown kind refused"); }
    { Criteria c = base(); c.modifiedDays = -1;
      check(!SavedSearch::sanitize(&c), "negative days refused"); }
    { Criteria c = base(); c.minSizeBytes = -5;
      check(!SavedSearch::sanitize(&c), "negative size refused"); }

    // Summary names every criterion and the scope.
    { Criteria c = base(); c.kind = "image"; c.modifiedDays = 7;
      c.minSizeBytes = 10000000; c.tag = "Blue";
      const QString s = SavedSearch::summary(c);
      check(s.contains("Images") && s.contains("7 days")
            && s.contains("Blue") && s.contains("subfolders"),
            "summary covers criteria"); }
    { Criteria c = base(); c.query = "invoice"; c.recursive = false;
      const QString s = SavedSearch::summary(c);
      check(s.contains("invoice") && !s.contains("subfolders"),
            "summary query + non-recursive"); }

    // JSON round trip preserves every field.
    QList<Criteria> list;
    { Criteria c = base(); c.name = "Big PDFs"; c.kind = "document";
      c.query = "report"; c.modifiedDays = 30;
      c.minSizeBytes = 104857600; c.tag = "Work"; c.recursive = false;
      list.append(c); }
    { Criteria c = base(); c.name = "Recent images"; c.kind = "image";
      c.modifiedDays = 1; list.append(c); }
    const QList<Criteria> back =
        SavedSearch::fromJson(SavedSearch::toJson(list));
    check(back.size() == 2, "round trip count");
    check(back.at(0).name == "Big PDFs"
          && back.at(0).minSizeBytes == 104857600
          && back.at(0).tag == "Work" && !back.at(0).recursive
          && back.at(0).scope == dir.absolutePath(),
          "round trip fields");
    check(back.at(1).modifiedDays == 1 && back.at(1).recursive,
          "round trip defaults");

    // Hostile stored data: junk entries dropped, dup names deduped.
    QJsonArray hostile;
    hostile.append(QJsonValue(42));
    hostile.append(QJsonObject{{"name", "No criteria"},
                               {"scope", dir.absolutePath()}});
    hostile.append(QJsonObject{{"name", "Dup"}, {"scope", "/tmp"},
                               {"kind", "image"}});
    hostile.append(QJsonObject{{"name", "dup"}, {"scope", "/tmp"},
                               {"kind", "audio"}});
    hostile.append(QJsonObject{{"name", "Bad kind"}, {"scope", "/tmp"},
                               {"kind", "hologram"}});
    const QList<Criteria> cleaned = SavedSearch::fromJson(hostile);
    check(cleaned.size() == 1 && cleaned.first().name == "Dup",
          "hostile JSON cleaned");

    std::printf("%s: %d/%d checks passed\n",
                failures ? "FAIL" : "PASS", checks - failures, checks);
    return failures ? 1 : 0;
}
