// Harness for src/vtgrid.* OSC 133 shell-integration marks:
// prompt/command/finish recording, exit codes, line indices staying
// correct as output scrolls into scrollback and as the scrollback
// cap trims, clear/ED3 invalidation, alternate-screen exclusion,
// duplicate-prompt de-dup, and UTF-8 OSC titles (previously mangled
// by a toLatin1() round-trip).
#include "vtgrid.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
static QByteArray esc(const char* body) { // OSC … BEL
    return QByteArray("\x1b]") + body + "\a";
}
static void lines(VtGrid& g, int n, const char* text = "out") {
    for (int i = 0; i < n; ++i) g.feed(QByteArray(text) + "\r\n");
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // Basic A/C/D cycle with exit code, split across feed() chunks.
    {
        VtGrid g(40, 6);
        g.feed(esc("133;A"));
        g.feed("$ false\r\n");
        g.feed(esc("133;C"));
        lines(g, 2);
        g.feed(esc("133;D;1"));
        g.feed(esc("133;A"));
        g.feed("$ ");
        auto marks = g.promptMarks();
        check(marks.size() == 2, "two prompts recorded");
        check(marks[0].line == 0, "first prompt on line 0");
        check(marks[0].commandLine == 1, "command output starts line 1");
        check(marks[0].finished && marks[0].exitCode == 1,
              "exit code 1 recorded");
        check(marks[1].line == 3 && !marks[1].finished
                  && marks[1].exitCode == -1,
              "second prompt open, no exit yet");
        check(g.takeEvents().marksChanged, "marksChanged raised");
        check(!g.takeEvents().marksChanged, "marksChanged drains");
        // plainText line at the mark really is the prompt.
        check(g.plainText().split(QLatin1Char('\n'))[0]
                  == QStringLiteral("$ false"),
              "mark line indexes plainText");
    }

    // D without a status, kitty-style extra fields, B is a no-op.
    {
        VtGrid g(40, 6);
        g.feed(esc("133;A;aid=42;cl=m"));
        g.feed("$ true\r\n");
        g.feed(esc("133;B"));
        g.feed(esc("133;C"));
        g.feed(esc("133;D"));
        auto marks = g.promptMarks();
        check(marks.size() == 1 && marks[0].finished
                  && marks[0].exitCode == -1,
              "D without status: finished, exit unknown");
    }

    // C without A (partial integration) still creates a mark;
    // D with no mark at all is ignored, not a crash.
    {
        VtGrid g(40, 6);
        g.feed(esc("133;D;0"));
        check(g.promptMarks().isEmpty(), "orphan D ignored");
        g.feed("output\r\n");
        g.feed(esc("133;C"));
        auto marks = g.promptMarks();
        check(marks.size() == 1 && marks[0].line == 1
                  && marks[0].commandLine == 1,
              "C without A creates its mark");
    }

    // Redrawn prompt: A again on the same line replaces, not stacks.
    {
        VtGrid g(40, 6);
        g.feed(esc("133;A"));
        g.feed("$ partial");
        g.feed("\r\x1b[K"); // redraw
        g.feed(esc("133;A"));
        g.feed("$ ");
        check(g.promptMarks().size() == 1,
              "same-line prompt redraw de-duplicated");
    }

    // Scrolling: mark indices stay glued to their prompt line as
    // output pushes it into scrollback.
    {
        VtGrid g(40, 5);
        g.feed(esc("133;A"));
        g.feed("$ ls\r\n");
        g.feed(esc("133;C"));
        lines(g, 20); // prompt scrolls well into scrollback
        g.feed(esc("133;D;0"));
        g.feed(esc("133;A"));
        g.feed("$ ");
        auto marks = g.promptMarks();
        check(marks.size() == 2, "marks survive scrolling");
        const QStringList text = g.plainText().split(QLatin1Char('\n'));
        check(marks[0].line >= 0 && marks[0].line < text.size()
                  && text[marks[0].line] == QStringLiteral("$ ls"),
              "scrolled mark still points at its prompt");
        check(marks[1].line == text.size() - 1,
              "newest prompt is the last line");
        check(marks[0].exitCode == 0 && marks[0].finished,
              "exit 0 after long output");
    }

    // Scrollback cap (2000): old marks drop, survivors shift, and
    // the shift is signalled so the UI re-reads them.
    {
        VtGrid g(40, 5);
        g.feed(esc("133;A"));
        g.feed("$ old\r\n");
        g.feed(esc("133;D;0"));
        lines(g, 2100);
        g.takeEvents();
        g.feed(esc("133;A"));
        g.feed("$ new");
        auto marks = g.promptMarks();
        check(marks.size() == 1, "trimmed mark dropped");
        const QStringList text = g.plainText().split(QLatin1Char('\n'));
        check(text[marks[0].line] == QStringLiteral("$ new"),
              "surviving mark index correct after trim");
        check(g.scrollbackLines() == 2000, "scrollback cap holds");
    }

    // Alternate screen: a full-screen app's OSC 133 is not a prompt.
    {
        VtGrid g(40, 6);
        g.feed(esc("133;A"));
        g.feed("$ vim\r\n");
        g.feed("\x1b[?1049h"); // enter alt screen
        g.feed(esc("133;A"));
        g.feed("editor");
        g.feed("\x1b[?1049l"); // leave
        check(g.promptMarks().size() == 1,
              "alt-screen marks ignored");
    }

    // clear() and ED3 invalidate marks; ED3 keeps screen marks.
    {
        VtGrid g(40, 5);
        g.feed(esc("133;A"));
        g.feed("$ a\r\n");
        lines(g, 10);
        g.feed(esc("133;A"));
        g.feed("$ b");
        check(g.promptMarks().size() == 2, "pre-clear marks present");
        g.feed("\x1b[3J"); // clear scrollback (+screen, existing)
        auto marks = g.promptMarks();
        check(marks.size() <= 1, "ED3 drops scrollback marks");
        g.clear();
        check(g.promptMarks().isEmpty(), "clear drops all marks");
        check(g.takeEvents().marksChanged, "clear signals marks");
        // Grid still usable afterwards, indices restart at screen.
        g.feed(esc("133;A"));
        g.feed("$ c");
        marks = g.promptMarks();
        check(marks.size() == 1 && marks[0].line == 0,
              "marks restart cleanly after clear");
    }

    // Mark cap: a long session keeps the newest 500.
    {
        VtGrid g(40, 5);
        for (int i = 0; i < 600; ++i) {
            g.feed(esc("133;A"));
            g.feed("$ x\r\n");
            g.feed(esc("133;D;0"));
        }
        auto marks = g.promptMarks();
        check(marks.size() == 500, "mark list capped at 500");
        check(marks.last().finished && marks.last().exitCode == 0,
              "newest mark kept under cap");
    }

    // UTF-8 OSC title survives (was toLatin1-mangled), OSC 7 too.
    {
        VtGrid g(40, 6);
        g.feed(QByteArray("\x1b]2;caf\xc3\xa9 \xe2\x80\x94 \xe2\x82\xb9\a"));
        auto ev = g.takeEvents();
        check(ev.titles.size() == 1
                  && ev.titles[0] == QString::fromUtf8("caf\xc3\xa9 \xe2\x80\x94 \xe2\x82\xb9"),
              "UTF-8 OSC title preserved");
        // ST-terminated OSC 133 also parses.
        g.feed(QByteArray("\x1b]133;A\x1b\\"));
        g.feed("$ ");
        check(g.promptMarks().size() == 1, "ST-terminated mark parses");
    }

    std::printf("%s: %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
