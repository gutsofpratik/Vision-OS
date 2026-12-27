#pragma once
#include <QChar>
#include <QSet>
#include <QString>
#include <QStringList>
#include <algorithm>

// Text transforms + document statistics (format capsule's
// Transform / Cleanup menus, Statistics sheet). Pure header so
// the harness can test it without the editor surface, like
// linesort.h / linemove.h.
//
// Scope rules (menu labels in QML name the same scope):
//  - Case ops act on the selection, or the word at the cursor
//    when nothing is selected (mac TextEdit transforms the
//    selection; word-at-cursor is the useful no-selection case).
//  - Cleanup line ops (trim, tabs<->spaces, unique, blank-line
//    squeeze/remove, reverse) act on the selected lines, or the
//    whole document when nothing is selected.
//  - Join acts on the selected lines, or the cursor line plus
//    the next line.
//  - Indent / outdent / delete-line act on the selected lines,
//    or the cursor line.
//  - Ensure-final-newline always acts on the whole document.
// A selection expands to whole lines for line ops (a selection
// ending exactly at a line start does not pull that line in),
// and a final newline is a terminator, never an extra empty
// line — the same rules as Sort / Move Lines.
//
// Every result carries the exact range to replace plus the
// selection to show afterwards, so the caller edits via
// replaceRange under one forced history snapshot: one Undo
// reverts the whole transform. `changed` is false when the
// transform would produce identical text, so the caller
// records no phantom undo step and can say so instead.
namespace textxform {

enum class Op {
    TrimTrailing, TabsToSpaces, SpacesToTabs,
    Upper, Lower, Title, Sentence,
    JoinLines, UniqueLines, SqueezeBlank, RemoveBlank,
    ReverseLines, Indent, Outdent, DeleteLine,
    EnsureFinalNewline
};

struct Result {
    bool changed = false;
    int lineCount = 0;      // lines in scope
    int affected = 0;       // lines actually changed/removed
    int rangeStart = 0;     // UTF-16 offsets into the document
    int rangeEnd = 0;
    QString replacement;
    int selectionStart = 0; // selection/cursor after the edit
    int selectionEnd = 0;
};

namespace detail {

inline bool isWordChar(QChar c) {
    return c.isLetterOrNumber() || c == QLatin1Char('_')
        || c == QLatin1Char('\'');
}

// Expand [start,end) to whole lines; returns block bounds with
// blockEnd past the trailing newline when there is one.
inline void lineBlock(const QString& text, int start, int end,
                      int& blockStart, int& lineEnd, int& blockEnd) {
    const int size = int(text.size());
    blockStart = start == 0
        ? 0
        : int(text.lastIndexOf(QLatin1Char('\n'), start - 1)) + 1;
    const int anchor = (end > start
                        && text[end - 1] == QLatin1Char('\n'))
        ? end - 1 : end;
    lineEnd = int(text.indexOf(QLatin1Char('\n'), anchor));
    if (lineEnd < 0) lineEnd = size;
    blockEnd = lineEnd < size ? lineEnd + 1 : size;
}

inline QString titleCase(const QString& s) {
    QString out;
    out.reserve(s.size());
    bool wordStart = true;
    for (QChar c : s) {
        if (c.isLetter()) {
            out += wordStart ? c.toUpper() : c.toLower();
            wordStart = false;
        } else {
            out += c;
            // Backend batch1133: apostrophes keep the word going
            // ("don't" stays "Don't", never "Don'T") -- including
            // the curly U+2019 every word processor writes, which
            // split "don’t" into "Don’T". A combining/spacing
            // mark belongs to the letter before it, so it never
            // restarts the word ("cafe\u0301x", Devanagari vowel
            // signs).
            const QChar::Category cat = c.category();
            if (cat == QChar::Mark_NonSpacing
                || cat == QChar::Mark_SpacingCombining
                || cat == QChar::Mark_Enclosing) {
                // wordStart unchanged: mark joins its base letter
            } else if (c != QLatin1Char('\'')
                       && c.unicode() != 0x2019) {
                wordStart = !c.isNumber();
            }
        }
    }
    return out;
}

inline QString sentenceCase(const QString& s) {
    QString out = s.toLower();
    bool capNext = true;
    for (int i = 0; i < out.size(); ++i) {
        QChar c = out.at(i);
        if (capNext && c.isLetter()) {
            out[i] = c.toUpper();
            capNext = false;
        } else if (c == QLatin1Char('.') || c == QLatin1Char('!')
                   || c == QLatin1Char('?')
                   || c == QLatin1Char('\n')) {
            capNext = true;
        }
    }
    return out;
}

inline QString expandTabs(const QString& line, int tabWidth) {
    QString out;
    int col = 0;
    for (QChar c : line) {
        if (c == QLatin1Char('\t')) {
            const int n = tabWidth - (col % tabWidth);
            out += QString(n, QLatin1Char(' '));
            col += n;
        } else {
            out += c;
            ++col;
        }
    }
    return out;
}

// Leading indentation only: interior alignment spaces are the
// author's, converting them would wreck tables.
inline QString leadingSpacesToTabs(const QString& line, int tabWidth) {
    int spaces = 0;
    while (spaces < line.size()
           && line.at(spaces) == QLatin1Char(' '))
        ++spaces;
    const int tabs = spaces / tabWidth;
    if (tabs == 0) return line;
    return QString(tabs, QLatin1Char('\t'))
        + line.mid(tabs * tabWidth);
}

inline bool isBlank(const QString& line) {
    return line.trimmed().isEmpty();
}

} // namespace detail

inline Result transform(const QString& text, int selectionStart,
                        int selectionEnd, Op op, int tabWidth = 4) {
    Result r;
    const int size = int(text.size());
    int start = std::clamp(selectionStart, 0, size);
    int end = std::clamp(selectionEnd, 0, size);
    if (end < start) std::swap(start, end);
    const bool hasSelection = end > start;
    tabWidth = std::clamp(tabWidth, 1, 16);

    // ---- Case ops: selection, else word at cursor. ----
    if (op == Op::Upper || op == Op::Lower || op == Op::Title
        || op == Op::Sentence) {
        int s = start, e = end;
        if (!hasSelection) {
            while (s > 0 && detail::isWordChar(text.at(s - 1))) --s;
            while (e < size && detail::isWordChar(text.at(e))) ++e;
        }
        r.rangeStart = s; r.rangeEnd = e;
        r.lineCount = 1;
        if (e <= s) { // no word here: nothing to transform
            r.selectionStart = r.selectionEnd = start;
            return r;
        }
        const QString in = text.mid(s, e - s);
        r.replacement = op == Op::Upper ? in.toUpper()
            : op == Op::Lower ? in.toLower()
            : op == Op::Title ? detail::titleCase(in)
                              : detail::sentenceCase(in);
        r.changed = r.replacement != in;
        r.affected = r.changed ? 1 : 0;
        r.selectionStart = s;
        r.selectionEnd = s + int(r.replacement.size());
        return r;
    }

    // ---- Ensure final newline: whole document. ----
    if (op == Op::EnsureFinalNewline) {
        r.rangeStart = r.rangeEnd = size;
        r.lineCount = size ? int(text.count(QLatin1Char('\n'))) + 1 : 0;
        r.selectionStart = r.selectionEnd = start;
        if (size == 0 || text.endsWith(QLatin1Char('\n'))) return r;
        r.replacement = QStringLiteral("\n");
        r.changed = true;
        r.affected = 1;
        return r;
    }

    // ---- Line ops. ----
    int scopeStart = start, scopeEnd = end;
    const bool wholeDoc = !hasSelection
        && (op == Op::TrimTrailing || op == Op::TabsToSpaces
            || op == Op::SpacesToTabs || op == Op::UniqueLines
            || op == Op::SqueezeBlank || op == Op::RemoveBlank
            || op == Op::ReverseLines);
    if (wholeDoc) { scopeStart = 0; scopeEnd = size; }
    if (op == Op::JoinLines && !hasSelection) {
        // Cursor line plus the next line, if there is one.
        const int nl = int(text.indexOf(QLatin1Char('\n'), start));
        if (nl < 0 || nl + 1 >= size) {
            int bs, le, be;
            detail::lineBlock(text, start, end, bs, le, be);
            r.rangeStart = bs; r.rangeEnd = be;
            r.lineCount = 1;
            r.selectionStart = r.selectionEnd = start;
            return r; // last line: nothing to join
        }
        scopeEnd = std::min(size, nl + 2); // inside the next line
        // (nl + 1 alone is its line start, which the block
        // expansion rightly treats as "not included")
    }

    int blockStart, lineEnd, blockEnd;
    detail::lineBlock(text, scopeStart, scopeEnd,
                      blockStart, lineEnd, blockEnd);
    const bool trailingNewline = blockEnd > lineEnd;
    const QString block = text.mid(blockStart, lineEnd - blockStart);
    QStringList lines = block.split(QLatin1Char('\n'));
    r.lineCount = int(lines.size());
    r.rangeStart = blockStart;
    r.rangeEnd = blockEnd;

    // ---- Delete line(s): swallow the newline too. ----
    if (op == Op::DeleteLine) {
        r.replacement.clear();
        r.affected = r.lineCount;
        r.changed = blockEnd > blockStart || blockStart > 0;
        if (!trailingNewline && blockStart > 0) {
            // Last line, no terminator: take the preceding
            // newline instead of leaving a blank line behind.
            r.rangeStart = blockStart - 1;
            r.rangeEnd = blockEnd;
        }
        r.selectionStart = r.selectionEnd = r.rangeStart;
        if (size == 0) r.changed = false;
        return r;
    }

    QStringList out;
    int affected = 0;
    switch (op) {
    case Op::TrimTrailing:
        for (const QString& line : lines) {
            int e = int(line.size());
            while (e > 0 && (line.at(e - 1) == QLatin1Char(' ')
                             || line.at(e - 1) == QLatin1Char('\t')))
                --e;
            if (e != line.size()) ++affected;
            out.append(line.left(e));
        }
        break;
    case Op::TabsToSpaces:
        for (const QString& line : lines) {
            QString v = detail::expandTabs(line, tabWidth);
            if (v != line) ++affected;
            out.append(v);
        }
        break;
    case Op::SpacesToTabs:
        for (const QString& line : lines) {
            QString v = detail::leadingSpacesToTabs(line, tabWidth);
            if (v != line) ++affected;
            out.append(v);
        }
        break;
    case Op::JoinLines: {
        QStringList parts;
        for (const QString& line : lines) {
            const QString t = line.trimmed();
            if (!t.isEmpty()) parts.append(t);
        }
        out.append(parts.join(QLatin1Char(' ')));
        affected = r.lineCount > 1 ? r.lineCount : 0;
        break;
    }
    case Op::UniqueLines: {
        QSet<QString> seen;
        for (const QString& line : lines) {
            if (seen.contains(line)) { ++affected; continue; }
            seen.insert(line);
            out.append(line);
        }
        break;
    }
    case Op::SqueezeBlank: {
        bool prevBlank = false;
        for (const QString& line : lines) {
            if (detail::isBlank(line)) {
                if (prevBlank) { ++affected; continue; }
                prevBlank = true;
                out.append(QString());
            } else {
                prevBlank = false;
                out.append(line);
            }
        }
        break;
    }
    case Op::RemoveBlank:
        for (const QString& line : lines) {
            if (detail::isBlank(line)) { ++affected; continue; }
            out.append(line);
        }
        break;
    case Op::ReverseLines:
        out = lines;
        std::reverse(out.begin(), out.end());
        affected = r.lineCount > 1 ? r.lineCount : 0;
        break;
    case Op::Indent: {
        const QString pad(tabWidth, QLatin1Char(' '));
        for (const QString& line : lines) {
            // Blank lines stay blank: indenting them would
            // only create trailing whitespace.
            if (detail::isBlank(line)) { out.append(line); continue; }
            out.append(pad + line);
            ++affected;
        }
        break;
    }
    case Op::Outdent:
        for (const QString& line : lines) {
            int cut = 0;
            if (line.startsWith(QLatin1Char('\t'))) cut = 1;
            else while (cut < tabWidth && cut < line.size()
                        && line.at(cut) == QLatin1Char(' '))
                ++cut;
            if (cut > 0) ++affected;
            out.append(line.mid(cut));
        }
        break;
    default:
        out = lines;
        break;
    }

    r.replacement = out.join(QLatin1Char('\n'))
        + (trailingNewline ? QStringLiteral("\n") : QString());
    const QString before = text.mid(blockStart, blockEnd - blockStart);
    r.changed = r.replacement != before;
    r.affected = r.changed ? affected : 0;
    // Keep the transformed block selected so the result (and a
    // repeat of the same op) is obvious; cursor-only ops keep
    // the cursor in its line where that is meaningful.
    if (hasSelection || wholeDoc || op == Op::JoinLines) {
        r.selectionStart = blockStart;
        r.selectionEnd = blockStart + int(r.replacement.size())
            - (trailingNewline ? 1 : 0);
        if (r.selectionEnd < r.selectionStart)
            r.selectionEnd = r.selectionStart;
    } else {
        const int delta = int(r.replacement.size())
            - (blockEnd - blockStart);
        r.selectionStart = r.selectionEnd =
            std::clamp(start + delta, blockStart,
                       blockStart + int(r.replacement.size()));
    }
    return r;
}

// Duplicate the selection right after itself and select the
// copy; with no selection, duplicate the word at the cursor.
// changed=false when there is no word/selection to duplicate.
inline Result duplicateSelection(const QString& text,
                                 int selectionStart,
                                 int selectionEnd) {
    Result r;
    const int size = int(text.size());
    int start = std::clamp(selectionStart, 0, size);
    int end = std::clamp(selectionEnd, 0, size);
    if (end < start) std::swap(start, end);
    if (end == start) {
        while (start > 0 && detail::isWordChar(text.at(start - 1)))
            --start;
        while (end < size && detail::isWordChar(text.at(end))) ++end;
    }
    r.rangeStart = r.rangeEnd = end;
    r.lineCount = 1;
    if (end <= start) {
        r.selectionStart = r.selectionEnd = selectionStart;
        return r;
    }
    r.replacement = text.mid(start, end - start);
    r.changed = true;
    r.affected = 1;
    r.selectionStart = end;
    r.selectionEnd = end + int(r.replacement.size());
    return r;
}

// Whole-line range for Select Line (Ctrl+L), without the
// trailing newline.
inline void selectLineRange(const QString& text, int cursor,
                            int& lineStart, int& lineEnd) {
    int blockEnd;
    const int at = std::clamp(cursor, 0, int(text.size()));
    detail::lineBlock(text, at, at, lineStart, lineEnd, blockEnd);
}

// ---- Statistics (Statistics sheet + selection readout). ----
struct Stats {
    int words = 0;
    int characters = 0;        // UTF-16 code units, as editor counts
    int charactersNoSpaces = 0;
    int lines = 0;
    int paragraphs = 0;
    int sentences = 0;
    int longestLine = 0;
    double averageWordLength = 0.0;
    double readingMinutes = 0.0; // at 200 wpm
};

inline Stats stats(const QString& text) {
    Stats s;
    s.characters = int(text.size());
    if (text.isEmpty()) return s;
    s.lines = int(text.count(QLatin1Char('\n')))
        + (text.endsWith(QLatin1Char('\n')) ? 0 : 1);
    // Words split on any whitespace run — the same definition
    // the status bar's word count has always used.
    int wordChars = 0;
    bool inWord = false;
    for (QChar c : text) {
        if (c.isSpace()) { inWord = false; continue; }
        ++s.charactersNoSpaces;
        ++wordChars;
        if (!inWord) { ++s.words; inWord = true; }
    }
    if (s.words > 0)
        s.averageWordLength = double(wordChars) / s.words;
    s.readingMinutes = s.words / 200.0;

    bool inParagraph = false;
    bool prevTerminator = false;
    for (const QString& line : text.split(QLatin1Char('\n'))) {
        s.longestLine = std::max(s.longestLine, int(line.size()));
        if (detail::isBlank(line)) inParagraph = false;
        else if (!inParagraph) { ++s.paragraphs; inParagraph = true; }
    }
    for (QChar c : text) {
        const bool term = c == QLatin1Char('.')
            || c == QLatin1Char('!') || c == QLatin1Char('?');
        if (term && !prevTerminator) ++s.sentences;
        prevTerminator = term;
    }
    return s;
}

} // namespace textxform
