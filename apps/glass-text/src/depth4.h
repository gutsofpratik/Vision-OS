#pragma once
#include "depth3.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QRegularExpression>
#include <QUrl>
#include <algorithm>

// Depth batch 5 pure logic (Qt Core only, harness-tested like
// depth.h/depth2.h/depth3.h): paragraph join/sort/move/jump,
// quote/checklist/list-marker line ops, trim-lines, dedupe
// keeping the last occurrence, repeated-word collapse,
// punctuation normalise/smarten, PascalCase/CONSTANT_CASE,
// reverse words, key=value line sort, URL query parse/build,
// JSON flattening, NDJSON <-> JSON array, word-frequency
// report and text insights. Edit ops return
// textdepth::EditResult: the caller applies the range via
// replaceRange under one forced history snapshot, so one Undo
// reverts the whole op and changed=false records none.
namespace textdepth4 {

using textdepth::EditResult;
namespace d = textdepth::detail;

// ---- paragraph ops --------------------------------------------------
// Paragraphs are blank-line separated blocks (depth3's
// paragraphsOf); rejoining normalises runs of blank lines to
// one blank line, like the existing paragraph ops.
inline EditResult paragraphScope(const QString& text, int selStart,
                                 int selEnd, QStringList& paras,
                                 bool& trailing, const char* what) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    if (in.trimmed().isEmpty()) {
        r.ok = false;
        r.error = QStringLiteral("no paragraphs to %1")
                      .arg(QString::fromLatin1(what));
        return r;
    }
    paras = textdepth3::paragraphsOf(in, trailing);
    r.lineCount = int(paras.size());
    return r;
}

inline EditResult finishParagraphs(EditResult r, const QString& text,
                                   const QStringList& paras,
                                   bool trailing) {
    QString out = paras.join(QStringLiteral("\n\n"));
    if (trailing && !out.isEmpty()) out += QLatin1Char('\n');
    return d::finish(r, text, out);
}

// Join the lines inside every paragraph in scope into one line
// per paragraph (blank lines between paragraphs are kept).
// Unlike Unwrap Paragraph (cursor paragraph only) this acts on
// the selection, else the whole document.
inline EditResult joinParagraphs(const QString& text, int selStart,
                                 int selEnd) {
    QStringList paras;
    bool trailing = false;
    EditResult r = paragraphScope(text, selStart, selEnd, paras,
                                  trailing, "join");
    if (!r.ok) return r;
    int affected = 0;
    for (QString& para : paras) {
        const QString joined =
            QString(para).replace(QLatin1Char('\n'), QLatin1Char(' '))
                .simplified();
        if (joined != para) affected++;
        para = joined;
    }
    r.affected = affected;
    return finishParagraphs(r, text, paras, trailing);
}

// Sort paragraphs alphabetically (case-folded, stable in both
// directions — descending inverts the comparison, it does not
// reverse the list, so equal paragraphs keep their order).
inline EditResult sortParagraphs(const QString& text, int selStart,
                                 int selEnd, bool descending) {
    QStringList paras;
    bool trailing = false;
    EditResult r = paragraphScope(text, selStart, selEnd, paras,
                                  trailing, "sort");
    if (!r.ok) return r;
    std::stable_sort(paras.begin(), paras.end(),
                     [&](const QString& a, const QString& b) {
                         const QString ka = a.trimmed().toCaseFolded();
                         const QString kb = b.trimmed().toCaseFolded();
                         return descending ? ka > kb : ka < kb;
                     });
    r.affected = int(paras.size());
    return finishParagraphs(r, text, paras, trailing);
}

// Move the paragraph containing the cursor one paragraph up or
// down in the whole document. Separator blank lines stay where
// they are; only the two paragraph blocks swap. At the document
// edge (or with a single paragraph) nothing changes and no
// phantom undo is recorded. The moved paragraph ends selected.
inline EditResult moveParagraph(const QString& text, int cursor,
                                bool down) {
    EditResult r;
    r.rangeStart = 0;
    r.rangeEnd = int(text.size());
    if (text.trimmed().isEmpty()) {
        r.ok = false;
        r.error = QStringLiteral("no paragraph to move");
        return r;
    }
    QStringList lines = text.split(QLatin1Char('\n'));
    struct Block { int first, last; }; // line indexes, inclusive
    QList<Block> blocks;
    for (int i = 0; i < lines.size();) {
        if (lines[i].trimmed().isEmpty()) { i++; continue; }
        int j = i;
        while (j + 1 < lines.size()
               && !lines[j + 1].trimmed().isEmpty())
            j++;
        blocks.append({i, j});
        i = j + 1;
    }
    r.lineCount = int(blocks.size());
    const int cursorLine =
        int(text.left(std::clamp(cursor, 0, int(text.size())))
                .count(QLatin1Char('\n')));
    int at = -1;
    for (int i = 0; i < blocks.size(); i++) {
        if (cursorLine >= blocks[i].first
            && cursorLine <= blocks[i].last)
            at = i;
        else if (at < 0 && cursorLine < blocks[i].first)
            at = i; // cursor in a blank gap: paragraph below
    }
    if (at < 0) at = int(blocks.size()) - 1;
    const int other = down ? at + 1 : at - 1;
    if (other < 0 || other >= blocks.size()) {
        // Document edge: unchanged, selection stays at cursor.
        r = d::finish(r, text, text);
        r.selectionStart = r.selectionEnd =
            std::clamp(cursor, 0, int(text.size()));
        return r;
    }
    const Block a = blocks[std::min(at, other)];
    const Block b = blocks[std::max(at, other)];
    QStringList out;
    out += lines.mid(0, a.first);
    out += lines.mid(b.first, b.last - b.first + 1);
    out += lines.mid(a.last + 1, b.first - a.last - 1);
    out += lines.mid(a.first, a.last - a.first + 1);
    out += lines.mid(b.last + 1);
    r.affected = 1;
    EditResult done = d::finish(r, text, out.join(QLatin1Char('\n')));
    // Select the moved paragraph where it landed.
    const int landedFirst = down ? a.first + (b.last - b.first + 1)
                                     + (b.first - a.last - 1)
                                 : a.first;
    const int landedLines = blocks[at].last - blocks[at].first + 1;
    int start = 0;
    for (int i = 0; i < landedFirst; i++)
        start += int(out[i].size()) + 1;
    int end = start;
    for (int i = 0; i < landedLines; i++)
        end += int(out[landedFirst + i].size()) + 1;
    done.selectionStart = start;
    done.selectionEnd = std::max(start, end - 1);
    return done;
}

// Offset of the next/previous paragraph start, -1 when there is
// none. Forward lands on the first paragraph start after the
// cursor; backward lands on the current paragraph's start
// first (macOS Option-arrow grammar), then earlier ones.
inline int paragraphJumpOffset(const QString& text, int pos,
                               bool forward) {
    QList<int> starts;
    int lineStart = 0;
    bool prevBlank = true;
    for (int i = 0; i <= text.size(); i++) {
        if (i < text.size() && text[i] != QLatin1Char('\n')) continue;
        const QString line = text.mid(lineStart, i - lineStart);
        const bool blank = line.trimmed().isEmpty();
        if (!blank && prevBlank) starts.append(lineStart);
        prevBlank = blank;
        lineStart = i + 1;
    }
    pos = std::clamp(pos, 0, int(text.size()));
    if (forward) {
        for (int s : starts)
            if (s > pos) return s;
        return -1;
    }
    int found = -1;
    for (int s : starts)
        if (s < pos) found = s;
    return found;
}

// ---- line ops -------------------------------------------------------
// Toggle double quotes around every non-blank touched line:
// if all of them are already quoted, the quotes come off.
inline EditResult quoteLines(const QString& text, int selStart,
                             int selEnd) {
    return textdepth2::lineOp(
        text, selStart, selEnd, [](QStringList& lines) {
            bool allQuoted = true, anyContent = false;
            for (const QString& line : lines) {
                const QString t = line.trimmed();
                if (t.isEmpty()) continue;
                anyContent = true;
                if (t.size() < 2 || !t.startsWith(QLatin1Char('"'))
                    || !t.endsWith(QLatin1Char('"')))
                    allQuoted = false;
            }
            if (!anyContent) return 0;
            int affected = 0;
            for (QString& line : lines) {
                const QString t = line.trimmed();
                if (t.isEmpty()) continue;
                const int ind = textdepth2::indentOf(line);
                line = line.left(ind)
                    + (allQuoted ? t.mid(1, t.size() - 2)
                                 : QLatin1Char('"') + t
                                       + QLatin1Char('"'));
                affected++;
            }
            return affected;
        });
}

// Prefix "- [ ] " (Markdown checklist) after each non-blank
// line's indent, skipping lines that are already checklist
// items, so re-running is a no-op.
inline EditResult checklistLines(const QString& text, int selStart,
                                 int selEnd) {
    static const QRegularExpression already(
        QStringLiteral("^[-*+]\\s+\\[[ xX]\\]\\s"));
    return textdepth2::lineOp(
        text, selStart, selEnd, [](QStringList& lines) {
            int affected = 0;
            for (QString& line : lines) {
                const QString t = line.trimmed();
                if (t.isEmpty() || already.match(t).hasMatch())
                    continue;
                const int ind = textdepth2::indentOf(line);
                line = line.left(ind)
                    + QStringLiteral("- [ ] ") + line.mid(ind);
                affected++;
            }
            return affected;
        });
}

// Strip list markers (-, *, +, bullet, checklist boxes and
// "1." / "1)" numbering), keeping the indent. Extends Remove
// Line Numbers, which only knows numbering.
inline EditResult stripListMarkers(const QString& text, int selStart,
                                   int selEnd) {
    static const QRegularExpression marker(QStringLiteral(
        "^(\\s*)(?:[-*+\\x{2022}]\\s+(?:\\[[ xX]\\]\\s+)?"
        "|\\d{1,6}[.)]\\s+)"));
    return textdepth2::lineOp(
        text, selStart, selEnd, [](QStringList& lines) {
            int affected = 0;
            for (QString& line : lines) {
                const auto m = marker.match(line);
                if (!m.hasMatch()) continue;
                line = m.captured(1)
                    + line.mid(int(m.capturedLength()));
                affected++;
            }
            return affected;
        });
}

// Trim whitespace from both ends of every touched line (Trim
// Trailing and Strip Leading each do one end only).
inline EditResult trimLines(const QString& text, int selStart,
                            int selEnd) {
    return textdepth2::lineOp(
        text, selStart, selEnd, [](QStringList& lines) {
            int affected = 0;
            for (QString& line : lines) {
                const QString t = line.trimmed();
                if (t != line) affected++;
                line = t;
            }
            return affected;
        });
}

// Remove duplicate lines keeping the LAST occurrence (Remove
// Duplicate Lines keeps the first). Blank lines are never
// removed — they are paragraph structure, not duplicates.
inline EditResult dedupeKeepLast(const QString& text, int selStart,
                                 int selEnd) {
    return textdepth2::lineOp(
        text, selStart, selEnd, [](QStringList& lines) {
            QSet<QString> seen;
            QStringList kept;
            int removed = 0;
            for (int i = int(lines.size()) - 1; i >= 0; i--) {
                const QString& line = lines[i];
                if (!line.trimmed().isEmpty()
                    && seen.contains(line)) {
                    removed++;
                    continue;
                }
                seen.insert(line);
                kept.prepend(line);
            }
            lines = kept;
            return removed;
        });
}

// Sort contiguous key=value / key: value blocks by key
// (case-folded, stable). Blank lines, comments and any other
// line break a block and stay put — an .env/INI tidy-up that
// never moves a comment away from the block it heads.
inline EditResult sortKeyValueLines(const QString& text, int selStart,
                                    int selEnd) {
    static const QRegularExpression kv(QStringLiteral(
        "^\\s*([A-Za-z0-9_.\\-]+)\\s*[:=]"));
    return textdepth2::lineOp(
        text, selStart, selEnd, [](QStringList& lines) {
            int affected = 0;
            int i = 0;
            while (i < lines.size()) {
                if (!kv.match(lines[i]).hasMatch()) { i++; continue; }
                int j = i;
                while (j + 1 < lines.size()
                       && kv.match(lines[j + 1]).hasMatch())
                    j++;
                if (j > i) {
                    std::stable_sort(
                        lines.begin() + i, lines.begin() + j + 1,
                        [](const QString& a, const QString& b) {
                            return kv.match(a).captured(1).toCaseFolded()
                                < kv.match(b).captured(1).toCaseFolded();
                        });
                    affected += j - i + 1;
                }
                i = j + 1;
            }
            return affected;
        });
}

// ---- word / punctuation ops -----------------------------------------
// Collapse immediately repeated words ("the the" -> "the",
// case-insensitive, first spelling kept). Punctuation between
// the copies ("the, the") is left alone, and so is a blank
// line: batch658, the old \s+ separator crossed paragraph
// boundaries, so a paragraph ending in the word the next
// paragraph starts with ("Notes\n\nNotes are below.") lost
// the boundary and the second word, merging the paragraphs.
// The separator is spaces/tabs plus at most one line break
// (a wrapped line), never a blank line.
inline EditResult collapseRepeatedWords(const QString& text,
                                        int selStart, int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    QString out = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    if (out.trimmed().isEmpty()) {
        r.ok = false;
        r.error = QStringLiteral("no words to check");
        return r;
    }
    static const QRegularExpression repeated(
        QStringLiteral(
            "\\b([\\p{L}][\\p{L}\\p{M}'\\x{2019}-]*)"
            "(?:[^\\S\\r\\n]+|[^\\S\\r\\n]*\\r?\\n[^\\S\\r\\n]*)"
            "\\1\\b"),
        QRegularExpression::CaseInsensitiveOption);
    int affected = 0;
    while (true) {
        int found = 0;
        auto it = repeated.globalMatch(out);
        while (it.hasNext()) { it.next(); found++; }
        if (found == 0) break;
        affected += found;
        out.replace(repeated, QStringLiteral("\\1"));
    }
    r.affected = affected;
    return d::finish(r, text, out);
}

// Curly quotes/dashes/ellipsis to plain ASCII (the reverse of
// Smarten Quotes), for code, terminals and plain-text forms.
inline EditResult normalizePunctuation(const QString& text,
                                       int selStart, int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    if (in.isEmpty()) {
        r.ok = false;
        r.error = QStringLiteral("nothing to normalise");
        return r;
    }
    QString out;
    for (QChar c : in) {
        switch (c.unicode()) {
        case 0x2018: case 0x2019: case 0x201A: case 0x201B:
            out += QLatin1Char('\''); break;
        case 0x201C: case 0x201D: case 0x201E: case 0x00AB:
        case 0x00BB:
            out += QLatin1Char('"'); break;
        case 0x2013: case 0x2011: case 0x2212:
            out += QLatin1Char('-'); break;
        case 0x2014:
            out += QStringLiteral("--"); break;
        case 0x2026:
            out += QStringLiteral("..."); break;
        case 0x00A0: case 0x202F: case 0x2007:
            out += QLatin1Char(' '); break;
        default:
            out += c; break;
        }
    }
    r.affected = 1;
    return d::finish(r, text, out);
}

// Straight quotes to curly (opening/closing by context,
// apostrophes inside words), "..." to an ellipsis and "--" to
// an em dash. A heuristic, not a typesetter: quotes in code
// will be curled too, so scope it with a selection there.
inline EditResult smartenQuotes(const QString& text, int selStart,
                                int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    if (in.isEmpty()) {
        r.ok = false;
        r.error = QStringLiteral("nothing to smarten");
        return r;
    }
    in.replace(QStringLiteral("..."), QString(QChar(0x2026)));
    in.replace(QStringLiteral("--"), QString(QChar(0x2014)));
    QString out;
    for (int i = 0; i < in.size(); i++) {
        const QChar c = in[i];
        if (c != QLatin1Char('"') && c != QLatin1Char('\'')) {
            out += c;
            continue;
        }
        const QChar prev = out.isEmpty() ? QChar() : out.back();
        const bool opening = prev.isNull() || prev.isSpace()
            || prev == QLatin1Char('(') || prev == QLatin1Char('[')
            || prev == QLatin1Char('{') || prev == QChar(0x2014)
            || prev == QChar(0x201C) || prev == QChar(0x2018);
        if (c == QLatin1Char('"'))
            out += opening ? QChar(0x201C) : QChar(0x201D);
        else
            out += opening ? QChar(0x2018) : QChar(0x2019);
    }
    r.affected = 1;
    return d::finish(r, text, out);
}

// PascalCase / CONSTANT_CASE (camel/snake/kebab already exist
// in depth2; these two complete the identifier set).
inline EditResult identifierStyle(const QString& text, int selStart,
                                  int selEnd, bool constant) {
    EditResult r;
    textdepth2::wordScope(text, selStart, selEnd,
                          r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    const QStringList words = textdepth2::identifierWords(in);
    if (words.isEmpty()) {
        r.ok = false;
        r.error = QStringLiteral("no word to convert — select text first");
        return r;
    }
    QString out;
    if (constant) {
        QStringList upper;
        for (const QString& w : words) upper.append(w.toUpper());
        out = upper.join(QLatin1Char('_'));
    } else {
        for (QString w : words) {
            if (!w.isEmpty()) w[0] = w[0].toUpper();
            out += w;
        }
    }
    r.affected = 1;
    return d::finish(r, text, out);
}

// Reverse word order in the selection/document. Words keep
// their attached punctuation; spacing normalises to single
// spaces (and line breaks are lost), so this is for phrases,
// not paragraphs.
inline EditResult reverseWords(const QString& text, int selStart,
                               int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    QStringList words =
        in.split(QRegularExpression(QStringLiteral("\\s+")),
                 Qt::SkipEmptyParts);
    if (words.size() < 2) {
        r.ok = false;
        r.error = QStringLiteral("need at least two words to reverse");
        return r;
    }
    std::reverse(words.begin(), words.end());
    r.affected = int(words.size());
    return d::finish(r, text, words.join(QLatin1Char(' ')));
}

// ---- converters -------------------------------------------------------
// Backend batch1048: a decoded field that cannot survive the
// plain "key = value" line shape -- a newline/CR (it would
// become extra lines build reads as invented parameters), an
// '=' inside a key (build would split the key there), edge
// whitespace (build trims it away), or a field that itself
// looks JSON-quoted (build would unquote it) -- is shown
// JSON-quoted, the same one-leaf-per-line device jsonScalar
// uses below, and urlQueryBuild unquotes it. Plain fields
// stay plain, so ordinary queries read exactly as before and
// parse -> build round-trips every parameter faithfully.
inline QString quoteQueryField(const QString& s, bool isKey) {
    const bool needs = s.contains(QLatin1Char('\n'))
        || s.contains(QLatin1Char('\r')) || s != s.trimmed()
        || (isKey && s.contains(QLatin1Char('=')))
        || (s.size() >= 2 && s.startsWith(QLatin1Char('"'))
            && s.endsWith(QLatin1Char('"')));
    if (!needs) return s;
    const QString quoted = QString::fromUtf8(
        QJsonDocument(QJsonArray{s}).toJson(QJsonDocument::Compact));
    return quoted.mid(1, quoted.size() - 2);
}
inline QString unquoteQueryField(const QString& s) {
    if (s.size() < 2 || !s.startsWith(QLatin1Char('"'))
        || !s.endsWith(QLatin1Char('"')))
        return s;
    const QJsonDocument doc = QJsonDocument::fromJson(
        (QLatin1Char('[') + s + QLatin1Char(']')).toUtf8());
    if (!doc.isArray() || doc.array().size() != 1
        || !doc.array().first().isString())
        return s; // quoted-looking but not JSON: keep verbatim
    return doc.array().first().toString();
}

// URL or bare query string -> one "key = value" line per
// parameter, percent- and +-decoded, duplicates kept in order.
inline EditResult urlQueryParse(const QString& text, int selStart,
                                int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart)
                     .trimmed();
    const int q = int(in.indexOf(QLatin1Char('?')));
    if (q >= 0) in = in.mid(q + 1);
    const int hash = int(in.indexOf(QLatin1Char('#')));
    if (hash >= 0) in = in.left(hash);
    if (!in.contains(QLatin1Char('='))) {
        r.ok = false;
        r.error = QStringLiteral(
            "no query parameters found — select a URL or "
            "query string");
        return r;
    }
    auto decode = [](QString s) {
        s.replace(QLatin1Char('+'), QLatin1Char(' '));
        return QUrl::fromPercentEncoding(s.toUtf8());
    };
    QStringList lines;
    for (const QString& pair : in.split(QLatin1Char('&'))) {
        if (pair.isEmpty()) continue;
        const int eq = int(pair.indexOf(QLatin1Char('=')));
        const QString key = decode(eq < 0 ? pair : pair.left(eq));
        const QString value =
            eq < 0 ? QString() : decode(pair.mid(eq + 1));
        if (key.isEmpty()) continue;
        lines.append(quoteQueryField(key, true)
                     + QStringLiteral(" = ")
                     + quoteQueryField(value, false));
    }
    if (lines.isEmpty()) {
        r.ok = false;
        r.error = QStringLiteral("no query parameters found");
        return r;
    }
    r.affected = int(lines.size());
    r.lineCount = int(lines.size());
    return d::finish(r, text, lines.join(QLatin1Char('\n')));
}

// "key = value" lines (tab-separated also accepted) -> an
// encoded query string. A line with neither is refused by
// number rather than silently dropped.
inline EditResult urlQueryBuild(const QString& text, int selStart,
                                int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    QStringList pairs;
    const QStringList lines = in.split(QLatin1Char('\n'));
    for (int i = 0; i < lines.size(); i++) {
        const QString line = lines[i].trimmed();
        if (line.isEmpty()) continue;
        // A JSON-quoted key may itself contain '=' (batch1048):
        // its closing quote, not the first '=', ends the key.
        int at = -1;
        if (line.startsWith(QLatin1Char('"'))) {
            for (int j = 1; j < line.size(); j++) {
                if (line[j] == QLatin1Char('\\')) { j++; continue; }
                if (line[j] != QLatin1Char('"')) continue;
                const QString rest = line.mid(j + 1).trimmed();
                if (rest.startsWith(QLatin1Char('='))
                    || rest.startsWith(QLatin1Char('\t')))
                    at = int(line.size() - rest.size());
                break;
            }
        }
        if (at < 0) at = int(line.indexOf(QLatin1Char('=')));
        if (at < 0) at = int(line.indexOf(QLatin1Char('\t')));
        if (at < 0) {
            r.ok = false;
            r.error = QStringLiteral(
                "line %1 has no '=' — expected key = value lines")
                          .arg(i + 1);
            return r;
        }
        const QString key =
            unquoteQueryField(line.left(at).trimmed());
        const QString value =
            unquoteQueryField(line.mid(at + 1).trimmed());
        if (key.isEmpty()) {
            r.ok = false;
            r.error = QStringLiteral("line %1 has an empty key")
                          .arg(i + 1);
            return r;
        }
        pairs.append(QString::fromUtf8(QUrl::toPercentEncoding(key))
                     + QLatin1Char('=')
                     + QString::fromUtf8(
                           QUrl::toPercentEncoding(value)));
    }
    if (pairs.isEmpty()) {
        r.ok = false;
        r.error = QStringLiteral("no key = value lines found");
        return r;
    }
    r.affected = int(pairs.size());
    return d::finish(r, text, pairs.join(QLatin1Char('&')));
}

inline QString jsonScalar(const QJsonValue& v) {
    if (v.isString()) {
        const QString s = v.toString();
        // Keep one leaf per line: a multi-line string is shown
        // JSON-quoted instead of breaking the report's shape.
        if (!s.contains(QLatin1Char('\n'))) return s;
        const QString quoted = QString::fromUtf8(
            QJsonDocument(QJsonArray{s}).toJson(QJsonDocument::Compact));
        return quoted.mid(1, quoted.size() - 2);
    }
    const QString wrapped = QString::fromUtf8(
        QJsonDocument(QJsonArray{v}).toJson(QJsonDocument::Compact));
    return wrapped.mid(1, wrapped.size() - 2);
}

inline void flattenInto(const QJsonValue& v, const QString& path,
                        QStringList& lines) {
    if (v.isObject() && !v.toObject().isEmpty()) {
        const QJsonObject obj = v.toObject();
        for (auto it = obj.begin(); it != obj.end(); ++it)
            flattenInto(it.value(),
                        path.isEmpty() ? it.key()
                                       : path + QLatin1Char('.')
                                             + it.key(),
                        lines);
    } else if (v.isArray() && !v.toArray().isEmpty()) {
        const QJsonArray arr = v.toArray();
        for (int i = 0; i < arr.size(); i++)
            flattenInto(arr[i],
                        path + QStringLiteral("[%1]").arg(i), lines);
    } else {
        lines.append(path + QStringLiteral(" = ") + jsonScalar(v));
    }
}

// JSON object/array -> "path.to.leaf = value" lines (array
// indexes as [n]); a quick way to read or grep a payload.
inline EditResult flattenJson(const QString& text, int selStart,
                              int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(in.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || doc.isNull()) {
        r.ok = false;
        r.error = d::lineColError(
            in, int(err.offset),
            QStringLiteral("invalid JSON: ") + err.errorString());
        return r;
    }
    if ((doc.isObject() && doc.object().isEmpty())
        || (doc.isArray() && doc.array().isEmpty())) {
        r.ok = false;
        r.error = QStringLiteral("nothing to flatten — empty JSON");
        return r;
    }
    QStringList lines;
    flattenInto(doc.isObject() ? QJsonValue(doc.object())
                               : QJsonValue(doc.array()),
                QString(), lines);
    r.affected = int(lines.size());
    r.lineCount = int(lines.size());
    return d::finish(r, text, lines.join(QLatin1Char('\n')));
}

// One JSON value per line (NDJSON/JSON Lines) -> a pretty
// JSON array. An invalid line is refused by number.
inline EditResult ndjsonToArray(const QString& text, int selStart,
                                int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    QJsonArray arr;
    const QStringList lines = in.split(QLatin1Char('\n'));
    for (int i = 0; i < lines.size(); i++) {
        const QString line = lines[i].trimmed();
        if (line.isEmpty()) continue;
        // Wrap so scalar values (123, "x", true) parse too —
        // QJsonDocument alone only accepts object/array roots.
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(
            (QLatin1Char('[') + line + QLatin1Char(']')).toUtf8(), &err);
        if (err.error != QJsonParseError::NoError || !doc.isArray()
            || doc.array().size() != 1) {
            r.ok = false;
            r.error = QStringLiteral("line %1 is not valid JSON")
                          .arg(i + 1);
            return r;
        }
        arr.append(doc.array().first());
    }
    if (arr.isEmpty()) {
        r.ok = false;
        r.error = QStringLiteral("no JSON lines found");
        return r;
    }
    QString out = QString::fromUtf8(
        QJsonDocument(arr).toJson(QJsonDocument::Indented));
    if (out.endsWith(QLatin1Char('\n'))) out.chop(1);
    r.affected = int(arr.size());
    return d::finish(r, text, out);
}

// JSON array -> one compact JSON value per line (NDJSON).
inline EditResult arrayToNdjson(const QString& text, int selStart,
                                int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(in.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || doc.isNull()) {
        r.ok = false;
        r.error = d::lineColError(
            in, int(err.offset),
            QStringLiteral("invalid JSON: ") + err.errorString());
        return r;
    }
    if (!doc.isArray()) {
        r.ok = false;
        r.error = QStringLiteral(
            "not a JSON array — nothing to split into lines");
        return r;
    }
    if (doc.array().isEmpty()) {
        r.ok = false;
        r.error = QStringLiteral("the array is empty");
        return r;
    }
    QStringList lines;
    for (const QJsonValue& v : doc.array()) {
        // Wrap in an array so scalars serialise too, then
        // strip the brackets back off.
        const QString wrapped = QString::fromUtf8(
            QJsonDocument(QJsonArray{v}).toJson(QJsonDocument::Compact));
        lines.append(wrapped.mid(1, wrapped.size() - 2));
    }
    r.affected = int(lines.size());
    r.lineCount = int(lines.size());
    return d::finish(r, text, lines.join(QLatin1Char('\n')));
}

// ---- reports ----------------------------------------------------------
// Top words as TSV ("word<TAB>count"), for pasting into a
// spreadsheet. Uses the Statistics sheet's word extraction
// (single letters and identifier-glued words excluded).
inline QString wordFrequencyReport(const QString& text, int limit) {
    QStringList lines;
    for (const textdepth::WordFreq& w :
         textdepth::wordFrequency(text, limit))
        lines.append(w.word + QLatin1Char('\t')
                     + QString::number(w.count));
    return lines.join(QLatin1Char('\n'));
}

struct Insights {
    int totalWords = 0;
    int uniqueWords = 0;
    double averageWordLength = 0;
    QString longestWord;
    double speakingMinutes = 0; // at 130 words/minute aloud
};

inline Insights textInsights(const QString& text) {
    Insights out;
    static const QRegularExpression wordRe(QStringLiteral(
        "[\\p{L}][\\p{L}\\p{M}'\\x{2019}-]*"));
    QSet<QString> seen;
    qint64 letters = 0;
    auto it = wordRe.globalMatch(text);
    while (it.hasNext()) {
        const QString word = it.next().captured();
        out.totalWords++;
        seen.insert(word.toCaseFolded());
        letters += word.size();
        if (word.size() > out.longestWord.size())
            out.longestWord = word;
    }
    out.uniqueWords = int(seen.size());
    if (out.totalWords > 0) {
        out.averageWordLength =
            double(letters) / double(out.totalWords);
        out.speakingMinutes = double(out.totalWords) / 130.0;
    }
    return out;
}

// ---- dispatch ---------------------------------------------------------
inline EditResult applyDepth4(const QString& text, int selStart,
                              int selEnd, const QString& op, int arg,
                              const QString& argText) {
    Q_UNUSED(arg);
    Q_UNUSED(argText);
    using namespace Qt::Literals::StringLiterals;
    if (op == u"join-paragraphs"_s)
        return joinParagraphs(text, selStart, selEnd);
    if (op == u"sort-paragraphs"_s)
        return sortParagraphs(text, selStart, selEnd, false);
    if (op == u"sort-paragraphs-desc"_s)
        return sortParagraphs(text, selStart, selEnd, true);
    if (op == u"move-paragraph-up"_s)
        return moveParagraph(text, selStart, false);
    if (op == u"move-paragraph-down"_s)
        return moveParagraph(text, selStart, true);
    if (op == u"quote-lines"_s)
        return quoteLines(text, selStart, selEnd);
    if (op == u"checklist-lines"_s)
        return checklistLines(text, selStart, selEnd);
    if (op == u"strip-list-markers"_s)
        return stripListMarkers(text, selStart, selEnd);
    if (op == u"trim-lines"_s)
        return trimLines(text, selStart, selEnd);
    if (op == u"dedupe-keep-last"_s)
        return dedupeKeepLast(text, selStart, selEnd);
    if (op == u"sort-key-value"_s)
        return sortKeyValueLines(text, selStart, selEnd);
    if (op == u"collapse-repeated-words"_s)
        return collapseRepeatedWords(text, selStart, selEnd);
    if (op == u"normalize-punctuation"_s)
        return normalizePunctuation(text, selStart, selEnd);
    if (op == u"smarten-quotes"_s)
        return smartenQuotes(text, selStart, selEnd);
    if (op == u"identifier-pascal"_s)
        return identifierStyle(text, selStart, selEnd, false);
    if (op == u"identifier-constant"_s)
        return identifierStyle(text, selStart, selEnd, true);
    if (op == u"reverse-words"_s)
        return reverseWords(text, selStart, selEnd);
    if (op == u"url-query-parse"_s)
        return urlQueryParse(text, selStart, selEnd);
    if (op == u"url-query-build"_s)
        return urlQueryBuild(text, selStart, selEnd);
    if (op == u"flatten-json"_s)
        return flattenJson(text, selStart, selEnd);
    if (op == u"ndjson-to-array"_s)
        return ndjsonToArray(text, selStart, selEnd);
    if (op == u"array-to-ndjson"_s)
        return arrayToNdjson(text, selStart, selEnd);
    EditResult r;
    r.ok = false;
    r.error = QStringLiteral("unknown operation");
    return r;
}

} // namespace textdepth4
