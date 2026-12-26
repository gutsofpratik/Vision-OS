// Backend batch673: Stickies persist-per-keystroke (testing564
// F11, handed to backend lane by frontend567). Editor
// onTextChanged -> updateText -> persist() rewrote the whole
// stickies.json on every character, and unknown-id
// update/cycle/remove also rewrote the store (clobbering any
// external change with stale in-memory state). Text edits must
// debounce (~300 ms) with a flush on structural ops and on
// destruction (no lost last keystrokes on quit), and unknown
// ids must not touch the file at all.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QStandardPaths>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    std::fflush(stdout);
    if (!ok) ++failures;
}
static QString storePath() {
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/stickies.json");
}
static void seed(const QByteArray& bytes) {
    QFile::remove(storePath());
    QFile f(storePath());
    if (f.open(QIODevice::WriteOnly)) { f.write(bytes); f.close(); }
}
static QByteArray readStore() {
    QFile f(storePath());
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static void spinMs(int ms) {
    QElapsedTimer t; t.start();
    while (t.elapsed() < ms)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-stickies"));

    seed("[{\"id\":\"s1\",\"text\":\"old\",\"colour\":\"#ffd60a\"}]");
    {
        StickiesBackend b;
        check(b.stickies().size() == 1, "seed loads");
        // Three keystrokes: memory updates, file not yet rewritten.
        b.updateText(QStringLiteral("s1"), QStringLiteral("o"));
        b.updateText(QStringLiteral("s1"), QStringLiteral("ol"));
        b.updateText(QStringLiteral("s1"), QStringLiteral("new text"));
        check(b.stickies()[0].toMap().value("text") == "new text",
              "in-memory text updates at once");
        check(readStore().contains("\"old\"")
                  && !readStore().contains("new text"),
              "keystrokes do not rewrite stickies.json immediately");
        spinMs(600);
        check(readStore().contains("new text"),
              "debounced persist lands after the pause");

        // Unknown ids never touch the file: plant a sentinel
        // externally, stale in-memory state must not clobber it.
        seed("[{\"id\":\"ext\",\"text\":\"external\",\"colour\":\"#64d2ff\"}]");
        b.updateText(QStringLiteral("nope"), QStringLiteral("ghost"));
        b.cycleColour(QStringLiteral("nope"));
        b.removeSticky(QStringLiteral("nope"));
        spinMs(600);
        check(readStore().contains("external"),
              "unknown-id update/cycle/remove leave store untouched");

        // Structural op flushes a pending text edit immediately.
        b.updateText(QStringLiteral("s1"), QStringLiteral("pending"));
        b.cycleColour(QStringLiteral("s1"));
        check(readStore().contains("pending"),
              "cycleColour flushes pending text edit at once");
    }
    // Destruction flushes: quit inside the debounce window
    // must not lose the last keystrokes.
    seed("[{\"id\":\"s1\",\"text\":\"old\",\"colour\":\"#ffd60a\"}]");
    {
        StickiesBackend b;
        b.updateText(QStringLiteral("s1"), QStringLiteral("last words"));
    }
    check(readStore().contains("last words"),
          "destruction flushes pending text edit");

    std::printf(failures ? "%d failure(s)\n" : "all pass\n", failures);
    return failures ? 1 : 0;
}
