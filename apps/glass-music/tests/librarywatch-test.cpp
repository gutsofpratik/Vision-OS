// Harness for the filesystem-watch rules (src/librarywatch.h),
// incl. batch443 clock-step / bounded-walk regressions:
// audio-extension agreement with the scan, directory watch-set
// construction (root first, sorted, capped honestly), per-file
// watch set for in-place retags (audio only, sorted, capped
// honestly), and the debounce clock (quiet period, max wait,
// re-arm delay). QtCore only -- the real QFileSystemWatcher
// wiring lives in the backend.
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

    // File watch set: audio only, sorted, deduped, so an in-place
    // retag of a covered track is seen without a manual Rescan.
    const FileWatchSet files = fileWatchSet(
        {QStringLiteral("/Music/B/b.flac"),
         QStringLiteral("/Music/A/a.mp3"),
         QStringLiteral("/Music/A/a.mp3"),
         QStringLiteral("/Music/A/cover.jpg"),
         QStringLiteral("/Music/A/a.lrc"),
         QStringLiteral("/Music/C/c.OPUS")});
    expect(files.files == QStringList({QStringLiteral("/Music/A/a.mp3"),
                                       QStringLiteral("/Music/B/b.flac"),
                                       QStringLiteral("/Music/C/c.OPUS")})
               && !files.truncated,
           "file watch set audio-only sorted deduped");
    expect(fileWatchSet({}).files.isEmpty()
               && !fileWatchSet({}).truncated,
           "file watch set empty library watches nothing");

    // File cap: stable sorted prefix kept, overflow reported --
    // beyond the cap an in-place retag still needs Rescan, and
    // the UI is told via truncated instead of guessing.
    QStringList manyFiles;
    for (int i = 0; i < 10; ++i)
        manyFiles << QStringLiteral("/Music/t%1.mp3").arg(i);
    const FileWatchSet cappedFiles = fileWatchSet(manyFiles, 4);
    expect(cappedFiles.files.size() == 4 && cappedFiles.truncated
               && cappedFiles.files.first()
                      == QStringLiteral("/Music/t0.mp3"),
           "file watch set caps with truncated flag");
    const FileWatchSet exactFiles = fileWatchSet(manyFiles, 10);
    expect(exactFiles.files.size() == 10 && !exactFiles.truncated,
           "file watch set exact cap is not truncated");
    const FileWatchSet zeroFiles = fileWatchSet(manyFiles, 0);
    expect(zeroFiles.files.isEmpty() && zeroFiles.truncated,
           "file watch set zero cap truncates honestly");
    expect(fileWatchSet(manyFiles, -3).files.isEmpty(),
           "file watch set negative cap watches nothing");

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

    // batch443: a wall-clock step backwards after a change must
    // not stall the rescan for the size of the step (the backend
    // fed epoch ms and cast the delay to int for QTimer: a 1 h
    // step armed a 1 h timer, a >24.8 d step overflowed int).
    // Timestamps that go backwards are untrustworthy: due now,
    // delay 0, never a delay past the quiet/max-wait bounds.
    Debouncer stepped;
    stepped.noteChange(100000000);
    expect(stepped.due(100000000 - 3600000)
               && stepped.delayMs(100000000 - 3600000) == 0,
           "debouncer clock step back is due, not stalled");
    Debouncer steppedStorm;
    steppedStorm.noteChange(0);
    steppedStorm.noteChange(10000);
    expect(steppedStorm.due(5000)
               && steppedStorm.delayMs(5000) == 0,
           "debouncer now before last change is due");
    // Negative timestamps (monotonic epoch before the sentinel)
    // are real changes, not "nothing pending".
    Debouncer negative;
    negative.noteChange(-5000);
    expect(negative.pending() && !negative.due(-5000)
               && negative.delayMs(-5000) == 2000
               && negative.due(-3000),
           "debouncer negative timestamp still pending");
    // Extreme timestamps must not overflow the deadline maths.
    Debouncer extreme;
    extreme.noteChange(qint64(9223372036854775807LL) - 1000);
    expect(!extreme.due(qint64(9223372036854775807LL) - 1000)
               && extreme.delayMs(
                      qint64(9223372036854775807LL) - 1000)
                      == 2000,
           "debouncer extreme timestamp delay bounded");
    // The subdir walk feeding watchSet is bounded: the backend
    // stops collecting at kMaxScannedSubdirs instead of
    // materialising every directory in a huge tree on the GUI
    // thread, and a full collection still reports truncated.
    expect(kMaxScannedSubdirs > kMaxWatchedDirs,
           "subdir scan bound above watch cap");
    QStringList scanned;
    for (int i = 0; i < kMaxScannedSubdirs; ++i)
        scanned << QStringLiteral("/Music/s%1").arg(i);
    const WatchSet bounded = watchSet(QStringLiteral("/Music"),
                                      scanned);
    expect(bounded.dirs.size() == kMaxWatchedDirs
               && bounded.truncated,
           "bounded subdir scan still truncates honestly");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
