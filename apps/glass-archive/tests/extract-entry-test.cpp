// Backend harness: extract selected entries (extractEntry /
 // extractEntries, multi-select)
// against the real zip/tar/7z tools. The probe/conflict/password
// machinery is shared with whole-archive extract, scoped to the
// entries that would be written. Asserts on filesystem contents
// + backend status. Run via tests/run-extract-entry-test.sh.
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
    for (int i = 0; i < 1500 && arc.busy(); ++i) {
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
    return p.waitForFinished(30000) && p.exitCode() == 0;
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString root = tmp.path();

    writeFile(root + "/src/a.txt", "a\n");
    writeFile(root + "/src/sub/b.txt", "b\n");
    writeFile(root + "/src/sub/deep/c.txt", "c\n");
    writeFile(root + "/src/a*b.txt", "star\n");
    writeFile(root + "/src/aXb.txt", "ex\n");
    writeFile(root + "/src/-dash.txt", "dash\n");

    struct Format { QString name, file, folderEntry; QStringList make; };
    const QList<Format> formats = {
        {"zip", "t.zip", "sub/",
         {"zip", "-qr", root + "/t.zip", "."}},
        {"tar.gz", "t.tar.gz", "sub/",
         {"tar", "--owner=0", "--group=0", "-czf",
          root + "/t.tar.gz", "."}},
        {"7z", "t.7z", "sub",
         {"7z", "a", "-bso0", root + "/t.7z", "."}},
    };
    // Entry names as the listing reports them (tar keeps the
    // "./" the fixture was built with; zip/7z normalise it away).
    auto entry = [](const Format& f, const QString& name) {
        return f.name == QStringLiteral("tar.gz")
            ? QStringLiteral("./") + name : name;
    };

    for (const Format& fmt : formats) {
        if (!make(root + "/src", fmt.make)) {
            check(false, fmt.name + ": create fixture archive");
            continue;
        }
        const QString archive = root + "/" + fmt.file;
        // One file only: siblings stay in the archive.
        {
            const QString dest = root + "/" + fmt.name + "-one";
            QDir().mkpath(dest);
            QFile::copy(archive, dest + "/" + fmt.file);
            ArchiveBackend arc;
            arc.extractEntry(dest + "/" + fmt.file,
                             entry(fmt, "sub/b.txt"), false);
            check(waitIdle(arc) && !arc.isError()
                      && readFile(dest + "/sub/b.txt") == "b\n"
                      && !QFileInfo::exists(dest + "/a.txt")
                      && !QFileInfo::exists(dest + "/sub/deep/c.txt"),
                  fmt.name + ": single entry extracts alone: "
                      + arc.status());
            check(arc.status().contains("Extracted '"),
                  fmt.name + ": status names the entry");
        }
        // Folder entry brings its whole subtree, nothing else.
        {
            const QString dest = root + "/" + fmt.name + "-folder";
            QDir().mkpath(dest);
            QFile::copy(archive, dest + "/" + fmt.file);
            ArchiveBackend arc;
            arc.extractEntry(dest + "/" + fmt.file,
                             entry(fmt, fmt.folderEntry), false);
            const bool folderOk = waitIdle(arc) && !arc.isError()
                && readFile(dest + "/sub/b.txt") == "b\n"
                && readFile(dest + "/sub/deep/c.txt") == "c\n"
                && !QFileInfo::exists(dest + "/a.txt");
            check(folderOk,
                  fmt.name + ": folder entry extracts subtree: "
                      + arc.status());
        }
        // Wildcard and dash names are members, not patterns.
        {
            const QString dest = root + "/" + fmt.name + "-names";
            QDir().mkpath(dest);
            QFile::copy(archive, dest + "/" + fmt.file);
            ArchiveBackend arc;
            arc.extractEntry(dest + "/" + fmt.file,
                             entry(fmt, "a*b.txt"), false);
            check(waitIdle(arc) && !arc.isError()
                      && readFile(dest + "/a*b.txt") == "star\n"
                      && !QFileInfo::exists(dest + "/aXb.txt"),
                  fmt.name + ": a*b.txt is literal, aXb.txt stays: "
                      + arc.status());
            arc.extractEntry(dest + "/" + fmt.file,
                             entry(fmt, "-dash.txt"), false);
            check(waitIdle(arc) && !arc.isError()
                      && readFile(dest + "/-dash.txt") == "dash\n",
                  fmt.name + ": -dash.txt is a member, not a switch: "
                      + arc.status());
        }
        // Not in the archive: exact refusal, nothing written.
        {
            const QString dest = root + "/" + fmt.name + "-missing";
            QDir().mkpath(dest);
            QFile::copy(archive, dest + "/" + fmt.file);
            ArchiveBackend arc;
            arc.extractEntry(dest + "/" + fmt.file,
                             entry(fmt, "nope.txt"), false);
            check(waitIdle(arc) && arc.isError()
                      && arc.status().contains("is not in")
                      && !QFileInfo::exists(dest + "/a.txt"),
                  fmt.name + ": missing entry refused: "
                      + arc.status());
        }
        // Conflict pause is scoped: an existing sibling does not
        // pause; the selected item itself does.
        {
            const QString dest = root + "/" + fmt.name + "-conflict";
            QDir().mkpath(dest);
            QFile::copy(archive, dest + "/" + fmt.file);
            writeFile(dest + "/a.txt", "old-a\n");
            ArchiveBackend arc;
            arc.extractEntry(dest + "/" + fmt.file,
                             entry(fmt, "sub/b.txt"), false);
            check(waitIdle(arc) && !arc.extractConflictPending()
                      && !arc.isError()
                      && readFile(dest + "/a.txt") == "old-a\n",
                  fmt.name + ": sibling conflict does not pause");
            arc.extractEntry(dest + "/" + fmt.file,
                             entry(fmt, "a.txt"), false);
            waitIdle(arc);
            check(arc.extractConflictPending()
                      && arc.extractConflicts().size() == 1,
                  fmt.name + ": selected conflict pauses alone");
            arc.resolveExtractConflict(false); // Skip Existing
            check(waitIdle(arc) && !arc.isError()
                      && readFile(dest + "/a.txt") == "old-a\n"
                      && arc.status().contains("skipping 1"),
                  fmt.name + ": skip keeps the selected item: "
                      + arc.status());
        }
    }

    // Unsafe sibling: the clean item extracts, the escape entry
    // is never written; selecting the escape entry refuses.
    {
        writeFile(root + "/evil-src/good.txt", "good\n");
        make(root + "/evil-src",
             {"tar", "--owner=0", "--group=0", "-cf",
              root + "/evil.tar", "--transform",
              "s,^good.txt,../evil.txt,", "good.txt"});
        make(root + "/evil-src",
             {"tar", "--owner=0", "--group=0", "-rf",
              root + "/evil.tar", "good.txt"});
        const QString dest = root + "/evil-dest";
        QDir().mkpath(dest);
        QFile::copy(root + "/evil.tar", dest + "/evil.tar");
        ArchiveBackend arc;
        arc.extractEntry(dest + "/evil.tar", "good.txt", false);
        check(waitIdle(arc) && !arc.isError()
                  && readFile(dest + "/good.txt") == "good\n"
                  && !QFileInfo::exists(root + "/evil.txt"),
              "unsafe sibling: clean item extracts, escape unwritten: "
                  + arc.status());
        arc.extractEntry(dest + "/evil.tar", "../evil.txt", false);
        check(waitIdle(arc) && arc.isError()
                  && !QFileInfo::exists(root + "/evil.txt"),
              "unsafe selection: refused, nothing written: "
                  + arc.status());
    }

    // Encrypted archive: the password pause remembers the
    // selection, so the retry extracts one item, not all.
    {
        ArchiveBackend maker;
        maker.create(root + "/enc.7z",
                     {root + "/src/a.txt", root + "/src/sub"},
                     QStringLiteral("hunter2"));
        check(waitIdle(maker) && !maker.isError(),
              "encrypted fixture created: " + maker.status());
        const QString dest = root + "/enc-dest";
        QDir().mkpath(dest);
        QFile::copy(root + "/enc.7z", dest + "/enc.7z");
        ArchiveBackend arc; // fresh: no stored password
        arc.extractEntry(dest + "/enc.7z", "sub/b.txt", false);
        waitIdle(arc);
        check(arc.passwordPending(),
              "encrypted selection pauses for password");
        arc.submitPassword(QStringLiteral("hunter2"));
        const bool retryOk = waitIdle(arc) && !arc.isError()
            && readFile(dest + "/sub/b.txt") == "b\n"
            && !QFileInfo::exists(dest + "/a.txt");
        check(retryOk,
              "password retry extracts only the selection: "
                  + arc.status());
    }


    // Multi-select: several items at once, scoped the same way.
    for (const Format& fmt : formats) {
        const QString archive = root + "/" + fmt.file;
        // Two files + a folder subtree; the rest stays behind.
        {
            const QString dest = root + "/" + fmt.name + "-multi";
            QDir().mkpath(dest);
            QFile::copy(archive, dest + "/" + fmt.file);
            ArchiveBackend arc;
            arc.extractEntries(dest + "/" + fmt.file,
                               {entry(fmt, "a.txt"),
                                entry(fmt, fmt.folderEntry),
                                entry(fmt, "-dash.txt")}, false);
            check(waitIdle(arc) && !arc.isError()
                      && readFile(dest + "/a.txt") == "a\n"
                      && readFile(dest + "/sub/b.txt") == "b\n"
                      && readFile(dest + "/sub/deep/c.txt") == "c\n"
                      && readFile(dest + "/-dash.txt") == "dash\n"
                      && !QFileInfo::exists(dest + "/a*b.txt")
                      && !QFileInfo::exists(dest + "/aXb.txt"),
                  fmt.name + ": multi-select extracts exactly the "
                      "selection: " + arc.status());
            check(arc.status().contains("3 selected items"),
                  fmt.name + ": status counts the selection");
        }
        // Overlapping selection (folder + its child) and a
        // duplicate pick write each entry once, no tool error
        // (tar must not be named the descendant twice).
        {
            const QString dest = root + "/" + fmt.name + "-overlap";
            QDir().mkpath(dest);
            QFile::copy(archive, dest + "/" + fmt.file);
            ArchiveBackend arc;
            arc.extractEntries(dest + "/" + fmt.file,
                               {entry(fmt, fmt.folderEntry),
                                entry(fmt, "sub/b.txt"),
                                entry(fmt, "sub/b.txt")}, false);
            check(waitIdle(arc) && !arc.isError()
                      && readFile(dest + "/sub/b.txt") == "b\n"
                      && readFile(dest + "/sub/deep/c.txt") == "c\n"
                      && !QFileInfo::exists(dest + "/a.txt"),
                  fmt.name + ": overlapping multi-select: "
                      + arc.status());
        }
        // One missing name refuses the whole selection, naming
        // it, and writes none of the valid picks.
        {
            const QString dest = root + "/" + fmt.name + "-multi-miss";
            QDir().mkpath(dest);
            QFile::copy(archive, dest + "/" + fmt.file);
            ArchiveBackend arc;
            arc.extractEntries(dest + "/" + fmt.file,
                               {entry(fmt, "a.txt"),
                                entry(fmt, "nope.txt")}, false);
            check(waitIdle(arc) && arc.isError()
                      && arc.status().contains("nope.txt")
                      && arc.status().contains("is not in")
                      && !QFileInfo::exists(dest + "/a.txt"),
                  fmt.name + ": missing pick refuses all: "
                      + arc.status());
        }
        // Conflict pause covers only selected conflicts; Skip
        // keeps that one and extracts the other pick.
        {
            const QString dest = root + "/" + fmt.name + "-multi-conf";
            QDir().mkpath(dest);
            QFile::copy(archive, dest + "/" + fmt.file);
            writeFile(dest + "/a.txt", "old-a\n");
            writeFile(dest + "/aXb.txt", "old-x\n"); // unselected
            ArchiveBackend arc;
            arc.extractEntries(dest + "/" + fmt.file,
                               {entry(fmt, "a.txt"),
                                entry(fmt, "sub/b.txt")}, false);
            waitIdle(arc);
            check(arc.extractConflictPending()
                      && arc.extractConflicts().size() == 1,
                  fmt.name + ": multi conflict pauses on selected "
                      "only");
            arc.resolveExtractConflict(false); // Skip Existing
            check(waitIdle(arc) && !arc.isError()
                      && readFile(dest + "/a.txt") == "old-a\n"
                      && readFile(dest + "/sub/b.txt") == "b\n"
                      && readFile(dest + "/aXb.txt") == "old-x\n",
                  fmt.name + ": multi skip extracts the rest: "
                      + arc.status());
        }
    }
    // Empty selection refuses without touching anything.
    {
        ArchiveBackend arc;
        arc.extractEntries(root + "/t.zip", {}, false);
        check(arc.isError()
                  && arc.status().contains("Select an item"),
              "empty selection refused: " + arc.status());
    }
    // Unsafe entry inside a multi-selection refuses naming it
    // and writes none of the clean picks; the same clean picks
    // without it extract (unsafe sibling neither blocks nor is
    // written).
    {
        const QString dest = root + "/evil-multi";
        QDir().mkpath(dest);
        QFile::copy(root + "/evil.tar", dest + "/evil.tar");
        ArchiveBackend arc;
        arc.extractEntries(dest + "/evil.tar",
                           {"good.txt", "../evil.txt"}, false);
        check(waitIdle(arc) && arc.isError()
                  && arc.status().contains("../evil.txt")
                  && !QFileInfo::exists(dest + "/good.txt")
                  && !QFileInfo::exists(root + "/evil.txt"),
              "unsafe pick refuses whole selection: "
                  + arc.status());
        arc.extractEntries(dest + "/evil.tar", {"good.txt"}, false);
        check(waitIdle(arc) && !arc.isError()
                  && readFile(dest + "/good.txt") == "good\n"
                  && !QFileInfo::exists(root + "/evil.txt"),
              "clean selection beside unsafe sibling extracts: "
                  + arc.status());
    }
    // Encrypted archive: the password pause remembers the full
    // multi-selection, not just one item or the whole archive.
    {
        const QString dest = root + "/enc-multi";
        QDir().mkpath(dest);
        QFile::copy(root + "/enc.7z", dest + "/enc.7z");
        ArchiveBackend arc; // fresh: no stored password
        arc.extractEntries(dest + "/enc.7z",
                           {"a.txt", "sub/b.txt"}, false);
        waitIdle(arc);
        check(arc.passwordPending(),
              "encrypted multi-selection pauses for password");
        arc.submitPassword(QStringLiteral("wrong"));
        waitIdle(arc);
        check(arc.passwordPending(),
              "wrong password re-pauses, selection kept");
        arc.submitPassword(QStringLiteral("hunter2"));
        check(waitIdle(arc) && !arc.isError()
                  && readFile(dest + "/a.txt") == "a\n"
                  && readFile(dest + "/sub/b.txt") == "b\n"
                  && !QFileInfo::exists(dest + "/sub/deep/c.txt"),
              "password retry extracts full selection only: "
                  + arc.status());
    }

    std::printf(failures ? "%d FAILURE(S)\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
