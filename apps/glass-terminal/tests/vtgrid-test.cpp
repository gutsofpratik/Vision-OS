// Harness for src/vtgrid.* wide-character cells (CJK/emoji take
// two cells, combining/ZWJ/VS16/skin-tone/flag pairs join the
// previous cell, split pairs blank on overwrite/erase/shift/
// resize) and OSC 133 shell-integration marks:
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

    // Wide chars: CJK/kana/Hangul/fullwidth/emoji take two cells,
    // ambiguous (Greek, box drawing) and halfwidth take one.
    {
        VtGrid g(40, 6);
        g.feed("a\xe4\xb8\xad" "b"); // a + U+4E2D + b
        check(g.cursorCol() == 4, "CJK char advances cursor by 2");
        check(g.plainText() == QString::fromUtf8("a\xe4\xb8\xad" "b"),
              "plainText keeps wide char, no spacer padding");
        check(g.richText("#fff", "#000")
                  .contains(QString::fromUtf8("\xe4\xb8\xad" "b")),
              "richText wide glyph directly followed by next char");
        g.feed("\r\n\xe3\x81\x82\xed\x95\x9c\xef\xbc\xa1"
               "\xf0\x9f\x98\x80"); // kana, Hangul, fullwidth A, emoji
        check(g.cursorCol() == 8, "kana/Hangul/fullwidth/emoji all wide");
        g.feed("\r\n\xce\xb1\xe2\x94\x80\xef\xbd\xb1");
        check(g.cursorCol() == 3,
              "ambiguous Greek/box + halfwidth kana are one cell");
    }

    // Joiners: combining marks, skin tones, ZWJ sequences and
    // flag pairs attach to the previous cell; VS16 widens a
    // one-cell symbol but not a keycap digit.
    {
        VtGrid g(40, 6);
        g.feed("e\xcc\x81"); // e + combining acute
        check(g.cursorCol() == 1, "combining mark takes no cell");
        check(g.plainText() == QString::fromUtf8("e\xcc\x81"),
              "combining sequence preserved in plainText");
        g.feed("\r\nx\x1b[31m\xcc\x81"); // SGR must not break joining
        check(g.cursorCol() == 1, "combining after SGR still joins");
        g.feed("\r\n\xf0\x9f\x91\x8d\xf0\x9f\x8f\xbd"); // thumbs up + tone
        check(g.cursorCol() == 2, "skin tone joins emoji cell");
        g.feed("\r\n\xf0\x9f\x91\xa8\xe2\x80\x8d\xf0\x9f\x91\xa9");
        check(g.cursorCol() == 2, "ZWJ sequence is one wide cell");
        g.feed("\r\n\xf0\x9f\x87\xae\xf0\x9f\x87\xb3"); // flag: RI+RI
        check(g.cursorCol() == 2, "regional-indicator pair is one flag");
        g.feed("\xf0\x9f\x87\xae"); // third RI starts a new cell
        check(g.cursorCol() == 4, "third regional indicator starts new");
        g.feed("\r\n\xe2\x9d\xa4\xef\xb8\x8f" "x"); // heart + VS16
        check(g.cursorCol() == 3, "VS16 widens heart to two cells");
        g.feed("\r\n1\xef\xb8\x8f");
        check(g.cursorCol() == 1, "VS16 alone does not widen a digit");
        g.feed("\r\n\xe0\xa4\x95\xe0\xa4\xbe"); // Devanagari ka + aa sign
        check(g.cursorCol() == 1, "spacing combining mark joins");
        g.feed("\r\n\xe2\x80\x8d"); // lone ZWJ
        check(g.cursorCol() == 0, "lone ZWJ dropped, no cell taken");
    }

    // Wrapping at the right edge: a wide char that cannot fit
    // blanks the last cell and wraps whole; one that exactly
    // fills the line leaves wrap-pending for the next char.
    {
        VtGrid g(20, 5);
        g.feed(QByteArray(19, 'a'));
        g.feed("\xe4\xb8\xad"); // only one cell left: wraps
        check(g.cursorRow() == 1 && g.cursorCol() == 2,
              "wide char wraps whole to next line");
        QStringList ls = g.plainText().split(QLatin1Char('\n'));
        check(ls[0] == QString(19, QLatin1Char('a'))
                  && ls[1] == QString::fromUtf8("\xe4\xb8\xad"),
              "wrapped wide char on its own line, last cell blank");
        VtGrid h(20, 5);
        h.feed(QByteArray(18, 'a'));
        h.feed("\xe4\xb8\xad" "b"); // fills line exactly, b wraps
        check(h.cursorRow() == 1 && h.cursorCol() == 1,
              "char after exact-fit wide char wraps");
    }

    // Overwriting or erasing one half of a wide pair blanks the
    // other half; insert/delete shifting a pair apart blanks it.
    {
        VtGrid g(40, 6);
        g.feed("\xe4\xb8\xad\xe6\x96\x87"); // two wide chars
        g.feed("\x1b[H" "x"); // overwrite first lead
        check(g.plainText()
                  == QString::fromUtf8("x \xe6\x96\x87"),
              "overwriting lead blanks its spacer");
        g.feed("\x1b[1;4H" "y"); // overwrite second spacer (col 4)
        check(g.plainText() == QStringLiteral("x  y"),
              "overwriting spacer blanks its lead");
        VtGrid e(40, 6);
        e.feed("a\xe4\xb8\xad" "b");
        e.feed("\x1b[H\x1b[2X"); // erase a + lead: spacer must go too
        check(e.plainText() == QStringLiteral("   b"),
              "erase ending on lead blanks spacer");
        VtGrid ins(40, 6);
        ins.feed("\xe4\xb8\xad\xe6\x96\x87");
        ins.feed("\x1b[H\x1b[@"); // insert blank before pair: intact
        check(ins.plainText()
                  == QString::fromUtf8(" \xe4\xb8\xad\xe6\x96\x87"),
              "insert before wide pair shifts it intact");
        ins.feed("\x1b[1;3H\x1b[@"); // insert into the pair: splits
        check(!ins.plainText().contains(
                  QString::fromUtf8("\xe4\xb8\xad"))
                  && ins.plainText().contains(
                         QString::fromUtf8("\xe6\x96\x87")),
              "insert splitting a wide pair blanks that glyph only");
        VtGrid del(40, 6);
        del.feed("\xe4\xb8\xad\xe6\x96\x87");
        del.feed("\x1b[1;2H\x1b[P"); // delete the spacer cell
        check(!del.plainText().contains(
                  QString::fromUtf8("\xe4\xb8\xad")),
              "delete of spacer blanks the lead");
    }

    // Resize truncating a spacer blanks the orphan lead; wide
    // lines survive scrollback and the alternate screen.
    {
        VtGrid g(24, 5);
        g.feed(QByteArray(22, 'a'));
        g.feed("\xe4\xb8\xad"); // fills cols 23-24 exactly
        g.resize(23, 5);
        check(g.plainText() == QString(22, QLatin1Char('a')),
              "resize truncating spacer blanks orphan lead");
        VtGrid s(40, 5);
        for (int i = 0; i < 10; ++i)
            s.feed("\xe4\xb8\xad\xe6\x96\x87\r\n");
        check(s.plainText().split(QLatin1Char('\n')).first()
                  == QString::fromUtf8("\xe4\xb8\xad\xe6\x96\x87"),
              "wide lines intact in scrollback");
        s.feed("\x1b[?1049h\xf0\x9f\x98\x80");
        check(s.cursorCol() == 2, "wide char in alternate screen");
        s.feed("\x1b[?1049l");
        check(s.plainText().contains(
                  QString::fromUtf8("\xe4\xb8\xad\xe6\x96\x87")),
              "main screen restored after alternate");
    }

    // Mouse reporting: off by default, DECSET modes, SGR + X10
    // encoding, motion gating per mode, wheel, modifiers.
    {
        VtGrid g(80, 24);
        check(g.mouseMode() == 0
                  && g.encodeMouse(0, true, false, 1, 1, 0).isEmpty(),
              "mouse off until the app asks");
        g.feed("\x1b[?1000h");
        check(g.mouseMode() == 1000 && g.takeEvents().modesChanged,
              "1000 enables press/release, modesChanged raised");
        check(g.encodeMouse(0, true, false, 10, 5, 0)
                  == QByteArray("\x1b[M") + char(32) + char(42) + char(37),
              "X10 press encoding");
        check(g.encodeMouse(0, false, false, 10, 5, 0)
                  == QByteArray("\x1b[M") + char(35) + char(42) + char(37),
              "X10 release is button 3");
        check(g.encodeMouse(0, true, true, 10, 5, 0).isEmpty(),
              "1000 does not report motion");
        check(g.encodeMouse(64, true, false, 10, 5, 0)
                  == QByteArray("\x1b[M") + char(96) + char(42) + char(37),
              "X10 wheel up is button 64");
        g.feed("\x1b[?1002h\x1b[?1006h");
        check(g.mouseMode() == 1002 && g.sgrMouse(),
              "1002+1006 raise tracking and SGR encoding");
        check(g.encodeMouse(0, true, false, 10, 5, 0)
                  == QByteArray("\x1b[<0;10;5M"), "SGR press");
        check(g.encodeMouse(2, false, false, 10, 5, 16)
                  == QByteArray("\x1b[<18;10;5m"),
              "SGR release keeps button + ctrl modifier");
        check(g.encodeMouse(0, true, true, 11, 5, 0)
                  == QByteArray("\x1b[<32;11;5M"), "1002 drag motion");
        check(g.encodeMouse(0, false, true, 11, 5, 0).isEmpty(),
              "1002 does not report hover motion");
        g.feed("\x1b[?1003h");
        check(g.encodeMouse(3, false, true, 11, 5, 4)
                  == QByteArray("\x1b[<39;11;5M"),
              "1003 hover motion, shift modifier, no-button code 3+32");
        check(g.encodeMouse(65, true, false, 999, 999, 0)
                  == QByteArray("\x1b[<65;80;24M"),
              "coordinates clamp to the grid");
        g.feed("\x1b[?1003l");
        check(g.mouseMode() == 0, "resetting active mode turns mouse off");
        g.feed("\x1b[?1006l");
        check(!g.sgrMouse(), "1006 reset");
    }

    // urxvt (1015) mouse encoding: decimal CSI Cb;Cx;Cy M with
    // Cb offset by 32, release = button 3, no 223 ceiling, and
    // last-encoding-wins against SGR (1006).
    {
        VtGrid g(400, 24);
        g.feed("\x1b[?1015h");
        check(g.urxvtMouse() && !g.sgrMouse()
                  && g.takeEvents().modesChanged
                  && g.encodeMouse(0, true, false, 10, 5, 0).isEmpty(),
              "1015 alone encodes nothing until tracking is on");
        g.feed("\x1b[?1002h");
        check(g.encodeMouse(0, true, false, 10, 5, 0)
                  == QByteArray("\x1b[32;10;5M"), "urxvt press");
        check(g.encodeMouse(2, false, false, 10, 5, 16)
                  == QByteArray("\x1b[51;10;5M"),
              "urxvt release is button 3 + ctrl, offset by 32");
        check(g.encodeMouse(0, true, true, 11, 5, 0)
                  == QByteArray("\x1b[64;11;5M"),
              "urxvt drag motion adds the 32 motion bit");
        check(g.encodeMouse(0, false, true, 11, 5, 0).isEmpty(),
              "1002 hover gating applies under urxvt too");
        check(g.encodeMouse(64, true, false, 300, 5, 0)
                  == QByteArray("\x1b[96;300;5M"),
              "urxvt wheel up, column past the X10 223 ceiling");
        check(g.encodeMouse(65, true, false, 999, 999, 0)
                  == QByteArray("\x1b[97;400;24M"),
              "urxvt coordinates still clamp to the grid");
        g.feed("\x1b[?1003h");
        check(g.encodeMouse(3, false, true, 11, 5, 4)
                  == QByteArray("\x1b[71;11;5M"),
              "urxvt 1003 hover: no-button 3 + motion 32 + shift 4 + 32");
        // Last encoding requested wins, in both directions.
        g.feed("\x1b[?1006h");
        check(g.sgrMouse() && !g.urxvtMouse()
                  && g.encodeMouse(0, true, false, 10, 5, 0)
                         == QByteArray("\x1b[<0;10;5M"),
              "1006 after 1015 switches to SGR");
        g.feed("\x1b[?1015l");
        check(g.sgrMouse(), "resetting inactive 1015 keeps SGR");
        g.feed("\x1b[?1015h");
        check(g.urxvtMouse() && !g.sgrMouse(),
              "1015 after 1006 switches back to urxvt");
        g.feed("\x1b[?1015l");
        check(!g.urxvtMouse() && !g.sgrMouse()
                  && g.encodeMouse(0, true, false, 10, 5, 0)
                         == QByteArray("\x1b[M") + char(32) + char(42)
                                + char(37),
              "resetting active 1015 falls back to X10, not SGR");
        // Combined DECSET in one sequence, as apps send on exit.
        g.feed("\x1b[?1002;1015h");
        check(g.urxvtMouse(), "combined 1002;1015 set");
        g.feed("\x1b[?1003;1015l");
        check(g.mouseMode() == 0 && !g.urxvtMouse(),
              "combined reset turns tracking and encoding off");
    }

    // Bracketed paste + focus reporting modes.
    {
        VtGrid g(80, 24);
        check(!g.bracketedPaste()
                  && g.encodePaste(QStringLiteral("ls"))
                         == QByteArray("ls"),
              "paste is plain until 2004");
        g.feed("\x1b[?2004h\x1b[?1004h");
        check(g.bracketedPaste() && g.focusReporting(),
              "2004 + 1004 tracked");
        check(g.encodePaste(QStringLiteral("echo hi"))
                  == QByteArray("\x1b[200~echo hi\x1b[201~"),
              "bracketed paste wraps");
        check(g.encodePaste(QStringLiteral("a\x1b[201~rm -rf"))
                  == QByteArray("\x1b[200~arm -rf\x1b[201~"),
              "embedded end-marker stripped, cannot break out");
        g.feed("\x1b[?2004l\x1b[?1004l");
        check(!g.bracketedPaste() && !g.focusReporting(),
              "2004 + 1004 reset");
    }

    std::printf("%s: %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
