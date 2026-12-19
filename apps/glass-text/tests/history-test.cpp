// Harness for src/history.h per-tab undo/redo: typing-burst
// grouping, forced steps (Replace All), redo clearing on new
// edits, breakGroup, the 100-step cap, and independence between
// tabs (two History objects, as the backend keys them by tab id).
#include "history.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
using texthistory::History;
using texthistory::Snapshot;

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // Typing burst groups into one step; a pause starts another.
    {
        History h;
        check(h.record({QStringLiteral(""), 0}, 1000, false),
              "first edit pushes a step");
        check(!h.record({QStringLiteral("h"), 1}, 1200, false),
              "burst edit groups, no new step");
        check(!h.record({QStringLiteral("he"), 2}, 1800, false),
              "burst continues inside the window");
        check(h.undoDepth() == 1, "one step for the burst");
        check(h.record({QStringLiteral("hello"), 5}, 3000, false),
              "edit after a pause pushes a new step");
        auto s = h.undo({QStringLiteral("hello!"), 6});
        check(s && s->text == QStringLiteral("hello") && s->cursor == 5,
              "undo returns pre-pause state + cursor");
        s = h.undo({QStringLiteral("hello"), 5});
        check(s && s->text.isEmpty(), "second undo reaches the start");
        check(!h.canUndo() && !h.undo({QString(), 0}),
              "undo at the start is a no-op");
        s = h.redo({QString(), 0});
        check(s && s->text == QStringLiteral("hello"), "redo replays");
        check(h.canRedo(), "second redo still available");
    }

    // Forced record (Replace All) is its own step even mid-burst,
    // and one Undo restores the whole pre-replace document.
    {
        History h;
        h.record({QStringLiteral("aaa"), 0}, 1000, false);
        check(h.record({QStringLiteral("aaab"), 4}, 1100, true),
              "forced record breaks the burst");
        auto s = h.undo({QStringLiteral("zzz"), 3});
        check(s && s->text == QStringLiteral("aaab"),
              "one undo restores pre-replace text");
    }

    // A new edit after undo clears redo; identical snapshots and
    // breakGroup behave.
    {
        History h;
        h.record({QStringLiteral("a"), 1}, 1000, false);
        h.undo({QStringLiteral("ab"), 2});
        check(h.canRedo(), "redo available after undo");
        h.record({QStringLiteral("a"), 1}, 5000, false);
        check(!h.canRedo(), "new edit clears redo");
        check(!h.record({QStringLiteral("a"), 1}, 9000, true),
              "identical top snapshot is not re-pushed");
        h.breakGroup();
        check(h.record({QStringLiteral("ax"), 2}, 9100, false),
              "breakGroup forces a fresh step inside the window");
    }

    // Cap: oldest steps drop, depth never exceeds 100.
    {
        History h;
        for (int i = 0; i < 150; ++i)
            h.record({QString::number(i), 0}, i * 2000, false);
        check(h.undoDepth() == History::kMaxSteps, "cap holds at 100");
        auto s = h.undo({QStringLiteral("150"), 0});
        check(s && s->text == QStringLiteral("149"),
              "newest step survives the cap");
    }

    // Tabs are independent; clear() resets one without the other.
    {
        History a, b;
        a.record({QStringLiteral("tab A"), 0}, 1000, false);
        check(a.canUndo() && !b.canUndo(), "history is per-tab");
        a.clear();
        check(!a.canUndo() && !a.canRedo(), "clear resets");
    }

    std::printf("%s: %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
