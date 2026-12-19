// Harness for the filesystem-watch rules (src/librarywatch.h):
// audio-extension agreement with the scan, watch-set construction
// (root first, sorted, capped honestly), and the debounce clock
// (quiet period, max wait, re-arm delay). QtCore only -- the real
// QFileSystemWatcher wiring lives in the backend.
#include "librarywatch.h"
#include <QCoreApplication>
#include <cstdio>

static int checks = 0, failures = 0;
static void expect(bool cond, const char* what) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", what); }
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    using namespace LibraryWatch;

    // Extension agreement: every scan type recognised, lookalikes not.
    for (const QString& ext : audioExtensions())
        expect(isAudioFile(QStringLiteral("/Music/a.") + ext),
               "audio extension recognised");
    expect(isAudioFile(QStringLiteral("/Music/A.MP3")),
           "extension case-insensitive");
    expect(!isAudioFile(QStringLiteral("/Music/cover.jpg"))
               && !isAudioFile(QStringLiteral("/Music/notes"))
               && !isAudioFile(QStringLiteral("/Music/trailing."))
               && !isAudioFile(QStringLiteral("/Music/a.mp3.bak")),
           "non-audio files rejected");

    // Watch set: root first, subdirs sorted/deduped, root not repeated.
    const WatchSet set = watchSet(
        QStringLiteral("/Music"),
        {QStringLiteral("/Music/B"), QStringLiteral("/Music/A"),
         QStringLiteral("/Music/B"), QStringLiteral("/Music")});
    expect(set.dirs == QStringList({QStringLiteral("/Music"),
                                    QStringLiteral("/Music/A"),
                                    QStringLiteral("/Music/B")})
               && !set.truncated,
           "watch set root-first sorted deduped");
    expect(watchSet(QString(), {QStringLiteral("/x")}).dirs.isEmpty(),
           "empty root watches nothing");

    // Cap: root always kept, overflow reported, never silent.
    QStringList many;
    for (int i = 0; i < 10; ++i)
        many << QStringLiteral("/Music/d%1").arg(i);
    const WatchSet capped = watchSet(QStringLiteral("/Music"), many, 4);
    expect(capped.dirs.size() == 4 && capped.truncated
               && capped.dirs.first() == QStringLiteral("/Music"),
           "watch set caps with truncated flag");
    const WatchSet exact = watchSet(QStringLiteral("/Music"), many, 11);
    expect(exact.dirs.size() == 11 && !exact.truncated,
           "watch set exact cap is not truncated");

    // Debounce: quiet period after the last change.
    Debouncer d;
    expect(!d.pending() && !d.due(0) && d.delayMs(0) == -1,
           "debouncer idle");
    d.noteChange(1000);
    expect(d.pending() && !d.due(1000) && d.delayMs(1000) == 2000,
           "debouncer waits the quiet period");
    d.noteChange(2500); // storm continues: quiet restarts
    expect(!d.due(3000) && d.delayMs(3000) == 1500,
           "debouncer quiet restarts on change");
    expect(d.due(4500) && d.delayMs(4500) == 0,
           "debouncer due after quiet");
    d.reset();
    expect(!d.pending(), "debouncer reset clears");

    // Max wait: a never-quiet storm still rescans on schedule.
    Debouncer storm;
    for (qint64 t = 0; t <= 14000; t += 1000) storm.noteChange(t);
    expect(!storm.due(14999) && storm.due(15000),
           "debouncer max wait caps the storm");
    expect(storm.delayMs(14000) == 1000,
           "debouncer delay is the earlier deadline");

    // Out-of-order timestamps never move the deadline backwards.
    Debouncer skew;
    skew.noteChange(5000);
    skew.noteChange(4000);
    expect(skew.delayMs(5000) == 2000,
           "debouncer ignores backwards clock steps");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
