#include "vtgrid.h"
#include <QUrl>
#include <algorithm>

static const int kAnsi[16] = {
    0x000000, 0xcd0000, 0x00cd00, 0xcdcd00, 0x0000ee, 0xcd00cd,
    0x00cdcd, 0xe5e5e5, 0x7f7f7f, 0xff0000, 0x00ff00, 0xffff00,
    0x5c5cff, 0xff00ff, 0x00ffff, 0xffffff};
static int color256(int n) {
    if (n < 16) return kAnsi[n];
    if (n >= 232) { int v = 8 + (n - 232) * 10; return (v << 16) | (v << 8) | v; }
    n -= 16;
    auto c = [](int v) { return v == 0 ? 0 : 55 + v * 40; };
    return (c(n / 36) << 16) | (c((n / 6) % 6) << 8) | c(n % 6);
}

VtGrid::VtGrid(int cols, int rows)
    : m_cols(qBound(20, cols, 500)), m_rows(qBound(5, rows, 200)) {
    m_screen.fill(blankLine(), m_rows);
    m_scrollBottom = m_rows - 1;
}
VtGrid::VtGrid(const VtGrid& o) { *this = o; }
VtGrid& VtGrid::operator=(const VtGrid& o) {
    if (this == &o) return *this;
    m_cols = o.m_cols; m_rows = o.m_rows;
    m_screen = o.m_screen; m_savedScreen = o.m_savedScreen;
    m_scrollback = o.m_scrollback;
    m_cx = o.m_cx; m_cy = o.m_cy;
    m_savedCx = o.m_savedCx; m_savedCy = o.m_savedCy;
    m_scrollTop = o.m_scrollTop; m_scrollBottom = o.m_scrollBottom;
    m_alt = o.m_alt; m_wrapPending = o.m_wrapPending;
    m_wrapMode = o.m_wrapMode; m_cursorVisible = o.m_cursorVisible;
    m_pen = o.m_pen; m_savedPen = o.m_savedPen;
    m_state = o.m_state; m_csi = o.m_csi; m_osc = o.m_osc;
    m_events = o.m_events; m_marks = o.m_marks;
    m_scrolledTotal = o.m_scrolledTotal;
    m_trimmedTotal = o.m_trimmedTotal;
    m_decoder = QStringDecoder(QStringDecoder::Utf8);
    return *this;
}
VtGrid::Line VtGrid::blankLine() const {
    Line line(m_cols);
    for (Cell& c : line) { c.bg = m_pen.bg; }
    return line;
}
void VtGrid::clear() {
    m_scrollback.clear();
    m_screen.fill(blankLine(), m_rows);
    m_cx = m_cy = 0; m_wrapPending = false;
    // plainText() restarts at the screen: every scrolled line is
    // now "trimmed" and no mark survives.
    m_trimmedTotal = m_scrolledTotal;
    if (!m_marks.isEmpty()) {
        m_marks.clear();
        m_events.marksChanged = true;
    }
}
QVector<VtGrid::PromptMark> VtGrid::promptMarks() const {
    QVector<PromptMark> out;
    for (const StoredMark& s : m_marks) {
        const qint64 line = s.line - m_trimmedTotal;
        if (line < 0) continue; // trimmed out of scrollback
        PromptMark m;
        m.line = int(line);
        m.commandLine = s.commandLine < 0
            ? -1 : int(qMax<qint64>(0, s.commandLine - m_trimmedTotal));
        m.exitCode = s.exitCode;
        m.finished = s.finished;
        out.append(m);
    }
    return out;
}
void VtGrid::resize(int cols, int rows) {
    cols = qBound(20, cols, 500); rows = qBound(5, rows, 200);
    if (cols == m_cols && rows == m_rows) return;
    auto fit = [&](QVector<Line>& g) {
        g.resize(rows);
        for (Line& line : g) line.resize(cols);
    };
    fit(m_screen);
    if (!m_savedScreen.isEmpty()) fit(m_savedScreen);
    m_cols = cols; m_rows = rows;
    m_cx = qMin(m_cx, cols - 1); m_cy = qMin(m_cy, rows - 1);
    m_scrollTop = 0; m_scrollBottom = rows - 1;
    m_wrapPending = false;
}
VtGrid::Events VtGrid::takeEvents() {
    Events e = m_events; m_events = Events(); return e;
}
void VtGrid::scrollUp(int n, int top, int bottom) {
    n = qMin(n, bottom - top + 1);
    if (!m_alt && top == 0) { // main screen: lines enter scrollback
        for (int i = 0; i < n; ++i) m_scrollback.append(m_screen[top + i]);
        m_scrolledTotal += n;
        while (m_scrollback.size() > 2000) {
            m_scrollback.removeFirst();
            m_trimmedTotal++;
        }
        // Trimming shifts every surviving mark's plainText() index:
        // tell the backend to re-emit them.
        if (!m_marks.isEmpty() && m_marks.first().line < m_trimmedTotal)
            m_events.marksChanged = true;
    }
    for (int y = top; y <= bottom - n; ++y) m_screen[y] = m_screen[y + n];
    for (int y = bottom - n + 1; y <= bottom; ++y)
        m_screen[y] = blankLine();
}
void VtGrid::scrollDown(int n, int top, int bottom) {
    n = qMin(n, bottom - top + 1);
    for (int y = bottom; y >= top + n; --y) m_screen[y] = m_screen[y - n];
    for (int y = top; y < top + n; ++y) m_screen[y] = blankLine();
}
void VtGrid::lineFeed() {
    m_wrapPending = false;
    if (m_cy == m_scrollBottom) scrollUp(1, m_scrollTop, m_scrollBottom);
    else if (m_cy < m_rows - 1) m_cy++;
}
void VtGrid::putChar(const QString& ch) {
    if (m_wrapPending) {
        m_cx = 0;
        lineFeed();
    }
    Cell cell = m_pen; cell.ch = ch;
    m_screen[m_cy][m_cx] = cell;
    if (m_cx == m_cols - 1) {
        if (m_wrapMode) m_wrapPending = true;
    } else m_cx++;
}
void VtGrid::eraseInLine(int mode) {
    const int from = mode == 0 ? m_cx : 0;
    const int to = mode == 1 ? m_cx : m_cols - 1;
    for (int x = from; x <= to; ++x) {
        Cell c; c.bg = m_pen.bg; m_screen[m_cy][x] = c;
    }
}
void VtGrid::eraseInDisplay(int mode) {
    if (mode == 3) { // clear scrollback; screen (and its marks) stay
        m_scrollback.clear();
        m_trimmedTotal = m_scrolledTotal;
        const int before = int(m_marks.size());
        m_marks.erase(std::remove_if(m_marks.begin(), m_marks.end(),
                                     [&](const StoredMark& s) {
                                         return s.line < m_scrolledTotal;
                                     }),
                      m_marks.end());
        if (int(m_marks.size()) != before) m_events.marksChanged = true;
    }
    if (mode == 0) {
        eraseInLine(0);
        for (int y = m_cy + 1; y < m_rows; ++y) m_screen[y] = blankLine();
    } else if (mode == 1) {
        eraseInLine(1);
        for (int y = 0; y < m_cy; ++y) m_screen[y] = blankLine();
    } else {
        for (int y = 0; y < m_rows; ++y) m_screen[y] = blankLine();
    }
}
void VtGrid::applySgr(const QVector<int>& p) {
    if (p.isEmpty()) { m_pen = Cell(); return; }
    for (int i = 0; i < p.size(); ++i) {
        const int v = p[i];
        if (v == 0) m_pen = Cell();
        else if (v == 1) m_pen.bold = true;
        else if (v == 2) m_pen.dim = true;
        else if (v == 3) m_pen.italic = true;
        else if (v == 4) m_pen.underline = true;
        else if (v == 7) m_pen.reverse = true;
        else if (v == 9) m_pen.strike = true;
        else if (v == 22) { m_pen.bold = false; m_pen.dim = false; }
        else if (v == 23) m_pen.italic = false;
        else if (v == 24) m_pen.underline = false;
        else if (v == 27) m_pen.reverse = false;
        else if (v == 29) m_pen.strike = false;
        else if (v >= 30 && v <= 37) m_pen.fg = kAnsi[v - 30];
        else if (v == 39) m_pen.fg = -1;
        else if (v >= 40 && v <= 47) m_pen.bg = kAnsi[v - 40];
        else if (v == 49) m_pen.bg = -1;
        else if (v >= 90 && v <= 97) m_pen.fg = kAnsi[v - 90 + 8];
        else if (v >= 100 && v <= 107) m_pen.bg = kAnsi[v - 100 + 8];
        else if ((v == 38 || v == 48) && i + 1 < p.size()) {
            int& target = v == 38 ? m_pen.fg : m_pen.bg;
            if (p[i + 1] == 5 && i + 2 < p.size()) {
                target = color256(qBound(0, p[i + 2], 255)); i += 2;
            } else if (p[i + 1] == 2 && i + 4 < p.size()) {
                target = (qBound(0, p[i + 2], 255) << 16)
                       | (qBound(0, p[i + 3], 255) << 8)
                       | qBound(0, p[i + 4], 255);
                i += 4;
            }
        }
    }
}
void VtGrid::setAlternate(bool on) {
    if (on == m_alt) return;
    if (on) {
        m_savedScreen = m_screen;
        m_savedCx = m_cx; m_savedCy = m_cy;
        m_screen.fill(blankLine(), m_rows);
        m_alt = true;
    } else {
        m_screen = m_savedScreen.isEmpty()
            ? QVector<Line>(m_rows, blankLine()) : m_savedScreen;
        m_savedScreen.clear();
        m_cx = m_savedCx; m_cy = m_savedCy;
        m_alt = false;
    }
    m_scrollTop = 0; m_scrollBottom = m_rows - 1;
    m_wrapPending = false;
}
void VtGrid::csiDispatch(const QByteArray& raw, char finalByte) {
    const bool priv = raw.startsWith('?');
    QVector<int> p;
    for (const QByteArray& part :
         raw.mid(priv ? 1 : 0).split(';'))
        p.append(part.isEmpty() ? 0 : part.toInt());
    auto arg = [&](int i, int dflt) {
        return i < p.size() && p[i] > 0 ? p[i] : dflt;
    };
    m_wrapPending = false;
    switch (finalByte) {
    case 'A': m_cy = qMax(0, m_cy - arg(0, 1)); break;
    case 'B': case 'e': m_cy = qMin(m_rows - 1, m_cy + arg(0, 1)); break;
    case 'C': case 'a': m_cx = qMin(m_cols - 1, m_cx + arg(0, 1)); break;
    case 'D': m_cx = qMax(0, m_cx - arg(0, 1)); break;
    case 'E': m_cy = qMin(m_rows - 1, m_cy + arg(0, 1)); m_cx = 0; break;
    case 'F': m_cy = qMax(0, m_cy - arg(0, 1)); m_cx = 0; break;
    case 'G': case '`': m_cx = qBound(0, arg(0, 1) - 1, m_cols - 1); break;
    case 'H': case 'f':
        m_cy = qBound(0, arg(0, 1) - 1, m_rows - 1);
        m_cx = qBound(0, arg(1, 1) - 1, m_cols - 1); break;
    case 'd': m_cy = qBound(0, arg(0, 1) - 1, m_rows - 1); break;
    case 'J': eraseInDisplay(p.isEmpty() ? 0 : p[0]); break;
    case 'K': eraseInLine(p.isEmpty() ? 0 : p[0]); break;
    case 'X':
        for (int x = m_cx; x < qMin(m_cols, m_cx + arg(0, 1)); ++x) {
            Cell c; c.bg = m_pen.bg; m_screen[m_cy][x] = c;
        } break;
    case 'P': { // delete chars, shift left
        Line& line = m_screen[m_cy];
        const int n = qMin(arg(0, 1), m_cols - m_cx);
        for (int x = m_cx; x < m_cols - n; ++x) line[x] = line[x + n];
        for (int x = m_cols - n; x < m_cols; ++x) {
            Cell c; c.bg = m_pen.bg; line[x] = c;
        } } break;
    case '@': { // insert blank chars, shift right
        Line& line = m_screen[m_cy];
        const int n = qMin(arg(0, 1), m_cols - m_cx);
        for (int x = m_cols - 1; x >= m_cx + n; --x) line[x] = line[x - n];
        for (int x = m_cx; x < m_cx + n; ++x) {
            Cell c; c.bg = m_pen.bg; line[x] = c;
        } } break;
    case 'L': if (m_cy >= m_scrollTop && m_cy <= m_scrollBottom)
                  scrollDown(arg(0, 1), m_cy, m_scrollBottom); break;
    case 'M': if (m_cy >= m_scrollTop && m_cy <= m_scrollBottom)
                  scrollUp(arg(0, 1), m_cy, m_scrollBottom); break;
    case 'S': scrollUp(arg(0, 1), m_scrollTop, m_scrollBottom); break;
    case 'T': scrollDown(arg(0, 1), m_scrollTop, m_scrollBottom); break;
    case 'm': applySgr(p); break;
    case 'r':
        m_scrollTop = qBound(0, arg(0, 1) - 1, m_rows - 1);
        m_scrollBottom = qBound(m_scrollTop, arg(1, m_rows) - 1, m_rows - 1);
        m_cx = m_cy = 0; break;
    case 's': m_savedCx = m_cx; m_savedCy = m_cy; m_savedPen = m_pen; break;
    case 'u': m_cx = m_savedCx; m_cy = m_savedCy; m_pen = m_savedPen; break;
    case 'h': case 'l': {
        const bool on = finalByte == 'h';
        for (int v : p) {
            if (!priv) continue;
            if (v == 25) m_cursorVisible = on;
            else if (v == 7) m_wrapMode = on;
            else if (v == 1049 || v == 47 || v == 1047) setAlternate(on);
        } } break;
    default: break; // modes/reports we do not implement: consumed
    }
}
void VtGrid::oscDispatch(const QString& osc) {
    const int semi = osc.indexOf(QLatin1Char(';'));
    if (semi <= 0) return;
    const QString code = osc.left(semi), payload = osc.mid(semi + 1);
    if ((code == QStringLiteral("0") || code == QStringLiteral("2"))
        && !payload.trimmed().isEmpty())
        m_events.titles.append(payload.trimmed());
    else if (code == QStringLiteral("7"))
        m_events.cwds.append(QUrl(payload).toLocalFile());
    else if (code == QStringLiteral("133"))
        shellMark(payload);
}
// OSC 133 shell integration (FinalTerm/iTerm2/kitty/VTE dialect):
// A = prompt starts here, B = prompt ends / input starts,
// C = command output starts, D[;exit] = command finished.
// Extra ;-fields (kitty aid=, cl=, …) are ignored.
void VtGrid::shellMark(const QString& payload) {
    if (m_alt) return; // full-screen apps own the screen, not prompts
    const QStringList fields = payload.split(QLatin1Char(';'));
    if (fields.isEmpty() || fields[0].isEmpty()) return;
    const QChar kind = fields[0][0];
    const qint64 here = cursorEverLine();
    if (kind == QLatin1Char('A')) {
        // A redrawn prompt re-emits A on the same line: replace the
        // unfinished mark there instead of stacking duplicates.
        if (!m_marks.isEmpty() && !m_marks.last().finished
            && m_marks.last().line == here)
            m_marks.removeLast();
        StoredMark m; m.line = here;
        m_marks.append(m);
        while (m_marks.size() > 500) m_marks.removeFirst();
        m_events.marksChanged = true;
    } else if (kind == QLatin1Char('C')) {
        if (m_marks.isEmpty() || m_marks.last().finished) {
            StoredMark m; m.line = here; // C without A (partial setup)
            m_marks.append(m);
            while (m_marks.size() > 500) m_marks.removeFirst();
        }
        m_marks.last().commandLine = here;
        m_events.marksChanged = true;
    } else if (kind == QLatin1Char('D')) {
        if (m_marks.isEmpty()) return;
        StoredMark& m = m_marks.last();
        bool ok = false;
        const int code = fields.size() > 1 ? fields[1].toInt(&ok) : -1;
        m.exitCode = ok ? code : -1; // D may omit the status
        m.finished = true;
        m_events.marksChanged = true;
    }
    // B (input start) needs no record: the prompt line is the mark.
}
void VtGrid::feed(const QByteArray& bytes) {
    const QString text = m_decoder.decode(bytes);
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        switch (m_state) {
        case State::Ground:
            if (c == QLatin1Char('\x1b')) m_state = State::Esc;
            else if (c == QLatin1Char('\n') || c == QLatin1Char('\v')
                     || c == QLatin1Char('\f')) lineFeed();
            else if (c == QLatin1Char('\r')) { m_cx = 0; m_wrapPending = false; }
            else if (c == QLatin1Char('\b')) {
                m_cx = qMax(0, m_cx - 1); m_wrapPending = false; }
            else if (c == QLatin1Char('\t')) {
                m_cx = qMin(m_cols - 1, (m_cx / 8 + 1) * 8);
                m_wrapPending = false; }
            else if (c == QLatin1Char('\a')) m_events.bells++;
            else if (c.unicode() >= 0x20 && c.unicode() != 0x7f) {
                // Keep surrogate pairs in one cell.
                if (c.isHighSurrogate() && i + 1 < text.size()
                    && text[i + 1].isLowSurrogate())
                    putChar(text.mid(i++, 2));
                else putChar(QString(c));
            }
            break;
        case State::Esc:
            m_state = State::Ground;
            if (c == QLatin1Char('[')) { m_csi.clear(); m_state = State::Csi; }
            else if (c == QLatin1Char(']')) { m_osc.clear(); m_state = State::Osc; }
            else if (c == QLatin1Char('7')) {
                m_savedCx = m_cx; m_savedCy = m_cy; m_savedPen = m_pen; }
            else if (c == QLatin1Char('8')) {
                m_cx = m_savedCx; m_cy = m_savedCy; m_pen = m_savedPen; }
            else if (c == QLatin1Char('c')) { clear(); m_pen = Cell(); }
            else if (c == QLatin1Char('D')) lineFeed();
            else if (c == QLatin1Char('E')) { m_cx = 0; lineFeed(); }
            else if (c == QLatin1Char('M')) { // reverse index
                if (m_cy == m_scrollTop)
                    scrollDown(1, m_scrollTop, m_scrollBottom);
                else m_cy = qMax(0, m_cy - 1); }
            else if (c == QLatin1Char('(') || c == QLatin1Char(')')
                     || c == QLatin1Char('*') || c == QLatin1Char('+')
                     || c == QLatin1Char('#'))
                m_state = State::Charset; // consume designator
            break;
        case State::Charset: m_state = State::Ground; break;
        case State::Csi:
            if (c.unicode() >= 0x40 && c.unicode() <= 0x7e) {
                csiDispatch(m_csi, char(c.unicode()));
                m_state = State::Ground;
            } else m_csi.append(char(c.unicode()));
            break;
        case State::Osc:
            if (c == QLatin1Char('\a')) {
                oscDispatch(m_osc); m_state = State::Ground;
            } else if (c == QLatin1Char('\x1b')) m_state = State::OscEsc;
            else m_osc.append(c);
            break;
        case State::OscEsc:
            if (c == QLatin1Char('\\')) oscDispatch(m_osc);
            m_state = State::Ground;
            break;
        }
    }
}
static QString linePlain(const QVector<VtGrid::Cell>& line) {
    QString out;
    for (const VtGrid::Cell& c : line) out += c.ch;
    while (out.endsWith(QLatin1Char(' '))) out.chop(1);
    return out;
}
QString VtGrid::plainText() const {
    QStringList lines;
    for (const Line& l : m_scrollback) lines.append(linePlain(l));
    int last = m_rows - 1;
    while (last > m_cy && linePlain(m_screen[last]).isEmpty()) last--;
    for (int y = 0; y <= last; ++y) lines.append(linePlain(m_screen[y]));
    return lines.join(QLatin1Char('\n'));
}
QString VtGrid::richText(const QString& defaultFg,
                         const QString& defaultBg) const {
    auto css = [](int rgb) {
        return QStringLiteral("#%1").arg(rgb, 6, 16, QLatin1Char('0'));
    };
    QString out;
    auto emitLine = [&](const Line& line) {
        int end = line.size();
        while (end > 0 && line[end - 1].ch == QStringLiteral(" ")
               && line[end - 1].bg < 0 && !line[end - 1].reverse) end--;
        int x = 0;
        while (x < end) {
            const Cell& c = line[x];
            int y = x + 1;
            auto same = [&](const Cell& a, const Cell& b) {
                return a.fg == b.fg && a.bg == b.bg && a.bold == b.bold
                    && a.italic == b.italic && a.underline == b.underline
                    && a.reverse == b.reverse && a.dim == b.dim
                    && a.strike == b.strike;
            };
            while (y < end && same(line[y], c)) y++;
            QString text;
            for (int i = x; i < y; ++i) text += line[i].ch;
            QString fg = c.fg >= 0 ? css(c.fg) : defaultFg;
            QString bg = c.bg >= 0 ? css(c.bg) : defaultBg;
            if (c.reverse) std::swap(fg, bg);
            QString style = QStringLiteral("color:%1").arg(fg);
            if (c.bg >= 0 || c.reverse)
                style += QStringLiteral(";background-color:%1").arg(bg);
            if (c.bold) style += QStringLiteral(";font-weight:bold");
            if (c.italic) style += QStringLiteral(";font-style:italic");
            if (c.dim) style += QStringLiteral(";opacity:0.65");
            QString deco;
            if (c.underline) deco += QStringLiteral(" underline");
            if (c.strike) deco += QStringLiteral(" line-through");
            if (!deco.isEmpty())
                style += QStringLiteral(";text-decoration:%1").arg(deco);
            out += QStringLiteral("<span style=\"%1\">%2</span>")
                       .arg(style, text.toHtmlEscaped()
                                        .replace(QLatin1Char(' '),
                                                 QStringLiteral("&nbsp;")));
            x = y;
        }
        out += QStringLiteral("<br/>");
    };
    for (const Line& l : m_scrollback) emitLine(l);
    int last = m_rows - 1;
    while (last > m_cy && linePlain(m_screen[last]).isEmpty()) last--;
    for (int y = 0; y <= last; ++y) emitLine(m_screen[y]);
    return out;
}
