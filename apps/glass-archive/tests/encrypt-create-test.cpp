// Backend harness: creating password-protected archives with the
// real 7z tool. Encrypted 7z (header-encrypted) and zip (AES-256)
// are created through the backend, list/extract in the same session
// without re-asking, pause for a fresh backend, refuse tar +
// password and newline passwords, and the password never appears
// in status text. Run via tests/run-encrypt-create-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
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
static const QString kPw = QStringLiteral("correct horse 9");

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString root = tmp.path();
    writeFile(root + "/src/a.txt", "secret-a\n");
    writeFile(root + "/src/sub/b.txt", "secret-b\n");
    const QStringList sources{root + "/src/a.txt", root + "/src/sub"};

    // Encrypted 7z: created, listed at once (session password), and
    // extractable in-session; a fresh backend must pause for it.
    {
        ArchiveBackend arc;
        arc.create(root + "/enc.7z", sources, kPw);
        check(waitIdle(arc) && !arc.isError()
                  && QFileInfo::exists(root + "/enc.7z"),
              "encrypted 7z created: " + arc.status());
        check(!arc.passwordPending() && arc.rows().size() >= 2,
              "new 7z lists without re-asking (session password)");
        check(!arc.status().contains(kPw),
              "password never appears in status text");
        arc.extract(root + "/enc.7z", true);
        check(waitIdle(arc) && !arc.isError()
                  && readFile(root + "/enc/a.txt") == "secret-a\n"
                  && readFile(root + "/enc/sub/b.txt") == "secret-b\n",
              "encrypted 7z extracts in-session: " + arc.status());
    }
    {
        ArchiveBackend fresh;
        fresh.list(root + "/enc.7z");
        check(waitIdle(fresh) && fresh.passwordPending(),
              "fresh backend pauses: 7z headers really are encrypted");
        fresh.cancelPassword();
    }

    // Encrypted zip (AES-256 via 7z): names list, contents extract
    // in-session; a fresh backend pauses on extract, nothing written.
    {
        ArchiveBackend arc;
        arc.create(root + "/enc.zip", sources, kPw);
        check(waitIdle(arc) && !arc.isError()
                  && QFileInfo::exists(root + "/enc.zip"),
              "encrypted zip created: " + arc.status());
        arc.extract(root + "/enc.zip", true);
        check(waitIdle(arc) && !arc.isError()
                  && readFile(root + "/enc 2/a.txt") == "secret-a\n",
              "encrypted zip extracts in-session: " + arc.status());
    }
    {
        ArchiveBackend fresh;
        fresh.extract(root + "/enc.zip", true);
        check(waitIdle(fresh) && fresh.passwordPending(),
              "fresh backend pauses before extracting encrypted zip");
        fresh.cancelPassword();
    }

    // Refusals: tar cannot be encrypted here; newline passwords
    // would truncate on stdin. Nothing is written either way.
    {
        ArchiveBackend arc;
        arc.create(root + "/enc.tar.gz", sources, kPw);
        check(waitIdle(arc) && arc.isError()
                  && arc.status().contains(QStringLiteral("tar"))
                  && !QFileInfo::exists(root + "/enc.tar.gz"),
              "tar + password refused by name, nothing written");
        arc.create(root + "/nl.7z", sources, QStringLiteral("a\nb"));
        check(waitIdle(arc) && arc.isError()
                  && !QFileInfo::exists(root + "/nl.7z"),
              "newline password refused, nothing written");
        // Plain create still works exactly as before.
        arc.create(root + "/plain.zip", sources);
        check(waitIdle(arc) && !arc.isError()
                  && QFileInfo::exists(root + "/plain.zip"),
              "plain zip create unchanged");
    }

    std::printf(failures ? "FAILURES: %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
