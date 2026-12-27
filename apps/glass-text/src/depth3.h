#pragma once
#include "depth2.h"
#include <QDate>
#include <QRegularExpression>
#include <algorithm>

// Depth batch 4 pure logic (Qt Core only, harness-tested like
// depth.h/depth2.h): invert/smart-title case, capitalise lines,
// numeric line sort, paragraph dedupe/numbering, bullet/semicolon
// line affixes, strip leading whitespace, trim blank edges,
// sentence splitting, accent folding, wrap at a chosen column,
// occurrence counting, number/date extraction, character-code
// report, go-to-percent, lorem paragraphs, password generation
// (caller supplies the random source) and checksum validation.
// Edit ops return textdepth::EditResult: the caller applies the
// range via replaceRange under one forced history snapshot, so
// one Undo reverts the whole op and changed=false records none.
namespace textdepth3 {

using textdepth::EditResult;
namespace d = textdepth::detail;

// ---- case ---------------------------------------------------------
inline EditResult invertCase(const QString& text, int selStart,
                             int selEnd) {
    EditResult r;
    textdepth2::wordScope(text, selStart, selEnd,
                          r.rangeStart, r.rangeEnd);
    QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    if (in.isEmpty()) {
        r.ok = false;
        r.error = QStringLiteral("no word to invert — select text first");
        return r;
    }
    for (QChar& c : in) {
        if (c.isLower()) c = c.toUpper();
        else if (c.isUpper()) c = c.toLower();
    }
    r.affected = 1;
    return d::finish(r, text, in);
}

// Smart title case: minor words stay lowercase unless first, last
// or after a colon; acronyms (NASA) and mixed-case words
// (McDonald, iPhone) are preserved as written.
inline QString smartTitle(const QString& in) {
    static const QSet<QString> minor = {
        QStringLiteral("a"), QStringLiteral("an"),
        QStringLiteral("the"), QStringLiteral("and"),
        QStringLiteral("but"), QStringLiteral("or"),
        QStringLiteral("nor"), QStringLiteral("for"),
        QStringLiteral("so"), QStringLiteral("yet"),
        QStringLiteral("at"), QStringLiteral("by"),
        QStringLiteral("in"), QStringLiteral("into"),
        QStringLiteral("of"), QStringLiteral("off"),
        QStringLiteral("on"), QStringLiteral("onto"),
        QStringLiteral("per"), QStringLiteral("to"),
        QStringLiteral("up"), QStringLiteral("via"),
        QStringLiteral("with"), QStringLiteral("as"),
        QStringLiteral("from"), QStringLiteral("over")};
    // Word spans (letters with internal apostrophes).
    // Backend batch1133: the curly apostrophe U+2019 is just as
    // word-internal as ASCII ' ("don’t" was split and came back
    // "Don’T"), and combining/spacing marks belong to the letter
    // before them ("cafe\u0301x" restarted at the x).
    struct Span { int start, end; };
    QList<Span> words;
    auto isMark = [](QChar c) {
        const QChar::Category cat = c.category();
        return cat == QChar::Mark_NonSpacing
            || cat == QChar::Mark_SpacingCombining
            || cat == QChar::Mark_Enclosing;
    };
    for (int i = 0; i < in.size();) {
        if (!in[i].isLetter()) { i++; continue; }
        int j = i;
        while (j < in.size()
               && (in[j].isLetter() || isMark(in[j])
                   || ((in[j] == QLatin1Char('\'')
                        || in[j].unicode() == 0x2019)
                       && j + 1 < in.size()
                       && in[j + 1].isLetter())))
            j++;
        words.append({i, j});
        i = j;
    }
    QString out = in;
    for (int w = 0; w < words.size(); w++) {
        const QString word =
            in.mid(words[w].start, words[w].end - words[w].start);
        const QString lower = word.toLower();
        bool allUpper = word.size() >= 2;
        bool mixed = false;
        for (int i = 0; i < word.size(); i++) {
            if (word[i].isLower()) allUpper = false;
            if (i > 0 && word[i].isUpper() && word[i - 1].isLower())
                mixed = true;
        }
        if (allUpper || mixed) continue; // NASA, McDonald: as written
        bool afterColon = false;
        for (int i = words[w].start - 1; i >= 0; i--) {
            if (in[i].isSpace()) continue;
            afterColon = in[i] == QLatin1Char(':');
            break;
        }
        const bool capitalise = w == 0 || w == words.size() - 1
            || afterColon || !minor.contains(lower);
        QString replacement = lower;
        if (capitalise && !replacement.isEmpty())
            replacement[0] = replacement[0].toUpper();
        out.replace(words[w].start, words[w].end - words[w].start,
                    replacement);
    }
    return out;
}

inline EditResult smartTitleCase(const QString& text, int selStart,
                                 int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    if (in.trimmed().isEmpty()) {
        r.ok = false;
        r.error = QStringLiteral("nothing to title-case");
        return r;
    }
    r.affected = 1;
    return d::finish(r, text, smartTitle(in));
}

// Capitalise the first letter of each touched line; the rest of
// the line is left exactly as written.
inline EditResult capitaliseLines(const QString& text, int selStart,
                                  int selEnd) {
    return textdepth2::lineOp(
        text, selStart, selEnd, [](QStringList& lines) {
            int affected = 0;
            for (QString& line : lines) {
                for (int i = 0; i < line.size(); i++) {
                    if (!line[i].isLetter()) continue;
                    if (line[i].isLower()) {
                        line[i] = line[i].toUpper();
                        affected++;
                    }
                    break;
                }
            }
            return affected;
        });
}

// ---- line ops -------------------------------------------------------
// Sort by the first number on each line (stable; lines without a
// number go last in both directions). Backend batch1018: the
// number grammar is the one people write -- optional sign,
// thousands groups ("1,000"), leading/trailing-dot fractions
// (".5", "-.5", "5.") and exponents ("1e3", "1e-2"). The old
// -?\d+(\.\d+)? read ".5" as 5, "-.5" as +5, "1,000" as 1 and
// "1e3" as 1. A comma only joins when it forms a thousands
// group, so "1, 5" / "1,25" still read as 1.
inline EditResult sortNumeric(const QString& text, int selStart,
                              int selEnd, bool descending) {
    static const QRegularExpression numberRe(QStringLiteral(
        "[-+]?(?:\\d{1,3}(?:,\\d{3})+(?!\\d)(?:\\.\\d*)?"
        "|\\d+(?:\\.\\d*)?|\\.\\d+)(?:[eE][-+]?\\d+)?"));
    return textdepth2::lineOp(
        text, selStart, selEnd, [&](QStringList& lines) {
            auto key = [](const QString& line, bool& has) {
                const auto m = numberRe.match(line);
                has = m.hasMatch();
                return has ? QString(m.captured())
                                 .remove(QLatin1Char(','))
                                 .toDouble()
                           : 0.0;
            };
            std::stable_sort(
                lines.begin(), lines.end(),
                [&](const QString& a, const QString& b) {
                    bool ha = false, hb = false;
                    const double ka = key(a, ha), kb = key(b, hb);
                    if (ha != hb) return ha; // numbered lines first
                    if (!ha) return false;
                    return descending ? ka > kb : ka < kb;
                });
            return int(lines.size());
        });
}

// Prefix every non-blank touched line (skipping lines that
// already carry it, so re-running is a no-op).
inline EditResult prefixLines(const QString& text, int selStart,
                              int selEnd, const QString& prefix) {
    if (prefix.isEmpty()) {
        EditResult r;
        r.ok = false;
        r.error = QStringLiteral("no prefix given");
        return r;
    }
    return textdepth2::lineOp(
        text, selStart, selEnd, [&](QStringList& lines) {
            int affected = 0;
            for (QString& line : lines) {
                if (line.trimmed().isEmpty()
                    || line.trimmed().startsWith(prefix.trimmed()))
                    continue;
                line = prefix + line;
                affected++;
            }
            return affected;
        });
}

// Suffix every non-blank touched line (skipping lines that
// already end with it).
inline EditResult suffixLines(const QString& text, int selStart,
                              int selEnd, const QString& suffix) {
    if (suffix.isEmpty()) {
        EditResult r;
        r.ok = false;
        r.error = QStringLiteral("no suffix given");
        return r;
    }
    return textdepth2::lineOp(
        text, selStart, selEnd, [&](QStringList& lines) {
            int affected = 0;
            for (QString& line : lines) {
                if (line.trimmed().isEmpty()
                    || line.trimmed().endsWith(suffix))
                    continue;
                line = line + suffix;
                affected++;
            }
            return affected;
        });
}

inline EditResult stripLeadingWhitespace(const QString& text,
                                         int selStart, int selEnd) {
    return textdepth2::lineOp(
        text, selStart, selEnd, [](QStringList& lines) {
            int affected = 0;
            for (QString& line : lines) {
                const int ind = textdepth2::indentOf(line);
                if (ind > 0 && !line.trimmed().isEmpty()) {
                    line = line.mid(ind);
                    affected++;
                }
            }
            return affected;
        });
}

// Drop blank lines at the start/end of the scope; interior
// blank lines are untouched.
inline EditResult trimBlankEdges(const QString& text, int selStart,
                                 int selEnd) {
    return textdepth2::lineOp(
        text, selStart, selEnd, [](QStringList& lines) {
            int affected = 0;
            while (!lines.isEmpty() && lines.first().trimmed().isEmpty()) {
                lines.removeFirst();
                affected++;
            }
            while (!lines.isEmpty() && lines.last().trimmed().isEmpty()) {
                lines.removeLast();
                affected++;
            }
            return affected;
        });
}

// ---- paragraph ops --------------------------------------------------
// Paragraphs are blank-line separated blocks. The trailing
// newline of the scope is a terminator and is preserved.
inline QStringList paragraphsOf(const QString& in, bool& trailing) {
    QString body = in;
    trailing = body.endsWith(QLatin1Char('\n'));
    if (trailing) body.chop(1);
    static const QRegularExpression blankLine(
        QStringLiteral("\\n[ \\t]*\\n(?:[ \\t]*\\n)*"));
    return body.split(blankLine);
}

inline EditResult dedupeParagraphs(const QString& text, int selStart,
                                   int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    bool trailing = false;
    const QStringList paras = paragraphsOf(in, trailing);
    r.lineCount = int(paras.size());
    QSet<QString> seen;
    QStringList kept;
    int removed = 0;
    for (const QString& para : paras) {
        // Compare trimmed text: surrounding blank space is not
        // part of the paragraph, interior spacing is.
        const QString key = para.trimmed();
        if (!key.isEmpty() && seen.contains(key)) {
            removed++;
            continue;
        }
        seen.insert(key);
        kept.append(para);
    }
    r.affected = removed;
    QString out = kept.join(QStringLiteral("\n\n"));
    if (trailing && !out.isEmpty()) out += QLatin1Char('\n');
    return d::finish(r, text, out);
}

inline EditResult numberParagraphs(const QString& text, int selStart,
                                   int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    if (in.trimmed().isEmpty()) {
        r.ok = false;
        r.error = QStringLiteral("no paragraphs to number");
        return r;
    }
    bool trailing = false;
    QStringList paras = paragraphsOf(in, trailing);
    r.lineCount = int(paras.size());
    const int width = int(QString::number(paras.size()).size());
    int affected = 0;
    for (int i = 0; i < paras.size(); i++) {
        if (paras[i].trimmed().isEmpty()) continue;
        paras[i] = QStringLiteral("%1. ").arg(i + 1, width) + paras[i];
        affected++;
    }
    r.affected = affected;
    QString out = paras.join(QStringLiteral("\n\n"));
    if (trailing) out += QLatin1Char('\n');
    return d::finish(r, text, out);
}

// Split one flattened paragraph into sentences. A terminator
// run (. ! ? …) plus closing quotes/brackets ends a sentence
// only when what follows looks like a new sentence (capital,
// digit, opening quote/bracket) or the paragraph ends — and
// never after a known abbreviation ("Mr.", "Dr.", "Fig."),
// an initial ("J. R. R. Tolkien") or a dotted abbreviation
// with short segments ("e.g.", "U.S.", "Ph.D."). Decimals
// ("3.14") never split (no space follows the dot). Known
// limits, stated in the README: a sentence starting lowercase
// is not split, and a one-letter word ending a sentence
// ("...grade A. Next") reads as an initial and merges.
inline QStringList sentencesOf(const QString& flat) {
    static const QSet<QString> abbreviations = {
        QStringLiteral("mr"), QStringLiteral("mrs"),
        QStringLiteral("ms"), QStringLiteral("dr"),
        QStringLiteral("prof"), QStringLiteral("hon"),
        QStringLiteral("rev"), QStringLiteral("sen"),
        QStringLiteral("gov"), QStringLiteral("gen"),
        QStringLiteral("col"), QStringLiteral("maj"),
        QStringLiteral("sgt"), QStringLiteral("capt"),
        QStringLiteral("lt"), QStringLiteral("sr"),
        QStringLiteral("jr"), QStringLiteral("st"),
        QStringLiteral("vs"), QStringLiteral("fig"),
        QStringLiteral("figs"), QStringLiteral("no"),
        QStringLiteral("nos"), QStringLiteral("vol"),
        QStringLiteral("pp"), QStringLiteral("ed"),
        QStringLiteral("eds"), QStringLiteral("al"),
        QStringLiteral("approx"), QStringLiteral("appt"),
        QStringLiteral("dept"), QStringLiteral("est"),
        QStringLiteral("inc"), QStringLiteral("ltd"),
        QStringLiteral("co"), QStringLiteral("corp"),
        QStringLiteral("jan"), QStringLiteral("feb"),
        QStringLiteral("mar"), QStringLiteral("apr"),
        QStringLiteral("jun"), QStringLiteral("jul"),
        QStringLiteral("aug"), QStringLiteral("sep"),
        QStringLiteral("sept"), QStringLiteral("oct"),
        QStringLiteral("nov"), QStringLiteral("dec")};
    auto isTerminator = [](QChar c) {
        return c == QLatin1Char('.') || c == QLatin1Char('!')
            || c == QLatin1Char('?') || c == QChar(0x2026);
    };
    auto isCloser = [](QChar c) {
        return c == QLatin1Char('"') || c == QLatin1Char('\'')
            || c == QChar(0x201D) || c == QChar(0x2019)
            || c == QLatin1Char(')') || c == QLatin1Char(']');
    };
    QStringList lines;
    int start = 0;
    for (int i = 0; i < flat.size(); i++) {
        if (!isTerminator(flat[i])) continue;
        int end = i;
        while (end < flat.size() && isTerminator(flat[end])) end++;
        const bool singleDot = end - i == 1
            && flat[i] == QLatin1Char('.');
        while (end < flat.size() && isCloser(flat[end])) end++;
        // What follows must look like a new sentence.
        int next = end;
        while (next < flat.size() && flat[next].isSpace()) next++;
        if (next < flat.size()) {
            const QChar c = flat[next];
            if (!(c.isUpper() || c.isDigit()
                  || c == QLatin1Char('"') || c == QChar(0x201C)
                  || c == QLatin1Char('(') || c == QLatin1Char('[')))
                continue;
            if (next == end) continue; // no gap: "word.Next" glued
        }
        if (singleDot) {
            // The token before the dot: letters and inner dots.
            int t = i;
            while (t > 0 && (flat[t - 1].isLetter()
                             || flat[t - 1] == QLatin1Char('.')))
                t--;
            const QString token = flat.mid(t, i - t);
            const QString lower = token.toLower();
            if (abbreviations.contains(lower)) continue;
            if (token.size() == 1 && token[0].isUpper())
                continue; // an initial
            if (token.contains(QLatin1Char('.'))) {
                // Dotted abbreviation when every segment is
                // short ("e.g", "U.S", "Ph.D"); a domain-like
                // token ("example.com") still ends a sentence.
                bool shortSegments = true;
                for (const QString& seg :
                     token.split(QLatin1Char('.')))
                    if (seg.isEmpty() || seg.size() > 2)
                        shortSegments = false;
                if (shortSegments) continue;
            }
        }
        const QString sentence = flat.mid(start, end - start).trimmed();
        if (!sentence.isEmpty()) lines.append(sentence);
        start = next;
        i = next - 1;
    }
    const QString rest = flat.mid(start).trimmed();
    if (!rest.isEmpty()) lines.append(rest);
    return lines;
}

// One sentence per line. Paragraph breaks are kept;
// abbreviations and initials no longer split (see sentencesOf
// for the exact rules and their limits).
inline EditResult splitSentences(const QString& text, int selStart,
                                 int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    if (in.trimmed().isEmpty()) {
        r.ok = false;
        r.error = QStringLiteral("no sentences to split");
        return r;
    }
    bool trailing = false;
    const QStringList paras = paragraphsOf(in, trailing);
    QStringList outParas;
    int sentences = 0;
    for (const QString& para : paras) {
        const QString flat =
            QString(para).replace(QLatin1Char('\n'), QLatin1Char(' '))
                .simplified();
        const QStringList lines = sentencesOf(flat);
        sentences += int(lines.size());
        outParas.append(lines.join(QLatin1Char('\n')));
    }
    r.lineCount = sentences;
    r.affected = sentences;
    QString out = outParas.join(QStringLiteral("\n\n"));
    if (trailing) out += QLatin1Char('\n');
    return d::finish(r, text, out);
}

// Fold accents to ASCII, preserving case and spacing (unlike
// Slugify): é→e, ß→ss, æ→ae, ø→o, ł→l, þ→th, đ→d.
inline EditResult foldAccents(const QString& text, int selStart,
                              int selEnd) {
    EditResult r;
    d::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    static const QHash<QChar, QString> special = {
        {QChar(0x00DF), QStringLiteral("ss")},  // ß
        {QChar(0x1E9E), QStringLiteral("SS")},  // ẞ
        {QChar(0x00E6), QStringLiteral("ae")},  // æ
        {QChar(0x00C6), QStringLiteral("AE")},  // Æ
        {QChar(0x0153), QStringLiteral("oe")},  // œ
        {QChar(0x0152), QStringLiteral("OE")},  // Œ
        {QChar(0x00F8), QStringLiteral("o")},   // ø
        {QChar(0x00D8), QStringLiteral("O")},   // Ø
        {QChar(0x0111), QStringLiteral("d")},   // đ
        {QChar(0x0110), QStringLiteral("D")},   // Đ
        {QChar(0x0142), QStringLiteral("l")},   // ł
        {QChar(0x0141), QStringLiteral("L")},   // Ł
        {QChar(0x00FE), QStringLiteral("th")},  // þ
        {QChar(0x00DE), QStringLiteral("Th")},  // Þ
        {QChar(0x00F0), QStringLiteral("d")},   // ð
        {QChar(0x00D0), QStringLiteral("D")}};  // Ð
    // batch663: fold per character, Latin only. Decomposing
    // the whole string (KD) and dropping every non-spacing
    // mark also rewrote other scripts: a Hangul syllable
    // split into jamo, and Thai/Hindi combining marks --
    // letters, not accents -- were deleted, changing the
    // words. Non-Latin characters now pass through byte-
    // exact; a combining mark is dropped only when it
    // follows a Latin letter (decomposed é, Vietnamese
    // stacked marks).
    auto isLatin = [](ushort u) {
        return u < 0x0250                    // ASCII..Latin Ext-B
            || (u >= 0x1E00 && u <= 0x1EFF)  // Latin Ext Additional
            || (u >= 0x2C60 && u <= 0x2C7F)  // Latin Ext-C
            || (u >= 0xA720 && u <= 0xA7FF)  // Latin Ext-D
            || (u >= 0xAB30 && u <= 0xAB6F)  // Latin Ext-E
            || (u >= 0xFF21 && u <= 0xFF3A)  // fullwidth A-Z
            || (u >= 0xFF41 && u <= 0xFF5A); // fullwidth a-z
    };
    QString out;
    bool afterLatin = false;
    for (int i = 0; i < in.size(); ++i) {
        const QChar c = in[i];
        if (c.isHighSurrogate() && i + 1 < in.size()
            && in[i + 1].isLowSurrogate()) {
            out += c;
            out += in[++i];
            afterLatin = false;
            continue;
        }
        if (c.category() == QChar::Mark_NonSpacing) {
            if (!afterLatin) out += c;
            continue;
        }
        const auto it = special.constFind(c);
        if (it != special.constEnd()) {
            out += it.value();
            afterLatin = true;
        } else if (isLatin(c.unicode())) {
            const QString decomposed =
                QString(c).normalized(
                    QString::NormalizationForm_KD);
            for (const QChar d : decomposed)
                if (d.category() != QChar::Mark_NonSpacing)
                    out += d;
            afterLatin = c.isLetter();
        } else {
            out += c;
            afterLatin = false;
        }
    }
    r.affected = 1;
    return d::finish(r, text, out);
}

// Wrap/reflow at a chosen column (the Cleanup menu's 72 uses the
// same engine; this validates the width instead of guessing).
inline EditResult wrapAtColumn(const QString& text, int selStart,
                               int selEnd, int width) {
    if (width < 20 || width > 200) {
        EditResult r;
        r.ok = false;
        r.error = QStringLiteral("wrap column must be 20–200");
        return r;
    }
    return textdepth::reflowParagraph(text, selStart, selEnd,
                                      width, false);
}

// ---- counting / extraction ------------------------------------------
struct Occurrences {
    int count = 0;
    int firstOffset = -1;
};

// Non-overlapping occurrences, same rule as Find/Replace All
// ("aa" in "aaa" is 1). Case-insensitive by default, matching
// the find capsule's default.
inline Occurrences countOccurrences(const QString& text,
                                    const QString& needle,
                                    bool matchCase = false) {
    Occurrences out;
    if (needle.isEmpty() || needle.size() > text.size()) return out;
    const Qt::CaseSensitivity cs =
        matchCase ? Qt::CaseSensitive : Qt::CaseInsensitive;
    int at = 0;
    while (true) {
        const int found = int(text.indexOf(needle, at, cs));
        if (found < 0) break;
        if (out.firstOffset < 0) out.firstOffset = found;
        out.count++;
        at = found + int(needle.size());
    }
    return out;
}

inline int lineOfOffset(const QString& text, int offset) {
    return int(text.left(offset).count(QLatin1Char('\n'))) + 1;
}

// Unique numbers in document order (integers, decimals with .
// or ,, optional leading minus and trailing %). Numbers glued
// to letters (abc123, v2) are identifiers, not numbers.
inline QList<textdepth2::ExtractItem> extractNumbers(
    const QString& text) {
    QList<textdepth2::ExtractItem> out;
    QSet<QString> seen;
    static const QRegularExpression re(QStringLiteral(
        "(?<![A-Za-z0-9_])-?\\d+(?:[.,]\\d+)?%?(?![A-Za-z0-9_])"));
    auto it = re.globalMatch(text);
    while (it.hasNext()) {
        const auto m = it.next();
        if (seen.contains(m.captured())) continue;
        seen.insert(m.captured());
        out.append({QStringLiteral("number"), m.captured(),
                    int(m.capturedStart()),
                    lineOfOffset(text, int(m.capturedStart()))});
    }
    return out;
}

// Unique, calendar-valid dates in document order: ISO
// (2026-12-19), d/m/yyyy and d.m.yyyy (day first), "19 Dec
// 2026" and "Dec 19, 2026". Impossible dates (2026-02-30) are
// refused, not listed.
inline QList<textdepth2::ExtractItem> extractDates(
    const QString& text) {
    QList<textdepth2::ExtractItem> out;
    QSet<QString> seen;
    auto add = [&](const QString& label, int offset, const QDate& date) {
        if (!date.isValid() || seen.contains(label)) return;
        seen.insert(label);
        out.append({QStringLiteral("date"), label, offset,
                    lineOfOffset(text, offset)});
    };
    static const QRegularExpression isoRe(QStringLiteral(
        "\\b(\\d{4})-(\\d{2})-(\\d{2})\\b"));
    auto iit = isoRe.globalMatch(text);
    while (iit.hasNext()) {
        const auto m = iit.next();
        add(m.captured(), int(m.capturedStart()),
            QDate(m.captured(1).toInt(), m.captured(2).toInt(),
                  m.captured(3).toInt()));
    }
    static const QRegularExpression dmyRe(QStringLiteral(
        "\\b(\\d{1,2})[/.](\\d{1,2})[/.](\\d{4})\\b"));
    auto dit = dmyRe.globalMatch(text);
    while (dit.hasNext()) {
        const auto m = dit.next();
        add(m.captured(), int(m.capturedStart()),
            QDate(m.captured(3).toInt(), m.captured(2).toInt(),
                  m.captured(1).toInt()));
    }
    static const QStringList monthNames = {
        QStringLiteral("jan"), QStringLiteral("feb"),
        QStringLiteral("mar"), QStringLiteral("apr"),
        QStringLiteral("may"), QStringLiteral("jun"),
        QStringLiteral("jul"), QStringLiteral("aug"),
        QStringLiteral("sep"), QStringLiteral("oct"),
        QStringLiteral("nov"), QStringLiteral("dec")};
    auto monthOf = [&](const QString& name) {
        return int(monthNames.indexOf(name.left(3).toLower())) + 1;
    };
    static const QRegularExpression dMonRe(QStringLiteral(
        "\\b(\\d{1,2})\\s+([A-Za-z]{3,9})\\s+(\\d{4})\\b"));
    auto mit = dMonRe.globalMatch(text);
    while (mit.hasNext()) {
        const auto m = mit.next();
        const int month = monthOf(m.captured(2));
        if (month > 0)
            add(m.captured(), int(m.capturedStart()),
                QDate(m.captured(3).toInt(), month,
                      m.captured(1).toInt()));
    }
    static const QRegularExpression monDRe(QStringLiteral(
        "\\b([A-Za-z]{3,9})\\s+(\\d{1,2}),\\s+(\\d{4})\\b"));
    auto nit = monDRe.globalMatch(text);
    while (nit.hasNext()) {
        const auto m = nit.next();
        const int month = monthOf(m.captured(1));
        if (month > 0)
            add(m.captured(), int(m.capturedStart()),
                QDate(m.captured(3).toInt(), month,
                      m.captured(2).toInt()));
    }
    std::sort(out.begin(), out.end(),
              [](const textdepth2::ExtractItem& a,
                 const textdepth2::ExtractItem& b) {
                  return a.offset < b.offset;
              });
    return out;
}

// Character-code report: one line per code point (surrogate
// pairs count once), "é  U+00E9  233". Capped so a whole
// document selection cannot flood the clipboard; the caller
// reports truncation honestly.
struct CharCodes {
    QString report;
    int count = 0;      // code points in the input
    bool truncated = false;
};

inline CharCodes charCodes(const QString& in, int limit = 256) {
    CharCodes out;
    const QList<uint> points = in.toUcs4();
    out.count = int(points.size());
    const int shown = std::min(out.count, std::max(0, limit));
    out.truncated = shown < out.count;
    QStringList lines;
    for (int i = 0; i < shown; i++) {
        const uint cp = points[i];
        QString glyph;
        if (cp == U'\n') glyph = QStringLiteral("\\n");
        else if (cp == U'\t') glyph = QStringLiteral("\\t");
        else if (cp == U'\r') glyph = QStringLiteral("\\r");
        else if (cp == U' ') glyph = QStringLiteral("space");
        else if (cp < 0x20 || cp == 0x7F)
            glyph = QStringLiteral("control");
        else { const char32_t c32 = char32_t(cp);
            glyph = QString::fromUcs4(&c32, 1); }
        // Glyph keeps its own case; only the hex is uppercase.
        lines.append(QStringLiteral("%1  U+%2  %3")
                         .arg(glyph)
                         .arg(QStringLiteral("%1")
                                  .arg(uint(cp), 4, 16,
                                       QLatin1Char('0'))
                                  .toUpper())
                         .arg(uint(cp)));
    }
    out.report = lines.join(QLatin1Char('\n'));
    return out;
}

// Offset of the line start at pct% through the document
// (0 = start, 100 = end). Percent is clamped, not refused.
inline int offsetForPercent(const QString& text, int pct) {
    pct = std::clamp(pct, 0, 100);
    if (text.isEmpty() || pct == 0) return 0;
    if (pct == 100) return int(text.size());
    const int at = int(qint64(text.size()) * pct / 100);
    const int lineStart =
        int(text.lastIndexOf(QLatin1Char('\n'), at - 1)) + 1;
    return lineStart;
}

// ---- inserts ----------------------------------------------------------
// N lorem paragraphs (1–10), varied, blank-line separated.
inline QString loremParagraphs(int count) {
    static const QStringList paras = {
        QStringLiteral(
            "Lorem ipsum dolor sit amet, consectetur adipiscing "
            "elit. Sed do eiusmod tempor incididunt ut labore et "
            "dolore magna aliqua."),
        QStringLiteral(
            "Ut enim ad minim veniam, quis nostrud exercitation "
            "ullamco laboris nisi ut aliquip ex ea commodo "
            "consequat."),
        QStringLiteral(
            "Duis aute irure dolor in reprehenderit in voluptate "
            "velit esse cillum dolore eu fugiat nulla pariatur."),
        QStringLiteral(
            "Excepteur sint occaecat cupidatat non proident, sunt "
            "in culpa qui officia deserunt mollit anim id est "
            "laborum."),
        QStringLiteral(
            "Sed ut perspiciatis unde omnis iste natus error sit "
            "voluptatem accusantium doloremque laudantium, totam "
            "rem aperiam.")};
    count = std::clamp(count, 1, 10);
    QStringList out;
    for (int i = 0; i < count; i++)
        out.append(paras[i % paras.size()]);
    return out.join(QStringLiteral("\n\n"));
}

// Password of `length` (8–128, else "") containing at least one
// lowercase, uppercase, digit and symbol. `pick(n)` must return
// a uniformly random value in [0, n) — the backend passes the
// system CSPRNG; tests pass a seeded generator. Ambiguous
// characters (0/O, 1/l/I) are excluded.
template <typename Pick>
inline QString generatePassword(int length, Pick&& pick) {
    if (length < 8 || length > 128) return QString();
    static const QString lower = QStringLiteral("abcdefghjkmnpqrstuvwxyz");
    static const QString upper = QStringLiteral("ABCDEFGHJKMNPQRSTUVWXYZ");
    static const QString digits = QStringLiteral("23456789");
    static const QString symbols = QStringLiteral("!@#$%^&*()-_=+");
    const QString all = lower + upper + digits + symbols;
    for (int attempt = 0; attempt < 200; attempt++) {
        QString out;
        for (int i = 0; i < length; i++)
            out += all[pick(int(all.size()))];
        auto hasAny = [&](const QString& set) {
            for (QChar c : out)
                if (set.contains(c)) return true;
            return false;
        };
        if (hasAny(lower) && hasAny(upper) && hasAny(digits)
            && hasAny(symbols))
            return out;
    }
    return QString(); // a broken random source: refuse, don't weaken
}

// Checksum hex for md5/sha1/sha256; "" for anything else (the
// caller reports it instead of silently hashing with SHA-256).
inline QString checksumHex(const QString& text,
                           const QString& algorithm) {
    if (algorithm != QStringLiteral("md5")
        && algorithm != QStringLiteral("sha1")
        && algorithm != QStringLiteral("sha256"))
        return QString();
    return textdepth::hashHex(text, algorithm);
}

// ---- dispatch ---------------------------------------------------------
inline EditResult applyDepth3(const QString& text, int selStart,
                              int selEnd, const QString& op, int arg,
                              const QString& argText) {
    using namespace Qt::Literals::StringLiterals;
    if (op == u"invert-case"_s)
        return invertCase(text, selStart, selEnd);
    if (op == u"smart-title"_s)
        return smartTitleCase(text, selStart, selEnd);
    if (op == u"capitalise-lines"_s)
        return capitaliseLines(text, selStart, selEnd);
    if (op == u"sort-numeric"_s)
        return sortNumeric(text, selStart, selEnd, false);
    if (op == u"sort-numeric-desc"_s)
        return sortNumeric(text, selStart, selEnd, true);
    if (op == u"dedupe-paragraphs"_s)
        return dedupeParagraphs(text, selStart, selEnd);
    if (op == u"number-paragraphs"_s)
        return numberParagraphs(text, selStart, selEnd);
    if (op == u"prefix-lines"_s)
        return prefixLines(text, selStart, selEnd, argText);
    if (op == u"suffix-lines"_s)
        return suffixLines(text, selStart, selEnd, argText);
    if (op == u"strip-leading"_s)
        return stripLeadingWhitespace(text, selStart, selEnd);
    if (op == u"trim-blank-edges"_s)
        return trimBlankEdges(text, selStart, selEnd);
    if (op == u"split-sentences"_s)
        return splitSentences(text, selStart, selEnd);
    if (op == u"fold-accents"_s)
        return foldAccents(text, selStart, selEnd);
    if (op == u"wrap-column"_s)
        return wrapAtColumn(text, selStart, selEnd, arg);
    EditResult r;
    r.ok = false;
    r.error = QStringLiteral("unknown operation");
    return r;
}

} // namespace textdepth3
