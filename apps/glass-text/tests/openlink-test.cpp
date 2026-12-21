// Backend harness: markdown-preview link open. The preview's
// onLinkActivated used Qt.openUrlExternally(link), so the
// user's chosen handler (browser/mail/files) inherited
// LD_PRELOAD/BASH_ENV and a shadow-first PATH from Text.
// Doc.openLink now routes through trusted xdg-open detached
// with the scrubbed env (same mimeapps handler choice, batch65
// route); absent/unstartable (xdg-utils is a declared
// dependency) is the honest error, never an env-inheriting
// fallback. Fragment-only links stay a silent no-op, as
// openUrlExternally treated them; schemeless/empty links are
// refused without launching anything.
// Run via tests/run-openlink-test.sh. Harness, NOT VM proof.
#include "backend.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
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
    QGuiApplication::setApplicationName("glass-text-openlink-test");

    // Fake xdg-open under /tmp (canonical harness-fake location)
    // recording argv + the env hooks that must never reach it.
    char tmpl[] = "/tmp/glass-text-openlink-test-XXXXXX";
    const char* made = ::mkdtemp(tmpl);
    if (!made) { std::printf("FAIL mkdtemp\n"); return 1; }
    const QString fakeDir = QString::fromLatin1(made);
    const QString record = fakeDir + "/record.txt";
    const QString fake = fakeDir + "/xdg-open";
    check(writeExe(fake,
        "#!/bin/sh\n"
        "{\n"
        "printf 'args:%s\\n' \"$*\"\n"
        "printf 'PATH=%s\\n' \"$PATH\"\n"
        "printf 'LD_PRELOAD=%s\\n' \"${LD_PRELOAD-}\"\n"
        "printf 'BASH_ENV=%s\\n' \"${BASH_ENV-}\"\n"
        "} > \"" + record.toUtf8() + "\"\n"),
        "fake xdg-open written");

    qputenv("PATH", (fakeDir + ":/usr/bin:/bin").toUtf8());
    qputenv("LD_PRELOAD", "/tmp/evil.so");
    qputenv("BASH_ENV", "/tmp/evil.sh");
    qunsetenv("GLASS_TEXT_TEST_HARNESS");

    TextBackend b;

    // 1. No harness flag: the PATH shadow must NOT run. A real
    // trusted xdg-open may start (ok) or be absent (honest
    // error) -- either way the shadow gets nothing.
    QVariantMap r = b.openLink("https://example.com/page").toMap();
    QThread::msleep(500);
    check(!QFileInfo::exists(record),
          "PATH shadow xdg-open never runs without harness flag");
    check(r.value("ok").toBool()
              || !r.value("error").toString().isEmpty(),
          "trusted tool starts or honest error, no fake ok");

    // 2. Harness flag: the temp fake is the trusted stand-in; it
    // must receive the link with a scrubbed env (trusted PATH,
    // no LD_PRELOAD/BASH_ENV).
    qputenv("GLASS_TEXT_TEST_HARNESS", "1");
    QFile::remove(record);
    r = b.openLink("https://example.com/page").toMap();
    check(r.value("ok").toBool(), "harness fake launch reports ok");
    check(waitForRecord(record), "harness fake actually ran");
    const QString rec = readAll(record);
    check(rec.contains("args:https://example.com/page"),
          "xdg-open received the link");
    check(!rec.contains("PATH=" + fakeDir)
              && rec.contains("PATH=/usr/local/sbin:/usr/local/bin:"
                              "/usr/sbin:/usr/bin:/sbin:/bin"),
          "link handler PATH is the fixed trusted PATH");
    check(rec.contains("LD_PRELOAD=\n") && rec.contains("BASH_ENV=\n"),
          "LD_PRELOAD/BASH_ENV stripped from link handler env");

    // 3. Fragment-only link: silent no-op (ok, nothing launched),
    // as openUrlExternally treated in-document anchors.
    QFile::remove(record);
    r = b.openLink("#heading").toMap();
    QThread::msleep(300);
    check(r.value("ok").toBool() && !QFileInfo::exists(record),
          "fragment link is a no-op, nothing launched");

    // 4. Schemeless / empty links: honest refusal, no launch
    // (a leading-dash string must never reach xdg-open as argv).
    r = b.openLink("example.com").toMap();
    check(!r.value("ok").toBool()
              && !r.value("error").toString().isEmpty()
              && !QFileInfo::exists(record),
          "schemeless link refused, nothing launched");
    r = b.openLink("").toMap();
    check(!r.value("ok").toBool()
              && !QFileInfo::exists(record),
          "empty link refused, nothing launched");
    r = b.openLink("--help").toMap();
    check(!r.value("ok").toBool()
              && !QFileInfo::exists(record),
          "dash link refused, nothing launched");

    // 5. Unstartable tool (bad interpreter): honest error,
    // never ok, never an env-inheriting fallback.
    check(writeExe(fake, "#!/nonexistent/interp\nexit 0\n"),
          "bad-interpreter fake written");
    r = b.openLink("https://example.com/page").toMap();
    check(!r.value("ok").toBool()
              && !r.value("error").toString().isEmpty(),
          "unstartable xdg-open -> honest error");

    std::printf(failures ? "\n%d failure(s)\n" : "\nALL PASS\n", failures);
    return failures ? 1 : 0;
}
