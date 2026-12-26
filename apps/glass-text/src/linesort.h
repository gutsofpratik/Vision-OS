#pragma once
#include <QString>
#include <QStringList>
#include <algorithm>

// Sort Lines (format capsule / Ctrl+Shift+A / Ctrl+Shift+D).
// Pure header so the harness can test it without the editor
// surface, like goto.h and history.h.
//
// Scope: with a selection, the lines it touches are sorted (the
// selection expands to whole lines; a selection ending exactly
// at a line start does not pull that line in). With no selection
// the whole document sorts. A final newline is a terminator, not
// an extra empty line, so it stays at the end instead of sorting
// to the top; interior blank lines sort first ascending (last
// descending), like any other empty string.
//
// Order is the order a person reads a list in, not byte order:
// case-folded (Apple / banana / Cherry interleave), and runs of
// digits compare by value (item2 before item10, a01 before a1b
// only via what follows the number). Lines that compare equal —
// duplicates, or "a" vs "A" — keep their original relative order
// in BOTH directions (stable sort; descending inverts the
// comparison, it does not reverse the list).
//
// The result carries the exact range to replace in the document
// (rangeStart..rangeEnd, including the block's trailing newline
// when it has one) plus the selection to show afterwards (the
// sorted lines, without that newline), so the caller edits via
// replaceRange under one forced history snapshot — one Undo
// restores the pre-sort text. `changed` is false when the lines
// were already in order, so the caller records no phantom undo
// step and can say "already sorted" instead.
namespace textsort {

struct Result {
    bool changed = false;
    int lineCount = 0;     // lines in the sorted block
    int rangeStart = 0;    // UTF-16 offsets into the document
    int rangeEnd = 0;      // includes trailing newline if present
    QString replacement;   // sorted block, newline included if any
    int selectionStart = 0; // sorted lines, for selectAndShow
    int selectionEnd = 0;
};

namespace detail {
// Next Unicode code point at pos (advances pos past it), so
// astral characters order by code point, not by surrogate value.
inline uint32_t nextCodePoint(const QString& s, int& pos) {
    const QChar c = s[pos++];
    if (c.isHighSurrogate() && pos < s.size()
        && s[pos].isLowSurrogate())
        return QChar::surrogateToUcs4(c, s[pos++]);
    return c.unicode();
}

// <0 / 0 / >0: case-folded, digit runs by numeric value.
inline int compareLines(const QString& a, const QString& b) {
    const QString fa = a.toCaseFolded(), fb = b.toCaseFolded();
    int i = 0, j = 0;
    while (i < fa.size() && j < fb.size()) {
        if (fa[i].isDigit() && fb[j].isDigit()) {
            int iEnd = i, jEnd = j;
            while (iEnd < fa.size() && fa[iEnd].isDigit()) ++iEnd;
            while (jEnd < fb.size() && fb[jEnd].isDigit()) ++jEnd;
            // Numeric value: strip leading zeros, longer wins,
            // then digit by digit on equal length. Digits are
            // compared by digitValue(), not code point, so a
            // non-ASCII decimal digit (Arabic-Indic, Devanagari)
            // sorts by its value and its zero is a zero. Equal
            // values (a01 vs a1) fall through to what follows
            // the run.
            int iNum = i, jNum = j;
            while (iNum < iEnd && fa[iNum].digitValue() == 0) ++iNum;
            while (jNum < jEnd && fb[jNum].digitValue() == 0) ++jNum;
            const int iLen = iEnd - iNum, jLen = jEnd - jNum;
            if (iLen != jLen) return iLen < jLen ? -1 : 1;
            for (int k = 0; k < iLen; ++k) {
                const int da = fa[iNum + k].digitValue();
                const int db = fb[jNum + k].digitValue();
                if (da != db) return da < db ? -1 : 1;
            }
            i = iEnd;
            j = jEnd;
            continue;
        }
        const uint32_t ca = nextCodePoint(fa, i);
        const uint32_t cb = nextCodePoint(fb, j);
        if (ca != cb) return ca < cb ? -1 : 1;
    }
    if (i < fa.size()) return 1;  // b is a prefix of a
    if (j < fb.size()) return -1; // a is a prefix of b
    return 0;
}
} // namespace detail

inline Result sortLines(const QString& text, int selectionStart,
                        int selectionEnd, bool descending) {
    Result r;
    const int size = int(text.size());
    int start = std::clamp(selectionStart, 0, size);
    int end = std::clamp(selectionEnd, 0, size);
    if (end < start) std::swap(start, end);
    if (start == end) { // no selection: the whole document
        start = 0;
        end = size;
    }
    // Expand to whole lines. A selection ending at a line start
    // (just past a newline) ends on the line that newline
    // terminates — the next line is not part of the block.
    r.rangeStart = start == 0
        ? 0
        : int(text.lastIndexOf(QLatin1Char('\n'), start - 1)) + 1;
    const int anchor = (end > start && text[end - 1] == QLatin1Char('\n'))
        ? end - 1
        : end;
    int lineEnd = int(text.indexOf(QLatin1Char('\n'), anchor));
    if (lineEnd < 0) lineEnd = size;
    const bool trailingNewline = lineEnd < size;
    r.rangeEnd = trailingNewline ? lineEnd + 1 : size;

    QStringList lines = text.mid(r.rangeStart, lineEnd - r.rangeStart)
                            .split(QLatin1Char('\n'));
    r.lineCount = int(lines.size());
    std::stable_sort(lines.begin(), lines.end(),
                     [descending](const QString& a, const QString& b) {
                         const int c = detail::compareLines(a, b);
                         return descending ? c > 0 : c < 0;
                     });
    const QString joined = lines.join(QLatin1Char('\n'));
    r.replacement = trailingNewline
        ? joined + QLatin1Char('\n')
        : joined;
    r.changed = r.replacement
        != text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    r.selectionStart = r.rangeStart;
    r.selectionEnd = r.rangeStart + int(joined.size());
    return r;
}

} // namespace textsort
