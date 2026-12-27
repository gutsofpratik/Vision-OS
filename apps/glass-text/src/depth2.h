#pragma once
#include "depth.h"
#include <QDateTime>
#include <QRegularExpression>
#include <QTimeZone>
#include <algorithm>
#include <cmath>
#include <random>

// Depth batch 3 pure logic (Qt Core only, harness-tested like
// depth.h): comment/quote toggles, line numbering, align-equals,
// identifier cases, slugify, surround, escape suite, table /
// epoch / colour / maths converters, shuffle, collapse-spaces,
// sort-by-last-word, expand-selection, matching bracket, bracket
// balance, URL/email/TODO extraction, indentation detection,
// readability, spell-suggestion parsing and comment-token lookup.
// Edit ops return textdepth::EditResult: the caller applies the
// range via replaceRange under one forced history snapshot, so
// one Undo reverts the whole op and changed=false records none.
namespace textdepth2 {

using textdepth::EditResult;
namespace d = textdepth::detail;

// ---- line-block helpers -----------------------------------------
// Transform the lines touched by the selection (whole document
// when nothing is selected), final newline stays a terminator.
template <typename F>
inline EditResult lineOp(const QString& text, int selStart, int selEnd,
                         F&& fn) {
    EditResult r;
    int blockStart, lineEnd, blockEnd;
    if (selEnd > selStart)
        d::lineBlock(text, selStart, selEnd, blockStart, lineEnd, blockEnd);
    else {
        blockStart = 0;
        lineEnd = int(text.size());
        if (lineEnd > 0 && text[lineEnd - 1] == QLatin1Char('\n'))
            lineEnd--;
        blockEnd = int(text.size());
    }
    Q_UNUSED(blockEnd);
    r.rangeStart = blockStart;
    r.rangeEnd = lineEnd;
    QStringList lines =
        text.mid(blockStart, lineEnd - blockStart).split(QLatin1Char('\n'));
    r.lineCount = int(lines.size());
    r.affected = fn(lines);
    return d::finish(r, text, lines.join(QLatin1Char('\n')));
}

inline int indentOf(const QString& line) {
    int i = 0;
    while (i < line.size() && (line[i] == QLatin1Char(' ')
                               || line[i] == QLatin1Char('\t')))
        i++;
    return i;
}

// Toggle a line prefix (comment token, ">") on the touched lines.
// If every non-blank line already carries it, it comes off;
// otherwise it goes on after each line's indent. Blank lines are
// left alone in both directions.
inline EditResult toggleLinePrefix(const QString& text, int selStart,
                                   int selEnd, const QString& token) {
    if (token.isEmpty()) {
        EditResult r;
        r.ok = false;
        r.error = QStringLiteral("no prefix to toggle");
        return r;
    }
    return lineOp(text, selStart, selEnd, [&](QStringList& lines) {
        bool allPrefixed = true, anyContent = false;
        for (const QString& line : lines) {
            const QString trimmed = line.trimmed();
            if (trimmed.isEmpty()) continue;
            anyContent = true;
            if (!trimmed.startsWith(token)) allPrefixed = false;
        }
        int affected = 0;
        if (!anyContent) return 0;
        for (QString& line : lines) {
            if (line.trimmed().isEmpty()) continue;
            const int ind = indentOf(line);
            if (allPrefixed) {
                int at = ind + int(token.size());
                if (at < line.size() && line[at] == QLatin1Char(' '))
                    at++;
                line = line.left(ind) + line.mid(at);
            } else {
                line = line.left(ind) + token + QLatin1Char(' ')
                    + line.mid(ind);
            }
            affected++;
        }
        return affected;
    });
}

inline EditResult numberLines(const QString& text, int selStart,
                              int selEnd) {
    return lineOp(text, selStart, selEnd, [](QStringList& lines) {
        const int width = int(QString::number(lines.size()).size());
        for (int i = 0; i < lines.size(); i++)
            lines[i] = QString::number(i + 1).rightJustified(width)
                       + QStringLiteral(". ")
                       + lines[i];
        return int(lines.size());
    });
}

inline EditResult stripLineNumbers(const QString& text, int selStart,
                                   int selEnd) {
    static const QRegularExpression re(
        QStringLiteral("^\\s*\\d{1,6}[.)]\\s+"));
    return lineOp(text, selStart, selEnd, [](QStringList& lines) {
        int affected = 0;
        for (QString& line : lines) {
            const auto m = re.match(line);
            if (m.hasMatch()) {
                line = line.mid(int(m.capturedLength()));
                affected++;
            }
        }
        return affected;
    });
}

// Align the first assignment '=' of each touched line into
// one column. Lines without one are left alone: an '=' that
// is part of a compound/comparison/arrow operator (==, <=,
// >=, !=, +=, :=, =>, =~, ...) is not an assignment, and
// aligning on it would split the operator ("> =", "+ =") and
// corrupt the code. A real assignment later on such a line
// ("if (a <= b) { c = 5; }") still aligns.
inline EditResult alignEquals(const QString& text, int selStart,
                              int selEnd) {
    return lineOp(text, selStart, selEnd, [](QStringList& lines) {
        QList<int> at;
        int widest = 0;
        for (const QString& line : lines) {
            int pos = -1;
            for (int i = 0; i < line.size(); i++) {
                if (line[i] != QLatin1Char('=')) continue;
                // Batch1068: only a bare '=' is an assignment.
                // Neighbours that make it another operator:
                // before -- = < > ! + - * / % & | ^ ~ : ;
                // after -- = > ~ (==, =>, =~).
                const QChar before =
                    i > 0 ? line[i - 1] : QChar();
                const QChar after = i + 1 < line.size()
                    ? line[i + 1] : QChar();
                const bool compound =
                    QStringLiteral("=<>!+-*/%&|^~:")
                        .contains(before)
                    || after == QLatin1Char('=')
                    || after == QLatin1Char('>')
                    || after == QLatin1Char('~');
                if (!compound) { pos = i; break; }
            }
            at.append(pos);
            if (pos >= 0)
                widest = std::max(
                    widest, int(line.left(pos).trimmed().size())
                                + indentOf(line));
        }
        int affected = 0;
        for (int i = 0; i < lines.size(); i++) {
            if (at[i] < 0) continue;
            const QString left = lines[i].left(at[i]).trimmed();
            const QString right = lines[i].mid(at[i] + 1).trimmed();
            const QString rebuilt =
                lines[i].left(indentOf(lines[i])) + left
                + QString(widest - indentOf(lines[i])
                              - int(left.size()),
                          QLatin1Char(' '))
                + QStringLiteral(" = ") + right;
            if (rebuilt != lines[i]) affected++;
            lines[i] = rebuilt;
        }
        return affected;
    });
}

inline EditResult shuffleLines(const QString& text, int selStart,
                               int selEnd, int seed) {
    return lineOp(text, selStart, selEnd, [seed](QStringList& lines) {
        std::mt19937 rng(seed == 0 ? 1u : unsigned(seed));
        std::shuffle(lines.begin(), lines.end(), rng);
        return int(lines.size());
    });
}

inline EditResult sortByLastWord(const QString& text, int selStart,
                                 int selEnd) {
    return lineOp(text, selStart, selEnd, [](QStringList& lines) {
        auto key = [](const QString& line) {
            const QStringList words =
                line.trimmed().split(QRegularExpression(
                    QStringLiteral("\\s+")), Qt::SkipEmptyParts);
            return words.isEmpty() ? QString()
                                   : words.last().toCaseFolded();
        };
        // Stable: equal last words keep their relative order.
        std::stable_sort(lines.begin(), lines.end(),
                         [&](const QString& a, const QString& b) {
                             return key(a) < key(b);
                         });
        return int(lines.size());
    });
}

// Collapse runs of spaces/tabs inside each line to one space;
// leading indent is preserved, trailing space is dropped.
inline EditResult collapseSpaces(const QString& text, int selStart,
                                 int selEnd) {
    static const QRegularExpression re(QStringLiteral("[ \\t]+"));
    return lineOp(text, selStart, selEnd, [](QStringList& lines) {
        int affected = 0;
        for (QString& line : lines) {
            const int ind = indentOf(line);
            // Body has no leading space left after indentOf,
            // so trimmed() only drops the trailing run.
            const QString rebuilt = line.left(ind)
                + line.mid(ind).replace(re, QStringLiteral(" ")).trimmed();
            if (rebuilt != line) affected++;
            line = rebuilt;
        }
        return affected;
    });
}

// ---- word-scope helpers -----------------------------------------
// Selection, else the word (letters/digits/_/-) at the cursor.
inline void wordScope(const QString& text, int start, int end,
                      int& scopeStart, int& scopeEnd) {
    d::clampSel(text, start, end);
    if (end > start) { scopeStart = start; scopeEnd = end; return; }
    auto wordChar = [](QChar c) {
        return c.isLetterOrNumber() || c == QLatin1Char('_')
            || c == QLatin1Char('-');
    };
    int s = start, e = start;
    while (s > 0 && wordChar(text[s - 1])) s--;
    while (e < text.size() && wordChar(text[e])) e++;
    scopeStart = s;
    scopeEnd = e;
}

inline QStringList identifierWords(const QString& in) {
    QStringList words;
    QString cur;
    for (int i = 0; i < in.size(); i++) {
        const QChar c = in[i];
        if (!c.isLetterOrNumber()) {
            if (!cur.isEmpty()) { words.append(cur); cur.clear(); }
            continue;
        }
        // camelCase hump: lower/digit followed by upper. An
        // acronym run also ends before the capital that starts
        // the next word (XMLHttp -> XML + Http): upper followed
        // by lower, with an upper already in the current word.
        const bool acronymEnd = !cur.isEmpty()
            && cur.back().isUpper()
            && i + 1 < in.size() && in[i + 1].isLower();
        if (!cur.isEmpty() && c.isUpper()
            && (cur.back().isLower() || cur.back().isDigit()
                || acronymEnd)) {
            words.append(cur);
            cur.clear();
        }
        cur += c;
    }
    if (!cur.isEmpty()) words.append(cur);
    for (QString& w : words) w = w.toLower();
    return words;
}

inline EditResult identifierCase(const QString& text, int selStart,
                                 int selEnd, const QString& style) {
    EditResult r;
    wordScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    const QStringList words = identifierWords(in);
    if (words.isEmpty()) {
        r.ok = false;
        r.error = QStringLiteral("no word to convert — select text first");
        return r;
    }
    QString out;
    if (style == QStringLiteral("snake"))
        out = words.join(QLatin1Char('_'));
    else if (style == QStringLiteral("kebab"))
        out = words.join(QLatin1Char('-'));
    else {
        for (int i = 0; i < words.size(); i++) {
            QString w = words[i];
            if (i > 0 || style == QStringLiteral("pascal"))
                w[0] = w[0].toUpper();
            out += w;
        }
    }
    r.affected = 1;
    return d::finish(r, text, out);
}

inline EditResult slugify(const QString& text, int selStart, int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    // Decompose accents (é -> e + combining mark) and drop marks.
    const QString decomposed =
        in.normalized(QString::NormalizationForm_KD);
    QString out;
    bool pendingDash = false;
    for (QChar c : decomposed) {
        if (c.category() == QChar::Mark_NonSpacing) continue;
        if (c.isLetterOrNumber()) {
            if (pendingDash && !out.isEmpty()) out += QLatin1Char('-');
            pendingDash = false;
            out += c.toLower();
        } else {
            pendingDash = true;
        }
    }
    if (out.isEmpty()) {
        r.ok = false;
        r.error = QStringLiteral("nothing slug-like in that text");
        return r;
    }
    r.affected = 1;
    return d::finish(r, text, out);
}

// Wrap the selection (else word at cursor) in a pair given as
// "open|close"; invoking again on the wrapped text unwraps it.
inline EditResult surround(const QString& text, int selStart, int selEnd,
                           const QString& pair) {
    EditResult r;
    const int bar = int(pair.indexOf(QLatin1Char('|')));
    if (bar < 0) {
        r.ok = false;
        r.error = QStringLiteral("unknown surround pair");
        return r;
    }
    const QString open = pair.left(bar), close = pair.mid(bar + 1);
    wordScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    if (in.size() >= open.size() + close.size()
        && in.startsWith(open) && in.endsWith(close)) {
        r.affected = 1;
        return d::finish(
            r, text, in.mid(open.size(), in.size() - open.size()
                                             - close.size()));
    }
    if (r.rangeStart >= open.size()
        && text.mid(r.rangeStart - open.size(), open.size()) == open
        && text.mid(r.rangeEnd, close.size()) == close) {
        r.rangeStart -= int(open.size());
        r.rangeEnd += int(close.size());
        r.affected = 1;
        return d::finish(r, text, in);
    }
    r.affected = 1;
    EditResult out = d::finish(r, text, open + in + close);
    // Keep the original text selected, not the wrappers.
    out.selectionStart = r.rangeStart + int(open.size());
    out.selectionEnd = out.selectionStart + int(in.size());
    return out;
}

// ---- escape suite (auto-detect direction) -----------------------
inline EditResult htmlEscapeToggle(const QString& text, int selStart,
                                   int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    static const QRegularExpression entity(
        QStringLiteral("&(#x[0-9a-fA-F]+|#\\d+|amp|lt|gt|quot|apos);"));
    r.affected = 1;
    if (entity.match(in).hasMatch()) {
        QString out;
        int at = 0;
        auto it = entity.globalMatch(in);
        while (it.hasNext()) {
            const auto m = it.next();
            out += in.mid(at, int(m.capturedStart()) - at);
            const QString body = m.captured(1);
            if (body == QStringLiteral("amp")) out += QLatin1Char('&');
            else if (body == QStringLiteral("lt")) out += QLatin1Char('<');
            else if (body == QStringLiteral("gt")) out += QLatin1Char('>');
            else if (body == QStringLiteral("quot")) out += QLatin1Char('"');
            else if (body == QStringLiteral("apos")) out += QLatin1Char('\'');
            else {
                const uint code = body.startsWith(QStringLiteral("#x"))
                    ? body.mid(2).toUInt(nullptr, 16)
                    : body.mid(1).toUInt();
                const char32_t cp = code;
                out += QString::fromUcs4(&cp, 1);
            }
            at = int(m.capturedEnd());
        }
        out += in.mid(at);
        return d::finish(r, text, out);
    }
    in.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
    in.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
    in.replace(QLatin1Char('>'), QStringLiteral("&gt;"));
    in.replace(QLatin1Char('"'), QStringLiteral("&quot;"));
    in.replace(QLatin1Char('\''), QStringLiteral("&apos;"));
    return d::finish(r, text, in);
}

// Shared \-escape decoder: \" \\ \/ \n \t \r \b \f \uXXXX.
// Returns false (with error) on a malformed escape.
inline bool decodeBackslash(const QString& in, QString& out,
                            QString& error) {
    out.clear();
    for (int i = 0; i < in.size(); i++) {
        if (in[i] != QLatin1Char('\\')) { out += in[i]; continue; }
        if (++i >= in.size()) {
            error = QStringLiteral("trailing backslash");
            return false;
        }
        const QChar c = in[i];
        if (c == QLatin1Char('n')) out += QLatin1Char('\n');
        else if (c == QLatin1Char('t')) out += QLatin1Char('\t');
        else if (c == QLatin1Char('r')) out += QLatin1Char('\r');
        else if (c == QLatin1Char('b')) out += QChar('\b');
        else if (c == QLatin1Char('f')) out += QChar('\f');
        else if (c == QLatin1Char('"') || c == QLatin1Char('\\')
                 || c == QLatin1Char('/') || c == QLatin1Char('\''))
            out += c;
        else if (c == QLatin1Char('u')) {
            bool ok = false;
            const uint code = in.mid(i + 1, 4).toUInt(&ok, 16);
            if (!ok || in.mid(i + 1, 4).size() != 4) {
                error = QStringLiteral("bad \\u escape");
                return false;
            }
            out += QChar(ushort(code)); // surrogate pairs recombine
            i += 4;
        } else {
            error = QStringLiteral("unknown escape \\%1").arg(c);
            return false;
        }
    }
    return true;
}

inline EditResult jsonStringToggle(const QString& text, int selStart,
                                   int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    r.affected = 1;
    if (in.contains(QLatin1Char('\\'))) {
        QString out, error;
        if (!decodeBackslash(in, out, error)) {
            r.ok = false;
            r.error = QStringLiteral("not a valid escaped string: ")
                + error;
            return r;
        }
        return d::finish(r, text, out);
    }
    QString out;
    for (QChar c : in) {
        if (c == QLatin1Char('"')) out += QStringLiteral("\\\"");
        else if (c == QLatin1Char('\\')) out += QStringLiteral("\\\\");
        else if (c == QLatin1Char('\n')) out += QStringLiteral("\\n");
        else if (c == QLatin1Char('\t')) out += QStringLiteral("\\t");
        else if (c == QLatin1Char('\r')) out += QStringLiteral("\\r");
        else if (c.unicode() < 0x20)
            out += QStringLiteral("\\u")
                       + QString::number(c.unicode(), 16)
                             .rightJustified(4, QLatin1Char('0'));
        else out += c;
    }
    return d::finish(r, text, out);
}

inline EditResult unicodeEscapeToggle(const QString& text, int selStart,
                                      int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    r.affected = 1;
    static const QRegularExpression esc(
        QStringLiteral("\\\\u[0-9a-fA-F]{4}"));
    if (esc.match(in).hasMatch()) {
        QString out, error;
        if (!decodeBackslash(in, out, error)) {
            r.ok = false;
            r.error = QStringLiteral("not valid \\u text: ") + error;
            return r;
        }
        return d::finish(r, text, out);
    }
    QString out;
    for (QChar c : in) {
        if (c.unicode() < 0x80 && c != QLatin1Char('\\'))
            out += c;
        else
            out += QStringLiteral("\\u")
                       + QString::number(c.unicode(), 16)
                             .rightJustified(4, QLatin1Char('0'));
    }
    return d::finish(r, text, out);
}

inline EditResult hexToggle(const QString& text, int selStart,
                            int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    const QString compact =
        QString(in).remove(QRegularExpression(QStringLiteral("\\s+")));
    static const QRegularExpression hexOnly(
        QStringLiteral("^[0-9a-fA-F]+$"));
    r.affected = 1;
    // Pure hex of even length decodes; anything else encodes.
    if (compact.size() >= 2 && compact.size() % 2 == 0
        && hexOnly.match(compact).hasMatch()) {
        const QByteArray bytes = QByteArray::fromHex(compact.toLatin1());
        QStringDecoder decoder(QStringConverter::Utf8);
        const QString out = decoder.decode(bytes);
        if (decoder.hasError() || out.contains(QChar('\0'))) {
            r.ok = false;
            r.error = QStringLiteral(
                "that hex is not UTF-8 text — nothing changed");
            return r;
        }
        return d::finish(r, text, out);
    }
    return d::finish(r, text,
                     QString::fromLatin1(in.toUtf8().toHex()));
}

inline EditResult rot13(const QString& text, int selStart, int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    for (QChar& c : in) {
        if (c >= QLatin1Char('a') && c <= QLatin1Char('z'))
            c = QChar('a' + (c.unicode() - 'a' + 13) % 26);
        else if (c >= QLatin1Char('A') && c <= QLatin1Char('Z'))
            c = QChar('A' + (c.unicode() - 'A' + 13) % 26);
    }
    r.affected = 1;
    return d::finish(r, text, in);
}

// ---- converters --------------------------------------------------
// TSV/CSV <-> Markdown table (auto-detect). CSV is the simple
// comma split — quoted commas are not parsed, and the README
// says so; a single-column input is refused, not guessed at.
inline EditResult tableConvert(const QString& text, int selStart,
                               int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    const bool trailingNewline = in.endsWith(QLatin1Char('\n'));
    if (trailingNewline) in.chop(1);
    QStringList lines = in.split(QLatin1Char('\n'));
    r.lineCount = int(lines.size());
    r.affected = r.lineCount;
    auto cellsOf = [](const QString& line, QChar sep) {
        QStringList cells = line.split(sep);
        for (QString& c : cells) c = c.trimmed();
        return cells;
    };
    static const QRegularExpression separatorRow(
        QStringLiteral("^\\|?[\\s:|-]+\\|?$"));
    const bool isMarkdown = lines.size() >= 2
        && lines[0].contains(QLatin1Char('|'))
        && separatorRow.match(lines[1].trimmed()).hasMatch()
        && lines[1].contains(QLatin1Char('-'));
    QStringList out;
    if (isMarkdown) {
        // Split on unescaped pipes only: a cell pipe is
        // written backslash-pipe (by the TSV/CSV branch below,
        // and in hand-written Markdown), so splitting on every
        // '|' tore such a cell in two and left a stray
        // backslash -- the converter's own output did not
        // round-trip. A doubled backslash reads back as one
        // backslash; any other backslash is kept verbatim.
        auto markdownCells = [](QString line) {
            line = line.trimmed();
            if (line.startsWith(QLatin1Char('|')))
                line = line.mid(1);
            if (line.endsWith(QLatin1Char('|'))) {
                int backslashes = 0;
                for (int j = int(line.size()) - 2;
                     j >= 0 && line[j] == QLatin1Char('\\'); j--)
                    backslashes++;
                if (backslashes % 2 == 0) line.chop(1);
            }
            QStringList cells;
            QString cell;
            for (int j = 0; j < line.size(); j++) {
                const QChar c = line[j];
                if (c == QLatin1Char('\\') && j + 1 < line.size()
                        && (line[j + 1] == QLatin1Char('|')
                            || line[j + 1]
                                   == QLatin1Char('\\'))) {
                    cell += line[j + 1];
                    j++;
                } else if (c == QLatin1Char('|')) {
                    cells.append(cell.trimmed());
                    cell.clear();
                } else {
                    cell += c;
                }
            }
            cells.append(cell.trimmed());
            return cells;
        };
        for (int i = 0; i < lines.size(); i++) {
            if (i == 1) continue; // separator row
            out.append(markdownCells(lines[i])
                           .join(QLatin1Char('\t')));
        }
    } else {
        const QChar sep = in.contains(QLatin1Char('\t'))
            ? QLatin1Char('\t') : QLatin1Char(',');
        QList<QStringList> rows;
        int cols = 0;
        if (sep == QLatin1Char(',')) {
            // Backend batch1053: CSV was split on every comma,
            // so a quoted field ("Smith, John", "said ""hi""",
            // a field spanning lines) tore into extra cells
            // and shifted every later column. Parse quoted
            // fields properly: commas/newlines inside quotes
            // are cell text, "" is one quote, quoted edge
            // spaces survive; unquoted cells trim as before.
            // An unterminated quote refuses instead of
            // silently mangling the table.
            QStringList row;
            QString cell;
            bool quotedCell = false;
            auto endCell = [&]() {
                row.append(quotedCell ? cell : cell.trimmed());
                cell.clear();
                quotedCell = false;
            };
            int i = 0;
            while (i < in.size()) {
                // Field start: optional spaces, then a quote
                // opens a quoted field.
                int j = i;
                while (j < in.size()
                       && (in[j] == QLatin1Char(' ')
                           || in[j] == QLatin1Char('\t')))
                    j++;
                if (j < in.size() && in[j] == QLatin1Char('"')) {
                    quotedCell = true;
                    j++;
                    bool closed = false;
                    while (j < in.size()) {
                        if (in[j] == QLatin1Char('"')) {
                            if (j + 1 < in.size()
                                && in[j + 1] == QLatin1Char('"')) {
                                cell += QLatin1Char('"');
                                j += 2;
                            } else {
                                closed = true;
                                j++;
                                break;
                            }
                        } else if (in[j] == QLatin1Char('\r')
                                   && j + 1 < in.size()
                                   && in[j + 1]
                                          == QLatin1Char('\n')) {
                            cell += QLatin1Char('\n');
                            j += 2;
                        } else {
                            cell += in[j++];
                        }
                    }
                    if (!closed) {
                        r.ok = false;
                        r.error = QStringLiteral(
                            "unterminated quoted CSV field — "
                            "close the quote and try again");
                        return r;
                    }
                    i = j;
                    // Lenient tail after the closing quote
                    // (spaces, then anything up to the
                    // separator is kept, not dropped).
                    while (i < in.size()
                           && in[i] != QLatin1Char(',')
                           && in[i] != QLatin1Char('\n')) {
                        if (in[i] != QLatin1Char(' ')
                            && in[i] != QLatin1Char('\t')
                            && in[i] != QLatin1Char('\r'))
                            cell += in[i];
                        i++;
                    }
                } else {
                    while (i < in.size()
                           && in[i] != QLatin1Char(',')
                           && in[i] != QLatin1Char('\n')) {
                        if (in[i] != QLatin1Char('\r'))
                            cell += in[i];
                        i++;
                    }
                }
                if (i < in.size() && in[i] == QLatin1Char(',')) {
                    endCell();
                    i++;
                    if (i == in.size()) endCell(); // trailing ,
                } else {
                    endCell();
                    if (i < in.size()) i++; // the newline
                    rows.append(row);
                    row.clear();
                }
            }
            if (!row.isEmpty()) rows.append(row);
            r.lineCount = int(rows.size());
            r.affected = r.lineCount;
            for (const QStringList& rw : rows)
                cols = std::max(cols, int(rw.size()));
        } else {
            for (const QString& line : lines) {
                rows.append(cellsOf(line, sep));
                cols = std::max(cols, int(rows.last().size()));
            }
        }
        if (cols < 2) {
            r.ok = false;
            r.error = QStringLiteral(
                "no table found — need tab- or comma-separated "
                "columns, or a Markdown table");
            return r;
        }
        for (int i = 0; i < rows.size(); i++) {
            QStringList cells = rows[i];
            while (cells.size() < cols) cells.append(QString());
            for (QString& c : cells) {
                // Backslash first, so a literal backslash-pipe
                // in a cell
                // stays distinct from an escaped pipe on the
                // way back (see markdownCells above).
                c.replace(QLatin1Char('\\'),
                          QStringLiteral("\\\\"));
                c.replace(QLatin1Char('|'),
                          QStringLiteral("\\|"));
                // A quoted CSV field may span lines; a
                // Markdown row cannot, so the break shows
                // as <br> instead of tearing the row.
                c.replace(QLatin1Char('\n'),
                          QStringLiteral("<br>"));
            }
            out.append(QStringLiteral("| ")
                       + cells.join(QStringLiteral(" | "))
                       + QStringLiteral(" |"));
            if (i == 0) {
                QStringList dashes;
                for (int c = 0; c < cols; c++)
                    dashes.append(QStringLiteral("---"));
                out.append(QStringLiteral("| ")
                           + dashes.join(QStringLiteral(" | "))
                           + QStringLiteral(" |"));
            }
        }
    }
    QString joined = out.join(QLatin1Char('\n'));
    if (trailingNewline) joined += QLatin1Char('\n');
    return d::finish(r, text, joined);
}

// Epoch seconds/milliseconds <-> ISO 8601 UTC, auto-detect.
inline EditResult epochConvert(const QString& text, int selStart,
                              int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in =
        text.mid(r.rangeStart, r.rangeEnd - r.rangeStart).trimmed();
    r.affected = 1;
    bool numeric = false;
    const double value = in.toDouble(&numeric);
    static const QRegularExpression plainNumber(
        QStringLiteral("^-?\\d+(\\.\\d+)?$"));
    if (numeric && plainNumber.match(in).hasMatch()) {
        const bool millis = std::abs(value) >= 1e12;
        const double msValue = millis ? value : value * 1000.0;
        // Batch648: refuse before the cast. A plain number with
        // enough digits (999999999999999999999999, or 400 digits
        // overflowing to inf) cast double->qint64 out of range --
        // undefined behaviour, not an error -- and in practice
        // produced a fabricated in-range date. The existing
        // out-of-range refusal is the honest answer; the
        // QDateTime validity check below still bounds the
        // representable calendar range.
        if (!std::isfinite(msValue)
            || msValue < -9223372036854775808.0 // -2^63
            || msValue >= 9223372036854775808.0) { // 2^63
            r.ok = false;
            r.error = QStringLiteral("that timestamp is out of range");
            return r;
        }
        const qint64 ms = qint64(msValue);
        const QDateTime dt =
            QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::utc());
        if (!dt.isValid()) {
            r.ok = false;
            r.error = QStringLiteral("that timestamp is out of range");
            return r;
        }
        // Fractional seconds are real input (1700000000.5):
        // keep the milliseconds instead of silently dropping
        // them from the converted date.
        return d::finish(r, text,
                         dt.toString(dt.time().msec() != 0
                             ? QStringLiteral(
                                   "yyyy-MM-ddTHH:mm:ss.zzzZ")
                             : QStringLiteral(
                                   "yyyy-MM-ddTHH:mm:ssZ")));
    }
    QDateTime dt = QDateTime::fromString(in, Qt::ISODate);
    if (!dt.isValid())
        dt = QDateTime::fromString(
            in, QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    if (!dt.isValid())
        dt = QDateTime::fromString(in, QStringLiteral("yyyy-MM-dd"));
    if (!dt.isValid()) {
        r.ok = false;
        r.error = QStringLiteral(
            "select an epoch timestamp or an ISO date/time");
        return r;
    }
    if (dt.timeZone() == QTimeZone::systemTimeZone()
        && !in.endsWith(QLatin1Char('Z')))
        dt.setTimeZone(QTimeZone::utc()); // naive input read as UTC
    // Batch648: an ISO time with milliseconds converts to
    // fractional epoch seconds, never truncated to whole
    // seconds (and the numeric branch reads it back exactly,
    // at any date -- epoch millis would fall under its 1e12
    // seconds/millis threshold before 2001).
    if (dt.time().msec() != 0) {
        const qint64 msTotal = dt.toMSecsSinceEpoch();
        const qint64 absMs = msTotal < 0 ? -msTotal : msTotal;
        return d::finish(r, text,
                         QStringLiteral("%1%2.%3")
                             .arg(msTotal < 0 ? QStringLiteral("-")
                                              : QString())
                             .arg(absMs / 1000)
                             .arg(absMs % 1000, 3, 10,
                                  QLatin1Char('0')));
    }
    return d::finish(r, text,
                     QString::number(dt.toSecsSinceEpoch()));
}

// #rgb / #rgba / #rrggbb / #rrggbbaa <-> rgb() / rgba(),
// auto-detect. Channels and alpha may be CSS percentages.
// Backend batch1013: the alpha pattern admitted any run
// of digits and dots, so a malformed alpha ("1.2.3", "..")
// matched and toDouble()
// silently yielded 0 -- the colour became fully transparent
// instead of being refused; percent forms and #rgba were
// refused outright though the tokeniser admits '%'.
inline EditResult colorConvert(const QString& text, int selStart,
                              int selEnd) {
    EditResult r;
    wordScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    // wordScope stops at '#'/parens; widen to the raw selection
    // or the token around the cursor instead.
    if (selEnd > selStart) {
        r.rangeStart = selStart;
        r.rangeEnd = selEnd;
    } else {
        int s = selStart, e = selStart;
        auto tok = [](QChar c) {
            return c.isLetterOrNumber() || c == QLatin1Char('#')
                || c == QLatin1Char('(') || c == QLatin1Char(')')
                || c == QLatin1Char(',') || c == QLatin1Char('.')
                || c == QLatin1Char('%') || c == QLatin1Char(' ');
        };
        while (s > 0 && tok(text[s - 1])
               && text[s - 1] != QLatin1Char(' '))
            s--;
        while (e < text.size() && tok(text[e])) e++;
        while (e > s && text[e - 1] == QLatin1Char(' ')) e--;
        r.rangeStart = s;
        r.rangeEnd = e;
    }
    const QString in =
        text.mid(r.rangeStart, r.rangeEnd - r.rangeStart).trimmed();
    r.affected = 1;
    static const QRegularExpression hexRe(
        QStringLiteral("^#([0-9a-fA-F]{3}|[0-9a-fA-F]{4}"
                       "|[0-9a-fA-F]{6}|[0-9a-fA-F]{8})$"));
    const auto hm = hexRe.match(in);
    if (hm.hasMatch()) {
        QString h = hm.captured(1);
        if (h.size() == 3 || h.size() == 4) {
            QString expanded;
            for (QChar c : h) expanded += QString() + c + c;
            h = expanded;
        }
        const int red = h.mid(0, 2).toInt(nullptr, 16);
        const int green = h.mid(2, 2).toInt(nullptr, 16);
        const int blue = h.mid(4, 2).toInt(nullptr, 16);
        if (h.size() == 8) {
            const double alpha =
                h.mid(6, 2).toInt(nullptr, 16) / 255.0;
            return d::finish(
                r, text,
                QStringLiteral("rgba(%1, %2, %3, %4)")
                    .arg(red).arg(green).arg(blue)
                    .arg(QString::number(alpha, 'f', 2)));
        }
        return d::finish(r, text,
                         QStringLiteral("rgb(%1, %2, %3)")
                             .arg(red).arg(green).arg(blue));
    }
    // A channel is an integer byte or a percentage; alpha is
    // a strict number (never "1.2.3"/"..") or a percentage.
    static const QRegularExpression rgbRe(QStringLiteral(
        "^rgba?\\(\\s*(\\d{1,3}|(?:\\d+(?:\\.\\d*)?|\\.\\d+)%)"
        "\\s*,\\s*(\\d{1,3}|(?:\\d+(?:\\.\\d*)?|\\.\\d+)%)"
        "\\s*,\\s*(\\d{1,3}|(?:\\d+(?:\\.\\d*)?|\\.\\d+)%)"
        "\\s*(?:,\\s*((?:\\d+(?:\\.\\d*)?|\\.\\d+)%?)\\s*)?\\)$"));
    const auto rm = rgbRe.match(in);
    if (rm.hasMatch()) {
        auto byte = [](const QString& s) {
            const double v = s.endsWith(QLatin1Char('%'))
                ? std::lround(s.chopped(1).toDouble() * 255.0
                              / 100.0)
                : s.toInt();
            return QStringLiteral("%1").arg(
                int(std::clamp(v, 0.0, 255.0)), 2, 16,
                QLatin1Char('0'));
        };
        QString out = QLatin1Char('#') + byte(rm.captured(1))
            + byte(rm.captured(2)) + byte(rm.captured(3));
        if (!rm.captured(4).isEmpty()) {
            const QString a = rm.captured(4);
            const double alpha = std::clamp(
                a.endsWith(QLatin1Char('%'))
                    ? a.chopped(1).toDouble() / 100.0
                    : a.toDouble(),
                0.0, 1.0);
            out += QStringLiteral("%1").arg(
                int(std::lround(alpha * 255.0)), 2, 16,
                QLatin1Char('0'));
        }
        return d::finish(r, text, out);
    }
    r.ok = false;
    r.error = QStringLiteral(
        "select a colour like #3a7bd5 or rgb(58, 123, 213)");
    return r;
}

// Safe arithmetic evaluator: + - * / % ^, parentheses, unary
// minus, pi/e/tau, sqrt/abs/floor/ceil/round/sin/cos/tan/log/
// ln/exp/min/max/pow. No variables, no eval — a hand parser, so
// a hostile selection can only ever produce a number or an error.
struct MathParser {
    QString s;
    int pos = 0;
    QString error;
    // Recursion bound (batch408): parsePower/parseUnary/
    // parseAtom recurse per '^', unary sign, parenthesis and
    // function nesting, so a pasted "-----...1" or
    // "(((...1...)))" selection overflowed the stack and
    // crashed the editor instead of reporting an error.
    // 1000 counted frames still allows ~330 nested
    // parentheses/functions (3 counted frames per level).
    int depth = 0;
    static constexpr int kMaxDepth = 1000;
    struct DepthGuard {
        MathParser& p;
        bool ok;
        explicit DepthGuard(MathParser& parser)
            : p(parser), ok(++p.depth <= kMaxDepth) {
            if (!ok && p.error.isEmpty())
                p.error = QStringLiteral(
                    "expression nested too deeply");
        }
        ~DepthGuard() { --p.depth; }
    };
    void skip() {
        while (pos < s.size() && s[pos].isSpace()) pos++;
    }
    bool eat(QChar c) {
        skip();
        if (pos < s.size() && s[pos] == c) { pos++; return true; }
        return false;
    }
    double parseExpr() { // + -
        double v = parseTerm();
        while (error.isEmpty()) {
            if (eat(QLatin1Char('+'))) v += parseTerm();
            else if (eat(QLatin1Char('-'))) v -= parseTerm();
            else break;
        }
        return v;
    }
    double parseTerm() { // * / %
        double v = parsePower();
        while (error.isEmpty()) {
            if (eat(QLatin1Char('*'))) v *= parsePower();
            else if (eat(QLatin1Char('/'))) {
                const double d = parsePower();
                if (d == 0) { error = QStringLiteral("division by zero"); return 0; }
                v /= d;
            } else if (eat(QLatin1Char('%'))) {
                const double d = parsePower();
                if (d == 0) { error = QStringLiteral("modulo by zero"); return 0; }
                v = std::fmod(v, d);
            } else break;
        }
        return v;
    }
    double parsePower() { // ^, right-associative
        DepthGuard guard(*this);
        if (!guard.ok) return 0;
        const double base = parseUnary();
        if (error.isEmpty() && eat(QLatin1Char('^')))
            return std::pow(base, parsePower());
        return base;
    }
    double parseUnary() {
        DepthGuard guard(*this);
        if (!guard.ok) return 0;
        if (eat(QLatin1Char('-'))) return -parseUnary();
        if (eat(QLatin1Char('+'))) return parseUnary();
        return parseAtom();
    }
    double parseAtom() {
        DepthGuard guard(*this);
        if (!guard.ok) return 0;
        skip();
        if (eat(QLatin1Char('('))) {
            const double v = parseExpr();
            if (!eat(QLatin1Char(')')) && error.isEmpty())
                error = QStringLiteral("missing closing parenthesis");
            return v;
        }
        if (pos < s.size() && (s[pos].isDigit()
                               || s[pos] == QLatin1Char('.'))) {
            const int start = pos;
            while (pos < s.size()
                   && (s[pos].isDigit() || s[pos] == QLatin1Char('.')
                       || s[pos] == QLatin1Char('e')
                       || ((s[pos] == QLatin1Char('-')
                            || s[pos] == QLatin1Char('+'))
                           && pos > start
                           && s[pos - 1] == QLatin1Char('e'))))
                pos++;
            bool ok = false;
            const double v = s.mid(start, pos - start).toDouble(&ok);
            if (!ok) error = QStringLiteral("bad number");
            return v;
        }
        if (pos < s.size() && s[pos].isLetter()) {
            const int start = pos;
            while (pos < s.size() && s[pos].isLetter()) pos++;
            const QString name = s.mid(start, pos - start).toLower();
            if (name == QStringLiteral("pi")) return M_PI;
            if (name == QStringLiteral("e")) return M_E;
            if (name == QStringLiteral("tau")) return 2 * M_PI;
            if (!eat(QLatin1Char('('))) {
                error = QStringLiteral("unknown name '%1'").arg(name);
                return 0;
            }
            QList<double> args;
            args.append(parseExpr());
            while (eat(QLatin1Char(','))) args.append(parseExpr());
            if (!eat(QLatin1Char(')'))) {
                if (error.isEmpty())
                    error = QStringLiteral(
                        "missing closing parenthesis");
                return 0;
            }
            auto one = [&](double (*fn)(double)) {
                if (args.size() != 1) {
                    error = QStringLiteral("%1 takes one argument")
                                .arg(name);
                    return 0.0;
                }
                return fn(args[0]);
            };
            if (name == QStringLiteral("sqrt")) return one(std::sqrt);
            if (name == QStringLiteral("abs")) return one(std::fabs);
            if (name == QStringLiteral("floor")) return one(std::floor);
            if (name == QStringLiteral("ceil")) return one(std::ceil);
            if (name == QStringLiteral("round")) return one(std::round);
            if (name == QStringLiteral("sin")) return one(std::sin);
            if (name == QStringLiteral("cos")) return one(std::cos);
            if (name == QStringLiteral("tan")) return one(std::tan);
            if (name == QStringLiteral("log")) return one(std::log10);
            if (name == QStringLiteral("ln")) return one(std::log);
            if (name == QStringLiteral("exp")) return one(std::exp);
            if (name == QStringLiteral("min")
                || name == QStringLiteral("max")) {
                double v = args[0];
                for (double a : args)
                    v = name == QStringLiteral("min")
                        ? std::min(v, a) : std::max(v, a);
                return v;
            }
            if (name == QStringLiteral("pow") && args.size() == 2)
                return std::pow(args[0], args[1]);
            error = QStringLiteral("unknown function '%1'").arg(name);
            return 0;
        }
        error = QStringLiteral("expected a number");
        return 0;
    }
};

inline EditResult mathEval(const QString& text, int selStart,
                           int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in =
        text.mid(r.rangeStart, r.rangeEnd - r.rangeStart).trimmed();
    if (in.isEmpty() || in.contains(QLatin1Char('\n'))) {
        r.ok = false;
        r.error = QStringLiteral("select an expression on one line");
        return r;
    }
    MathParser p;
    p.s = in;
    const double v = p.parseExpr();
    p.skip();
    if (p.error.isEmpty() && p.pos != in.size())
        p.error = QStringLiteral("unexpected '%1'").arg(in[p.pos]);
    if (!p.error.isEmpty() || !std::isfinite(v)) {
        r.ok = false;
        r.error = QStringLiteral("could not evaluate: %1")
                      .arg(p.error.isEmpty()
                               ? QStringLiteral("not a finite number")
                               : p.error);
        return r;
    }
    QString out = QString::number(v, 'f', 10);
    if (out.contains(QLatin1Char('.'))) {
        while (out.endsWith(QLatin1Char('0'))) out.chop(1);
        if (out.endsWith(QLatin1Char('.'))) out.chop(1);
    }
    if (out == QStringLiteral("-0")) out = QStringLiteral("0");
    r.affected = 1;
    return d::finish(r, text, out);
}

// ---- selection / bracket navigation ------------------------------
inline bool isOpenBracket(QChar c) {
    return c == QLatin1Char('(') || c == QLatin1Char('[')
        || c == QLatin1Char('{');
}
inline bool isCloseBracket(QChar c) {
    return c == QLatin1Char(')') || c == QLatin1Char(']')
        || c == QLatin1Char('}');
}
inline QChar matchingChar(QChar c) {
    if (c == QLatin1Char('(')) return QLatin1Char(')');
    if (c == QLatin1Char(')')) return QLatin1Char('(');
    if (c == QLatin1Char('[')) return QLatin1Char(']');
    if (c == QLatin1Char(']')) return QLatin1Char('[');
    if (c == QLatin1Char('{')) return QLatin1Char('}');
    return QLatin1Char('{');
}

// Offset of the bracket matching the one at (or just before)
// pos, nesting-aware; -1 when there is none. Brackets inside
// strings/comments are counted — no lexer here, README says so.
inline int matchingBracket(const QString& text, int pos) {
    pos = std::clamp(pos, 0, int(text.size()));
    int at = -1;
    if (pos < text.size()
        && (isOpenBracket(text[pos]) || isCloseBracket(text[pos])))
        at = pos;
    else if (pos > 0
             && (isOpenBracket(text[pos - 1])
                 || isCloseBracket(text[pos - 1])))
        at = pos - 1;
    if (at < 0) return -1;
    const QChar open = isOpenBracket(text[at]) ? text[at]
                                               : matchingChar(text[at]);
    const QChar close = matchingChar(open);
    if (isOpenBracket(text[at])) {
        int depth = 0;
        for (int i = at; i < text.size(); i++) {
            if (text[i] == open) depth++;
            else if (text[i] == close && --depth == 0) return i;
        }
    } else {
        int depth = 0;
        for (int i = at; i >= 0; i--) {
            if (text[i] == close) depth++;
            else if (text[i] == open && --depth == 0) return i;
        }
    }
    return -1;
}

struct Range { int start = -1, end = -1; };

// Expand the selection one step: word -> sentence -> paragraph
// -> enclosing brackets -> line -> document, always the smallest
// candidate strictly larger than the current selection that
// contains it. Returns the input range when nothing is larger.
inline Range expandSelection(const QString& text, int start, int end) {
    d::clampSel(text, start, end);
    QList<Range> candidates;
    int s, e;
    wordScope(text, start, end, s, e);
    if (e > s) candidates.append({s, e});
    // Sentence: bounded by . ! ? or blank lines around the cursor.
    {
        int ss = start;
        while (ss > 0 && text[ss - 1] != QLatin1Char('.')
               && text[ss - 1] != QLatin1Char('!')
               && text[ss - 1] != QLatin1Char('?')
               && !(text[ss - 1] == QLatin1Char('\n') && ss > 1
                    && text[ss - 2] == QLatin1Char('\n')))
            ss--;
        while (ss < text.size() && text[ss].isSpace()) ss++;
        int ee = std::max(end, start);
        while (ee < text.size() && text[ee] != QLatin1Char('.')
               && text[ee] != QLatin1Char('!')
               && text[ee] != QLatin1Char('?')
               && !(text[ee] == QLatin1Char('\n') && ee + 1 < text.size()
                    && text[ee + 1] == QLatin1Char('\n')))
            ee++;
        if (ee < text.size()
            && (text[ee] == QLatin1Char('.')
                || text[ee] == QLatin1Char('!')
                || text[ee] == QLatin1Char('?')))
            ee++;
        if (ee > ss) candidates.append({ss, ee});
    }
    // Paragraph: blank-line bounded.
    {
        int ss = start;
        while (ss > 0
               && !(text[ss - 1] == QLatin1Char('\n') && ss > 1
                    && text[ss - 2] == QLatin1Char('\n')))
            ss--;
        int ee = std::max(end, start);
        while (ee < text.size()
               && !(text[ee] == QLatin1Char('\n')
                    && ee + 1 < text.size()
                    && text[ee + 1] == QLatin1Char('\n')))
            ee++;
        if (ee > ss) candidates.append({ss, ee});
    }
    // Innermost enclosing bracket pair (contents, then with pair).
    {
        QList<int> stack;
        int bestOpen = -1, bestClose = -1;
        for (int i = 0; i < text.size(); i++) {
            if (isOpenBracket(text[i])) stack.append(i);
            else if (isCloseBracket(text[i]) && !stack.isEmpty()
                     && matchingChar(text[stack.last()]) == text[i]) {
                const int open = stack.takeLast();
                if (open < start && i >= end
                    && (bestOpen < 0 || open > bestOpen)) {
                    bestOpen = open;
                    bestClose = i;
                }
            }
        }
        if (bestOpen >= 0) {
            candidates.append({bestOpen + 1, bestClose});
            candidates.append({bestOpen, bestClose + 1});
        }
    }
    // Line, then document.
    {
        int blockStart, lineEnd, blockEnd;
        d::lineBlock(text, start, std::max(end, start + 1),
                     blockStart, lineEnd, blockEnd);
        candidates.append({blockStart, lineEnd});
    }
    candidates.append({0, int(text.size())});
    Range best{start, end};
    int bestSize = INT_MAX;
    for (const Range& c : candidates) {
        if (c.start > start || c.end < end) continue;
        const int size = c.end - c.start;
        if (size > end - start && size < bestSize) {
            best = c;
            bestSize = size;
        }
    }
    return best;
}

struct BracketReport {
    bool balanced = true;
    QString error;
    int offset = -1;
    int line = 0;
    int pairs = 0;
};

inline BracketReport bracketBalance(const QString& text) {
    BracketReport rep;
    QList<QPair<QChar, int>> stack;
    auto lineOf = [&](int offset) {
        return int(text.left(offset).count(QLatin1Char('\n'))) + 1;
    };
    for (int i = 0; i < text.size(); i++) {
        const QChar c = text[i];
        if (isOpenBracket(c)) {
            stack.append({c, i});
        } else if (isCloseBracket(c)) {
            if (stack.isEmpty()
                || matchingChar(stack.last().first) != c) {
                rep.balanced = false;
                rep.offset = i;
                rep.line = lineOf(i);
                rep.error = QStringLiteral(
                                "unmatched '%1' on line %2")
                                .arg(c).arg(rep.line);
                return rep;
            }
            stack.removeLast();
            rep.pairs++;
        }
    }
    if (!stack.isEmpty()) {
        const auto [c, at] = stack.first();
        rep.balanced = false;
        rep.offset = at;
        rep.line = lineOf(at);
        rep.error = QStringLiteral("unclosed '%1' from line %2")
                        .arg(c).arg(rep.line);
    }
    return rep;
}

// ---- extraction ---------------------------------------------------
struct ExtractItem {
    QString kind;  // url / email / todo
    QString label;
    int offset = 0;
    int line = 1;
};

inline QList<ExtractItem> extractItems(const QString& text) {
    QList<ExtractItem> out;
    auto lineOf = [&](int offset) {
        return int(text.left(offset).count(QLatin1Char('\n'))) + 1;
    };
    QSet<QString> seen;
    static const QRegularExpression urlRe(QStringLiteral(
        "https?://[^\\s<>\"'\\])}]+"));
    auto uit = urlRe.globalMatch(text);
    while (uit.hasNext()) {
        const auto m = uit.next();
        QString url = m.captured();
        while (!url.isEmpty()
               && QStringLiteral(".,;:!?").contains(url.back()))
            url.chop(1);
        if (seen.contains(url)) continue;
        seen.insert(url);
        out.append({QStringLiteral("url"), url,
                    int(m.capturedStart()),
                    lineOf(int(m.capturedStart()))});
    }
    static const QRegularExpression emailRe(QStringLiteral(
        "[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\\.[A-Za-z]{2,}"));
    auto eit = emailRe.globalMatch(text);
    while (eit.hasNext()) {
        const auto m = eit.next();
        if (seen.contains(m.captured())) continue;
        seen.insert(m.captured());
        out.append({QStringLiteral("email"), m.captured(),
                    int(m.capturedStart()),
                    lineOf(int(m.capturedStart()))});
    }
    static const QRegularExpression todoRe(QStringLiteral(
        "\\b(TODO|FIXME|HACK|XXX)\\b"));
    const QStringList lines = text.split(QLatin1Char('\n'));
    int offset = 0;
    for (int i = 0; i < lines.size(); i++) {
        if (todoRe.match(lines[i]).hasMatch())
            out.append({QStringLiteral("todo"), lines[i].trimmed(),
                        offset, i + 1});
        offset += int(lines[i].size()) + 1;
    }
    std::sort(out.begin(), out.end(),
              [](const ExtractItem& a, const ExtractItem& b) {
                  return a.offset < b.offset;
              });
    return out;
}

// ---- indentation + readability ------------------------------------
struct IndentReport {
    QString kind; // tabs / spaces / mixed / none
    int width = 0;
    int tabLines = 0;
    int spaceLines = 0;
};

inline IndentReport detectIndentation(const QString& text) {
    IndentReport rep;
    QHash<int, int> widths;
    for (const QString& line : text.split(QLatin1Char('\n'))) {
        if (line.trimmed().isEmpty()) continue;
        if (line.startsWith(QLatin1Char('\t'))) rep.tabLines++;
        else if (line.startsWith(QLatin1Char(' '))) {
            rep.spaceLines++;
            widths[indentOf(line)]++;
        }
    }
    if (rep.tabLines == 0 && rep.spaceLines == 0)
        rep.kind = QStringLiteral("none");
    else if (rep.tabLines > 0 && rep.spaceLines > 0)
        rep.kind = QStringLiteral("mixed");
    else if (rep.tabLines > 0)
        rep.kind = QStringLiteral("tabs");
    else {
        rep.kind = QStringLiteral("spaces");
        // Width = smallest common indent step (gcd of indents,
        // capped to the usual 2/3/4/8).
        int g = 0;
        for (auto it = widths.begin(); it != widths.end(); ++it)
            g = std::gcd(g, it.key());
        rep.width = (g == 2 || g == 3 || g == 4 || g == 8) ? g : 4;
    }
    return rep;
}

struct Readability {
    bool ok = false;
    double flesch = 0;  // Flesch reading ease, higher = easier
    double grade = 0;   // Flesch–Kincaid grade level
    int words = 0;
    int sentences = 0;
    int syllables = 0;
};

inline int syllablesIn(const QString& word) {
    const QString w = word.toLower();
    int groups = 0;
    bool inVowel = false;
    for (QChar c : w) {
        const bool vowel = QStringLiteral("aeiouy").contains(c);
        if (vowel && !inVowel) groups++;
        inVowel = vowel;
    }
    if (w.endsWith(QLatin1Char('e')) && groups > 1) groups--;
    return std::max(1, groups);
}

inline Readability readability(const QString& text) {
    Readability rep;
    static const QRegularExpression wordRe(
        QStringLiteral("[A-Za-z]+(?:'[A-Za-z]+)?"));
    auto it = wordRe.globalMatch(text);
    while (it.hasNext()) {
        rep.words++;
        rep.syllables += syllablesIn(it.next().captured());
    }
    rep.sentences = int(text.count(QRegularExpression(
        QStringLiteral("[.!?]+(?=\\s|$)"))));
    if (rep.words == 0) return rep;
    if (rep.sentences == 0) rep.sentences = 1;
    const double wps = double(rep.words) / rep.sentences;
    const double spw = double(rep.syllables) / rep.words;
    rep.flesch = 206.835 - 1.015 * wps - 84.6 * spw;
    rep.grade = 0.39 * wps + 11.8 * spw - 15.59;
    rep.ok = true;
    return rep;
}

// ---- spell suggestions --------------------------------------------
// Parse aspell/hunspell pipe mode ("-a") output for one word:
//   & word count offset: sugg1, sugg2, …   (misspelled)
//   # word offset                          (no suggestions)
//   *                                      (correct)
inline QStringList parseSpellSuggestions(const QString& output) {
    for (const QString& line : output.split(QLatin1Char('\n'))) {
        if (line.startsWith(QStringLiteral("& "))) {
            const int colon = int(line.indexOf(QStringLiteral(": ")));
            if (colon < 0) return {};
            QStringList out =
                line.mid(colon + 2).split(QStringLiteral(", "));
            for (QString& s : out) s = s.trimmed();
            out.removeAll(QString());
            return out;
        }
        if (line.startsWith(QStringLiteral("# "))
            || line.startsWith(QLatin1Char('*')))
            return {};
    }
    return {};
}

// Line-comment token for a path's extension; "" when the file
// type has no line comment we know (Markdown, plain text) — the
// caller reports that instead of guessing a syntax.
inline QString commentTokenForPath(const QString& path) {
    const int dot = int(path.lastIndexOf(QLatin1Char('.')));
    const QString ext = dot < 0 ? QString()
                                : path.mid(dot + 1).toLower();
    static const QSet<QString> hash = {
        QStringLiteral("py"), QStringLiteral("sh"),
        QStringLiteral("bash"), QStringLiteral("zsh"),
        QStringLiteral("rb"), QStringLiteral("pl"),
        QStringLiteral("yaml"), QStringLiteral("yml"),
        QStringLiteral("toml"), QStringLiteral("ini"),
        QStringLiteral("conf"), QStringLiteral("r")};
    static const QSet<QString> slashes = {
        QStringLiteral("js"), QStringLiteral("ts"),
        QStringLiteral("jsx"), QStringLiteral("tsx"),
        QStringLiteral("c"), QStringLiteral("h"),
        QStringLiteral("cpp"), QStringLiteral("hpp"),
        QStringLiteral("cc"), QStringLiteral("java"),
        QStringLiteral("go"), QStringLiteral("rs"),
        QStringLiteral("swift"), QStringLiteral("kt"),
        QStringLiteral("php"), QStringLiteral("css"),
        QStringLiteral("scss"), QStringLiteral("qml"),
        QStringLiteral("cs"), QStringLiteral("scala")};
    static const QSet<QString> dashes = {
        QStringLiteral("sql"), QStringLiteral("lua"),
        QStringLiteral("hs")};
    if (hash.contains(ext)) return QStringLiteral("#");
    if (slashes.contains(ext)) return QStringLiteral("//");
    if (dashes.contains(ext)) return QStringLiteral("--");
    if (ext == QStringLiteral("lisp") || ext == QStringLiteral("clj"))
        return QStringLiteral(";;");
    return QString();
}

inline QString loremIpsum() {
    return QStringLiteral(
        "Lorem ipsum dolor sit amet, consectetur adipiscing "
        "elit. Sed do eiusmod tempor incididunt ut labore et "
        "dolore magna aliqua. Ut enim ad minim veniam, quis "
        "nostrud exercitation ullamco laboris nisi ut aliquip "
        "ex ea commodo consequat.");
}

// ---- dispatch ------------------------------------------------------
inline EditResult applyDepth2(const QString& text, int selStart,
                              int selEnd, const QString& op, int arg,
                              const QString& argText) {
    using namespace Qt::Literals::StringLiterals;
    if (op == u"comment-toggle"_s)
        return toggleLinePrefix(text, selStart, selEnd, argText);
    if (op == u"quote-toggle"_s)
        return toggleLinePrefix(text, selStart, selEnd,
                                QStringLiteral(">"));
    if (op == u"number-lines"_s)
        return numberLines(text, selStart, selEnd);
    if (op == u"strip-line-numbers"_s)
        return stripLineNumbers(text, selStart, selEnd);
    if (op == u"align-equals"_s)
        return alignEquals(text, selStart, selEnd);
    if (op == u"shuffle-lines"_s)
        return shuffleLines(text, selStart, selEnd, arg);
    if (op == u"sort-last-word"_s)
        return sortByLastWord(text, selStart, selEnd);
    if (op == u"collapse-spaces"_s)
        return collapseSpaces(text, selStart, selEnd);
    if (op.startsWith(u"identifier-"_s))
        return identifierCase(text, selStart, selEnd, op.mid(11));
    if (op == u"slugify"_s) return slugify(text, selStart, selEnd);
    if (op == u"surround"_s)
        return surround(text, selStart, selEnd, argText);
    if (op == u"html-escape"_s)
        return htmlEscapeToggle(text, selStart, selEnd);
    if (op == u"json-string"_s)
        return jsonStringToggle(text, selStart, selEnd);
    if (op == u"unicode-escape"_s)
        return unicodeEscapeToggle(text, selStart, selEnd);
    if (op == u"hex-toggle"_s) return hexToggle(text, selStart, selEnd);
    if (op == u"rot13"_s) return rot13(text, selStart, selEnd);
    if (op == u"table-convert"_s)
        return tableConvert(text, selStart, selEnd);
    if (op == u"epoch-convert"_s)
        return epochConvert(text, selStart, selEnd);
    if (op == u"color-convert"_s)
        return colorConvert(text, selStart, selEnd);
    if (op == u"math-eval"_s) return mathEval(text, selStart, selEnd);
    EditResult r;
    r.ok = false;
    r.error = QStringLiteral("unknown operation");
    return r;
}

} // namespace textdepth2
