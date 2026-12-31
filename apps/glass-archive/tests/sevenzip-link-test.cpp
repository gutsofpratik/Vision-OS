// Backend harness: 7z symbolic-link targets are verified before
// extract writes anything. A 7z listing flags a link but not its
// target, so the probe reads each target from the entry itself:
// links that stay inside the destination extract as real symlinks,
// links pointing outside
// (absolute or escaping) refuse the whole archive with nothing
// written, wildcard/dash link names read only themselves, and an
// encrypted archive pauses for its password before its links are
// checked with the password on stdin. Newer 7z versions refuse
// parent components before containment is considered. Older versions
// accepted some of those targets with positive depth. A depth-zero
// target ("../a.txt", ".") is refused up front because 7z would
// drop it mid-extract, after writing other files; a
// depth-positive target that still escapes the destination is
// refused for containment. Tar resolves "../a.txt" against the
// link's folder and extracts it. Real tools, real files.
// Run via tests/run-sevenzip-link-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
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
static QString readFile(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll())
                                       : QStringLiteral("<missing>");
}
static bool waitIdle(ArchiveBackend& arc) {
    for (int i = 0; i < 3000 && arc.busy(); ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
    return !arc.busy();
}
static bool make(const QString& workDir, const QStringList& cmd) {
    QProcess p;
    p.setWorkingDirectory(workDir);
    p.start(cmd.first(), cmd.mid(1));
    return p.waitForFinished(60000) && p.exitCode() == 0;
}
// A symlink whose stored target is exactly `target`.
// QFileInfo::symLinkTarget() is absolute, so compare cleaned
// absolute resolutions of the stored target.
static QString resolvedTarget(const QString& linkPath,
                              const QString& target) {
    return target.startsWith(QLatin1Char('/'))
        ? QDir::cleanPath(target)
        : QDir::cleanPath(QFileInfo(linkPath).absolutePath()
                          + QLatin1Char('/') + target);
}
static bool makeLink(const QString& target, const QString& linkPath) {
    QDir().mkpath(QFileInfo(linkPath).absolutePath());
    return QFile::link(target, linkPath)
        && QFileInfo(linkPath).symLinkTarget()
               == resolvedTarget(linkPath, target);
}
static bool isLinkTo(const QString& path, const QString& target) {
    QFileInfo info(path);
    return info.isSymbolicLink()
        && info.symLinkTarget() == resolvedTarget(path, target);
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString root = tmp.path();
    const QString pw = QStringLiteral("link-test-pw");

    // Ordinary internal links must always round-trip. Probe the installed
    // tool separately for its policy on parent components below.
    writeFile(root + "/good-src/a.txt", "alpha\n");
    writeFile(root + "/good-src/sub/file.txt", "nested\n");
    check(makeLink("sub/file.txt", root + "/good-src/goodlink")
              && makeLink("a.txt", root + "/good-src/filelink")
              && makeLink("sub", root + "/good-src/dirlink"),
          "fixture good-link source tree");
    check(make(root + "/good-src",
               {"7z", "a", "-bso0", "-snl", root + "/good.7z", "."}),
          "fixture 7z with good links");
    {
        ArchiveBackend arc;
        arc.list(root + "/good.7z");
        bool sawLinkRow = false;
        if (waitIdle(arc))
            for (const QVariant& rv : arc.rows())
                if (rv.toMap().value("name").toString() == "goodlink")
                    sawLinkRow =
                        rv.toMap().value("link").toBool()
                        && rv.toMap().value("kind").toString() == "Link";
        check(sawLinkRow, "list shows the link entry as a Link row");
        arc.extract(root + "/good.7z", true);
        const bool ok = waitIdle(arc) && !arc.isError()
                  && isLinkTo(root + "/good/goodlink", "sub/file.txt")
                  && isLinkTo(root + "/good/filelink", "a.txt")
                  && isLinkTo(root + "/good/dirlink", "sub")
                  && readFile(root + "/good/goodlink") == "nested\n"
                  && readFile(root + "/good/filelink") == "alpha\n";
        check(ok, "good 7z links verified and extracted as symlinks: "
                  + arc.status());
    }

    // Absolute target: refused, nothing written at all.
    writeFile(root + "/bad-src/a.txt", "alpha\n");
    check(makeLink("/etc/passwd", root + "/bad-src/badlink"),
          "fixture absolute-link source");
    check(make(root + "/bad-src",
               {"7z", "a", "-bso0", "-snl", root + "/bad.7z", "."}),
          "fixture 7z with absolute link");
    {
        ArchiveBackend arc;
        arc.extract(root + "/bad.7z", true);
        const bool ok = waitIdle(arc) && arc.isError()
                  && arc.status().contains("badlink")
                  && arc.status().contains("/etc/passwd")
                  && arc.status().contains("Nothing extracted")
                  && !QFileInfo::exists(root + "/bad");
        check(ok, "absolute 7z link refused, nothing written: "
                  + arc.status());
    }

    // Escaping relative targets, top-level and nested.
    writeFile(root + "/esc-src/a.txt", "alpha\n");
    check(makeLink("../outside", root + "/esc-src/esclink")
              && makeLink("../../outside", root + "/esc-src/sub/deep"),
          "fixture escaping-link source");
    check(make(root + "/esc-src",
               {"7z", "a", "-bso0", "-snl", root + "/esc.7z", "."}),
          "fixture 7z with escaping links");
    {
        ArchiveBackend arc;
        arc.extract(root + "/esc.7z", true);
        const bool ok = waitIdle(arc) && arc.isError()
                  && arc.status().contains("points outside")
                  && !QFileInfo::exists(root + "/esc")
                  && !QFileInfo::exists(root + "/outside");
        check(ok, "escaping 7z link refused, nothing written: "
                  + arc.status());
    }

    // Internal ".." from a subfolder: the target stays inside the
    // destination, but 7z drops such links mid-extract (exit 2,
    // other files already written), so the probe refuses the
    // archive up front and writes nothing.
    writeFile(root + "/up-src/a.txt", "alpha\n");
    check(makeLink("../a.txt", root + "/up-src/sub/up"),
          "fixture internal-.. link source");
    check(make(root + "/up-src",
               {"7z", "a", "-bso0", "-snl", root + "/up.7z", "."}),
          "fixture 7z with internal-.. link");
    {
        ArchiveBackend arc;
        arc.extract(root + "/up.7z", true);
        const bool idle = waitIdle(arc);
        check(idle && arc.isError()
                  && arc.status().contains("sub/up")
                  && arc.status().contains("7z refuses")
                  && !QFileInfo::exists(root + "/up"),
              "7z internal-.. link refused before writing: "
                  + arc.status());
    }

    // Depth-positive ".." targets accepted by older 7z: "../sub/file.txt"
    // from a nested link and "../../../x/y/z/w.txt" from a deeper one
    // both resolve inside the destination and extract as real
    // symlinks (previously refused by the stricter root-relative
    // check).
    writeFile(root + "/deep-src/a/sub/file.txt", "nested\n");
    writeFile(root + "/deep-src/x/y/z/w.txt", "deep\n");
    check(makeLink("a/../x/y/z/w.txt", root + "/deep-src/detour")
              && makeLink("../sub/file.txt", root + "/deep-src/a/b/link")
              && makeLink("../../../x/y/z/w.txt",
                          root + "/deep-src/a/b/c/link"),
          "fixture depth-positive .. link source");
    check(make(root + "/deep-src",
               {"7z", "a", "-bso0", "-snl", root + "/deep.7z", "."}),
          "fixture 7z with depth-positive .. links");
    {
        ArchiveBackend arc;
        const QString probe = root + "/tool-probe";
        check(QDir().mkpath(probe), "create tool probe directory");
        const bool supported = make(probe, {"7z", "x", "-y", root + "/deep.7z"});
        arc.extract(root + "/deep.7z", true);
        const bool done = waitIdle(arc);
        const bool ok = done && !arc.isError()
                  && isLinkTo(root + "/deep/detour", "a/../x/y/z/w.txt")
                  && isLinkTo(root + "/deep/a/b/link",
                              "../sub/file.txt")
                  && isLinkTo(root + "/deep/a/b/c/link",
                              "../../../x/y/z/w.txt")
                  && readFile(root + "/deep/a/b/link") == "nested\n"
                  && readFile(root + "/deep/a/b/c/link") == "deep\n";
        if (supported)
            check(ok, "7z depth-positive .. links extracted: " + arc.status());
        else
            check(done && arc.isError() && arc.status().contains("7z refuses")
                      && !arc.passwordPending() && !QFileInfo::exists(root + "/deep"),
                  "unsupported links refused before writing: " + arc.status());
    }

    // A password prompt can appear before a link-policy error. Once the
    // password is accepted, a refused path must not reopen the prompt.
    check(make(root + "/deep-src", {"7z", "a", "-bso0", "-snl", "-p" + pw,
                                    root + "/deep-enc.7z", "."}),
          "fixture encrypted 7z with parent components");
    {
        ArchiveBackend arc;
        arc.extract(root + "/deep-enc.7z", true);
        check(waitIdle(arc) && arc.passwordPending()
                  && !QFileInfo::exists(root + "/deep-enc"),
              "pause before encrypted link policy check");
        arc.submitPassword(pw);
        const bool done = waitIdle(arc);
        const bool supported = isLinkTo(root + "/tool-probe/detour", "a/../x/y/z/w.txt");
        check(done && !arc.passwordPending() && (supported
                  ? !arc.isError() && isLinkTo(root + "/deep-enc/detour", "a/../x/y/z/w.txt")
                  : arc.isError() && arc.status().contains("7z refuses")
                    && !QFileInfo::exists(root + "/deep-enc")),
              "encrypted link policy applied without a false password retry: " + arc.status());
    }

    // Depth-zero "." target: resolves inside, but 7z drops it
    // mid-extract, so the probe refuses up front.
    writeFile(root + "/dot-src/a.txt", "alpha\n");
    check(makeLink(".", root + "/dot-src/sub/dotlink"),
          "fixture dot-link source");
    check(make(root + "/dot-src",
               {"7z", "a", "-bso0", "-snl", root + "/dot.7z", "."}),
          "fixture 7z with dot link");
    {
        ArchiveBackend arc;
        arc.extract(root + "/dot.7z", true);
        const bool ok = waitIdle(arc) && arc.isError()
                  && arc.status().contains("sub/dotlink")
                  && arc.status().contains("7z refuses")
                  && !QFileInfo::exists(root + "/dot");
        check(ok, "7z dot link refused before writing: "
                  + arc.status());
    }

    // Depth-positive but escaping: "../../x/y/z.txt" from a
    // shallow link passes 7z's lexical rule yet resolves above
    // the destination, so containment still refuses it.
    writeFile(root + "/escdeep-src/a.txt", "alpha\n");
    check(makeLink("../../x/y/z.txt", root + "/escdeep-src/sub/up"),
          "fixture escaping depth-positive link source");
    check(make(root + "/escdeep-src",
               {"7z", "a", "-bso0", "-snl", root + "/escdeep.7z",
                "."}),
          "fixture 7z with escaping depth-positive link");
    {
        ArchiveBackend arc;
        arc.extract(root + "/escdeep.7z", true);
        const bool ok = waitIdle(arc) && arc.isError()
                  && arc.status().contains("points outside")
                  && !QFileInfo::exists(root + "/escdeep");
        check(ok, "escaping depth-positive 7z link refused, "
              "nothing written: " + arc.status());
    }

    // Wildcard and dash names: the target read must match only the
    // link itself (a wildcard read would also pull in linkXstar
    // and fail the byte-count check), and a leading dash must not
    // become a switch.
    writeFile(root + "/wild-src/a.txt", "alpha\n");
    writeFile(root + "/wild-src/linkXstar", "decoy\n");
    check(makeLink("a.txt", root + "/wild-src/link*star")
              && makeLink("a.txt", root + "/wild-src/-dashlink"),
          "fixture wildcard/dash link source");
    check(make(root + "/wild-src",
               {"7z", "a", "-bso0", "-snl", root + "/wild.7z", "."}),
          "fixture 7z with wildcard/dash links");
    {
        ArchiveBackend arc;
        arc.extract(root + "/wild.7z", true);
        const bool ok = waitIdle(arc) && !arc.isError()
                  && isLinkTo(root + "/wild/link*star", "a.txt")
                  && isLinkTo(root + "/wild/-dashlink", "a.txt")
                  && readFile(root + "/wild/linkXstar") == "decoy\n";
        check(ok, "wildcard/dash 7z links verified and extracted: "
                  + arc.status());
    }

    // Encrypted (non-header) 7z: pause for the password before any
    // link check or writing; after submit, a bad link still
    // refuses and a good link extracts.
    check(make(root + "/bad-src",
               {"7z", "a", "-bso0", "-snl", "-p" + pw,
                root + "/bad-enc.7z", "."}),
          "fixture encrypted 7z with absolute link");
    {
        ArchiveBackend arc;
        arc.extract(root + "/bad-enc.7z", true);
        const bool ok = waitIdle(arc) && arc.passwordPending()
                  && !QFileInfo::exists(root + "/bad-enc");
        check(ok, "encrypted bad-link 7z pauses, nothing written");
        arc.submitPassword(pw);
        const bool refused = waitIdle(arc) && arc.isError()
                  && arc.status().contains("badlink")
                  && !QFileInfo::exists(root + "/bad-enc");
        check(refused, "after password, absolute link refused, nothing "
              "written: " + arc.status());
    }
    check(make(root + "/good-src",
               {"7z", "a", "-bso0", "-snl", "-p" + pw,
                root + "/good-enc.7z", "."}),
          "fixture encrypted 7z with good links");
    {
        ArchiveBackend arc;
        arc.extract(root + "/good-enc.7z", true);
        const bool ok = waitIdle(arc) && arc.passwordPending()
                  && !QFileInfo::exists(root + "/good-enc");
        check(ok, "encrypted good-link 7z pauses, nothing written");
        arc.submitPassword(pw);
        const bool extracted = waitIdle(arc) && !arc.isError()
                  && isLinkTo(root + "/good-enc/goodlink",
                              "sub/file.txt")
                  && isLinkTo(root + "/good-enc/filelink",
                              "a.txt");
        check(extracted,
              "after password, good links verified and extracted: "
                  + arc.status());
    }

    // Tar links resolve against the link's own folder too: an
    // internal "../a.txt" extracts, an escaping one refuses.
    writeFile(root + "/tar-src/a.txt", "alpha\n");
    check(makeLink("../a.txt", root + "/tar-src/sub/up"),
          "fixture tar internal-link source");
    check(make(root + "/tar-src",
               {"tar", "--owner=0", "--group=0", "-cf",
                root + "/tar-good.tar", "a.txt", "sub/up"}),
          "fixture tar with internal ../ link");
    {
        ArchiveBackend arc;
        arc.extract(root + "/tar-good.tar", true);
        const bool ok = waitIdle(arc) && !arc.isError()
                  && isLinkTo(root + "/tar-good/sub/up", "../a.txt")
                  && readFile(root + "/tar-good/sub/up") == "alpha\n";
        check(ok, "tar internal ../ link extracted: " + arc.status());
    }
    check(makeLink("../../outside", root + "/tar-src/sub/esc"),
          "fixture tar escaping-link source");
    check(make(root + "/tar-src",
               {"tar", "--owner=0", "--group=0", "-cf",
                root + "/tar-bad.tar", "a.txt", "sub/esc"}),
          "fixture tar with escaping link");
    {
        ArchiveBackend arc;
        arc.extract(root + "/tar-bad.tar", true);
        const bool ok = waitIdle(arc) && arc.isError()
                  && arc.status().contains("points outside")
                  && !QFileInfo::exists(root + "/tar-bad");
        check(ok, "tar escaping link refused, nothing written: "
                  + arc.status());
    }

    std::printf(failures ? "%d FAILURE(S)\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
