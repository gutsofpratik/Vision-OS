// Backend harness: create stores relative entry paths (never absolute
// home paths) for zip/7z/tar, dash-named sources archive correctly,
// and a destination inside a source folder is refused before writing.
// Real tools, real files, assertions on the backend's own listing.
// Run via tests/run-create-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static bool writeFile(const QString& path, const QString& text) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(text.toUtf8()) >= 0;
}
static bool waitIdle(ArchiveBackend& arc) {
    for (int i = 0; i < 1500 && arc.busy(); ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
    return !arc.busy();
}
// Create, then read back the listing the backend auto-opens.
static QStringList createAndList(ArchiveBackend& arc, const QString& dest,
                                 const QStringList& sources) {
    arc.create(dest, sources);
    if (!waitIdle(arc)) return {QStringLiteral("<busy>")};
    return arc.entries();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString root = tmp.path();

    // Two folders with distinct top names + a dash-named file.
    writeFile(root + "/docs/report.txt", "r\n");
    writeFile(root + "/docs/sub/nested.txt", "n\n");
    writeFile(root + "/pics/photo.txt", "p\n");
    writeFile(root + "/docs/-dash.txt", "d\n");

    ArchiveBackend arc;

    // Same-folder sources: bare names for every format.
    for (const QString& ext : {QStringLiteral("zip"),
                               QStringLiteral("7z"),
                               QStringLiteral("tar.gz"),
                               QStringLiteral("tar.zst"),
                               QStringLiteral("tar.lzma")}) {
        QStringList entries = createAndList(
            arc, root + "/same." + ext,
            {root + "/docs/report.txt", root + "/docs/sub"});
        check(entries.contains(QStringLiteral("report.txt"))
                  && entries.contains(QStringLiteral("sub/nested.txt")),
              ext + ": same-folder entries are relative ("
                  + entries.join(",") + ")");
        bool absolute = false;
        for (const QString& e : entries)
            absolute = absolute || e.startsWith(QLatin1Char('/'))
                       || e.contains(root.mid(1));
        check(!absolute, ext + ": no absolute path embedded");
    }

    // Scattered sources: zip/7z keep structure below the common
    // parent; tar stores each item flat (its -C behaviour). Neither
    // may embed the temp root.
    for (const QString& ext : {QStringLiteral("zip"),
                               QStringLiteral("7z")}) {
        QStringList entries = createAndList(
            arc, root + "/scattered." + ext,
            {root + "/docs/report.txt", root + "/pics/photo.txt"});
        check(entries.contains(QStringLiteral("docs/report.txt"))
                  && entries.contains(QStringLiteral("pics/photo.txt")),
              ext + ": scattered entries keep relative structure ("
                  + entries.join(",") + ")");
    }
    {
        QStringList entries = createAndList(
            arc, root + "/scattered.tar.gz",
            {root + "/docs/report.txt", root + "/pics/photo.txt"});
        check(entries.contains(QStringLiteral("report.txt"))
                  && entries.contains(QStringLiteral("photo.txt")),
              "tar.gz: scattered entries stay flat ("
                  + entries.join(",") + ")");
    }

    // Dash-named source is a path, not a tool switch.
    for (const QString& ext : {QStringLiteral("zip"),
                               QStringLiteral("7z"),
                               QStringLiteral("tar")}) {
        QStringList entries = createAndList(
            arc, root + "/dash." + ext, {root + "/docs/-dash.txt"});
        bool found = false;
        for (const QString& e : entries)
            found = found || e.endsWith(QStringLiteral("-dash.txt"));
        check(found, ext + ": dash-named source archived ("
                         + entries.join(",") + ")");
    }

    // Destination inside a source folder: refused, nothing written.
    {
        const QString dest = root + "/docs/inside.zip";
        arc.create(dest, {root + "/docs"});
        check(waitIdle(arc) && arc.isError()
                  && arc.status().contains(QStringLiteral("contain itself"))
                  && !QFileInfo::exists(dest),
              "zip: destination inside source folder refused ("
                  + arc.status() + ")");
    }
    // Destination equal to a source file: refused (also exists).
    {
        arc.create(root + "/docs/report.txt", {root + "/pics/photo.txt"});
        check(waitIdle(arc) && arc.isError(),
              "create never overwrites an existing file");
    }
    // Duplicate source listed twice is archived once, not an error.
    {
        QStringList entries = createAndList(
            arc, root + "/dupe.zip",
            {root + "/docs/report.txt", root + "/docs/report.txt"});
        check(entries.count(QStringLiteral("report.txt")) == 1,
              "zip: duplicate source deduplicated ("
                  + entries.join(",") + ")");
    }

    check(arc.isArchivePath(root + "/x.tar.zst")
              && arc.isArchivePath(root + "/x.tzst"),
          "tar.zst/tzst recognised as archives");
    check(arc.isArchivePath(root + "/x.tar.lz4")
              && arc.isArchivePath(root + "/x.tlz4")
              && arc.isArchivePath(root + "/x.tar.lzma")
              && arc.isArchivePath(root + "/X.TAR.LZ4"),
          "tar.lz4/tlz4/tar.lzma recognised as archives");
    // lz4 create rides tar's external lz4 filter: a real round-trip
    // where the lz4 program exists, tar's own honest failure
    // (and no half-written archive) where it does not.
    if (!QStandardPaths::findExecutable(QStringLiteral("lz4"))
             .isEmpty()) {
        QStringList entries = createAndList(
            arc, root + "/same.tar.lz4",
            {root + "/docs/report.txt", root + "/docs/sub"});
        check(entries.contains(QStringLiteral("report.txt"))
                  && entries.contains(
                         QStringLiteral("sub/nested.txt")),
              "tar.lz4: entries round-trip ("
                  + entries.join(",") + ")");
        arc.verify(root + "/same.tar.lz4");
        check(waitIdle(arc) && !arc.isError(), "tar.lz4: verify");
        arc.extract(root + "/same.tar.lz4", false);
        QFile restored(root + "/sub/nested.txt");
        check(waitIdle(arc) && !arc.isError() && restored.open(QIODevice::ReadOnly)
                  && restored.readAll() == "n\n", "tar.lz4: extract nested file");
    } else {
        const QString dest = root + "/same.tar.lz4";
        arc.create(dest, {root + "/docs/report.txt"});
        check(waitIdle(arc) && arc.isError()
                  && !QFileInfo::exists(dest),
              "tar.lz4 without lz4 installed fails honestly, "
              "nothing kept (" + arc.status() + ")");
    }
    // Unknown extension names the tar filters it does accept.
    arc.create(root + "/same.bogus",
               {root + "/docs/report.txt"});
    check(waitIdle(arc) && arc.isError()
              && arc.status().contains(QStringLiteral(".tar.lz4"))
              && arc.status().contains(
                     QStringLiteral(".tar.lzma"))
              && !QFileInfo::exists(root + "/same.bogus"),
          "unknown extension message lists lz4/lzma ("
              + arc.status() + ")");

    // Format picker contract: the QML picker binds to
    // createFormats(), so every format create() accepts must be
    // offered (tar.zst/lz4/lzma, tar.bz2 and plain tar were
    // backend-only), every offered value must be a recognised
    // archive extension, and createExtensions() must be
    // longest-first with aliases so format switching strips a
    // typed suffix instead of stacking extensions.
    {
        const QVariantList fmts = arc.createFormats();
        QStringList values;
        bool labelled = true;
        for (const QVariant& v : fmts) {
            const QVariantMap m = v.toMap();
            values << m.value(QStringLiteral("value")).toString();
            labelled = labelled
                && !m.value(QStringLiteral("label")).toString()
                        .isEmpty()
                && !m.value(QStringLiteral("detail")).toString()
                        .isEmpty();
        }
        const QStringList want = {
            QStringLiteral(".zip"), QStringLiteral(".tar"),
            QStringLiteral(".tar.gz"), QStringLiteral(".tar.xz"),
            QStringLiteral(".tar.bz2"), QStringLiteral(".tar.zst"),
            QStringLiteral(".tar.lz4"), QStringLiteral(".tar.lzma"),
            QStringLiteral(".7z")};
        bool complete = values.size() == want.size();
        for (const QString& w : want)
            complete = complete && values.contains(w)
                && arc.isArchivePath(root + "/x" + w);
        check(complete && labelled,
              "picker offers every creatable format, labelled ("
                  + values.join(",") + ")");
        const QStringList exts = arc.createExtensions();
        bool longestFirst = true;
        for (int i = 1; i < exts.size(); ++i)
            longestFirst = longestFirst
                && exts.at(i - 1).size() >= exts.at(i).size();
        check(longestFirst
                  && exts.contains(QStringLiteral(".tgz"))
                  && exts.contains(QStringLiteral(".tzst"))
                  && exts.contains(QStringLiteral(".tlz4"))
                  && !exts.contains(QStringLiteral(".rar")),
              "createExtensions longest-first with aliases, no rar ("
                  + exts.join(",") + ")");
    }

    std::printf("%s (%d failure(s))\n",
                failures == 0 ? "ALL PASS" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
