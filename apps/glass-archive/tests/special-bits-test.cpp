// Backend harness: extracted items never keep setuid/setgid/
// sticky or world-writable bits. Tar extracts with
// --no-same-permissions (4755 tool, 2755 folder, 0666 file,
// 0777/01777 folders recorded), so the special bits are never
// restored and the backend sweep strips other-write (and any
// special bits unzip/7z restored) from the entries it wrote,
// saying how many of each; other bits (plain exec,
// group-writable) are restored as recorded,
// a pre-existing file the user chose to skip is not touched,
// and implicit parent folders the listing never named (0777
// under a zero umask) are stripped too — unless they already
// existed, when they are the user's own folders.
// Real tools, real backend, asserted on stat() modes.
// Run via tests/run-special-bits-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QThread>
#include <cstdio>
#include <sys/stat.h>

static int failures = 0, checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static bool waitIdle(ArchiveBackend& arc) {
    for (int i = 0; i < 1500 && arc.busy(); ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
    return !arc.busy();
}
static mode_t modeOf(const QString& path) {
    struct stat st {};
    return ::stat(QFile::encodeName(path).constData(), &st) == 0
        ? st.st_mode & mode_t(07777) : mode_t(0);
}
static void writeFile(const QString& path, const QByteArray& body,
                      mode_t mode) {
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write(body);
    f.close();
    ::chmod(QFile::encodeName(path).constData(), mode);
}
static bool makeArchive(const QString& exe, const QStringList& args,
                        const QString& cwd) {
    QProcess make;
    make.setWorkingDirectory(cwd);
    make.start(exe, args);
    return make.waitForFinished(30000) && make.exitCode() == 0;
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString root = tmp.path();
    QDir().mkpath(root + "/src/sub");
    QDir().mkpath(root + "/src/sticky");
    QDir().mkpath(root + "/src/open");
    writeFile(root + "/src/sub/tool", "tool\n", 04755);
    writeFile(root + "/src/plain", "plain\n", 00755);
    writeFile(root + "/src/group.txt", "group\n", 00664);
    writeFile(root + "/src/shared.txt", "shared\n", 00666);
    writeFile(root + "/src/sticky/note.txt", "note\n", 00644);
    ::chmod(QFile::encodeName(root + "/src/sub").constData(), 02755);
    ::chmod(QFile::encodeName(root + "/src/sticky").constData(), 01777);
    ::chmod(QFile::encodeName(root + "/src/open").constData(), 00777);

    const QStringList files = {"a.tar", "a.zip", "a.7z"};
    check(makeArchive("tar", {"-cf", root + "/a.tar", "sub", "plain",
                              "group.txt", "shared.txt", "sticky", "open"}, root + "/src"),
          "tar fixture created");
    check(makeArchive("zip", {"-qr", root + "/a.zip", "sub", "plain",
                              "group.txt", "shared.txt", "sticky", "open"}, root + "/src"),
          "zip fixture created");
    check(makeArchive("7z", {"a", "-bd", root + "/a.7z", "sub",
                             "plain", "group.txt", "shared.txt",
                             "sticky", "open"}, root + "/src"),
          "7z fixture created");

    for (const QString& file : files) {
        const QString dest = root + "/" + file + "-dest";
        QDir().mkpath(dest);
        QFile::copy(root + "/" + file, dest + "/" + file);
        ArchiveBackend arc;
        const mode_t oldUmask = file == QStringLiteral("a.tar")
            ? ::umask(0) : mode_t(0);
        arc.extract(dest + "/" + file, false);
        const bool idle = waitIdle(arc);
        if (file == QStringLiteral("a.tar")) ::umask(oldUmask);
        check(idle && !arc.isError()
                  && arc.status().startsWith("Extracted"),
              file + ": extract succeeds: " + arc.status());
        check(!(modeOf(dest + "/sub/tool") & mode_t(06000)),
              file + ": tool carries no setuid/setgid");
        check(!(modeOf(dest + "/sub") & mode_t(06000)),
              file + ": folder carries no setgid");
        check(!(modeOf(dest + "/sticky") & mode_t(01000)),
              file + ": sticky folder carries no sticky bit");
        check(!(modeOf(dest + "/shared.txt") & mode_t(00002))
                  && !(modeOf(dest + "/open") & mode_t(00002))
                  && !(modeOf(dest + "/sticky") & mode_t(00002)),
              file + ": nothing extracted is world-writable");
        QFile f(dest + "/sub/tool");
        check(f.open(QIODevice::ReadOnly) && f.readAll() == "tool\n",
              file + ": contents intact");
        if (file == "a.tar") {
            // --no-same-permissions: tar never restores the
            // recorded 4755/2755 special bits, root included.
            check(modeOf(dest + "/sub/tool") == mode_t(00755),
                  "tar: tool 4755 -> 755");
            check(modeOf(dest + "/sub") == mode_t(00755),
                  "tar: folder 2755 -> 755");
            check(modeOf(dest + "/plain") == mode_t(00755),
                  "tar: plain exec bit restored as recorded");
            check(modeOf(dest + "/shared.txt") == mode_t(00664),
                  "tar: file 0666 -> 664 (only other-write removed)");
            check(modeOf(dest + "/open") == mode_t(00775),
                  "tar: folder 0777 -> 775");
            check(modeOf(dest + "/group.txt") == mode_t(00664),
                  "tar: group-writable restored as recorded");
            check(arc.status().contains(
                      "World-writable permission was removed from 3 item(s)"),
                  "tar: status reports the world-writable strip: "
                      + arc.status());
            check(modeOf(dest + "/sticky") == mode_t(00775),
                  "tar: sticky gone, world-writable removed (01777 -> 775)");
        }
    }

    // Skip Existing: the user's own setuid file is not an entry
    // this extract wrote, so it keeps its bits untouched.
    QDir().mkpath(root + "/skip-src");
    writeFile(root + "/skip-src/tool", "new\n", 04755);
    writeFile(root + "/skip-src/other.txt", "other\n", 00644);
    check(makeArchive("tar", {"-cf", root + "/skip.tar", "tool",
                              "other.txt"}, root + "/skip-src"),
          "skip fixture created");
    const QString dest = root + "/skip-dest";
    QDir().mkpath(dest);
    QFile::copy(root + "/skip.tar", dest + "/skip.tar");
    writeFile(dest + "/tool", "mine\n", 04777);
    ArchiveBackend arc;
    arc.extract(dest + "/skip.tar", false);
    check(waitIdle(arc) && arc.extractConflictPending(),
          "skip: conflict pauses before writing");
    arc.resolveExtractConflict(false); // Skip Existing
    check(waitIdle(arc) && !arc.isError(),
          "skip: extract completes: " + arc.status());
    check(modeOf(dest + "/tool") == mode_t(04777),
          "skip: pre-existing setuid+world-writable file untouched");
    QFile mine(dest + "/tool");
    check(mine.open(QIODevice::ReadOnly) && mine.readAll() == "mine\n",
          "skip: pre-existing contents kept");
    check(QFile::exists(dest + "/other.txt"),
          "skip: non-conflicting entry extracted");

    // Implicit parent folders: the listing names only
    // deep/nested/file.txt, so the tool creates deep/ and
    // deep/nested/ itself — 0777 under a zero umask. Those
    // folders carry no recorded bits, but world-writable is
    // stripped all the same; a parent that already existed is
    // the user's own folder and keeps its mode.
    QDir().mkpath(root + "/implicit-src/deep/nested");
    writeFile(root + "/implicit-src/deep/nested/file.txt",
              "deep\n", 00644);
    check(makeArchive("tar", {"-cf", root + "/implicit.tar",
                              "deep/nested/file.txt"},
                      root + "/implicit-src"),
          "implicit tar fixture created");
    check(makeArchive("zip", {"-q", root + "/implicit.zip",
                              "deep/nested/file.txt"},
                      root + "/implicit-src"),
          "implicit zip fixture created");
    for (const QString& file
             : {QStringLiteral("implicit.tar"),
                QStringLiteral("implicit.zip")}) {
        const QString idest = root + "/" + file + "-dest";
        QDir().mkpath(idest);
        QFile::copy(root + "/" + file, idest + "/" + file);
        ArchiveBackend iarc;
        const mode_t oldUmask = ::umask(0);
        iarc.extract(idest + "/" + file, false);
        const bool idle = waitIdle(iarc);
        ::umask(oldUmask);
        check(idle && !iarc.isError(),
              file + ": implicit extract succeeds: "
                  + iarc.status());
        check(modeOf(idest + "/deep") == mode_t(00775)
                  && modeOf(idest + "/deep/nested")
                         == mode_t(00775),
              file + ": implicit parents 777 -> 775");
        check(iarc.status().contains(
                  "World-writable permission was removed from "
                  "2 item(s)")
                  && iarc.status().contains(
                      "includes 2 folder(s) the archive did "
                      "not list"),
              file + ": status reports implicit strip: "
                  + iarc.status());
        QFile deep(idest + "/deep/nested/file.txt");
        check(deep.open(QIODevice::ReadOnly)
                  && deep.readAll() == "deep\n",
              file + ": implicit contents intact");
    }
    // Pre-existing parent: deep/ is already the user's folder
    // at 0777; only the created deep/nested/ is stripped.
    const QString pdest = root + "/implicit-pre-dest";
    QDir().mkpath(pdest + "/deep");
    ::chmod(QFile::encodeName(pdest + "/deep").constData(), 00777);
    QFile::copy(root + "/implicit.tar", pdest + "/implicit.tar");
    {
        ArchiveBackend parc;
        const mode_t oldUmask = ::umask(0);
        parc.extract(pdest + "/implicit.tar", false);
        const bool idle = waitIdle(parc);
        ::umask(oldUmask);
        check(idle && !parc.isError(),
              "pre-existing parent extract succeeds: "
                  + parc.status());
        check(modeOf(pdest + "/deep") == mode_t(00777),
              "pre-existing implicit parent untouched (777)");
        check(modeOf(pdest + "/deep/nested") == mode_t(00775),
              "created nested parent stripped (777 -> 775)");
        check(parc.status().contains(
                  "includes 1 folder(s) the archive did not "
                  "list"),
              "status counts only the created folder: "
                  + parc.status());
    }

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
