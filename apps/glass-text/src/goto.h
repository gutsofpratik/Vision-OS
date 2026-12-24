#pragma once
#include <QString>
#include <algorithm>

// Go to Line target resolution (Ctrl+G / click Ln,Col in the
// status bar). Pure header so the harness can test it without the
// editor surface, like history.h.
//
// Accepted input (whitespace tolerated):
//   "12"      line 12, whole line selected by the caller
//   "12:5"    line 12, column 5 ("12,5" also works)
//   "+5"/"-2" five lines down / two lines up from the cursor line
// Line and column are 1-based and clamp to the document instead
// of failing: "9999" on a 40-line file lands on line 40 and says
// so via `clamped`, it does not error or jump nowhere. Columns
// count Unicode code points (an astral emoji is one column) while
// `offset` stays in QString UTF-16 units, matching the editor's
// cursorPosition. Lines split on '\n'; a trailing newline makes a
// final empty line, exactly as the status bar counts them. A
// "\r\n" ending's '\r' belongs to the ending, not the line, so
// lineEnd/columns never land on it. Input is bounded
// (kMaxInputChars): the field has no length cap, and a pasted
// megabyte of digits must be refused, not copied and scanned
// whole on the GUI thread -- a real target is a few characters.
namespace textgoto {

inline constexpr int kMaxInputChars = 128;

struct Target {
    bool ok = false;
    QString error;      // human-readable, shown in the capsule
    int line = 1;       // resolved, clamped, 1-based
    int column = 1;     // resolved, clamped, 1-based (code points)
    bool hasColumn = false; // caller selects line vs places cursor
    bool clamped = false;   // requested line/column past the end
    int offset = 0;     // UTF-16 offset of line+column
    int lineStart = 0;  // UTF-16 offset of the line's first char
    int lineEnd = 0;    // UTF-16 offset past the line's last char
    int totalLines = 1;
};

inline int lineCount(const QString& text) {
    const qsizetype n = text.count(QLatin1Char('\n')) + 1;
    return int(std::min<qsizetype>(n, qsizetype(1) << 30));
}

// 1-based line containing a UTF-16 offset (clamped into range).
// Counts in place: copying the prefix allocated up to a
// whole document on the GUI thread for every relative jump.
inline int lineAtOffset(const QString& text, int offset) {
    offset = std::clamp(offset, 0, int(text.size()));
    int line = 1;
    for (int at = int(text.indexOf(QLatin1Char('\n'), 0));
         at >= 0 && at < offset;
         at = int(text.indexOf(QLatin1Char('\n'), at + 1)))
        ++line;
    return line;
}

namespace detail {
// Parse a run of decimal digits at pos, saturating instead of
// overflowing so "999999999999" clamps to the last line.
inline bool parseNumber(const QString& s, int& pos, qint64& value) {
    if (pos >= s.size() || !s[pos].isDigit()) return false;
    value = 0;
    while (pos < s.size() && s[pos].isDigit()) {
        value = std::min<qint64>(value * 10 + s[pos].digitValue(),
                                 qint64(1) << 40);
        ++pos;
    }
    return true;
}
inline void skipSpaces(const QString& s, int& pos) {
    while (pos < s.size() && s[pos].isSpace()) ++pos;
}
} // namespace detail

inline Target resolve(const QString& input, const QString& text,
                      int currentOffset) {
    Target t;
    if (input.size() > kMaxInputChars) {
        t.totalLines = lineCount(text);
        t.error = QStringLiteral("Not a line number — try 12 or 12:5");
        return t;
    }
    const QString s = input.trimmed();
    if (s.isEmpty()) {
        t.error = QStringLiteral("Type a line number");
        return t;
    }
    int pos = 0;
    qint64 line = 0, column = 1;
    bool relative = false, negative = false;
    if (s[pos] == QLatin1Char('+') || s[pos] == QLatin1Char('-')) {
        relative = true;
        negative = s[pos] == QLatin1Char('-');
        ++pos;
        detail::skipSpaces(s, pos);
    }
    if (!detail::parseNumber(s, pos, line)) {
        t.error = QStringLiteral("Not a line number — try 12 or 12:5");
        return t;
    }
    detail::skipSpaces(s, pos);
    if (pos < s.size()
        && (s[pos] == QLatin1Char(':') || s[pos] == QLatin1Char(','))) {
        if (relative) {
            t.error = QStringLiteral("Relative jumps take no column");
            return t;
        }
        ++pos;
        detail::skipSpaces(s, pos);
        if (!detail::parseNumber(s, pos, column)) {
            t.error = QStringLiteral("Column missing — try 12:5");
            return t;
        }
        t.hasColumn = true;
        detail::skipSpaces(s, pos);
    }
    if (pos != s.size()) {
        t.error = QStringLiteral("Not a line number — try 12 or 12:5");
        return t;
    }
    if (!relative && line == 0) {
        t.error = QStringLiteral("Lines start at 1");
        return t;
    }
    if (t.hasColumn && column == 0) {
        t.error = QStringLiteral("Columns start at 1");
        return t;
    }
    const qint64 wanted = relative
        ? qint64(lineAtOffset(text, currentOffset))
              + (negative ? -line : line)
        : line;

    // One walk over the document: count total lines and remember
    // the wanted line's span (or the last line's, when the target
    // clamps past the end). The old code scanned the whole text
    // for lineCount, copied the prefix for relative jumps, then
    // walked again -- three passes on the GUI thread per jump.
    int start = 0, end = int(text.size());
    int lastStart = 0, lastEnd = end;
    qint64 cur = 1;
    for (;;) {
        int nl = int(text.indexOf(QLatin1Char('\n'), start));
        int lineEnd = nl < 0 ? int(text.size()) : nl;
        // "\r\n": the CR is part of the ending, not the line.
        if (nl >= 0 && lineEnd > start
            && text[lineEnd - 1] == QLatin1Char('\r'))
            --lineEnd;
        lastStart = start;
        lastEnd = lineEnd;
        if (cur == wanted) { end = lineEnd; break; }
        if (nl < 0) break;
        start = nl + 1;
        ++cur;
    }
    // When the walk stopped at the wanted line the total is not
    // known yet; finish counting from there (still one pass).
    qint64 total = cur;
    if (cur == wanted) {
        for (int at = int(text.indexOf(QLatin1Char('\n'), start));
             at >= 0;
             at = int(text.indexOf(QLatin1Char('\n'), at + 1)))
            ++total;
    }
    t.totalLines = int(std::min<qint64>(total, qint64(1) << 30));
    const qint64 clampedLine = std::clamp<qint64>(wanted, 1, total);
    t.clamped = clampedLine != wanted;
    t.line = int(clampedLine);
    if (wanted > total) { start = lastStart; end = lastEnd; }
    if (wanted < 1) {
        // Relative jump above line 1: span is the first line.
        start = 0;
        int nl = int(text.indexOf(QLatin1Char('\n'), 0));
        end = nl < 0 ? int(text.size()) : nl;
        if (nl >= 0 && end > 0 && text[end - 1] == QLatin1Char('\r'))
            --end;
    }
    t.lineStart = start;
    t.lineEnd = end;

    // Column in code points -> UTF-16 offset, clamped to the line.
    qint64 wantedCol = t.hasColumn ? column : 1;
    int offset = start;
    qint64 col = 1;
    while (col < wantedCol && offset < end) {
        offset += text[offset].isHighSurrogate() && offset + 1 < end
                          && text[offset + 1].isLowSurrogate()
                      ? 2
                      : 1;
        ++col;
    }
    if (col < wantedCol) t.clamped = true;
    t.column = int(col);
    t.offset = offset;
    t.ok = true;
    return t;
}

} // namespace textgoto
