// Backend harness: password-protected zip/7z archives against the
// real zip/7z tools. No QML, no fakes: header-encrypted 7z list
// pause, wrong-password retry, non-header 7z + zip extract pause
// (nothing written while paused), cancel, verify pause, and the
// password never appearing in status text. The extract probe is
// async: waitIdle() pumps events until it pauses or finishes.
// Run via tests/run-password-test.sh.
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
static const QString kPw = QStringLiteral("hunter2pw");

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString root = tmp.path();
    writeFile(root + "/src/a.txt", "secret-a\n");
    writeFile(root + "/src/sub/b.txt", "secret-b\n");
    check(make(root + "/src", {"7z", "a", "-bso0", "-p" + kPw, "-mhe=on",
                               root + "/header.7z", "a.txt", "sub"}),
          "fixture header-encrypted 7z");
    check(make(root + "/src", {"7z", "a", "-bso0", "-p" + kPw,
                               root + "/plain-head.7z", "a.txt", "sub"}),
          "fixture non-header encrypted 7z");
    check(make(root + "/src", {"zip", "-qr", "-P", kPw,
                               root + "/pw.zip", "a.txt", "sub"}),
          "fixture password zip");
    check(make(root + "/src", {"zip", "-qr", root + "/plain.zip",
                               "a.txt", "sub"}),
          "fixture plain zip");

    // Header-encrypted list: pauses, wrong password retries in place,
    // right password lists and labels the archive encrypted.
    {
        ArchiveBackend arc;
        arc.list(root + "/header.7z");
        check(waitIdle(arc) && arc.passwordPending()
                  && arc.rows().isEmpty(),
              "header-encrypted list pauses for password");
        check(arc.passwordArchiveName() == "header.7z"
                  && arc.passwordError().isEmpty(),
              "pause names the archive, no error yet");
        arc.submitPassword("wrong-one");
        check(waitIdle(arc) && arc.passwordPending()
                  && !arc.passwordError().isEmpty(),
              "wrong password stays paused with an error");
        arc.submitPassword(kPw);
        check(waitIdle(arc) && !arc.passwordPending()
                  && arc.rows().size() >= 2 && arc.archiveEncrypted(),
              "right password lists, archive labelled encrypted: "
                  + arc.status());
        check(!arc.status().contains(kPw)
                  && !arc.archiveInfo().contains(kPw),
              "password never appears in status/info");
        // Session memory: extract now runs without re-asking.
        arc.extract(root + "/header.7z", true);
        check(!arc.passwordPending() && waitIdle(arc) && !arc.isError()
                  && readFile(root + "/header/a.txt") == "secret-a\n",
              "extract after list reuses session password: "
                  + arc.status());
    }

    // Non-header 7z extract: pauses before writing; cancel writes
    // nothing; retry with the password extracts.
    {
        ArchiveBackend arc;
        arc.extract(root + "/plain-head.7z", true);
        waitIdle(arc); // async probe -> password pause
        check(arc.passwordPending()
                  && !QFileInfo::exists(root + "/plain-head/a.txt"),
              "encrypted 7z extract pauses, nothing written");
        arc.cancelPassword();
        check(!arc.passwordPending()
                  && !QFileInfo::exists(root + "/plain-head/a.txt"),
              "cancel writes nothing");
        arc.extract(root + "/plain-head.7z", true);
        waitIdle(arc); // async probe -> password pause
        check(arc.passwordPending(), "extract pauses again after cancel");
        arc.submitPassword(kPw);
        check(waitIdle(arc) && !arc.isError()
                  && readFile(root + "/plain-head/a.txt") == "secret-a\n"
                  && readFile(root + "/plain-head/sub/b.txt")
                         == "secret-b\n",
              "password extract writes real contents: " + arc.status());
    }

    // Password zip: extract pauses (zipinfo detection), wrong
    // password re-pauses, right password extracts via 7z/stdin.
    {
        ArchiveBackend arc;
        arc.extract(root + "/pw.zip", true);
        waitIdle(arc); // async probe (zip encryption scan) -> pause
        check(arc.passwordPending()
                  && !QFileInfo::exists(root + "/pw/a.txt"),
              "password zip extract pauses, nothing written");
        arc.submitPassword("nope");
        const bool wrongIdle = waitIdle(arc);
        check(wrongIdle && arc.passwordPending()
                  && !arc.passwordError().isEmpty()
                  && readFile(root + "/pw/a.txt") != "secret-a\n",
              "wrong zip password re-pauses, no contents written: "
                  + arc.status());
        // The failed attempt created the destination folder; remove
        // it so the retry extracts into pw/ again, not "pw 2/".
        QDir(root + "/pw").removeRecursively();
        arc.submitPassword(kPw);
        check(waitIdle(arc) && !arc.isError()
                  && readFile(root + "/pw/a.txt") == "secret-a\n",
              "right zip password extracts: " + arc.status());
    }

    // Verify pauses too, then passes with the password (+ SHA-256).
    {
        ArchiveBackend arc;
        arc.verify(root + "/pw.zip");
        check(waitIdle(arc) && arc.passwordPending(),
              "verify of password zip pauses");
        arc.submitPassword(kPw);
        check(waitIdle(arc) && !arc.isError()
                  && arc.status().contains("integrity")
                  && arc.status().contains("SHA-256"),
              "verify passes with password: " + arc.status());
    }

    // Plain archive regression: no pause anywhere.
    {
        ArchiveBackend arc;
        arc.list(root + "/plain.zip");
        check(waitIdle(arc) && !arc.passwordPending()
                  && !arc.archiveEncrypted() && arc.rows().size() >= 2,
              "plain zip lists without a pause");
        arc.extract(root + "/plain.zip", true);
        const bool plainIdle = waitIdle(arc);
        check(!arc.passwordPending() && plainIdle && !arc.isError()
                  && readFile(root + "/plain/a.txt") == "secret-a\n",
              "plain zip extracts without a pause: " + arc.status());
    }

    std::printf(failures ? "FAILURES: %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
