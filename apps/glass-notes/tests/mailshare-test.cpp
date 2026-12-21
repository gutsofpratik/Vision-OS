// Backend harness: Email-as-PDF tool launch. emailNotePdf used
// to startDetached() a bare "xdg-email", i.e. PATH-resolved with
// the full inherited session env: a ~/.local/bin shadow first on
// PATH would run instead, receive the note PDF path + subject,
// and could keep the PDF while faking success; LD_PRELOAD /
// BASH_ENV hooks rode along too. Now trusted system dirs only
// (temp fake ONLY under GLASS_NOTES_TEST_HARNESS=1, like the
// recorder/translate tools), scrubbed env with a fixed trusted
// PATH, absent/unstartable = honest error naming the PDF path,
// never a fake "mailed".
// Run via tests/run-mailshare-test.sh. Harness, NOT VM proof.
#include "backend.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QStandardPaths>
#include <QThread>
#include <cstdio>
#include <cstdlib>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static bool writeExe(const QString& path, const QByteArray& body) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(body);
    f.close();
    return ::chmod(qPrintable(path), 0755) == 0;
}
static QString readAll(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly)
        ? QString::fromUtf8(f.readAll()) : QString();
}
// Security batch68 (testing67 race): the fake redirection
// creates the record before printf flushes, so existence alone
// read an empty receipt under load. Wait for the complete
// record: trailing BASH_ENV line present and newline-ended.
static bool recordComplete(const QString& path) {
    const QString c = readAll(path);
    return c.contains("BASH_ENV=") && c.endsWith("\n");
}
static bool waitForRecord(const QString& path, int ms = 3000) {
    for (int waited = 0; waited < ms; waited += 50) {
        if (recordComplete(path)) return true;
        QThread::msleep(50);
    }
    return recordComplete(path);
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName("glass-notes-mailshare-test");
    QDir().mkpath(QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation));

    // Fake xdg-email under /tmp (canonical harness-fake location)
    // recording argv + the env hooks that must never reach it.
    char tmpl[] = "/tmp/glass-notes-mail-test-XXXXXX";
    const char* made = ::mkdtemp(tmpl);
    if (!made) { std::printf("FAIL mkdtemp\n"); return 1; }
    const QString fakeDir = QString::fromLatin1(made);
    const QString record = fakeDir + "/record.txt";
    const QString fake = fakeDir + "/xdg-email";
    check(writeExe(fake,
        "#!/bin/sh\n"
        "{\n"
        "printf 'args:%s\\n' \"$*\"\n"
        "printf 'PATH=%s\\n' \"$PATH\"\n"
        "printf 'LD_PRELOAD=%s\\n' \"${LD_PRELOAD-}\"\n"
        "printf 'BASH_ENV=%s\\n' \"${BASH_ENV-}\"\n"
        "} > \"" + record.toUtf8() + "\"\n"),
        "fake xdg-email written");

    qputenv("PATH", (fakeDir + ":/usr/bin:/bin").toUtf8());
    qputenv("LD_PRELOAD", "/tmp/evil.so");
    qputenv("BASH_ENV", "/tmp/evil.sh");
    qunsetenv("GLASS_NOTES_TEST_HARNESS");

    NotesBackend b;
    const QString id = b.createNote("Notes");
    b.updateNote(id, "Secret Title", "secret body text");

    // 1. No harness flag: the PATH shadow must NOT run. A real
    // trusted xdg-email may start (ok) or be absent (honest
    // error) -- either way the shadow gets nothing.
    QVariantMap r = b.emailNotePdf(id);
    QThread::msleep(500);
    check(!QFileInfo::exists(record),
          "PATH shadow xdg-email never runs without harness flag");
    check(r.value("ok").toBool()
              || r.value("error").toString().contains("xdg-email"),
          "trusted tool starts or honest xdg-email error, no fake ok");

    // 2. Harness flag: the temp fake is the trusted stand-in; it
    // must receive --attach <existing pdf> --subject, with a
    // scrubbed env (trusted PATH, no LD_PRELOAD/BASH_ENV).
    qputenv("GLASS_NOTES_TEST_HARNESS", "1");
    QFile::remove(record);
    r = b.emailNotePdf(id);
    check(r.value("ok").toBool(), "harness fake launch reports ok");
    check(waitForRecord(record), "harness fake actually ran");
    const QString rec = readAll(record);
    const QString pdf = r.value("path").toString();
    check(!pdf.isEmpty() && QFileInfo::exists(pdf),
          "PDF written to the reported path");
    check(rec.contains("--attach " + pdf)
              && rec.contains("--subject Secret Title"),
          "fake received --attach pdf and --subject title");
    check(!rec.contains("PATH=" + fakeDir)
              && rec.contains("PATH=/usr/local/sbin:/usr/local/bin:"
                              "/usr/sbin:/usr/bin:/sbin:/bin"),
          "child PATH is the fixed trusted PATH");
    check(rec.contains("LD_PRELOAD=\n") && rec.contains("BASH_ENV=\n"),
          "LD_PRELOAD/BASH_ENV stripped from child env");

    // 3. Unstartable tool (bad interpreter): honest error naming
    // the PDF, never ok.
    QFile::remove(record);
    check(writeExe(fake, "#!/nonexistent/interp\nexit 0\n"),
          "bad-interpreter fake written");
    r = b.emailNotePdf(id);
    check(!r.value("ok").toBool()
              && r.value("error").toString().contains("could not start")
              && r.value("error").toString().contains(
                     r.value("path").toString().isEmpty()
                         ? QStringLiteral(".pdf")
                         : r.value("path").toString()),
          "unstartable xdg-email -> honest error with PDF path");

    // 4. Mail-note compose (security batch65): mailNote used
    // QDesktopServices::openUrl(mailto:...), so the user's
    // chosen mail handler inherited LD_PRELOAD/BASH_ENV and a
    // shadow-first PATH. It now goes through trusted xdg-open
    // (same mimeapps mailto handler) with the scrubbed env.
    const QString record2 = fakeDir + "/record2.txt";
    check(writeExe(fakeDir + "/xdg-open",
        "#!/bin/sh\n"
        "{\n"
        "printf 'args:%s\\n' \"$*\"\n"
        "printf 'PATH=%s\\n' \"$PATH\"\n"
        "printf 'LD_PRELOAD=%s\\n' \"${LD_PRELOAD-}\"\n"
        "printf 'BASH_ENV=%s\\n' \"${BASH_ENV-}\"\n"
        "} > \"" + record2.toUtf8() + "\"\n"),
        "fake xdg-open written");
    r = b.mailNote(id);
    check(r.value("ok").toBool(), "mailNote harness launch ok");
    check(waitForRecord(record2), "trusted xdg-open actually ran");
    const QString rec2 = readAll(record2);
    check(rec2.contains("mailto:?subject=Secret%20Title")
              && rec2.contains("secret%20body%20text"),
          "xdg-open received mailto subject+body");
    check(!rec2.contains("PATH=" + fakeDir)
              && rec2.contains("PATH=/usr/local/sbin:/usr/local/bin:"
                               "/usr/sbin:/usr/bin:/sbin:/bin"),
          "mail handler PATH is the fixed trusted PATH");
    check(rec2.contains("LD_PRELOAD=\n")
              && rec2.contains("BASH_ENV=\n"),
          "LD_PRELOAD/BASH_ENV stripped from mail handler env");

    // 5. Attachment chip (backend batch66): the chip used
    // Qt.openUrlExternally("file://" + path), so the user's
    // chosen handler inherited LD_PRELOAD/BASH_ENV and a
    // shadow-first PATH (and a path with spaces/# broke the
    // hand-built URL). Notes.openAttachment now routes the
    // percent-encoded file:// URL through trusted xdg-open
    // with the scrubbed env, same mimeapps handler choice.
    const QString attachPath = fakeDir + "/my file #1.pdf";
    QFile::remove(record2);
    r = b.openAttachment(attachPath);
    check(r.value("ok").toBool(), "openAttachment harness launch ok");
    check(waitForRecord(record2), "attachment xdg-open actually ran");
    const QString rec3 = readAll(record2);
    check(rec3.contains("args:file://" + fakeDir
                        + "/my%20file%20%231.pdf"),
          "xdg-open received percent-encoded file:// attachment");
    check(!rec3.contains("PATH=" + fakeDir)
              && rec3.contains("PATH=/usr/local/sbin:/usr/local/bin:"
                               "/usr/sbin:/usr/bin:/sbin:/bin"),
          "attachment handler PATH is the fixed trusted PATH");
    check(rec3.contains("LD_PRELOAD=\n")
              && rec3.contains("BASH_ENV=\n"),
          "LD_PRELOAD/BASH_ENV stripped from attachment handler env");
    r = b.openAttachment("");
    check(!r.value("ok").toBool()
              && !r.value("error").toString().isEmpty(),
          "empty attachment path refused honestly");
    check(writeExe(fakeDir + "/xdg-open",
                   "#!/nonexistent/interp\nexit 0\n"),
          "bad-interpreter xdg-open written");
    r = b.openAttachment(attachPath);
    check(!r.value("ok").toBool()
              && !r.value("error").toString().isEmpty(),
          "unstartable xdg-open -> honest attachment error");

    std::printf(failures ? "\n%d failure(s)\n" : "\nALL PASS\n", failures);
    return failures ? 1 : 0;
}
