// Harness for src/vtgrid.* wide-character cells (CJK/emoji take
// two cells, combining/ZWJ/VS16/skin-tone/flag pairs join the
// previous cell, split pairs blank on overwrite/erase/shift/
// resize) and OSC 133 shell-integration marks:
// prompt/command/finish recording, exit codes, line indices staying
// correct as output scrolls into scrollback and as the scrollback
// cap trims, marks staying glued to their text when a scroll
// region shifts lines (IL/DL, SU/SD, line feed / reverse index at
// a region edge; shifted-out prompt lines drop the mark, a
// shifted-out command line becomes unknown, alternate-screen
// shifts never move main-screen marks), clear/ED3 invalidation,
// alternate-screen exclusion, duplicate-prompt de-dup, and UTF-8
// OSC titles (previously mangled by a toLatin1() round-trip).
#include "vtgrid.h"
#include <QCoreApplication>
#include <cstdio>
#include <unistd.h>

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
// One prompt mark per screen row 0..n-1, text "$ r<row>", so a
// region shift can be checked against the text at each mark.
static void promptRows(VtGrid& g, int n) {
    for (int i = 0; i < n; ++i) {
        g.feed(QByteArray("\x1b[") + QByteArray::number(i + 1) + ";1H");
        g.feed(esc("133;A"));
        g.feed(QByteArray("$ r") + QByteArray::number(i));
    }
}
static bool markTextIs(VtGrid& g, int mark, const char* text) {
    const auto marks = g.promptMarks();
    if (mark < 0 || mark >= marks.size()) return false;
    const QStringList ls = g.plainText().split(QLatin1Char('\n'));
    const int line = marks[mark].line;
    return line >= 0 && line < ls.size()
        && ls[line] == QString::fromLatin1(text);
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

    // OSC 7 cwd (security batch646): only a local report may steer
    // the next tab/split shell. Output from ssh/a hostile file can
    // print OSC 7 too; a foreign host must never become the local
    // cwd, and neither may a non-file scheme or a relative path.
    {
        VtGrid g(40, 6);
        g.feed(esc("7;file://evil.example/home/victim/project"));
        check(g.takeEvents().cwds.isEmpty(),
              "batch646 OSC 7 foreign host not taken as local cwd");
        g.feed(esc("7;file:///home/victim/project"));
        auto ev = g.takeEvents();
        check(ev.cwds.size() == 1
                  && ev.cwds[0] == "/home/victim/project",
              "batch646 OSC 7 empty host accepted");
        g.feed(esc("7;file://localhost/home/victim/project"));
        check(g.takeEvents().cwds.size() == 1,
              "batch646 OSC 7 localhost accepted");
        char host[256] = {};
        if (::gethostname(host, sizeof(host) - 1) == 0 && host[0]) {
            g.feed(QByteArray("\x1b]7;file://") + host
                   + "/home/victim/project\a");
            check(g.takeEvents().cwds.size() == 1,
                  "batch646 OSC 7 local hostname accepted");
        }
        g.feed(esc("7;https://evil.example/home/victim"));
        check(g.takeEvents().cwds.isEmpty(),
              "batch646 OSC 7 non-file scheme rejected");
        g.feed(esc("7;file:relative/path"));
        check(g.takeEvents().cwds.isEmpty(),
              "batch646 OSC 7 relative path rejected");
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

    // Grapheme clusters: Indic conjuncts (consonant + virama +
    // consonant) are one cell, tag-sequence flags join their
    // black flag, and keycap sequences widen to two cells.
    {
        VtGrid g(40, 8);
        g.feed("\xe0\xa4\x95\xe0\xa5\x8d\xe0\xa4\xb7" "x"); // क्षx
        check(g.cursorCol() == 2, "Devanagari conjunct is one cell");
        check(g.plainText()
                  == QString::fromUtf8(
                         "\xe0\xa4\x95\xe0\xa5\x8d\xe0\xa4\xb7" "x"),
              "conjunct preserved in plainText");
        g.feed("\r\n\xe0\xa4\xa4\xe0\xa5\x8d\xe0\xa4\xb0\xe0\xa4\xbf");
        check(g.cursorCol() == 1, "conjunct + matra is one cell"); // त्रि
        g.feed("\r\n\xe0\xa6\x95\xe0\xa7\x8d\xe0\xa6\xb7"
               "\xe0\xb4\x95\xe0\xb5\x8d\xe0\xb4\xb7"); // ক্ষ + ക്ഷ
        check(g.cursorCol() == 2, "Bengali/Malayalam conjuncts join");
        g.feed("\r\n\xe0\xa4\x95\xe0\xa5\x8d" " x"); // क् + space + x
        check(g.cursorCol() == 3, "space after virama keeps its cell");
        g.feed("\r\n\xe0\xa4\x95\xe0\xa5\x8d\xe2\x80\x8c\xe0\xa4\xb7");
        check(g.cursorCol() == 2, "ZWNJ after virama breaks conjunct");
        g.feed("\r\n\xe0\xa4\x95\xe0\xa5\x8d\xe2\x80\x8d\xe0\xa4\xb7");
        check(g.cursorCol() == 1, "ZWJ after virama keeps conjunct");
        g.feed("\r\n1\xef\xb8\x8f\xe2\x83\xa3" "x"); // 1️⃣x
        check(g.cursorCol() == 3, "keycap sequence widens to two");
        g.feed("\r\n#\xe2\x83\xa3");
        check(g.cursorCol() == 2, "hash keycap widens to two");
        g.feed("\r\na\xe2\x83\xa3");
        check(g.cursorCol() == 1, "keycap mark on a letter stays one");
        // England subdivision flag: black flag + tag letters.
        g.feed("\r\n\xf0\x9f\x8f\xb4\xf3\xa0\x81\xa7\xf3\xa0\x81\xa2"
               "\xf3\xa0\x81\xa5\xf3\xa0\x81\xae\xf3\xa0\x81\xa7"
               "\xf3\xa0\x81\xbf" "x");
        check(g.cursorCol() == 3, "tag-sequence flag is one wide cell");
        g.feed("\r\n\xf0\x9f\x91\xa8\xe2\x80\x8d" " x"); // 👨 ZWJ space x
        check(g.cursorCol() == 4, "space after ZWJ keeps its cell");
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
        check(g.plainText() == QString(22, QLatin1Char('a'))
                  + QLatin1Char('\n')
                  + QString::fromUtf8("\xe4\xb8\xad"),
              "resize reflows wide glyph to the next line whole");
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

    // Paste sanitisation (security batch22 P1-2): clipboard
    // controls must never reach the PTY, CR is a line break.
    {
        VtGrid g(80, 24);
        // CR-only paste normalises to LF lines (the QML
        // multi-line warning keys off \r as well as \n).
        check(g.encodePaste(QStringLiteral("echo a\recho b"))
                  == QByteArray("echo a\necho b"),
              "CR-only paste becomes LF lines");
        check(g.encodePaste(QStringLiteral("a\r\nb\rc\n"))
                  == QByteArray("a\nb\nc\n"),
              "CRLF and CR normalise to single LF");
        // ESC neutralised: no escape sequence survives, plain
        // or bracketed; bracket markers removed whole.
        check(g.encodePaste(
                  QStringLiteral("a\x1b[31mred\x1b]8;;http://x\x07link"))
                  == QByteArray("a[31mred]8;;http://xlink"),
              "ESC/BEL stripped from plain paste");
        g.feed("\x1b[?2004h");
        check(g.encodePaste(QStringLiteral("x\x1b[200~y\x1b[201~z"))
                  == QByteArray("\x1b[200~xyz\x1b[201~"),
              "embedded start/end markers stripped whole");
        check(g.encodePaste(QStringLiteral("a\x1b[31mb"))
                  == QByteArray("\x1b[200~a[31mb\x1b[201~"),
              "ESC stripped inside bracketed paste");
        g.feed("\x1b[?2004l");
        // Other C0/C1 controls and DEL go; tab/newline stay.
        check(g.encodePaste(
                  QStringLiteral("a\tb\nc\u0000\u0003\u007f\u0085\u009bd"))
                  == QByteArray("a\tb\ncd"),
              "C0/C1/DEL stripped, tab and newline kept");
        // Normal paste is byte-identical, Unicode included.
        check(g.encodePaste(QStringLiteral("echo 'hi there'\t# ok\n"))
                  == QByteArray("echo 'hi there'\t# ok\n"),
              "normal paste unaffected");
        check(g.encodePaste(QString::fromUtf8("héllo → ✓"))
                  == QByteArray::fromRawData(
                         "héllo → ✓",
                         int(sizeof("héllo → ✓") - 1)),
              "unicode paste unaffected");
    }

    // Scroll-region shifts: IL pushes marks inside the region
    // down (prompt + command line together), a mark shifted out
    // of the region bottom is dropped, marks above the region
    // stay; DL pulls the survivors back up.
    {
        VtGrid g(40, 6);
        g.feed(esc("133;A")); g.feed("$ one\r\n");
        g.feed(esc("133;C")); g.feed("out1\r\n");
        g.feed(esc("133;D;0"));
        g.feed(esc("133;A")); g.feed("$ two\r\n");
        g.feed(esc("133;C")); g.feed("out2\r\n");
        g.feed(esc("133;D;0"));
        g.feed(esc("133;A")); g.feed("$ three");
        // Rows: 0 $one, 1 out1, 2 $two, 3 out2, 4 $three.
        g.feed("\x1b[3;5r"); // region rows 3-5 (top 2, bottom 4)
        g.takeEvents();
        g.feed("\x1b[3;1H\x1b[L"); // IL at region top
        auto marks = g.promptMarks();
        check(marks.size() == 2, "IL drops mark shifted out of region");
        check(marks[0].line == 0 && marks[0].commandLine == 1,
              "IL leaves above-region mark alone");
        check(marks[1].line == 3 && marks[1].commandLine == 4
                  && markTextIs(g, 1, "$ two"),
              "IL moves prompt+command marks down with their text");
        check(g.takeEvents().marksChanged, "IL shift signals marks");
        g.feed("\x1b[M"); // DL at the same row: back up
        marks = g.promptMarks();
        check(marks.size() == 2 && marks[1].line == 2
                  && marks[1].commandLine == 3
                  && markTextIs(g, 1, "$ two"),
              "DL moves marks back up with their text");
    }

    // Line feed at a partial region's bottom scrolls the region
    // up: marks inside follow, a command line shifted out of the
    // region top becomes unknown while its prompt (above the
    // region) survives, below-region marks stay.
    {
        VtGrid g(40, 6);
        g.feed(esc("133;A")); g.feed("$ one\r\n");
        g.feed(esc("133;C")); g.feed("out\r\n");
        g.feed(esc("133;D;0"));
        g.feed(esc("133;A")); g.feed("$ two\r\n");
        g.feed(esc("133;C")); g.feed("out2\r\n");
        g.feed(esc("133;D;0"));
        g.feed(esc("133;A")); g.feed("$ below");
        // Rows: 0 $one, 1 out, 2 $two, 3 out2, 4 $below.
        g.feed("\x1b[2;4r"); // region rows 2-4 (top 1, bottom 3)
        g.takeEvents();
        g.feed("\x1b[4;1H\n"); // LF on the region's bottom row
        auto marks = g.promptMarks();
        check(marks.size() == 3, "region LF keeps all prompts");
        check(marks[0].line == 0 && marks[0].commandLine == -1,
              "command line shifted out of region becomes unknown");
        check(marks[1].line == 1 && marks[1].commandLine == 2
                  && markTextIs(g, 1, "$ two"),
              "region LF moves inside marks up with their text");
        check(marks[2].line == 4 && markTextIs(g, 2, "$ below"),
              "region LF leaves below-region mark alone");
        check(g.takeEvents().marksChanged, "region LF signals marks");
    }

    // Reverse index at a partial region's top scrolls the region
    // down: inside marks follow, the region-bottom mark is
    // dropped, above/below marks stay.
    {
        VtGrid g(40, 6);
        promptRows(g, 5); // $ r0..$ r4 on rows 0..4
        g.feed("\x1b[2;4r"); // region rows 2-4 (top 1, bottom 3)
        g.takeEvents();
        g.feed("\x1b[2;1H\x1bM"); // RI on the region's top row
        auto marks = g.promptMarks();
        check(marks.size() == 4, "RI drops region-bottom mark");
        check(marks[0].line == 0 && marks[1].line == 2
                  && marks[2].line == 3 && marks[3].line == 4,
              "RI moves inside marks down, outside marks stay");
        check(markTextIs(g, 1, "$ r1") && markTextIs(g, 2, "$ r2")
                  && markTextIs(g, 3, "$ r4"),
              "RI marks still point at their prompt text");
        check(g.takeEvents().marksChanged, "RI shift signals marks");
    }

    // SU/SD over a partial region, multi-line: SU deletes the
    // region-top marks and pulls the rest up; SD pushes them
    // back down without resurrecting the deleted ones.
    {
        VtGrid g(40, 6);
        promptRows(g, 6);
        g.feed("\x1b[2;5r"); // region rows 2-5 (top 1, bottom 4)
        g.feed("\x1b[2S"); // SU 2
        auto marks = g.promptMarks();
        check(marks.size() == 4 && marks[0].line == 0
                  && marks[1].line == 1 && marks[2].line == 2
                  && marks[3].line == 5,
              "SU 2 drops region-top marks, pulls inside marks up");
        check(markTextIs(g, 1, "$ r3") && markTextIs(g, 3, "$ r5"),
              "SU marks still point at their prompt text");
        g.feed("\x1b[T"); // SD 1
        marks = g.promptMarks();
        check(marks.size() == 4 && marks[1].line == 2
                  && marks[2].line == 3 && marks[3].line == 5
                  && markTextIs(g, 2, "$ r4"),
              "SD pushes inside marks down, outside marks stay");
    }

    // IL/DL with the cursor outside the region are no-ops (marks
    // and the change signal included); multi-line IL/DL inside
    // the region shift by the full count; an over-large IL
    // clamps to the region height and clears its marks.
    {
        VtGrid g(40, 6);
        promptRows(g, 6);
        g.feed("\x1b[2;5r"); // region rows 2-5 (top 1, bottom 4)
        g.takeEvents();
        g.feed("\x1b[1;1H\x1b[L\x1b[M"); // cursor above the region
        auto marks = g.promptMarks();
        check(marks.size() == 6 && marks[5].line == 5
                  && !g.takeEvents().marksChanged,
              "IL/DL outside the region move no marks");
        g.feed("\x1b[3;1H\x1b[2L"); // IL 2 at row 3 (cy 2)
        marks = g.promptMarks();
        check(marks.size() == 4 && marks[2].line == 4
                  && marks[3].line == 5 && markTextIs(g, 2, "$ r2"),
              "IL 2 shifts by two, drops two at region bottom");
        g.feed("\x1b[2M"); // DL 2 at the same row
        marks = g.promptMarks();
        check(marks.size() == 4 && marks[2].line == 2
                  && markTextIs(g, 2, "$ r2"),
              "DL 2 shifts back up by two");
        VtGrid h(40, 6);
        promptRows(h, 6);
        h.feed("\x1b[2;4r\x1b[2;1H\x1b[99L"); // IL 99, region height 3
        marks = h.promptMarks();
        check(marks.size() == 3 && marks[0].line == 0
                  && marks[1].line == 4 && marks[2].line == 5,
              "over-large IL clamps, clearing region marks only");
    }

    // A prompt shifted out while its command output survives
    // drops the whole mark (no prompt, no jump target); the
    // neighbouring mark is untouched.
    {
        VtGrid g(40, 6);
        g.feed(esc("133;A")); g.feed("$ keep");
        g.feed("\x1b[2;1H"); g.feed(esc("133;A")); g.feed("$ gone");
        g.feed("\x1b[4;1H"); g.feed(esc("133;C")); g.feed("out");
        g.feed("\x1b[2;4r\x1b[S"); // SU: row 1 out, "out" row 3 -> 2
        auto marks = g.promptMarks();
        check(marks.size() == 1 && markTextIs(g, 0, "$ keep"),
              "prompt shifted out drops mark, command survival aside");
    }

    // Top-anchored regions: full-screen SU sends the top line to
    // scrollback and every mark keeps its plainText index (no
    // spurious change signal); a partial top region grows
    // scrollback, so below-region marks gain the scrolled count
    // while region/scrollback marks keep their index. Full-screen
    // RI pushes marks down and drops the bottom one.
    {
        VtGrid g(40, 5);
        promptRows(g, 5);
        g.takeEvents();
        g.feed("\x1b[S"); // SU, full screen
        auto marks = g.promptMarks();
        check(g.scrollbackLines() == 1 && marks.size() == 5
                  && marks[0].line == 0 && marks[4].line == 4
                  && markTextIs(g, 0, "$ r0")
                  && markTextIs(g, 4, "$ r4"),
              "full-screen SU keeps mark indices via scrollback");
        check(!g.takeEvents().marksChanged,
              "full-screen SU raises no spurious marks signal");
        VtGrid p(40, 6);
        promptRows(p, 6);
        p.feed("\x1b[1;3r"); // region rows 1-3 (top 0, bottom 2)
        p.takeEvents();
        p.feed("\x1b[S");
        marks = p.promptMarks();
        check(marks.size() == 6 && marks[0].line == 0
                  && marks[1].line == 1 && marks[2].line == 2
                  && marks[3].line == 4 && marks[5].line == 6,
              "top-region SU: below-region marks gain scrolled count");
        check(markTextIs(p, 3, "$ r3") && markTextIs(p, 5, "$ r5"),
              "top-region SU marks still point at their text");
        check(p.takeEvents().marksChanged,
              "top-region SU signals the below-region shift");
        VtGrid ri(40, 5);
        promptRows(ri, 5);
        ri.feed("\x1b[H\x1bM"); // RI at the very top
        marks = ri.promptMarks();
        check(marks.size() == 4 && marks[0].line == 1
                  && marks[3].line == 4 && markTextIs(ri, 0, "$ r0"),
              "full-screen RI pushes marks down, drops bottom mark");
    }

    // Region shifts with scrollback already present: the ever-
    // coordinate base is non-zero, scrollback marks stay, screen
    // marks inside the region follow their text.
    {
        VtGrid g(40, 5);
        g.feed(esc("133;A")); g.feed("$ old\r\n");
        g.feed(esc("133;C"));
        lines(g, 10); // $ old scrolls into scrollback
        g.feed("\x1b[1;1H"); g.feed(esc("133;A")); g.feed("$ a");
        g.feed("\x1b[3;1H"); g.feed(esc("133;A")); g.feed("$ b");
        g.feed("\x1b[5;1H"); g.feed(esc("133;A")); g.feed("$ c");
        g.feed("\x1b[2;4r\x1b[2;1H\x1b[L"); // IL in rows 2-4 region
        auto marks = g.promptMarks();
        check(marks.size() == 4 && marks[0].line == 0
                  && markTextIs(g, 0, "$ old"),
              "scrollback mark unmoved by screen region shift");
        check(marks[2].line == marks[1].line + 3
                  && marks[3].line == marks[1].line + 4
                  && markTextIs(g, 2, "$ b")
                  && markTextIs(g, 3, "$ c"),
              "screen marks shift correctly over a scrollback base");
    }

    // Alternate-screen region shifts (IL/DL/SU/SD/RI) never move
    // main-screen marks; the saved screen comes back intact.
    {
        VtGrid g(40, 6);
        promptRows(g, 3);
        g.takeEvents();
        g.feed("\x1b[?1049h"); // enter alt screen
        g.feed("editor\r\nmore\r\ntext");
        g.feed("\x1b[2;4r\x1b[2;1H\x1b[L\x1b[M\x1b[S\x1b[T\x1bM");
        g.feed("\x1b[?1049l"); // leave
        auto marks = g.promptMarks();
        check(marks.size() == 3 && marks[0].line == 0
                  && marks[2].line == 2 && markTextIs(g, 2, "$ r2")
                  && g.scrollbackLines() == 0,
              "alt-screen region shifts leave main marks alone");
        check(!g.takeEvents().marksChanged,
              "alt-screen shifts raise no marks signal");
    }

    // Scrollback trimming shifts surviving marks' plainText
    // indices even when the trimmed lines held no mark: that
    // shift is signalled so the UI does not keep stale indices.
    {
        VtGrid g(40, 5);
        lines(g, 2100); // scrollback full, trimming on every scroll
        g.feed(esc("133;A")); g.feed("$ new\r\n");
        g.takeEvents();
        lines(g, 5); // each scroll trims one old line
        auto marks = g.promptMarks();
        check(marks.size() == 1 && markTextIs(g, 0, "$ new"),
              "surviving mark index correct while trimming");
        check(g.takeEvents().marksChanged,
              "trimming signals the index shift");
    }

    // Character sets: DEC special graphics in G0 (the ncurses
    // border idiom ESC ( 0 … ESC ( B), plain ASCII below 0x5f.
    {
        VtGrid g(40, 6);
        g.feed("\x1b(0lqqqk\x1b(B plain");
        check(g.plainText() == QStringLiteral("┌───┐ plain"),
              "DEC special graphics box + back to ASCII");
        VtGrid g2(40, 6);
        g2.feed("\x1b(0ab`fg~}yz\x1b(B");
        check(g2.plainText() == QStringLiteral("▒␉◆°±·£≤≥"),
              "DEC symbols map to Unicode");
        VtGrid g3(40, 6);
        g3.feed("\x1b(0AZ09 \x1b(B");
        check(g3.plainText() == QStringLiteral("AZ09"),
              "DEC set leaves letters/digits/space ASCII");
    }
    // G1 via SO/SI, G2/G3 via locking shifts, SS2/SS3 one char.
    {
        VtGrid g(40, 6);
        g.feed("\x1b)0\x0eqx\x0fq"); // SO -> G1 special, SI -> G0
        check(g.plainText() == QStringLiteral("─│q"),
              "SO invokes G1, SI returns to G0");
        VtGrid g2(40, 6);
        g2.feed("\x1b*0\x1bnq\x0fq"); // LS2, then SI
        check(g2.plainText() == QStringLiteral("─q"), "LS2 invokes G2");
        VtGrid g3(40, 6);
        g3.feed("\x1b+0\x1boq\x0fq"); // LS3, then SI
        check(g3.plainText() == QStringLiteral("─q"), "LS3 invokes G3");
        VtGrid g4(40, 6);
        g4.feed("\x1b*0\x1bNqq"); // SS2: one shifted char only
        check(g4.plainText() == QStringLiteral("─q"),
              "SS2 shifts exactly one character");
        VtGrid g5(40, 6);
        g5.feed("\x1b+0\x1bOqq");
        check(g5.plainText() == QStringLiteral("─q"),
              "SS3 shifts exactly one character");
    }
    // UK set, unknown sets as ASCII, intermediate designators.
    {
        VtGrid g(40, 6);
        g.feed("\x1b(A#5\x1b(B#");
        check(g.plainText() == QStringLiteral("£5#"), "UK set # -> pound");
        VtGrid g2(40, 6);
        g2.feed("\x1b(Kqq"); // unknown national set: ASCII, not garbage
        check(g2.plainText() == QStringLiteral("qq"),
              "unknown charset designates as ASCII");
        VtGrid g3(40, 6);
        g3.feed("\x1b(%Gqq"); // UTF-8 designator: intermediates consumed
        check(g3.plainText() == QStringLiteral("qq"),
              "intermediate-byte designator consumed whole");
    }
    // Save/restore carries charset state; RIS resets it.
    {
        VtGrid g(40, 6);
        g.feed("\x1b(0\x1b" "7\x1b(Bq\x1b" "8\x1b[Cq");
        check(g.plainText() == QStringLiteral("q─"),
              "ESC 7/8 save and restore the charset");
        VtGrid g2(40, 6);
        g2.feed("\x1b)0\x0e\x1b[s\x0f\x1b[uq");
        check(g2.plainText() == QStringLiteral("─"),
              "CSI s/u save and restore GL invocation");
        VtGrid g3(40, 6);
        g3.feed("\x1b(0qq\x1b" "cq");
        check(g3.plainText() == QStringLiteral("q"),
              "RIS resets charset and screen");
    }
    // DECALN fills the screen with E and homes the cursor.
    {
        VtGrid g(20, 5);
        g.feed("hello\x1b#8");
        const QStringList ls = g.plainText().split(QLatin1Char('\n'));
        check(ls.size() == 5
                  && ls[0] == QString(20, QLatin1Char('E'))
                  && ls[4] == QString(20, QLatin1Char('E'))
                  && g.cursorRow() == 0 && g.cursorCol() == 0,
              "DECALN fills screen with E, cursor home");
    }
    // Charset state survives a copy (session storage copies grids).
    {
        VtGrid g(40, 6);
        g.feed("\x1b(0");
        VtGrid copy = g;
        copy.feed("q");
        check(copy.plainText() == QStringLiteral("─"),
              "copied grid keeps charset state");
    }

    // GR invocation (LS1R/LS2R/LS3R): U+00F1 is the GR position
    // of 'q', so with DEC special invoked into GR it draws ─;
    // without an explicit GR invocation Latin-1 passes through
    // even when G1 is designated special.
    {
        VtGrid g(40, 6);
        g.feed("\x1b)0\xc3\xb1"); // G1=DEC, no LS1R: ñ stays ñ
        check(g.plainText() == QStringLiteral("ñ"),
              "no GR invocation: Latin-1 unmapped");
        VtGrid g2(40, 6);
        g2.feed("\x1b)0\x1b~\xc3\xb1\xc3\xbe\xc3\x80");
        // ñ->─ (q), þ->· (~), À unclaimed (base @) stays À
        check(g2.plainText() == QStringLiteral("─·À"),
              "LS1R invokes G1 into GR");
        VtGrid g3(40, 6);
        g3.feed("\x1b*0\x1b}\xc3\xb1"); // LS2R: G2 into GR
        check(g3.plainText() == QStringLiteral("─"),
              "LS2R invokes G2 into GR");
        VtGrid g4(40, 6);
        g4.feed("\x1b+0\x1b|\xc3\xb1"); // LS3R: G3 into GR
        check(g4.plainText() == QStringLiteral("─"),
              "LS3R invokes G3 into GR");
        VtGrid g5(40, 6);
        g5.feed("\x1b)B\x1b~\xc3\xb1"); // ASCII in GR: ñ stays
        check(g5.plainText() == QStringLiteral("ñ"),
              "ASCII invoked into GR keeps Latin-1");
        VtGrid g6(40, 6);
        // Save/restore carries GR; RIS clears it.
        g6.feed("\x1b)0\x1b~\x1b" "7\x1b)B\x1b~\xc3\xb1"
                "\x1b" "8\x1b[2C\xc3\xb1"); // restore homes cursor
        check(g6.plainText() == QStringLiteral("ñ ─"),
              "ESC 7/8 save and restore GR invocation");
        VtGrid g7(40, 6);
        g7.feed("\x1b)0\x1b~\x1b" "c\xc3\xb1");
        check(g7.plainText() == QStringLiteral("ñ"),
              "RIS clears GR invocation");
        VtGrid g8(40, 6);
        // GL and GR side by side: G0 ASCII, G1 DEC in GR.
        g8.feed("\x1b)0\x1b~q\xc3\xb1");
        check(g8.plainText() == QStringLiteral("q─"),
              "GL ASCII and GR DEC coexist");
    }

    // Shrinking resize truncates bottom rows: marks there drop,
    // a truncated command line becomes unknown, scrollback marks
    // and growing/cols-only resizes leave marks alone.
    {
        VtGrid g(40, 8);
        promptRows(g, 7); // marks on rows 0..6
        g.takeEvents();
        g.resize(40, 5);
        auto marks = g.promptMarks();
        check(marks.size() == 5 && markTextIs(g, 4, "$ r4"),
              "shrinking resize drops marks on truncated rows");
        check(g.takeEvents().marksChanged,
              "resize truncation signals marksChanged");
        g.resize(40, 8); // grow back: nothing returns, no signal
        check(g.promptMarks().size() == 5
                  && !g.takeEvents().marksChanged,
              "growing resize leaves marks alone");
        g.resize(30, 8); // cols only
        check(g.promptMarks().size() == 5
                  && !g.takeEvents().marksChanged,
              "cols-only resize leaves marks alone");
    }
    {
        VtGrid g(40, 8);
        g.feed("\x1b[4;1H"); g.feed(esc("133;A")); g.feed("$ cmd");
        g.feed("\x1b[7;1H"); g.feed(esc("133;C")); g.feed("out");
        g.resize(40, 5); // command row 6 truncated, prompt row 3 kept
        auto marks = g.promptMarks();
        check(marks.size() == 1 && marks[0].line == 3
                  && marks[0].commandLine == -1,
              "truncated command line becomes unknown");
    }
    {
        VtGrid g(40, 6);
        g.feed(esc("133;A")); g.feed("$ old\r\n");
        lines(g, 8); // prompt scrolls into scrollback
        g.takeEvents();
        const int before = g.promptMarks().size();
        g.resize(40, 5);
        check(before == 1 && g.promptMarks().size() == 1
                  && markTextIs(g, 0, "$ old"),
              "scrollback mark survives shrinking resize");
    }
    {
        VtGrid g(40, 8);
        promptRows(g, 7);
        g.feed("\x1b[?1049h"); // alt screen: main is saved
        g.resize(40, 5);
        g.feed("\x1b[?1049l");
        check(g.promptMarks().size() == 5
                  && markTextIs(g, 4, "$ r4"),
              "alt-screen shrink truncates saved main marks");
    }


    // Resize reflow: soft-wrapped lines rejoin and re-wrap at
    // the new width, hard lines stay separate, excess moves to
    // scrollback instead of truncating, marks/cursor track text.
    {
        VtGrid g(20, 5);
        g.feed(QByteArray(30, 'a') + "\r\nbb");
        g.resize(40, 5);
        check(g.plainText() == QString(30, QLatin1Char('a'))
                  + QStringLiteral("\nbb")
                  && g.cursorRow() == 1 && g.cursorCol() == 2,
              "grow reflows wrapped line back together");
        g.resize(20, 5);
        check(g.plainText() == QString(20, QLatin1Char('a'))
                  + QLatin1Char('\n') + QString(10, QLatin1Char('a'))
                  + QStringLiteral("\nbb"),
              "shrink re-wraps at the new width");
        VtGrid h(20, 5);
        h.feed("aaaa\r\nbbbb");
        h.resize(40, 5);
        check(h.plainText() == QStringLiteral("aaaa\nbbbb"),
              "hard lines are never joined by reflow");
        VtGrid s(40, 5);
        for (int i = 0; i < 4; ++i)
            s.feed(QByteArray(30, char('a' + i)) + "\r\n");
        s.feed("end");
        s.resize(20, 5);
        check(s.scrollbackLines() == 4
                  && s.plainText().split(QLatin1Char('\n')).size() == 9
                  && s.plainText().endsWith(QStringLiteral("end")),
              "shrink excess moves to scrollback, nothing truncated");
        s.resize(40, 5);
        check(s.scrollbackLines() == 0
                  && s.plainText().split(QLatin1Char('\n')).size() == 5,
              "grow pulls scrollback back into the screen");
        VtGrid m(40, 6);
        m.feed(esc("133;A"));
        m.feed("$ " + QByteArray(30, 'x') + "\r\n");
        m.feed(esc("133;C")); m.feed("out\r\n");
        m.feed(esc("133;D;0")); m.feed(esc("133;A")); m.feed("$ ");
        m.takeEvents();
        m.resize(20, 6);
        auto marks = m.promptMarks();
        check(marks.size() == 2 && marks[0].line == 0
                  && marks[0].commandLine == 2
                  && marks[1].line == 3
                  && m.takeEvents().marksChanged,
              "reflow remaps prompt/command marks to their text");
        VtGrid c(40, 5);
        c.feed(QByteArray(30, 'a'));
        c.feed("\x1b[1;25H"); // cursor at offset 24
        c.resize(20, 5);
        check(c.cursorRow() == 1 && c.cursorCol() == 4,
              "reflow keeps the cursor on its character");
        VtGrid w(20, 5);
        w.feed(QByteArray(19, 'a'));
        w.feed("\xe4\xb8\xad" "b"); // wide wraps with a pad
        w.resize(40, 5);
        check(w.plainText() == QString(19, QLatin1Char('a'))
                  + QString::fromUtf8("\xe4\xb8\xad" "b")
                  && w.cursorCol() == 22,
              "wide wrap pad is not content after reflow");
        w.resize(20, 5);
        check(w.plainText() == QString(19, QLatin1Char('a'))
                  + QLatin1Char('\n')
                  + QString::fromUtf8("\xe4\xb8\xad" "b"),
              "re-shrink re-pads the wide glyph wrap");
        VtGrid t(20, 5);
        t.feed(QByteArray(18, 'a') + "  b"); // spaces wrap too
        t.resize(40, 5);
        check(t.plainText() == QString(18, QLatin1Char('a'))
                  + QStringLiteral("  b"),
              "trailing spaces in a wrapped segment are content");
        VtGrid p(20, 5);
        p.feed("$ ");
        p.resize(40, 5);
        check(p.cursorCol() == 2,
              "cursor stays after the prompt space on reflow");
        VtGrid a(40, 5);
        a.feed(QByteArray(30, 'a'));
        a.feed("\x1b[?1049h" "alt");
        a.resize(20, 5);
        a.feed("\x1b[?1049l");
        check(a.plainText() == QString(20, QLatin1Char('a'))
                  + QLatin1Char('\n') + QString(10, QLatin1Char('a')),
              "alt-screen resize reflows the saved main screen");
    }

    // VS16/keycap at the last column wrap the whole cluster to
    // the next line; an occupied next cell stays one cell.
    {
        VtGrid g(20, 5);
        g.feed(QByteArray(19, 'a'));
        g.feed("\xe2\x9d\xa4\xef\xb8\x8f" "x"); // heart + VS16
        check(g.cursorRow() == 1 && g.cursorCol() == 3
                  && g.plainText().split(QLatin1Char('\n'))[1]
                         == QString::fromUtf8(
                                "\xe2\x9d\xa4\xef\xb8\x8f" "x"),
              "VS16 in last column wraps cluster whole");
        VtGrid k(20, 5);
        k.feed(QByteArray(19, 'a'));
        k.feed("1\xef\xb8\x8f\xe2\x83\xa3"); // keycap 1
        check(k.cursorRow() == 1 && k.cursorCol() == 2,
              "keycap in last column wraps cluster whole");
        VtGrid o(40, 5);
        o.feed("ab\x1b[H");
        o.feed("\xe2\x9d\xa4\xef\xb8\x8f"); // next cell is 'b'
        check(o.cursorCol() == 1
                  && o.plainText().endsWith(QLatin1Char('b')),
              "VS16 with occupied next cell stays one cell");
        VtGrid n(20, 5);
        n.feed("\x1b[?7l"); // autowrap off
        n.feed(QByteArray(19, 'a'));
        n.feed("\xe2\x9d\xa4\xef\xb8\x8f");
        check(n.cursorRow() == 0,
              "VS16 does not wrap when autowrap is off");
    }

    // Nerd Font icons are two cells; Powerline separators and
    // unknown private-use stay one.
    {
        VtGrid g(40, 6);
        g.feed("\xef\x80\x95"); // U+F015 Font Awesome home
        check(g.cursorCol() == 2, "Font Awesome icon is two cells");
        g.feed("\xee\x82\xb0"); // U+E0B0 Powerline separator
        check(g.cursorCol() == 3, "Powerline separator is one cell");
        g.feed("\xee\x84\xa3"); // U+E123 unknown private use
        check(g.cursorCol() == 4, "unknown private-use is one cell");
        g.feed("\xee\xa9\xa0"); // U+EA60 Codicon
        check(g.cursorCol() == 6, "Codicon is two cells");
        g.feed("\xf3\xb0\x85\x81"); // U+F0141 Material Design
        check(g.cursorCol() == 8, "Material icon is two cells");
    }

    // Format controls take no cell; prepend and word-joiner
    // clusters join the following character; soft hyphen keeps
    // its cell.
    {
        VtGrid g(40, 6);
        g.feed("a\xe2\x80\x8e" "b"); // LRM between letters
        check(g.cursorCol() == 2, "LRM takes no cell");
        g.feed("\r\n" "a\xe2\x80\xae" "b"); // bidi override
        check(g.cursorCol() == 2, "bidi control takes no cell");
        g.feed("\r\n" "a\xef\xbb\xbf" "b"); // BOM joins both sides
        check(g.cursorCol() == 1, "BOM cluster is one cell");
        g.feed("\r\n" "a\xe2\x81\xa0" "b"); // word joiner
        check(g.cursorCol() == 1, "word-joiner cluster is one cell");
        g.feed("\r\n\xd8\x80" "ab"); // U+0600 prepend + a, then b
        check(g.cursorCol() == 2, "prepend joins following char");
        g.feed("\r\n" "x\xd8\x80" "a"); // prepend starts fresh cell
        check(g.cursorCol() == 2, "prepend does not join previous");
        g.feed("\r\n" "a\xc2\xad"); // soft hyphen
        check(g.cursorCol() == 2, "soft hyphen keeps its cell");
    }

    // DCS/APC/SOS/PM strings are consumed whole: sixel and
    // kitty placements render as half-block cells, queries
    // are answered honestly, payloads never spew as text.
    {
        VtGrid g(40, 10);
        g.setCellPixelSize(8, 16);
        g.feed("hi\r\n");
        g.feed("\x1bP0;0;0q\"1;1;80;32#0;2;100;0;0~~~~\x1b\\");
        g.feed("after");
        const QStringList ls = g.plainText().split(QLatin1Char('\n'));
        check(ls.size() > 3
                  && ls[1].contains(QStringLiteral("\u2580"))
                  && ls[3] == QStringLiteral("after")
                  && !g.plainText().contains(QStringLiteral("~~~~"))
                  && g.richText("#fff", "#000")
                         .contains(QStringLiteral("#ff0000")),
              "sixel renders half-blocks in palette colour, "
              "cursor below");
        VtGrid e(40, 10);
        e.setCellPixelSize(8, 16);
        e.feed(QByteArray("\x1bPq") + QByteArray(80, '~')
               + "-" + QByteArray(80, '~') + "\x1b\\");
        check(e.plainText().contains(QStringLiteral("\u2580")),
              "sixel without raster attributes still renders");
        VtGrid k(40, 10);
        k.feed("\x1b_Gi=31,a=q,t=d,f=24;AAAA\x1b\\");
        auto ev = k.takeEvents();
        check(ev.responses.size() == 1
                  && ev.responses[0].contains("i=31;OK")
                  && k.plainText().isEmpty(),
              "kitty raw query answered OK, nothing drawn");
        // 2x2 RGB: red green / blue white, in 2x1 cells.
        const QByteArray rgb = QByteArray(
            "\xff\x00\x00\x00\xff\x00"
            "\x00\x00\xff\xff\xff\xff", 12);
        k.feed("\x1b_Ga=T,c=2,r=1,s=2,v=2,f=24;"
               + rgb.toBase64() + "\x1b\\x");
        const QStringList kl = k.plainText().split(QLatin1Char('\n'));
        check(kl.size() > 1
                  && kl[0].startsWith(QStringLiteral("\u2580\u2580"))
                  && kl[1] == QStringLiteral("x")
                  && k.richText("#fff", "#000")
                         .contains(QStringLiteral("#ff0000"))
                  && k.richText("#fff", "#000")
                         .contains(QStringLiteral("#0000ff")),
              "kitty raw RGB renders half-blocks with fg/bg");
        // Truncated PNG payload: labelled placeholder +
        // honest error reply (valid PNG renders, below).
        VtGrid png(40, 10);
        png.feed("\x1b_Gi=7,a=T,c=5,r=2,s=40,v=32,f=100;"
                 "iVBORw0KGgo=\x1b\\");
        ev = png.takeEvents();
        check(png.plainText().startsWith(
                  QStringLiteral("[image 40x32]"))
                  && ev.responses.size() == 1
                  && ev.responses[0].contains("EINVAL"),
              "kitty bad PNG keeps placeholder, EINVAL");
        VtGrid ch(40, 10);
        const QByteArray chunkRgb(32 * 16 * 3, '\x7f');
        const QByteArray chunkB64 = chunkRgb.toBase64();
        ch.feed("\x1b_Ga=T,c=4,r=1,s=32,v=16,f=24,m=1;"
                + chunkB64.left(100) + "\x1b\\");
        check(ch.plainText().isEmpty(),
              "kitty first chunk places nothing yet");
        ch.feed("\x1b_Gm=0;" + chunkB64.mid(100) + "\x1b\\");
        check(ch.plainText().contains(QStringLiteral("\u2580"))
                  && ch.richText("#fff", "#000")
                         .contains(QStringLiteral("#7f7f7f")),
              "kitty chunked raw renders on the final chunk");
        VtGrid s(40, 6);
        s.feed("\x1bXgarbage\x1b\\" "ok");
        s.feed("\x1b^more\x1b\\");
        s.feed("\x1bP+q544e\x1b\\" "!");
        check(s.plainText() == QStringLiteral("ok!"),
              "SOS/PM/non-sixel DCS consumed silently");
        VtGrid sp(40, 10);
        sp.setCellPixelSize(8, 16);
        sp.feed("\x1bPq\"1;1;16;16");
        sp.feed("~~~~\x1b");
        sp.feed("\\done");
        check(sp.plainText().contains(QStringLiteral("\u2580"))
                  && sp.plainText().contains(QStringLiteral("done")),
              "sixel split across feeds still renders");
        VtGrid ab(40, 6);
        ab.feed("\x1bPq~~~~\x18ok"); // CAN aborts the string
        check(ab.plainText() == QStringLiteral("ok"),
              "CAN aborts a DCS string without placing");
    }

    // Kitty PNG (f=100) and zlib-compressed (o=z) payloads
    // render; stored images/placements support a=t/a=p and
    // the full a=d delete family.
    {
        const QString half = QStringLiteral("\u2580");
        // 2x2 solid-colour raw RGB payload (s=2,v=2,f=24).
        auto solid = [](int r, int g, int b) {
            QByteArray px;
            for (int i = 0; i < 4; ++i) {
                px.append(char(r)); px.append(char(g));
                px.append(char(b));
            }
            return px.toBase64();
        };
        auto place = [&](VtGrid& g, const QByteArray& ctrl,
                         const QByteArray& b64) {
            g.feed("\x1b_G" + ctrl + ";" + b64 + "\x1b\\");
        };
        // Valid PNG, dimensions from the PNG itself (no s/v):
        // 2x2 red green / blue white in 2x1 cells.
        const QByteArray pngRgb =
            "iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAIAAAD91JpzAAAA"
            "EklEQVR4nGP4z8DAAMIM/4EAAB/uBfsL2WiLAAAAAElFTkSu"
            "QmCC";
        VtGrid g(40, 10);
        place(g, "i=7,a=T,c=2,r=1,f=100", pngRgb);
        auto ev = g.takeEvents();
        check(g.plainText().startsWith(half + half)
                  && g.richText("#fff", "#000")
                         .contains(QStringLiteral("#ff0000"))
                  && g.richText("#fff", "#000")
                         .contains(QStringLiteral("#0000ff"))
                  && ev.responses.size() == 1
                  && ev.responses[0].contains("i=7;OK"),
              "kitty PNG renders half-blocks, OK reply");
        // RGBA PNG: opaque red + transparent green -> one
        // red cell, one blank; palette PNG renders too.
        VtGrid ga(40, 10);
        place(ga, "a=T,c=2,r=1,f=100",
              "iVBORw0KGgoAAAANSUhEUgAAAAIAAAABCAYAAAD0In+K"
              "AAAAD0lEQVR4nGP4z8DwHwgZAA/5Av4tR4H0AAAAAElFTk"
              "SuQmCC");
        check(ga.plainText().startsWith(half)
                  && ga.plainText().count(half) == 1
                  && !ga.richText("#fff", "#000")
                          .contains(QStringLiteral("#00ff00")),
              "kitty PNG alpha < 128 is transparent");
        VtGrid gp(40, 10);
        place(gp, "a=T,c=2,r=1,f=100",
              "iVBORw0KGgoAAAANSUhEUgAAAAIAAAABCAMAAADD/I+4A"
              "AAABlBMVEX/AAAA/wDSh+9xAAAAC0lEQVR4nGNgYAQAAAQ"
              "AAr96P0oAAAAASUVORK5CYII=");
        check(gp.plainText().count(half) == 2
                  && gp.richText("#fff", "#000")
                         .contains(QStringLiteral("#00ff00")),
              "kitty palette PNG renders");
        // o=z: zlib-compressed raw RGB, and compressed PNG.
        VtGrid gz(40, 10);
        place(gz, "i=8,a=T,c=2,r=1,s=2,v=2,f=24,o=z",
              "eJz7z8DA8B+EgQAAHe4F+w==");
        ev = gz.takeEvents();
        check(gz.plainText().count(half) == 2
                  && gz.richText("#fff", "#000")
                         .contains(QStringLiteral("#ff0000"))
                  && ev.responses.size() == 1
                  && ev.responses[0].contains("i=8;OK"),
              "kitty o=z raw RGB renders, OK reply");
        VtGrid gzp(40, 10);
        place(gzp, "a=T,c=2,r=1,f=100,o=z",
              "eJzrDPBz5+WS4mJgYOD19HAJAtJMIMwBIv9emVUMpIQ8X"
              "RxDKuYk/zh/4ADDIZ7/jQwM8u9Yf3PfzOgGyjJ4uvq5rH"
              "NKaAIAiH4U4A==");
        check(gzp.plainText().count(half) == 2
                  && gzp.richText("#fff", "#000")
                         .contains(QStringLiteral("#0000ff")),
              "kitty o=z PNG renders");
        // Queries: PNG/compressed now OK, unknown format not.
        VtGrid q(40, 6);
        q.feed("\x1b_Gi=1,a=q,f=100;AAAA\x1b\\"
               "\x1b_Gi=2,a=q,f=24,o=z;AAAA\x1b\\"
               "\x1b_Gi=3,a=q,f=999;AAAA\x1b\\");
        ev = q.takeEvents();
        check(ev.responses.size() == 3
                  && ev.responses[0].contains("i=1;OK")
                  && ev.responses[1].contains("i=2;OK")
                  && ev.responses[2].contains("ENOTSUPPORTED"),
              "kitty query: PNG/zlib OK, unknown format not");
        // Chunked PNG: id lives in the first chunk only.
        VtGrid chp(40, 10);
        chp.feed("\x1b_Gi=9,a=T,c=2,r=1,f=100,m=1;"
                 + pngRgb.left(40) + "\x1b\\");
        chp.feed("\x1b_Gm=0;" + pngRgb.mid(40) + "\x1b\\");
        ev = chp.takeEvents();
        check(chp.plainText().count(half) == 2
                  && ev.responses.size() == 1
                  && ev.responses[0].contains("i=9;OK"),
              "kitty chunked PNG renders, first-chunk id");
        // a=t stores without drawing; a=p places; unknown
        // id is ENOENT and draws nothing.
        VtGrid st(40, 10);
        place(st, "i=5,a=t,s=2,v=2,f=24", solid(255, 0, 0));
        ev = st.takeEvents();
        check(st.plainText().isEmpty()
                  && ev.responses.size() == 1
                  && ev.responses[0].contains("i=5;OK"),
              "kitty a=t stores, draws nothing");
        st.feed("\x1b_Ga=p,i=5,c=2,r=1\x1b\\");
        check(st.plainText().count(half) == 2,
              "kitty a=p places the stored image");
        st.feed("\x1b_Ga=p,i=99,c=2,r=1\x1b\\");
        ev = st.takeEvents();
        check(ev.responses.size() == 2
                  && ev.responses[1].contains("ENOENT")
                  && st.plainText().count(half) == 2,
              "kitty a=p unknown id is ENOENT, no placeholder");
        // Image number I=: assigned an id, place/delete by
        // number, uppercase frees.
        VtGrid num(40, 10);
        place(num, "I=5,a=t,s=2,v=2,f=24", solid(0, 255, 0));
        ev = num.takeEvents();
        check(ev.responses.size() == 1
                  && ev.responses[0].contains("I=5;OK")
                  && ev.responses[0].contains("i="),
              "kitty I= transmit assigned an id in reply");
        num.feed("\x1b_Ga=p,I=5,c=2,r=1\x1b\\");
        num.takeEvents();
        num.feed("\x1b_Ga=d,d=n,I=5\x1b\\");
        check(!num.plainText().contains(half),
              "kitty d=n deletes by image number");
        num.takeEvents();
        num.feed("\x1b_Ga=d,d=N,I=5\x1b\\"
                 "\x1b_Ga=p,I=5,c=2,r=1\x1b\\");
        ev = num.takeEvents();
        check(ev.responses.size() == 2
                  && ev.responses[1].contains("ENOENT"),
              "kitty d=N frees the numbered image");
        // Delete all visible (d=a, also the default): both
        // placements cleared, surrounding text stays.
        VtGrid da(40, 10);
        place(da, "i=1,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(255, 0, 0));
        place(da, "i=2,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(0, 255, 0));
        da.feed("keep");
        da.takeEvents();
        da.feed("\x1b_Ga=d,d=a\x1b\\");
        ev = da.takeEvents();
        check(!da.plainText().contains(half)
                  && da.plainText().contains(
                         QStringLiteral("keep"))
                  && ev.responses.isEmpty(),
              "kitty d=a clears all visible, text stays");
        // Delete by image id; lowercase keeps the image for
        // re-placement, uppercase frees it.
        VtGrid di(40, 10);
        place(di, "i=1,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(255, 0, 0));
        place(di, "i=2,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(0, 255, 0));
        di.takeEvents();
        di.feed("\x1b_Ga=d,d=i,i=1\x1b\\");
        ev = di.takeEvents();
        check(di.plainText().count(half) == 2
                  && !di.richText("#fff", "#000")
                          .contains(QStringLiteral("#ff0000"))
                  && ev.responses.size() == 1
                  && ev.responses[0].contains("i=1;OK"),
              "kitty d=i clears only that image, OK reply");
        di.feed("\x1b_Ga=p,i=1,c=2,r=1\x1b\\");
        check(di.plainText().count(half) == 4,
              "kitty lowercase delete keeps image for a=p");
        di.feed("\x1b_Ga=d,d=I,i=1\x1b\\"
                "\x1b_Ga=p,i=1,c=2,r=1\x1b\\");
        ev = di.takeEvents();
        check(di.plainText().count(half) == 2
                  && ev.responses.size() == 3
                  && ev.responses[2].contains("ENOENT"),
              "kitty d=I clears and frees the image");
        // Delete by placement id (d=i with p=): only that
        // placement of the image goes.
        VtGrid dp(40, 10);
        place(dp, "i=3,p=1,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(255, 0, 0));
        dp.feed("\x1b_Ga=p,i=3,p=2,c=2,r=1\x1b\\");
        dp.takeEvents();
        dp.feed("\x1b_Ga=d,d=i,i=3,p=1\x1b\\");
        const QStringList dpl =
            dp.plainText().split(QLatin1Char('\n'));
        check(dp.plainText().count(half) == 2
                  && dpl.size() > 1 && dpl[0].isEmpty()
                  && dpl[1].startsWith(half),
              "kitty d=i,p= deletes one placement only");
        // Re-placing the same image+placement id replaces
        // the old placement atomically.
        dp.feed("\x1b[5;1H\x1b_Ga=p,i=3,p=2,c=2,r=1\x1b\\");
        check(dp.plainText().count(half) == 2,
              "kitty same i+p re-place replaces old placement");
        // Uppercase frees only once nothing shows the image.
        VtGrid uf(40, 10);
        place(uf, "i=6,p=1,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(255, 0, 0));
        uf.feed("\x1b_Ga=p,i=6,p=2,c=2,r=1\x1b\\");
        uf.feed("\x1b_Ga=d,d=I,i=6,p=1\x1b\\"
                "\x1b_Ga=p,i=6,p=3,c=2,r=1\x1b\\");
        ev = uf.takeEvents();
        check(uf.plainText().count(half) == 4
                  && !ev.responses.last().contains("ENOENT"),
              "kitty d=I,p= keeps image while a placement shows");
        // Positional deletes: cell (d=p), cell+z (d=q),
        // cursor (d=c), column (d=x), row (d=y), z (d=z).
        VtGrid pos(40, 10);
        place(pos, "i=1,a=T,c=2,r=1,s=2,v=2,f=24,z=3",
              solid(255, 0, 0)); // row 0, cols 0-1, z=3
        pos.feed("\x1b[3;11H");
        place(pos, "i=2,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(0, 255, 0)); // row 2, cols 10-11, z=0
        pos.takeEvents();
        pos.feed("\x1b_Ga=d,d=q,x=1,y=1,z=0\x1b\\");
        check(pos.plainText().count(half) == 4,
              "kitty d=q with wrong z deletes nothing");
        pos.feed("\x1b_Ga=d,d=p,x=11,y=3\x1b\\");
        check(pos.plainText().count(half) == 2
                  && pos.richText("#fff", "#000")
                         .contains(QStringLiteral("#ff0000")),
              "kitty d=p deletes placement at the cell");
        pos.feed("\x1b_Ga=d,d=z,z=3\x1b\\");
        check(!pos.plainText().contains(half),
              "kitty d=z deletes by z-index");
        VtGrid col(40, 10);
        place(col, "i=1,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(255, 0, 0));
        col.feed("\x1b[3;1H");
        place(col, "i=2,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(0, 255, 0));
        col.feed("\x1b_Ga=d,d=y,y=1\x1b\\");
        check(col.plainText().count(half) == 2
                  && col.richText("#fff", "#000")
                         .contains(QStringLiteral("#00ff00")),
              "kitty d=y deletes crossing the row");
        col.feed("\x1b[1;1H\x1b_Ga=d,d=c\x1b\\");
        check(col.plainText().count(half) == 2,
              "kitty d=c away from image deletes nothing");
        col.feed("\x1b[3;2H\x1b_Ga=d,d=c\x1b\\");
        check(!col.plainText().contains(half),
              "kitty d=c deletes at the cursor");
        VtGrid cx(40, 10);
        place(cx, "i=1,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(255, 0, 0)); // cols 1-2
        cx.feed("\x1b[1;11H");
        place(cx, "i=2,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(0, 255, 0)); // cols 11-12
        cx.feed("\x1b_Ga=d,d=x,x=11\x1b\\");
        check(cx.plainText().count(half) == 2
                  && cx.richText("#fff", "#000")
                         .contains(QStringLiteral("#ff0000")),
              "kitty d=x deletes crossing the column");
        // Scrollback: d=a is visible-only, d=i and d=x reach
        // into scrollback.
        VtGrid sb(40, 5);
        place(sb, "i=8,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(255, 0, 0));
        lines(sb, 8);
        sb.feed("\x1b_Ga=d,d=a\x1b\\");
        check(sb.plainText().contains(half),
              "kitty d=a leaves scrollback placements");
        sb.feed("\x1b_Ga=d,d=i,i=8\x1b\\");
        check(!sb.plainText().contains(half),
              "kitty d=i clears scrollback cells");
        VtGrid sbx(40, 5);
        place(sbx, "i=8,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(255, 0, 0));
        lines(sbx, 8);
        sbx.feed("\x1b_Ga=d,d=x,x=1\x1b\\");
        check(!sbx.plainText().contains(half),
              "kitty d=x clears scrollback cells");
        // Text typed over an image survives its delete.
        VtGrid ov(40, 10);
        place(ov, "i=9,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(255, 0, 0));
        ov.feed("\x1b[1;1HZZ");
        ov.feed("\x1b_Ga=d,d=i,i=9\x1b\\");
        check(ov.plainText().startsWith(QStringLiteral("ZZ")),
              "kitty delete never erases overwriting text");
        // Alternate screen: d=a there leaves the main
        // screen's placement alone.
        VtGrid alt(40, 10);
        place(alt, "i=10,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(255, 0, 0));
        alt.feed("\x1b[?1049h");
        place(alt, "i=11,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(0, 255, 0));
        alt.feed("\x1b_Ga=d,d=a\x1b\\");
        check(!alt.plainText().contains(half),
              "kitty d=a clears alternate-screen placement");
        alt.feed("\x1b[?1049l");
        check(alt.plainText().contains(half),
              "kitty main placement survives alt d=a");
        alt.feed("\x1b_Ga=d,d=A\x1b\\"
                 "\x1b_Ga=p,i=10,c=2,r=1\x1b\\");
        ev = alt.takeEvents();
        check(!alt.plainText().contains(half)
                  && ev.responses.last().contains("ENOENT"),
              "kitty d=A clears and frees all");
        // Retransmitting an id replaces image + placements.
        VtGrid re(40, 10);
        place(re, "i=12,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(255, 0, 0));
        re.feed("\x1b[3;1H");
        place(re, "i=12,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(0, 255, 0));
        check(re.plainText().count(half) == 2
                  && !re.richText("#fff", "#000")
                          .contains(QStringLiteral("#ff0000")),
              "kitty retransmit replaces old placements");
        // C=1 keeps the cursor at the placement origin.
        VtGrid cm(40, 10);
        cm.feed("\x1b[2;3H");
        place(cm, "a=T,c=2,r=1,s=2,v=2,f=24,C=1",
              solid(255, 0, 0));
        check(cm.cursorRow() == 1 && cm.cursorCol() == 2,
              "kitty C=1 does not move the cursor");
        // Quiet levels and non-direct media.
        VtGrid qt(40, 10);
        place(qt, "i=1,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(255, 0, 0));
        qt.takeEvents();
        qt.feed("\x1b_Ga=d,d=i,i=1,q=1\x1b\\");
        ev = qt.takeEvents();
        check(ev.responses.isEmpty()
                  && !qt.plainText().contains(half),
              "kitty q=1 suppresses delete OK");
        qt.feed("\x1b_Gi=2,a=T,t=f,f=100;/tmp/x.png\x1b\\");
        ev = qt.takeEvents();
        check(ev.responses.size() == 1
                  && ev.responses[0].contains("ENOTSUPPORTED")
                  && !qt.plainText().contains(half)
                  && !qt.plainText().contains(
                         QStringLiteral("/tmp")),
              "kitty file medium refused, nothing drawn");
        // Deleting a nonexistent id is idempotent OK.
        qt.feed("\x1b_Ga=d,d=i,i=77\x1b\\");
        ev = qt.takeEvents();
        check(ev.responses.size() == 1
                  && ev.responses[0].contains("i=77;OK"),
              "kitty delete of unknown id answers OK");

        // Source rectangle (x/y/w/h): only that rectangle of
        // the image is sampled. 2x2 red green / blue white.
        const QByteArray quad = QByteArray(
            "\xff\x00\x00\x00\xff\x00"
            "\x00\x00\xff\xff\xff\xff", 12).toBase64();
        VtGrid sr(40, 10);
        place(sr, "i=20,a=T,c=1,r=1,s=2,v=2,f=24,x=1,w=1",
              quad);
        ev = sr.takeEvents();
        check(ev.responses.size() == 1
                  && ev.responses[0].contains("OK")
                  && sr.richText("#fff", "#000")
                         .contains(QStringLiteral("#00ff00"))
                  && sr.richText("#fff", "#000")
                         .contains(QStringLiteral("#ffffff"))
                  && !sr.richText("#fff", "#000")
                          .contains(QStringLiteral("#ff0000"))
                  && !sr.richText("#fff", "#000")
                          .contains(QStringLiteral("#0000ff")),
              "kitty source rect x/w samples right column only");
        VtGrid sr2(40, 10);
        place(sr2, "a=T,c=2,r=1,s=2,v=2,f=24,y=1,h=1", quad);
        check(sr2.richText("#fff", "#000")
                  .contains(QStringLiteral("#0000ff"))
                  && !sr2.richText("#fff", "#000")
                          .contains(QStringLiteral("#ff0000")),
              "kitty source rect y/h samples bottom row only");
        // w/h clamp to the image edge; a corner outside the
        // image is EINVAL and draws nothing.
        VtGrid sr3(40, 10);
        place(sr3, "i=23,a=T,c=1,r=1,s=2,v=2,f=24,x=1,w=99,h=99",
              quad);
        ev = sr3.takeEvents();
        check(ev.responses[0].contains("OK")
                  && sr3.plainText().count(half) == 1,
              "kitty source rect w/h clamp to the edge");
        VtGrid sr4(40, 10);
        place(sr4, "i=21,a=T,c=1,r=1,s=2,v=2,f=24,x=5", quad);
        ev = sr4.takeEvents();
        check(ev.responses.size() == 1
                  && ev.responses[0].contains("EINVAL")
                  && sr4.plainText().isEmpty(),
              "kitty source rect outside image: EINVAL, no draw");
        // The image was still stored whole: a=p without a
        // rectangle shows all of it, with one shows the crop.
        sr4.feed("\x1b_Ga=p,i=21,c=2,r=1\x1b\\");
        check(sr4.richText("#fff", "#000")
                  .contains(QStringLiteral("#ff0000")),
              "kitty stored image survives a bad source rect");
        VtGrid sr5(40, 10);
        place(sr5, "i=22,a=t,s=2,v=2,f=24", quad);
        sr5.feed("\x1b_Ga=p,i=22,c=1,r=1,x=0,w=1\x1b\\");
        check(sr5.richText("#fff", "#000")
                  .contains(QStringLiteral("#ff0000"))
                  && !sr5.richText("#fff", "#000")
                          .contains(QStringLiteral("#00ff00")),
              "kitty a=p honours the source rectangle");
        // Default cell size derives from the rectangle:
        // 16x16 image cropped to 8 wide is one 8px cell.
        VtGrid sr6(40, 10);
        sr6.setCellPixelSize(8, 16);
        const QByteArray big(16 * 16 * 3, '\x40');
        place(sr6, "a=T,s=16,v=16,f=24,x=8,w=8",
              big.toBase64());
        check(sr6.plainText().count(half) == 1,
              "kitty default size from source rectangle");

        // Placement at the bottom row: the cursor-below move
        // scrolls it up one; the record must follow (a
        // two-colour image, so a one-row-off record would
        // leave the top row behind on delete).
        VtGrid bot(40, 6);
        bot.feed("\x1b[5;1H");
        place(bot, "i=24,a=T,c=2,r=2,s=2,v=2,f=24", quad);
        bot.feed("\x1b_Ga=d,d=i,i=24\x1b\\");
        check(!bot.plainText().contains(half),
              "kitty bottom placement record follows the scroll");
        // Placement records survive resize. Rows-only shrink
        // clips the record; delete still clears what survived.
        VtGrid rz(40, 10);
        place(rz, "i=30,a=T,c=2,r=2,s=2,v=2,f=24",
              solid(255, 0, 0));
        rz.resize(40, 6); // rows only, placement rows 0-1 stay
        rz.feed("\x1b_Ga=d,d=i,i=30\x1b\\");
        check(!rz.plainText().contains(half),
              "kitty placement survives rows-only resize");
        VtGrid rz2(40, 10);
        rz2.feed("\x1b[9;1H"); // placement rows 8-9
        place(rz2, "i=31,a=T,c=2,r=2,s=2,v=2,f=24",
              solid(255, 0, 0));
        // Placement sits on rows 7-8 (the cursor-below scroll
        // shifted it up one); shrinking to 8 rows truncates
        // its bottom row, the top row stays.
        rz2.resize(40, 8);
        check(rz2.plainText().count(half) == 2,
              "kitty rows shrink truncates placement cells");
        rz2.feed("\x1b_Ga=d,d=i,i=31\x1b\\");
        check(!rz2.plainText().contains(half),
              "kitty clipped placement still deletes its cells");
        // Column reflow remaps the record (wider and narrower,
        // placement still fits the new width).
        VtGrid rz3(40, 10);
        rz3.feed("hello\r\n");
        place(rz3, "i=32,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(255, 0, 0));
        rz3.resize(60, 10);
        rz3.feed("\x1b_Ga=d,d=i,i=32\x1b\\");
        check(!rz3.plainText().contains(half)
                  && rz3.plainText().contains(
                         QStringLiteral("hello")),
              "kitty placement survives widening reflow");
        VtGrid rz4(40, 10);
        rz4.feed(QByteArray(30, 'a') + "\r\n");
        place(rz4, "i=33,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(255, 0, 0));
        rz4.resize(20, 10); // text wraps, placement row moves
        rz4.feed("\x1b_Ga=d,d=i,i=33\x1b\\");
        check(!rz4.plainText().contains(half),
              "kitty placement remapped by narrowing reflow");
        // A placement the reflow would wrap loses its record:
        // cells stay, delete no longer clears them.
        VtGrid rz5(40, 10);
        rz5.feed("\x1b[1;19H"); // cols 19-22
        place(rz5, "i=34,a=T,c=4,r=1,s=2,v=2,f=24",
              solid(255, 0, 0));
        rz5.resize(20, 10);
        rz5.feed("\x1b_Ga=d,d=i,i=34\x1b\\");
        check(rz5.plainText().contains(half),
              "kitty wrapped placement drops record, cells stay");
        // Scrollback placement survives a column resize.
        VtGrid rz6(40, 5);
        place(rz6, "i=35,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(255, 0, 0));
        lines(rz6, 8);
        rz6.resize(60, 5);
        rz6.feed("\x1b_Ga=d,d=i,i=35\x1b\\");
        check(!rz6.plainText().contains(half),
              "kitty scrollback placement survives resize");
        // Alternate screen: truncation clips its record, and
        // the saved main placement remaps through the reflow.
        VtGrid rz7(40, 10);
        place(rz7, "i=36,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(255, 0, 0));
        rz7.feed("\x1b[?1049h");
        place(rz7, "i=37,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(0, 255, 0));
        rz7.resize(60, 8);
        rz7.feed("\x1b_Ga=d,d=i,i=37\x1b\\");
        check(!rz7.plainText().contains(half),
              "kitty alt placement survives resize");
        rz7.feed("\x1b[?1049l");
        rz7.feed("\x1b_Ga=d,d=i,i=36\x1b\\");
        check(!rz7.plainText().contains(half),
              "kitty saved main placement survives alt resize");

        // Relative placements (P/Q/H/V): positioned from the
        // parent's top-left, cursor never moves.
        VtGrid rel(40, 12);
        rel.feed("\x1b[2;3H"); // parent top row 1, col 2
        place(rel, "i=40,p=1,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(255, 0, 0));
        rel.feed("\x1b[8;5H"); // cursor somewhere unrelated
        place(rel, "i=41,p=1,a=T,c=2,r=1,s=2,v=2,f=24,"
                   "P=40,Q=1,H=3,V=1",
              solid(0, 255, 0));
        ev = rel.takeEvents();
        {
            const QStringList ls =
                rel.plainText().split(QLatin1Char('\n'));
            check(ev.responses.last().contains("OK")
                      && rel.cursorRow() == 7
                      && rel.cursorCol() == 4
                      && ls.size() > 2
                      && ls[2] == QString(5, QLatin1Char(' '))
                                      + half + half,
                  "kitty relative placement at parent+H/V, "
                  "cursor unmoved");
        }
        // Missing parent: ENOPARENT, nothing drawn.
        rel.feed("\x1b_Ga=p,i=41,p=9,P=99,Q=1,c=2,r=1\x1b\\");
        ev = rel.takeEvents();
        check(ev.responses.last().contains("ENOPARENT")
                  && rel.plainText().count(half) == 4,
              "kitty relative with no parent: ENOPARENT");
        // Chain: grandchild relative to the child.
        place(rel, "i=42,a=t,s=2,v=2,f=24", solid(0, 0, 255));
        rel.feed("\x1b_Ga=p,i=42,p=1,P=41,Q=1,H=1,V=1,"
                 "c=2,r=1\x1b\\");
        ev = rel.takeEvents();
        check(ev.responses.last().contains("OK")
                  && rel.plainText().count(half) == 6,
              "kitty relative chain places grandchild");
        // Cycle: re-placing the parent relative to its own
        // grandchild, and a placement relative to itself.
        rel.feed("\x1b_Ga=p,i=40,p=1,P=42,Q=1,c=2,r=1\x1b\\");
        ev = rel.takeEvents();
        check(ev.responses.last().contains("ECYCLE")
                  && rel.plainText().count(half) == 6,
              "kitty relative cycle: ECYCLE, parent untouched");
        rel.feed("\x1b_Ga=p,i=41,p=1,P=41,Q=1,c=2,r=1\x1b\\");
        ev = rel.takeEvents();
        check(ev.responses.last().contains("ECYCLE"),
              "kitty relative self-parent: ECYCLE");
        // Virtual placements: EINVAL with a parent; alone it
        // records the placeholder grid and draws nothing at
        // the cursor (tiles render where placeholder cells
        // are printed — full coverage below).
        rel.feed("\x1b_Ga=p,i=41,p=7,U=1,P=40,Q=1,c=2,r=1\x1b\\");
        ev = rel.takeEvents();
        check(ev.responses.last().contains("EINVAL")
                  && rel.plainText().count(half) == 6,
              "kitty virtual+relative: EINVAL");
        rel.feed("\x1b_Ga=p,i=41,p=7,U=1,c=2,r=1\x1b\\");
        ev = rel.takeEvents();
        check(ev.responses.last().contains("OK")
                  && rel.plainText().count(half) == 6,
              "kitty virtual placement: OK, no draw at cursor");
        // Remove it again so the parent-delete cascade below
        // still frees the child image (a live virtual
        // placement would legitimately keep it).
        rel.feed("\x1b_Ga=d,d=i,i=41,p=7\x1b\\");
        rel.takeEvents();
        // Moving the parent (re-place same id) drags the chain.
        rel.feed("\x1b[5;1H");
        rel.feed("\x1b_Ga=p,i=40,p=1,c=2,r=1\x1b\\");
        {
            const QStringList ls =
                rel.plainText().split(QLatin1Char('\n'));
            // Parent row 4 col 0; child row 5 col 3;
            // grandchild row 6 col 4.
            check(ls.size() > 6
                      && ls[4].startsWith(half + half)
                      && ls[5] == QString(3, QLatin1Char(' '))
                                      + half + half
                      && ls[6] == QString(4, QLatin1Char(' '))
                                      + half + half,
                  "kitty relative chain follows parent move");
        }
        // Deleting the parent deletes the chain and frees the
        // descendant images (lowercase delete included).
        rel.feed("\x1b_Ga=d,d=i,i=40,p=1\x1b\\");
        check(!rel.plainText().contains(half),
              "kitty parent delete cascades to relative chain");
        rel.feed("\x1b_Ga=p,i=41,c=2,r=1\x1b\\");
        ev = rel.takeEvents();
        check(ev.responses.last().contains("ENOENT"),
              "kitty cascaded child image is freed");
        rel.feed("\x1b_Ga=p,i=42,c=2,r=1\x1b\\");
        ev = rel.takeEvents();
        check(ev.responses.last().contains("ENOENT"),
              "kitty cascaded grandchild image is freed");
        // Negative offset clips at the grid edge; the record
        // keeps the true origin for its own children.
        VtGrid clip(40, 10);
        place(clip, "i=50,p=1,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(255, 0, 0));
        place(clip, "i=51,p=1,a=T,c=2,r=1,s=2,v=2,f=24,"
                    "P=50,Q=1,H=-1,V=1",
              solid(0, 255, 0));
        {
            const QStringList ls =
                clip.plainText().split(QLatin1Char('\n'));
            check(ls.size() > 1 && ls[1] == half,
                  "kitty relative negative H clips to one cell");
        }
        // Parent on the other screen does not count.
        clip.feed("\x1b[?1049h");
        clip.feed("\x1b_Ga=p,i=51,p=2,P=50,Q=1,c=2,r=1\x1b\\");
        ev = clip.takeEvents();
        check(ev.responses.last().contains("ENOPARENT"),
              "kitty relative parent on other screen: ENOPARENT");
        clip.feed("\x1b[?1049l");
        // Scroll-region shift of the parent drags a child that
        // sits below the region.
        VtGrid scr(40, 12);
        scr.feed("\x1b[5;1H"); // parent row 4
        place(scr, "i=60,p=1,a=T,c=2,r=1,s=2,v=2,f=24",
              solid(255, 0, 0));
        place(scr, "i=61,p=1,a=T,c=2,r=1,s=2,v=2,f=24,"
                   "P=60,Q=1,H=0,V=2",
              solid(0, 255, 0));
        scr.feed("\x1b[1;5r\x1b[S"); // region rows 0-4 up one
        {
            const QStringList ls =
                scr.plainText().split(QLatin1Char('\n'));
            // plainText line 0 is the line the region scroll
            // pushed into scrollback; parent screen row 3,
            // child dragged to screen row 5.
            check(ls.size() > 6 && ls[4].startsWith(half)
                      && ls[6].startsWith(half),
                  "kitty relative child follows region scroll");
        }
        scr.feed("\x1b_Ga=d,d=i,i=61\x1b\\");
        check(scr.plainText().count(half) == 2,
              "kitty below-region record does not drift");
        // Depth cap: 32 relative links OK, the 33rd ETOODEEP.
        VtGrid deep(40, 10);
        place(deep, "i=100,p=1,a=T,c=1,r=1,s=2,v=2,f=24",
              solid(255, 0, 0));
        bool deepOk = true;
        for (int k = 1; k <= 33; ++k) {
            place(deep, QByteArray("i=") + QByteArray::number(100 + k)
                            + ",a=t,s=2,v=2,f=24",
                  solid(0, 255, 0));
            deep.feed("\x1b_Ga=p,i="
                      + QByteArray::number(100 + k)
                      + ",p=1,P=" + QByteArray::number(99 + k)
                      + ",Q=1,H=0,V=0,c=1,r=1\x1b\\");
            ev = deep.takeEvents();
            const bool ok = ev.responses.last().contains(
                k <= 32 ? "OK" : "ETOODEEP");
            deepOk = deepOk && ok;
        }
        check(deepOk, "kitty relative depth 32 OK, 33 ETOODEEP");
    }

    // Kitty virtual placements (U=1, Unicode placeholders):
    // the placement records a cell grid and draws nothing;
    // printed U+10EEEE cells render their tiles. Foreground
    // colour = image id (indexed or truecolour), underline
    // colour = placement id, diacritics = row/column/MSB.
    {
        const QString half = QStringLiteral("\u2580");
        auto solid = [](int r, int g, int b) {
            QByteArray px;
            for (int i = 0; i < 4; ++i) {
                px.append(char(r)); px.append(char(g));
                px.append(char(b));
            }
            return px.toBase64();
        };
        auto place = [&](VtGrid& g, const QByteArray& ctrl,
                         const QByteArray& b64) {
            g.feed("\x1b_G" + ctrl + ";" + b64 + "\x1b\\");
        };
        // Placeholder cell with the given diacritic code
        // points (0x0305 = value 0, 0x030d = 1, 0x030e = 2).
        auto ph = [](std::initializer_list<uint> ds) {
            QVector<char32_t> cps{char32_t(0x10eeee)};
            for (uint d : ds) cps.append(char32_t(d));
            return QString::fromUcs4(cps.constData(),
                                     cps.size()).toUtf8();
        };
        // a=T,U=1: OK, cursor unmoved, nothing drawn; then
        // placeholder cells (indexed fg = id) render tiles,
        // and plainText keeps the placeholders as received.
        VtGrid vp(40, 10);
        place(vp, "i=70,a=T,U=1,c=2,r=1,s=2,v=2,f=24",
              solid(255, 0, 0));
        auto ev = vp.takeEvents();
        check(ev.responses.last().contains("OK")
                  && vp.cursorRow() == 0 && vp.cursorCol() == 0
                  && !vp.plainText().contains(half),
              "kitty virtual a=T: OK, cursor unmoved, no draw");
        vp.feed("\x1b[38;5;70m" + ph({0x0305, 0x0305})
                + ph({0x0305, 0x030d}) + "\x1b[m");
        check(vp.cursorCol() == 2
                  && vp.richText("#fff", "#000").count(half) == 2
                  && vp.richText("#fff", "#000")
                         .contains(QStringLiteral("#ff0000"))
                  && vp.plainText().contains(
                         QString::fromUcs4(U"\U0010eeee")),
              "kitty placeholders render tiles, text kept");
        // Inference: no diacritics continues the left cell;
        // row-only diacritic starts that row at column 0 and
        // the next bare cell continues it. Truecolour fg.
        VtGrid vi(40, 10);
        place(vi, "i=71,a=T,U=1,c=2,r=2,s=2,v=2,f=24",
              solid(0, 255, 0));
        vi.feed("\x1b[38;2;0;0;71m" + ph({}) + ph({})
                + "\r\n" + ph({0x030d}) + ph({}) + "\x1b[m");
        check(vi.richText("#fff", "#000").count(half) == 4
                  && vi.richText("#fff", "#000")
                         .contains(QStringLiteral("#00ff00")),
              "kitty placeholder diacritic inference");
        // Placement id in the underline colour (SGR 58):
        // matching id renders, a different one is blank.
        VtGrid vpl(40, 10);
        place(vpl, "i=72,p=5,a=T,U=1,c=1,r=1,s=2,v=2,f=24",
              solid(0, 0, 255));
        vpl.feed("\x1b[38;5;72m\x1b[58;5;5m"
                 + ph({0x0305, 0x0305}) + "\x1b[m");
        check(vpl.richText("#fff", "#000").count(half) == 1
                  && vpl.richText("#fff", "#000")
                         .contains(QStringLiteral("#0000ff")),
              "kitty placeholder placement id via underline");
        VtGrid vpw(40, 10);
        place(vpw, "i=72,p=5,a=T,U=1,c=1,r=1,s=2,v=2,f=24",
              solid(0, 0, 255));
        vpw.feed("\x1b[38;5;72m\x1b[58;5;9m"
                 + ph({0x0305, 0x0305}) + "\x1b[m");
        check(vpw.richText("#fff", "#000").count(half) == 0,
              "kitty placeholder wrong placement id is blank");
        // No virtual placement / unknown image: blank, never
        // a glyph. U=1 without an id is EINVAL; a=p,U=1 for
        // a missing image is ENOENT.
        VtGrid vu(40, 10);
        vu.feed("\x1b[38;5;99m" + ph({0x0305, 0x0305})
                + "\x1b[m");
        check(vu.richText("#fff", "#000").count(half) == 0
                  && !vu.richText("#fff", "#000")
                          .contains(QString::fromUcs4(
                              U"\U0010eeee")),
              "kitty placeholder without placement is blank");
        place(vu, "a=T,U=1,c=1,r=1,s=2,v=2,f=24",
              solid(255, 0, 0));
        ev = vu.takeEvents();
        check(ev.responses.isEmpty()
                  || ev.responses.last().contains("EINVAL"),
              "kitty virtual without image id: EINVAL");
        vu.feed("\x1b_Ga=p,i=99,U=1,c=1,r=1\x1b\\");
        ev = vu.takeEvents();
        check(ev.responses.last().contains("ENOENT"),
              "kitty virtual a=p unknown image: ENOENT");
        // Delete by id blanks the rendering, keeps the text;
        // a=p,U=1 re-creates the virtual placement and the
        // same placeholder cells render again.
        vp.feed("\x1b_Ga=d,d=i,i=70\x1b\\");
        check(vp.richText("#fff", "#000").count(half) == 0
                  && vp.plainText().contains(
                         QString::fromUcs4(U"\U0010eeee")),
              "kitty virtual delete blanks tiles, keeps text");
        vp.feed("\x1b_Ga=p,i=70,U=1,c=2,r=1\x1b\\");
        check(vp.richText("#fff", "#000").count(half) == 2,
              "kitty virtual re-place revives placeholder tiles");
        // Image id above 2^24: MSB diacritic (value 1).
        VtGrid vm(40, 10);
        place(vm, "i=16777221,a=T,U=1,c=1,r=1,s=2,v=2,f=24",
              solid(255, 255, 0));
        vm.feed("\x1b[38;2;0;0;5m"
                + ph({0x0305, 0x0305, 0x030d}) + "\x1b[m");
        check(vm.richText("#fff", "#000").count(half) == 1
                  && vm.richText("#fff", "#000")
                         .contains(QStringLiteral("#ffff00")),
              "kitty placeholder image-id MSB diacritic");
        // A prepend-class diacritic (U+10A38 = value 284)
        // still joins the placeholder cell.
        VtGrid vd(40, 10);
        place(vd, "i=73,a=T,U=1,c=1,r=285,s=2,v=2,f=24",
              solid(255, 0, 255));
        vd.feed("\x1b[38;5;73m" + ph({0x10a38, 0x0305})
                + "\x1b[m");
        check(vd.cursorCol() == 1
                  && vd.richText("#fff", "#000").count(half) == 1,
              "kitty prepend-class diacritic joins placeholder");
        // Source rectangle on a virtual placement: only the
        // right half (blue) of a red/blue image is sampled.
        VtGrid vs(40, 10);
        QByteArray px;
        for (int y = 0; y < 2; ++y)
            for (int x = 0; x < 4; ++x) {
                px.append(char(x < 2 ? 255 : 0));
                px.append(char(0));
                px.append(char(x < 2 ? 0 : 255));
            }
        place(vs, "i=74,a=T,U=1,c=1,r=1,s=4,v=2,f=24,x=2,w=2",
              px.toBase64());
        vs.feed("\x1b[38;5;74m" + ph({0x0305, 0x0305})
                + "\x1b[m");
        check(vs.richText("#fff", "#000")
                      .contains(QStringLiteral("#0000ff"))
                  && !vs.richText("#fff", "#000")
                          .contains(QStringLiteral("#ff0000")),
              "kitty virtual source rectangle sampled");
        // Placeholder cells scroll into scrollback as text
        // and still render there; ED does not delete the
        // virtual placement.
        VtGrid vsc(40, 5);
        place(vsc, "i=75,a=T,U=1,c=1,r=1,s=2,v=2,f=24",
              solid(0, 255, 255));
        vsc.feed("\x1b[38;5;75m" + ph({0x0305, 0x0305})
                 + "\x1b[m\r\n");
        for (int i = 0; i < 8; ++i) vsc.feed("line\r\n");
        check(vsc.scrollbackLines() > 0
                  && vsc.richText("#fff", "#000").count(half)
                         == 1,
              "kitty placeholder renders from scrollback");
        vsc.feed("\x1b[2J\x1b[H\x1b[38;5;75m"
                 + ph({0x0305, 0x0305}) + "\x1b[m");
        check(vsc.richText("#fff", "#000").count(half) == 2,
              "kitty ED keeps virtual placement");
        // d=a deletes virtual placements too.
        vsc.feed("\x1b_Ga=d,d=a\x1b\\");
        check(vsc.richText("#fff", "#000").count(half) == 0,
              "kitty d=a deletes virtual placements");
    }

    // Backend batch1058: colon-form SGR (ITU T.416 subparams,
    // emitted by kitty/wezterm-style apps) must not reset the
    // pen. csiDispatch split params on ';' only, so the whole
    // "38:5:196" token failed toInt() -> 0 = SGR reset: bold set
    // earlier in the same sequence was wiped and no colour was
    // applied. Same for 48:/58: colours, truecolour with the
    // empty colour-space id (38:2::r:g:b), and underline style
    // 4:3 / 4:0.
    {
        VtGrid g(40, 6);
        g.feed("\x1b[1;38:5:196mred\x1b[m");
        check(g.richText("#fff", "#000")
                  .contains(QStringLiteral("color:#ff0000"))
                  && g.richText("#fff", "#000")
                         .contains(QStringLiteral("font-weight:bold")),
              "colon SGR 38:5:196 is red, keeps bold");
        VtGrid t(40, 6);
        t.feed("\x1b[38:2::0:128:255mtrue\x1b[m");
        check(t.richText("#fff", "#000")
                  .contains(QStringLiteral("color:#0080ff")),
              "colon SGR 38:2::0:128:255 truecolour");
        VtGrid b(40, 6);
        b.feed("\x1b[48:5:21mbg\x1b[m");
        check(b.richText("#fff", "#000")
                  .contains(QStringLiteral(
                      "background-color:#0000ff")),
              "colon SGR 48:5:21 background");
        VtGrid u(40, 6);
        u.feed("\x1b[4:3;58:5:9mcurly\x1b[m");
        check(u.richText("#fff", "#000")
                  .contains(QStringLiteral("underline"))
                  && u.richText("#fff", "#000")
                         .contains(QStringLiteral(
                             "text-decoration-color:#ff0000")),
              "colon SGR 4:3 underline + 58:5:9 colour");
        VtGrid n(40, 6);
        n.feed("\x1b[4mplain\x1b[4:0moff\x1b[m");
        check(n.richText("#fff", "#000")
                  .count(QStringLiteral("underline")) == 1,
              "colon SGR 4:0 turns underline off");
        // Semicolon form unchanged.
        VtGrid s(40, 6);
        s.feed("\x1b[38;5;196msemi\x1b[m");
        check(s.richText("#fff", "#000")
                  .contains(QStringLiteral("color:#ff0000")),
              "semicolon SGR 38;5;196 still red");
    }

    // Device reports: DA (sixel attribute), DSR cursor
    // position, window size in chars and pixels.
    {
        VtGrid g(40, 6);
        g.setCellPixelSize(8, 16);
        g.feed("ab\x1b[c");
        auto ev = g.takeEvents();
        check(ev.responses.size() == 1
                  && ev.responses[0] == QByteArray("\x1b[?62;4;22c"),
              "DA1 answers VT220+colour+sixel");
        g.feed("\x1b[6n\x1b[18t\x1b[16t\x1b[14t");
        ev = g.takeEvents();
        check(ev.responses.size() == 4
                  && ev.responses[0] == QByteArray("\x1b[1;3R")
                  && ev.responses[1] == QByteArray("\x1b[8;6;40t")
                  && ev.responses[2] == QByteArray("\x1b[6;16;8t")
                  && ev.responses[3] == QByteArray("\x1b[4;96;320t"),
              "DSR and window reports answer real geometry");
    }

    std::printf("%s: %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
