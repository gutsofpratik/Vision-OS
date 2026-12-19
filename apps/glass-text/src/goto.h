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
// final empty line, exactly as the status bar counts them.
namespace textgoto {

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
    return int(text.count(QLatin1Char('\n'))) + 1;
}

// 1-based line containing a UTF-16 offset (clamped into range).
inline int lineAtOffset(const QString& text, int offset) {
    offset = std::clamp(offset, 0, int(text.size()));
    return int(text.left(offset).count(QLatin1Char('\n'))) + 1;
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
    t.totalLines = lineCount(text);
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
    qint64 wanted = relative
        ? qint64(lineAtOffset(text, currentOffset))
              + (negative ? -line : line)
        : line;
    qint64 clampedLine = std::clamp<qint64>(wanted, 1, t.totalLines);
    t.clamped = clampedLine != wanted;
    t.line = int(clampedLine);

    // Walk to the target line's start.
    int start = 0;
    for (int i = 1; i < t.line; ++i)
        start = int(text.indexOf(QLatin1Char('\n'), start)) + 1;
    int end = int(text.indexOf(QLatin1Char('\n'), start));
    if (end < 0) end = int(text.size());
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
