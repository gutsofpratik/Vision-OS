#pragma once
#include <QString>
#include <algorithm>

// Move / Duplicate Lines (Alt+Up/Down, Alt+Shift+Up/Down, and
// the format capsule's Lines menu). Pure header so the harness
// can test it without the editor surface, like linesort.h.
//
// Scope matches Sort Lines: with a selection, the lines it
// touches are the block (the selection expands to whole lines;
// a selection ending exactly at a line start does not pull that
// line in). With no selection the cursor's line is the block
// and the cursor keeps its column in the moved/duplicated line.
// With a selection the whole block stays selected afterwards,
// so repeated Alt+Down walks the same lines down the document.
//
// A final newline is a terminator, not an extra empty line:
// the last line cannot move down past it, and moving the last
// line up (or a block down over it) moves the newline with the
// swap instead of inventing or dropping one — "a\nb" with b
// moved up is "b\na", never "b\na\n" or "ba".
//
// The result carries the exact range to replace plus the
// selection to show afterwards, so the caller edits via
// replaceRange under one forced history snapshot — one Undo
// restores the pre-move text. `changed` is false at the
// document edge (first line up, last line down), so the caller
// records no phantom undo step and can say so instead.
namespace textmove {

enum class Op { Up, Down, DuplicateUp, DuplicateDown };

struct Result {
    bool changed = false;
    int lineCount = 0;      // lines in the block
    int rangeStart = 0;     // UTF-16 offsets into the document
    int rangeEnd = 0;       // includes trailing newline if any
    QString replacement;    // text for rangeStart..rangeEnd
    int selectionStart = 0; // block (or cursor) after the edit
    int selectionEnd = 0;
};

inline Result moveLines(const QString& text, int selectionStart,
                        int selectionEnd, Op op) {
    Result r;
    const int size = int(text.size());
    int start = std::clamp(selectionStart, 0, size);
    int end = std::clamp(selectionEnd, 0, size);
    if (end < start) std::swap(start, end);
    const bool hasSelection = end > start;
    const int cursorColumn = start; // resolved against block below

    // Expand to whole lines (same rule as Sort Lines).
    const int blockStart = start == 0
        ? 0
        : int(text.lastIndexOf(QLatin1Char('\n'), start - 1)) + 1;
    const int anchor = (hasSelection
                        && text[end - 1] == QLatin1Char('\n'))
        ? end - 1
        : end;
    int lineEnd = int(text.indexOf(QLatin1Char('\n'), anchor));
    if (lineEnd < 0) lineEnd = size;
    const bool trailingNewline = lineEnd < size;
    const int blockEnd = trailingNewline ? lineEnd + 1 : size;
    const QString block = text.mid(blockStart, lineEnd - blockStart);
    r.lineCount = int(block.count(QLatin1Char('\n'))) + 1;
    const int column = cursorColumn - blockStart;

    // Selection/cursor to show for a block landing at `at`.
    auto landed = [&](int at) {
        if (hasSelection) {
            r.selectionStart = at;
            r.selectionEnd = at + int(block.size());
        } else {
            r.selectionStart = r.selectionEnd = at + column;
        }
    };

    switch (op) {
    case Op::Up: {
        if (blockStart == 0) { // already at the top
            r.rangeStart = blockStart;
            r.rangeEnd = blockEnd;
            landed(blockStart);
            return r;
        }
        // Previous line: blockStart - 1 is its newline.
        const int prevStart = blockStart < 2
            ? 0
            : int(text.lastIndexOf(QLatin1Char('\n'),
                                   blockStart - 2)) + 1;
        const QString prev = text.mid(prevStart,
                                      blockStart - 1 - prevStart);
        r.rangeStart = prevStart;
        r.rangeEnd = blockEnd;
        r.replacement = block + QLatin1Char('\n') + prev
            + (trailingNewline ? QStringLiteral("\n") : QString());
        r.changed = true;
        landed(prevStart);
        return r;
    }
    case Op::Down: {
        // Nothing below when the block runs to EOF; a trailing
        // newline alone is a terminator, not a line to swap with.
        if (blockEnd >= size) {
            r.rangeStart = blockStart;
            r.rangeEnd = blockEnd;
            landed(blockStart);
            return r;
        }
        const int nextStart = blockEnd;
        int nextLineEnd = int(text.indexOf(QLatin1Char('\n'),
                                           nextStart));
        if (nextLineEnd < 0) nextLineEnd = size;
        const bool nextTrailing = nextLineEnd < size;
        const QString next = text.mid(nextStart,
                                      nextLineEnd - nextStart);
        r.rangeStart = blockStart;
        r.rangeEnd = nextTrailing ? nextLineEnd + 1 : size;
        r.replacement = next + QLatin1Char('\n') + block
            + (nextTrailing ? QStringLiteral("\n") : QString());
        r.changed = true;
        landed(blockStart + int(next.size()) + 1);
        return r;
    }
    case Op::DuplicateUp:
    case Op::DuplicateDown: {
        // The copy joins with one newline; the block's own
        // trailing newline (when it has one) stays at the end,
        // so duplicating the last line of "a\nb" gives
        // "a\nb\nb" — no terminator invented, none dropped.
        r.rangeStart = blockStart;
        r.rangeEnd = blockEnd;
        r.replacement = block + QLatin1Char('\n') + block
            + (trailingNewline ? QStringLiteral("\n") : QString());
        r.changed = true;
        landed(op == Op::DuplicateDown
                   ? blockStart + int(block.size()) + 1
                   : blockStart);
        return r;
    }
    }
    return r;
}

} // namespace textmove
