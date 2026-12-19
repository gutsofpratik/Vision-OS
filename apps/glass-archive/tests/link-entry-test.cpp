// Backend harness: extraction link-entry pre-check + permission
// sweep (the Files b9caac54 rules applied to Archive). Entries
// writing through a link entry refuse under every spelling the
// tool normalises ("./a/evil", "a/./evil", "a//evil", link stored
// as "./a"), special entries (fifo/socket) refuse in tar and
// zip, a zip link outside the selected entries no longer blocks
// a selected extract, a pre-existing symlink where an entry's
// parent folder must go refuses instead of writing through it,
// a dangling symlink at the new-folder name is skipped over,
// safe internal links still extract, and tar setuid bits never
// survive (--no-same-permissions + the 07000 sweep).
// Fixtures are crafted with python3 tarfile/zipfile (raw stored
// names and unix modes the CLI tools will not create).
// Run via tests/run-link-entry-test.sh.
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
static bool writeFile(const QString& path, const QString& text) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(text.toUtf8()) >= 0;
}
static QString readFile(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll())
                                       : QStringLiteral("<missing>");
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString root = tmp.path();

    writeFile(root + "/fixtures.py", QStringLiteral(R"PY(
import io, os, stat, sys, tarfile, zipfile
root = sys.argv[1]
def tar(path, members):
    with tarfile.open(path, 'w') as t:
        for name, typ, link, data, mode in members:
            ti = tarfile.TarInfo(name)
            ti.type = typ; ti.linkname = link; ti.mode = mode
            ti.uid = ti.gid = 0
            if data is not None:
                ti.size = len(data); t.addfile(ti, io.BytesIO(data))
            else:
                ti.size = 0; t.addfile(ti)
D, R, L = tarfile.DIRTYPE, tarfile.REGTYPE, tarfile.SYMTYPE
for tag, linkname, evil in [
        ('dot', 'a', './a/evil'), ('inner', 'a', 'a/./evil'),
        ('slash', 'a', 'a//evil'), ('linkdot', './a', 'a/evil')]:
    tar(f'{root}/thru-{tag}.tar', [
        ('sub', D, '', None, 0o755),
        (linkname, L, 'sub', None, 0o777),
        (evil, R, '', b'evil\n', 0o644)])
tar(f'{root}/safe.tar', [
    ('sub', D, '', None, 0o755),
    ('sub/file.txt', R, '', b'nested\n', 0o644),
    ('a', L, 'sub', None, 0o777)])
tar(f'{root}/special.tar', [
    ('fifo', tarfile.FIFOTYPE, '', None, 0o644),
    ('sock', b's', '', None, 0o755),
    ('ok.txt', R, '', b'ok\n', 0o644)])
tar(f'{root}/ancestor.tar', [('a/evil.txt', R, '', b'evil\n', 0o644)])
tar(f'{root}/x.tar', [('f.txt', R, '', b'f\n', 0o644)])
tar(f'{root}/suid.tar', [
    ('tool', R, '', b'x\n', 0o4755),
    ('shared.txt', R, '', b'y\n', 0o666)])
def zipf(path, members):
    with zipfile.ZipFile(path, 'w') as z:
        for name, mode, data in members:
            zi = zipfile.ZipInfo(name)
            zi.create_system = 3
            zi.external_attr = mode << 16
            z.writestr(zi, data)
zipf(f'{root}/special.zip', [
    ('fifo', stat.S_IFIFO | 0o644, b''),
    ('ok.txt', stat.S_IFREG | 0o644, b'ok\n')])
zipf(f'{root}/link.zip', [
    ('link', stat.S_IFLNK | 0o777, b'/etc'),
    ('good.txt', stat.S_IFREG | 0o644, b'good\n')])
)PY"));
    QProcess py;
    py.start(QStringLiteral("python3"),
             {root + "/fixtures.py", root});
    check(py.waitForFinished(30000) && py.exitCode() == 0,
          "fixtures crafted");

    // Write-through spellings: refused, nothing written.
    for (const QString& tag : {QStringLiteral("dot"),
                               QStringLiteral("inner"),
                               QStringLiteral("slash"),
                               QStringLiteral("linkdot")}) {
        ArchiveBackend arc;
        arc.extract(root + "/thru-" + tag + ".tar", true);
        check(waitIdle(arc) && arc.isError()
                  && arc.status().contains("writes through link")
                  && !QFileInfo::exists(root + "/thru-" + tag),
              "thru-" + tag + " refused, nothing written: "
                  + arc.status());
    }

    // Safe internal link still extracts as a symlink.
    {
        ArchiveBackend arc;
        arc.extract(root + "/safe.tar", true);
        check(waitIdle(arc) && !arc.isError()
                  && QFileInfo(root + "/safe/a").isSymbolicLink()
                  && readFile(root + "/safe/a/file.txt")
                         == "nested\n",
              "safe link extracts: " + arc.status());
    }

    // Special entries refuse in tar and zip, nothing written.
    for (const QString& file : {QStringLiteral("special.tar"),
                                QStringLiteral("special.zip")}) {
        ArchiveBackend arc;
        arc.extract(root + "/" + file, true);
        check(waitIdle(arc) && arc.isError()
                  && !QFileInfo::exists(
                         root + "/"
                         + QFileInfo(file).completeBaseName()),
              file + " special entry refused: " + arc.status());
    }

    // Zip link outside the selection: whole extract refuses,
    // selected good.txt extracts (scoped typed listing).
    {
        ArchiveBackend arc;
        arc.extract(root + "/link.zip", true);
        check(waitIdle(arc) && arc.isError()
                  && arc.status().contains("symbolic link"),
              "zip link whole extract refused: " + arc.status());
        ArchiveBackend sel;
        sel.extractEntry(root + "/link.zip",
                         QStringLiteral("good.txt"), true);
        check(waitIdle(sel) && !sel.isError()
                  && readFile(root + "/link/good.txt") == "good\n"
                  && !QFileInfo(root + "/link/link")
                          .isSymbolicLink(),
              "zip selected entry extracts past unselected link: "
                  + sel.status());
    }

    // Pre-existing symlink parent in the destination: refuse,
    // the outside folder is untouched.
    {
        QDir().mkpath(root + "/outside");
        QDir().mkpath(root + "/beside");
        QFile::copy(root + "/ancestor.tar",
                    root + "/beside/ancestor.tar");
        QFile::link(root + "/outside", root + "/beside/a");
        ArchiveBackend arc;
        arc.extract(root + "/beside/ancestor.tar", false);
        check(waitIdle(arc) && arc.isError()
                  && arc.status().contains("not a real folder")
                  && !QFileInfo::exists(root + "/outside/evil.txt"),
              "ancestor symlink refused, outside untouched: "
                  + arc.status());
    }

    // Dangling symlink at the new-folder name: skipped over.
    {
        QFile::link(root + "/nowhere", root + "/x");
        ArchiveBackend arc;
        arc.extract(root + "/x.tar", true);
        check(waitIdle(arc) && !arc.isError()
                  && readFile(root + "/x 2/f.txt") == "f\n"
                  && QFileInfo(root + "/x").isSymbolicLink(),
              "dangling symlink dest skipped: " + arc.status());
    }

    // Setuid/world-writable never survive, even at umask 0
    // (--no-same-permissions drops the special bits, the
    // sweep strips other-write).
    {
        ArchiveBackend arc;
        const mode_t oldUmask = ::umask(0);
        arc.extract(root + "/suid.tar", true);
        const bool idle = waitIdle(arc);
        ::umask(oldUmask);
        struct stat st {};
        const bool toolOk = ::stat(
            QFile::encodeName(root + "/suid/tool").constData(),
            &st) == 0 && !(st.st_mode & mode_t(07000));
        const bool sharedOk = ::stat(
            QFile::encodeName(root + "/suid/shared.txt")
                .constData(), &st) == 0
            && !(st.st_mode & mode_t(00002));
        check(idle && !arc.isError() && toolOk && sharedOk,
              "setuid + world-writable stripped at umask 0: "
                  + arc.status());
    }

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
