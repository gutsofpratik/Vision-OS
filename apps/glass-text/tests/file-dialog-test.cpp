// Harness for src/filedialog.h Open / Save As plumbing: dialog
// file:// URLs <-> tab paths, seeding from a tab path, and the
// same-file check that keeps one file in one tab (and Save As
// from clobbering a file another tab is editing).
#include "filedialog.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
#include <unistd.h>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
using namespace textdialog;

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QString home = QStringLiteral("/home/tester");

    // "~" expansion: only "~" and "~/...", never "~user".
    check(expandHome(QStringLiteral("~/a.txt"), home)
              == QStringLiteral("/home/tester/a.txt"),
          "~/ expands");
    check(expandHome(QStringLiteral("~"), home) == home, "~ is home");
    check(expandHome(QStringLiteral("~other/a.txt"), home)
              == QStringLiteral("~other/a.txt"),
          "~user untouched");
    check(expandHome(QStringLiteral("/etc/a.txt"), home)
              == QStringLiteral("/etc/a.txt"),
          "absolute untouched");

    // Dialog URL -> path: decoding, localhost, refusals.
    check(localPathFromUrl(QStringLiteral("file:///home/tester/a.txt"))
              == QStringLiteral("/home/tester/a.txt"),
          "plain file url");
    check(localPathFromUrl(
              QStringLiteral("file:///home/tester/my%20notes%231.md"))
              == QStringLiteral("/home/tester/my notes#1.md"),
          "percent-encoding decoded");
    check(localPathFromUrl(QStringLiteral("file://localhost/tmp/a.txt"))
              == QStringLiteral("/tmp/a.txt"),
          "localhost is local");
    check(localPathFromUrl(QStringLiteral("file:///tmp/a.txt#frag"))
              == QStringLiteral("/tmp/a.txt"),
          "fragment not part of the name");
    for (const char* bad : {"", "https://example.com/a.txt",
                            "file://other-host/tmp/a.txt",
                            "/tmp/a.txt", "not a url"}) {
        check(localPathFromUrl(QString::fromLatin1(bad)).isEmpty(),
              bad[0] ? bad : "(empty url refused)");
    }

    // Path -> dialog URL round-trips, "~" included.
    check(urlFromLocalPath(QStringLiteral("~/a b.txt"), home)
              == QStringLiteral("file:///home/tester/a%20b.txt"),
          "url from ~/ path is encoded");
    check(localPathFromUrl(urlFromLocalPath(
              QStringLiteral("~/my notes#1.md"), home))
              == QStringLiteral("/home/tester/my notes#1.md"),
          "path -> url -> path round trip");
    check(urlFromLocalPath(QString(), home).isEmpty(),
          "empty path, empty url");

    // Seeding: tab path wins, empty falls back to Documents.
    Seed s = seedFor(QStringLiteral("~/Documents/untitled.txt"), home,
                     home + QStringLiteral("/Documents"));
    check(s.folderUrl == QStringLiteral("file:///home/tester/Documents")
              && s.fileUrl
                     == QStringLiteral(
                            "file:///home/tester/Documents/untitled.txt")
              && s.name == QStringLiteral("untitled.txt"),
          "seed from untitled tab");
    s = seedFor(QStringLiteral("/work/proj/main.cpp"), home,
                home + QStringLiteral("/Documents"));
    check(s.folderUrl == QStringLiteral("file:///work/proj")
              && s.name == QStringLiteral("main.cpp"),
          "seed from opened file");
    s = seedFor(QString(), home, home + QStringLiteral("/Documents"));
    check(s.folderUrl == QStringLiteral("file:///home/tester/Documents")
              && s.fileUrl.isEmpty() && s.name.isEmpty(),
          "empty path seeds fallback folder only");

    // Same file: aliases collapse, distinct files do not.
    check(samePath(QStringLiteral("~/a.txt"),
                   QStringLiteral("/home/tester/a.txt"), home),
          "~/ and absolute are the same");
    check(samePath(QStringLiteral("/home/tester/./sub/../a.txt"),
                   QStringLiteral("/home/tester/a.txt"), home),
          "dot segments collapse");
    check(!samePath(QStringLiteral("~/a.txt"),
                    QStringLiteral("~/b.txt"), home),
          "different names differ");
    check(!samePath(QString(), QStringLiteral("~/a.txt"), home),
          "empty is never the same");
    check(!samePath(QStringLiteral("~/A.txt"),
                    QStringLiteral("~/a.txt"), home),
          "case differs on a case-sensitive filesystem");

    QTemporaryDir tmp;
    check(tmp.isValid(), "temp dir");
    const QString real = tmp.path() + QStringLiteral("/real.txt");
    QFile f(real);
    check(f.open(QIODevice::WriteOnly) && f.write("x") == 1,
          "write real file");
    f.close();
    const QString link = tmp.path() + QStringLiteral("/link.txt");
    check(QFile::link(real, link), "make symlink");
    check(samePath(link, real, home), "symlink is its target");
    check(samePath(real, link, home), "symlink check is symmetric");
    const QString other = tmp.path() + QStringLiteral("/other.txt");
    QFile g(other);
    check(g.open(QIODevice::WriteOnly), "write other file");
    g.close();
    check(!samePath(link, other, home),
          "symlink is not a different file");

    // Aliases that are not a plain final-component symlink
    // (batch508): a hard link is the same file under another
    // name, a symlinked folder aliases a not-yet-created file
    // inside it, and a dangling final symlink aliases its
    // not-yet-created target. One file, one tab -- Save As must
    // not clobber another tab through any of these.
    const QString hard = tmp.path() + QStringLiteral("/hard.txt");
    check(::link(QFile::encodeName(real).constData(),
                 QFile::encodeName(hard).constData()) == 0,
          "make hard link");
    check(samePath(hard, real, home), "hard link is its file");
    check(!samePath(hard, other, home),
          "hard link is not a different file");
    QDir dir(tmp.path());
    check(dir.mkdir(QStringLiteral("realdir")), "make real dir");
    const QString linkdir = tmp.path() + QStringLiteral("/linkdir");
    check(QFile::link(tmp.path() + QStringLiteral("/realdir"),
                      linkdir),
          "make folder symlink");
    check(samePath(linkdir + QStringLiteral("/new.txt"),
                   tmp.path() + QStringLiteral("/realdir/new.txt"),
                   home),
          "symlinked folder aliases uncreated file inside");
    check(!samePath(linkdir + QStringLiteral("/new.txt"),
                    tmp.path() + QStringLiteral("/realdir/other.txt"),
                    home),
          "symlinked folder keeps distinct names distinct");
    const QString dangle = tmp.path() + QStringLiteral("/dangle.txt");
    check(QFile::link(QStringLiteral("notyet.txt"), dangle),
          "make dangling symlink");
    check(samePath(dangle,
                   tmp.path() + QStringLiteral("/notyet.txt"), home),
          "dangling symlink aliases its uncreated target");
    const QString loop1 = tmp.path() + QStringLiteral("/loop1.txt");
    const QString loop2 = tmp.path() + QStringLiteral("/loop2.txt");
    check(QFile::link(loop2, loop1) && QFile::link(loop1, loop2),
          "make symlink loop");
    check(!samePath(loop1, real, home),
          "symlink loop terminates, is not a real file");

    // Filters: text first, All files last (binary refused on open).
    const QStringList filters = nameFilters();
    check(filters.size() == 4
              && filters.first().startsWith(QStringLiteral("Text files"))
              && filters.last() == QStringLiteral("All files (*)"),
          "name filters shape");

    std::printf("%s: %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
