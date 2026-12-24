#pragma once
#include <QByteArray>
#include <QCryptographicHash>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QList>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QStringDecoder>
#include <QStringList>
#include <QUrl>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <algorithm>
#include <cmath>

// Depth-batch pure logic: bookmarks, symbol outline, line diff,
// JSON/XML formatting, Base64/URL codecs, number increment,
// paragraph reflow, sort variants, hashing, session snapshots
// and spell-check word extraction. Pure header (Qt Core only)
// so the harness tests it without the editor surface, like
// transform.h / linesort.h. Edit results carry the exact range
// to replace plus the selection afterwards, so the caller edits
// via replaceRange under one forced history snapshot — one Undo
// reverts the whole operation; `changed` false records nothing.
namespace textdepth {

struct EditResult {
    bool ok = true;
    bool changed = false;
    QString error;
    int lineCount = 0;
    int affected = 0;
    int rangeStart = 0;
    int rangeEnd = 0;
    QString replacement;
    int selectionStart = 0;
    int selectionEnd = 0;
};

namespace detail {
inline void clampSel(const QString& text, int& start, int& end) {
    const int size = int(text.size());
    start = std::clamp(start, 0, size);
    end = std::clamp(end, 0, size);
    if (end < start) std::swap(start, end);
}
// Expand [start,end) to whole lines (same rule as Sort/Move:
// a selection ending at a line start does not pull that line in).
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
// Scope for whole-value ops (JSON/XML/codecs): the selection, or
// the whole document when nothing is selected.
inline void valueScope(const QString& text, int start, int end,
                       int& scopeStart, int& scopeEnd) {
    clampSel(text, start, end);
    if (end > start) { scopeStart = start; scopeEnd = end; }
    else { scopeStart = 0; scopeEnd = int(text.size()); }
}
inline EditResult finish(EditResult r, const QString& text,
                         const QString& replacement) {
    r.replacement = replacement;
    r.changed = replacement
        != text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    r.selectionStart = r.rangeStart;
    r.selectionEnd = r.rangeStart + int(replacement.size());
    return r;
}
inline QString lineColError(const QString& text, int offset,
                            const QString& message) {
    offset = std::clamp(offset, 0, int(text.size()));
    const QString before = text.left(offset);
    const int line = int(before.count(QLatin1Char('\n'))) + 1;
    const int col = offset - int(before.lastIndexOf(QLatin1Char('\n')));
    return QStringLiteral("%1 (line %2, column %3)")
        .arg(message).arg(line).arg(col);
}
} // namespace detail

// ---- JSON / XML -------------------------------------------------
inline EditResult formatJson(const QString& text, int selStart,
                             int selEnd, bool minify) {
    EditResult r;
    detail::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    QJsonParseError err;
    const QJsonDocument doc =
        QJsonDocument::fromJson(in.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || doc.isNull()) {
        r.ok = false;
        r.error = detail::lineColError(
            in, int(err.offset),
            QStringLiteral("invalid JSON: ") + err.errorString());
        return r;
    }
    QString out = QString::fromUtf8(doc.toJson(
        minify ? QJsonDocument::Compact : QJsonDocument::Indented));
    if (!minify && out.endsWith(QLatin1Char('\n'))) out.chop(1);
    r.affected = 1;
    return detail::finish(r, text, out);
}

inline EditResult formatXml(const QString& text, int selStart,
                            int selEnd) {
    EditResult r;
    detail::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    QXmlStreamReader reader(in);
    QString out;
    QXmlStreamWriter writer(&out);
    writer.setAutoFormatting(true);
    writer.setAutoFormattingIndent(2);
    bool sawElement = false;
    while (!reader.atEnd()) {
        const auto token = reader.readNext();
        switch (token) {
        case QXmlStreamReader::StartDocument:
            // Only re-emit a declaration the source actually had;
            // an invented version="" is invalid XML.
            if (!reader.documentVersion().isEmpty())
                writer.writeStartDocument(
                    reader.documentVersion().toString(),
                    reader.isStandaloneDocument());
            break;
        case QXmlStreamReader::EndDocument:
            writer.writeEndDocument();
            break;
        case QXmlStreamReader::StartElement:
            sawElement = true;
            writer.writeStartElement(reader.namespaceUri().toString(),
                                     reader.name().toString());
            for (const auto& ns : reader.namespaceDeclarations())
                writer.writeNamespace(ns.namespaceUri().toString(),
                                      ns.prefix().toString());
            for (const auto& attr : reader.attributes())
                writer.writeAttribute(attr.namespaceUri().toString(),
                                      attr.name().toString(),
                                      attr.value().toString());
            break;
        case QXmlStreamReader::EndElement:
            writer.writeEndElement();
            break;
        case QXmlStreamReader::Characters:
            // Indentation whitespace between elements is the
            // formatter's to regenerate; real text is kept.
            if (!reader.isWhitespace() || reader.isCDATA())
                writer.writeCharacters(reader.text().toString());
            break;
        case QXmlStreamReader::Comment:
            writer.writeComment(reader.text().toString());
            break;
        case QXmlStreamReader::ProcessingInstruction:
            writer.writeProcessingInstruction(
                reader.processingInstructionTarget().toString(),
                reader.processingInstructionData().toString());
            break;
        case QXmlStreamReader::DTD:
            writer.writeDTD(reader.text().toString());
            break;
        default:
            break;
        }
    }
    if (reader.hasError()) {
        r.ok = false;
        r.error = QStringLiteral("invalid XML: %1 (line %2, column %3)")
                      .arg(reader.errorString())
                      .arg(reader.lineNumber())
                      .arg(reader.columnNumber());
        return r;
    }
    if (!sawElement) {
        r.ok = false;
        r.error = QStringLiteral("no XML element found");
        return r;
    }
    if (out.endsWith(QLatin1Char('\n'))) out.chop(1);
    r.affected = 1;
    return detail::finish(r, text, out);
}

// ---- Base64 / URL codecs ----------------------------------------
inline EditResult codec(const QString& text, int selStart, int selEnd,
                        const QString& op) {
    EditResult r;
    detail::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    QString out;
    if (op == QStringLiteral("base64-encode")) {
        out = QString::fromLatin1(in.toUtf8().toBase64());
    } else if (op == QStringLiteral("base64-decode")) {
        const QByteArray cleaned =
            in.simplified().remove(QLatin1Char(' ')).toLatin1();
        const auto decoded = QByteArray::fromBase64Encoding(
            cleaned, QByteArray::AbortOnBase64DecodingErrors);
        if (!decoded) {
            r.ok = false;
            r.error = QStringLiteral("not valid Base64");
            return r;
        }
        QStringDecoder dec(QStringDecoder::Utf8);
        out = dec.decode(decoded.decoded);
        if (dec.hasError() || out.contains(QChar('\0'))) {
            r.ok = false;
            r.error = QStringLiteral(
                "Base64 decodes to non-text bytes — refusing");
            return r;
        }
    } else if (op == QStringLiteral("url-encode")) {
        out = QString::fromLatin1(QUrl::toPercentEncoding(in));
    } else if (op == QStringLiteral("url-decode")) {
        auto isHex = [](QChar c) {
            return c.isDigit()
                || (c >= QLatin1Char('a') && c <= QLatin1Char('f'))
                || (c >= QLatin1Char('A') && c <= QLatin1Char('F'));
        };
        for (int i = 0; i < in.size(); ++i)
            if (in.at(i) == QLatin1Char('%')
                && (i + 2 >= in.size() || !isHex(in.at(i + 1))
                    || !isHex(in.at(i + 2)))) {
                r.ok = false;
                r.error = QStringLiteral("bad % escape at column %1")
                              .arg(i + 1);
                return r;
            }
        const QByteArray bytes =
            QUrl::fromPercentEncoding(in.toUtf8()).toUtf8();
        QStringDecoder dec(QStringDecoder::Utf8);
        out = dec.decode(bytes);
        if (dec.hasError()) {
            r.ok = false;
            r.error = QStringLiteral(
                "percent-encoding is not valid UTF-8 — refusing");
            return r;
        }
    } else {
        r.ok = false;
        r.error = QStringLiteral("unknown codec");
        return r;
    }
    r.affected = 1;
    return detail::finish(r, text, out);
}

// ---- Increment / decrement number -------------------------------
// Selection when it is exactly a number, else the number token
// touching the cursor (decimal, float, or 0x hex). Zero padding
// and decimal places are preserved (007 -> 008, 1.50 -> 2.50).
inline EditResult bumpNumber(const QString& text, int selStart,
                             int selEnd, int step) {
    EditResult r;
    detail::clampSel(text, selStart, selEnd);
    static const QRegularExpression numberRe(QStringLiteral(
        "-?(?:0[xX][0-9a-fA-F]+|\\d+(?:\\.\\d+)?)"));
    int start = -1, length = 0;
    QString token;
    if (selEnd > selStart) {
        const QString sel = text.mid(selStart, selEnd - selStart);
        const auto m = numberRe.match(sel.trimmed());
        if (m.hasMatch() && m.capturedLength() == sel.trimmed().size()) {
            start = selStart + int(sel.indexOf(sel.trimmed()));
            token = sel.trimmed();
            length = int(token.size());
        }
    }
    if (start < 0) {
        auto it = numberRe.globalMatch(text);
        while (it.hasNext()) {
            const auto m = it.next();
            const int s = int(m.capturedStart());
            const int e = s + int(m.capturedLength());
            if (selStart >= s && selStart <= e) {
                start = s; length = e - s; token = m.captured();
                break;
            }
            if (s > selStart) break;
        }
    }
    if (start < 0) {
        r.ok = false;
        r.error = QStringLiteral("no number at the cursor");
        return r;
    }
    // A '-' glued to a preceding digit/letter is a range or a
    // hyphenated word (3-5, utf-8), not a sign.
    if (token.startsWith(QLatin1Char('-')) && start > 0
        && (text.at(start - 1).isLetterOrNumber()
            || text.at(start - 1) == QLatin1Char('_'))) {
        token = token.mid(1);
        ++start;
        --length;
    }
    QString out;
    if (token.contains(QStringLiteral("0x"), Qt::CaseInsensitive)) {
        const bool negative = token.startsWith(QLatin1Char('-'));
        const QString digits = token.mid(negative ? 3 : 2);
        bool ok = false;
        const qlonglong value = digits.toLongLong(&ok, 16);
        if (!ok) { r.ok = false; r.error = QStringLiteral("number too large"); return r; }
        qlonglong next = (negative ? -value : value) + step;
        const bool nextNeg = next < 0;
        QString hex = QString::number(nextNeg ? -next : next, 16);
        const bool upper = digits != digits.toLower();
        if (upper) hex = hex.toUpper();
        if (digits.size() > 1 && digits.startsWith(QLatin1Char('0')))
            hex = hex.rightJustified(digits.size(), QLatin1Char('0'));
        out = (nextNeg ? QStringLiteral("-") : QString())
            + QStringLiteral("0x") + hex;
    } else if (token.contains(QLatin1Char('.'))) {
        const int decimals =
            int(token.size()) - int(token.indexOf(QLatin1Char('.'))) - 1;
        const double next = token.toDouble() + step;
        out = QString::number(next, 'f', decimals);
    } else {
        bool ok = false;
        const qlonglong value = token.toLongLong(&ok);
        if (!ok) { r.ok = false; r.error = QStringLiteral("number too large"); return r; }
        const qlonglong next = value + step;
        const QString digits = token.startsWith(QLatin1Char('-'))
            ? token.mid(1) : token;
        QString body = QString::number(next < 0 ? -next : next);
        if (digits.size() > 1 && digits.startsWith(QLatin1Char('0')))
            body = body.rightJustified(digits.size(), QLatin1Char('0'));
        out = (next < 0 ? QStringLiteral("-") : QString()) + body;
    }
    r.rangeStart = start;
    r.rangeEnd = start + length;
    r.affected = 1;
    return detail::finish(r, text, out);
}

// ---- Paragraph reflow -------------------------------------------
namespace detail {
inline bool isListItem(const QString& line) {
    static const QRegularExpression re(
        QStringLiteral("^\\s*(?:[-*+]|\\d+[.)])\\s+"));
    return re.match(line).hasMatch();
}
// Paragraph bounds around a cursor when nothing is selected:
// blank-line-delimited block containing the cursor line.
inline void paragraphBlock(const QString& text, int cursor,
                           int& blockStart, int& lineEnd,
                           int& blockEnd) {
    const QStringList lines = text.split(QLatin1Char('\n'));
    int pos = 0, cur = 0;
    for (int i = 0; i < lines.size(); ++i) {
        if (cursor <= pos + int(lines.at(i).size())) { cur = i; break; }
        pos += int(lines.at(i).size()) + 1;
        cur = i;
    }
    int first = cur, last = cur;
    while (first > 0 && !lines.at(first - 1).trimmed().isEmpty()) --first;
    while (last + 1 < lines.size()
           && !lines.at(last + 1).trimmed().isEmpty()) ++last;
    blockStart = 0;
    for (int i = 0; i < first; ++i)
        blockStart += int(lines.at(i).size()) + 1;
    lineEnd = blockStart;
    for (int i = first; i <= last; ++i) {
        lineEnd += int(lines.at(i).size());
        if (i < last) ++lineEnd;
    }
    blockEnd = lineEnd < int(text.size()) ? lineEnd + 1 : lineEnd;
}
inline QString reflow(const QString& block, int width, bool unwrap) {
    const QStringList lines = block.split(QLatin1Char('\n'));
    QStringList out;
    QStringList para; // lines of the current paragraph/list item
    auto flush = [&]() {
        if (para.isEmpty()) return;
        const QString joined = para.join(QLatin1Char(' ')).simplified();
        // Keep the first line's indent as hanging indent.
        QString indent;
        for (QChar c : para.first())
            if (c == QLatin1Char(' ') || c == QLatin1Char('\t'))
                indent += c;
            else break;
        const QString body = joined.trimmed();
        if (unwrap || width <= 0) {
            out.append(indent + body);
        } else {
            QString line = indent;
            for (const QString& word :
                 body.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
                if (line.trimmed().isEmpty()) line += word;
                else if (int(line.size()) + 1 + int(word.size()) <= width)
                    line += QLatin1Char(' ') + word;
                else { out.append(line); line = indent + word; }
            }
            out.append(line);
        }
        para.clear();
    };
    for (const QString& line : lines) {
        if (line.trimmed().isEmpty()) { flush(); out.append(QString()); }
        else if (isListItem(line)) { flush(); para.append(line); }
        else para.append(line);
    }
    flush();
    return out.join(QLatin1Char('\n'));
}
} // namespace detail

inline EditResult reflowParagraph(const QString& text, int selStart,
                                  int selEnd, int width, bool unwrap) {
    EditResult r;
    detail::clampSel(text, selStart, selEnd);
    int blockStart, lineEnd, blockEnd;
    if (selEnd > selStart)
        detail::lineBlock(text, selStart, selEnd,
                          blockStart, lineEnd, blockEnd);
    else
        detail::paragraphBlock(text, selStart,
                               blockStart, lineEnd, blockEnd);
    r.rangeStart = blockStart;
    r.rangeEnd = blockEnd;
    const bool trailing = blockEnd > lineEnd;
    const QString block = text.mid(blockStart, lineEnd - blockStart);
    r.lineCount = int(block.split(QLatin1Char('\n')).size());
    QString out = detail::reflow(block, width, unwrap);
    if (trailing) out += QLatin1Char('\n');
    r.affected = r.lineCount;
    return detail::finish(r, text, out);
}

// ---- Sort variants ----------------------------------------------
inline EditResult sortVariant(const QString& text, int selStart,
                              int selEnd, const QString& op) {
    EditResult r;
    detail::clampSel(text, selStart, selEnd);
    int start = selStart, end = selEnd;
    if (end == start) { start = 0; end = int(text.size()); }
    int blockStart, lineEnd, blockEnd;
    detail::lineBlock(text, start, end, blockStart, lineEnd, blockEnd);
    r.rangeStart = blockStart;
    r.rangeEnd = blockEnd;
    const bool trailing = blockEnd > lineEnd;
    QStringList lines =
        text.mid(blockStart, lineEnd - blockStart)
            .split(QLatin1Char('\n'));
    r.lineCount = int(lines.size());
    if (op == QStringLiteral("sort-unique")) {
        std::stable_sort(lines.begin(), lines.end(),
                         [](const QString& a, const QString& b) {
                             return a.toCaseFolded() < b.toCaseFolded();
                         });
        QStringList unique;
        QSet<QString> seen;
        for (const QString& line : lines) {
            const QString key = line.toCaseFolded();
            if (!seen.contains(key)) { seen.insert(key); unique.append(line); }
        }
        r.affected = int(lines.size()) - int(unique.size());
        lines = unique;
    } else { // sort-length: shortest first, alpha within a length
        std::stable_sort(lines.begin(), lines.end(),
                         [](const QString& a, const QString& b) {
                             if (a.size() != b.size())
                                 return a.size() < b.size();
                             return a.toCaseFolded() < b.toCaseFolded();
                         });
        r.affected = r.lineCount;
    }
    QString out = lines.join(QLatin1Char('\n'));
    if (trailing) out += QLatin1Char('\n');
    return detail::finish(r, text, out);
}

// ---- Reverse selection (by code point) --------------------------
inline EditResult reverseSelection(const QString& text, int selStart,
                                   int selEnd) {
    EditResult r;
    detail::valueScope(text, selStart, selEnd, r.rangeStart, r.rangeEnd);
    const QString in = text.mid(r.rangeStart, r.rangeEnd - r.rangeStart);
    QList<char32_t> points;
    for (int i = 0; i < in.size(); ++i) {
        const QChar c = in.at(i);
        if (c.isHighSurrogate() && i + 1 < in.size()
            && in.at(i + 1).isLowSurrogate())
            points.append(QChar::surrogateToUcs4(c, in.at(++i)));
        else
            points.append(c.unicode());
    }
    QString out;
    for (int i = int(points.size()) - 1; i >= 0; --i) {
        const char32_t cp = points.at(i);
        out += QString::fromUcs4(&cp, 1);
    }
    r.affected = 1;
    return detail::finish(r, text, out);
}

// ---- Bookmarks (1-based lines, sorted, unique) ------------------
inline QList<int> toggleBookmark(QList<int> marks, int line) {
    if (line < 1) return marks;
    if (marks.contains(line)) marks.removeAll(line);
    else { marks.append(line); std::sort(marks.begin(), marks.end()); }
    return marks;
}
// Next/previous bookmark strictly past `line`, wrapping; -1 none.
inline int nextBookmark(const QList<int>& marks, int line,
                        bool backwards) {
    if (marks.isEmpty()) return -1;
    if (!backwards) {
        for (int m : marks) if (m > line) return m;
        return marks.first();
    }
    for (int i = int(marks.size()) - 1; i >= 0; --i)
        if (marks.at(i) < line) return marks.at(i);
    return marks.last();
}
inline QList<int> pruneBookmarks(const QList<int>& marks, int totalLines) {
    QList<int> out;
    for (int m : marks)
        if (m >= 1 && m <= totalLines && !out.contains(m)) out.append(m);
    std::sort(out.begin(), out.end());
    return out;
}

// ---- Symbol outline ---------------------------------------------
struct OutlineItem {
    int level = 1;
    QString title;
    QString kind; // heading / function / class / ...
    int pos = 0;  // UTF-16 offset of the line start
    int line = 1; // 1-based
};
inline QList<OutlineItem> outline(const QString& text) {
    QList<OutlineItem> out;
    const QStringList lines = text.split(QLatin1Char('\n'));
    static const QRegularExpression atx(
        QStringLiteral("^\\s{0,3}(#{1,6})\\s+(.+?)\\s*#*\\s*$"));
    static const QRegularExpression setext(
        QStringLiteral("^(=+|-+)\\s*$"));
    static const QRegularExpression pyDef(QStringLiteral(
        "^\\s*(async\\s+def|def|class)\\s+([A-Za-z_]\\w*)"));
    static const QRegularExpression jsFn(QStringLiteral(
        "^\\s*(?:export\\s+)?(?:async\\s+)?function\\*?\\s+([A-Za-z_$][\\w$]*)"));
    static const QRegularExpression jsClass(QStringLiteral(
        "^\\s*(?:export\\s+)?(?:abstract\\s+)?class\\s+([A-Za-z_$][\\w$]*)"));
    static const QRegularExpression jsArrow(QStringLiteral(
        "^\\s*(?:export\\s+)?(?:const|let|var)\\s+([A-Za-z_$][\\w$]*)\\s*=\\s*(?:async\\s*)?(?:\\([^)]*\\)|[A-Za-z_$][\\w$]*)\\s*=>"));
    static const QRegularExpression typeDecl(QStringLiteral(
        "^\\s*(?:class|struct|enum(?:\\s+class)?|interface|trait|component)\\s+([A-Za-z_]\\w*)"));
    static const QRegularExpression rustGo(QStringLiteral(
        "^\\s*(?:pub\\s+)?(?:fn|func)\\s+(?:\\([^)]*\\)\\s*)?([A-Za-z_]\\w*)"));
    static const QRegularExpression shellFn(QStringLiteral(
        "^\\s*(?:function\\s+)?([A-Za-z_]\\w*)\\s*\\(\\s*\\)\\s*\\{"));
    // C-like definition: return type + name + (params) + {,
    // excluding control keywords and calls ending in ';'.
    static const QRegularExpression cFn(QStringLiteral(
        "^\\s*[A-Za-z_][\\w:<>,\\*& ]*?\\b([A-Za-z_]\\w*)\\s*\\([^;{}]*\\)\\s*(?:const\\s*)?\\{"));
    static const QSet<QString> notFn = {
        QStringLiteral("if"), QStringLiteral("for"),
        QStringLiteral("while"), QStringLiteral("switch"),
        QStringLiteral("return"), QStringLiteral("catch"),
        QStringLiteral("sizeof")};
    bool inFence = false;
    int pos = 0;
    for (int i = 0; i < lines.size(); ++i) {
        const QString& line = lines.at(i);
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith(QStringLiteral("```"))
            || trimmed.startsWith(QStringLiteral("~~~")))
            inFence = !inFence;
        else if (!inFence && !trimmed.isEmpty()) {
            auto add = [&](int level, const QString& title,
                           const QString& kind) {
                out.append({level, title, kind, pos, i + 1});
            };
            QRegularExpressionMatch m;
            if ((m = atx.match(line)).hasMatch())
                add(int(m.captured(1).size()), m.captured(2).trimmed(),
                    QStringLiteral("heading"));
            else if (i + 1 < lines.size()
                     && setext.match(lines.at(i + 1)).hasMatch()
                     && trimmed.size() < 80
                     && !trimmed.startsWith(QLatin1Char('#')))
                add(lines.at(i + 1).startsWith(QLatin1Char('=')) ? 1 : 2,
                    trimmed, QStringLiteral("heading"));
            else if ((m = pyDef.match(line)).hasMatch()) {
                const bool isClass =
                    m.captured(1) == QStringLiteral("class");
                add(isClass ? 1 : 2,
                    m.captured(2)
                        + (isClass ? QString() : QStringLiteral("()")),
                    isClass ? QStringLiteral("class")
                            : QStringLiteral("function"));
            }
            else if ((m = jsFn.match(line)).hasMatch()
                     || (m = jsArrow.match(line)).hasMatch()
                     || (m = rustGo.match(line)).hasMatch()
                     || (m = shellFn.match(line)).hasMatch())
                add(2, m.captured(1) + QStringLiteral("()"),
                    QStringLiteral("function"));
            else if ((m = jsClass.match(line)).hasMatch()
                     || (m = typeDecl.match(line)).hasMatch())
                add(1, m.captured(1), QStringLiteral("class"));
            else if ((m = cFn.match(line)).hasMatch()
                     && !notFn.contains(m.captured(1)))
                add(2, m.captured(1) + QStringLiteral("()"),
                    QStringLiteral("function"));
        }
        pos += int(line.size()) + 1;
        if (out.size() >= 500) break;
    }
    return out;
}

// ---- Line diff (unified, 3 lines of context) --------------------
struct DiffResult {
    int added = 0;
    int removed = 0;
    int unchanged = 0;
    bool identical = true;
    QString text; // unified diff body (no file headers)
};
inline DiffResult diffLines(const QString& oldText,
                            const QString& newText) {
    DiffResult r;
    if (oldText == newText) {
        r.unchanged = oldText.isEmpty()
            ? 0 : int(oldText.split(QLatin1Char('\n')).size());
        r.text = QStringLiteral("(identical)");
        return r;
    }
    r.identical = false;
    auto splitLines = [](const QString& t) {
        QStringList lines = t.split(QLatin1Char('\n'));
        if (!lines.isEmpty() && lines.last().isEmpty()
            && t.endsWith(QLatin1Char('\n')))
            lines.removeLast(); // final newline is a terminator
        if (t.isEmpty()) lines.clear();
        return lines;
    };
    const QStringList a = splitLines(oldText);
    const QStringList b = splitLines(newText);
    int prefix = 0;
    while (prefix < a.size() && prefix < b.size()
           && a.at(prefix) == b.at(prefix)) ++prefix;
    int suffix = 0;
    while (suffix < a.size() - prefix && suffix < b.size() - prefix
           && a.at(a.size() - 1 - suffix)
                  == b.at(b.size() - 1 - suffix)) ++suffix;
    const int aMid = int(a.size()) - prefix - suffix;
    const int bMid = int(b.size()) - prefix - suffix;
    struct Op { char kind; QString line; int aLine; int bLine; };
    QList<Op> ops;
    for (int i = 0; i < prefix; ++i)
        ops.append({' ', a.at(i), i + 1, i + 1});
    // LCS over the differing middle; beyond the cap the whole
    // middle is one replace block (still exact counts).
    const bool capped = qint64(aMid) * qint64(bMid) > 4000000;
    if (capped || aMid == 0 || bMid == 0) {
        for (int i = 0; i < aMid; ++i)
            ops.append({'-', a.at(prefix + i), prefix + i + 1, 0});
        for (int j = 0; j < bMid; ++j)
            ops.append({'+', b.at(prefix + j), 0, prefix + j + 1});
    } else {
        QList<int> dp((aMid + 1) * (bMid + 1), 0);
        auto at = [&](int i, int j) -> int& {
            return dp[i * (bMid + 1) + j];
        };
        for (int i = aMid - 1; i >= 0; --i)
            for (int j = bMid - 1; j >= 0; --j)
                at(i, j) = a.at(prefix + i) == b.at(prefix + j)
                    ? at(i + 1, j + 1) + 1
                    : std::max(at(i + 1, j), at(i, j + 1));
        int i = 0, j = 0;
        while (i < aMid && j < bMid) {
            if (a.at(prefix + i) == b.at(prefix + j)) {
                ops.append({' ', a.at(prefix + i),
                            prefix + i + 1, prefix + j + 1});
                ++i; ++j;
            } else if (at(i + 1, j) >= at(i, j + 1)) {
                ops.append({'-', a.at(prefix + i), prefix + i + 1, 0});
                ++i;
            } else {
                ops.append({'+', b.at(prefix + j), 0, prefix + j + 1});
                ++j;
            }
        }
        while (i < aMid) {
            ops.append({'-', a.at(prefix + i), prefix + i + 1, 0});
            ++i;
        }
        while (j < bMid) {
            ops.append({'+', b.at(prefix + j), 0, prefix + j + 1});
            ++j;
        }
    }
    for (int i = 0; i < suffix; ++i)
        ops.append({' ', a.at(a.size() - suffix + i),
                    int(a.size()) - suffix + i + 1,
                    int(b.size()) - suffix + i + 1});
    for (const Op& op : ops) {
        if (op.kind == '+') ++r.added;
        else if (op.kind == '-') ++r.removed;
        else ++r.unchanged;
    }
    // Group into hunks with 3 context lines.
    const int context = 3;
    QStringList out;
    int i = 0;
    while (i < ops.size()) {
        while (i < ops.size() && ops.at(i).kind == ' ') ++i;
        if (i >= ops.size()) break;
        int start = std::max(0, i - context);
        int end = i;
        int lastChange = i;
        while (end < ops.size()) {
            if (ops.at(end).kind != ' ') lastChange = end;
            if (end - lastChange > context * 2) break;
            ++end;
        }
        end = std::min(int(ops.size()), lastChange + context + 1);
        int aStart = 0, bStart = 0, aCount = 0, bCount = 0;
        for (int k = start; k < end; ++k) {
            if (ops.at(k).kind != '+') {
                if (!aStart) aStart = ops.at(k).aLine;
                ++aCount;
            }
            if (ops.at(k).kind != '-') {
                if (!bStart) bStart = ops.at(k).bLine;
                ++bCount;
            }
        }
        out.append(QStringLiteral("@@ -%1,%2 +%3,%4 @@")
                       .arg(aStart).arg(aCount).arg(bStart).arg(bCount));
        for (int k = start; k < end; ++k)
            out.append(QChar(ops.at(k).kind) + ops.at(k).line);
        i = end;
    }
    r.text = out.join(QLatin1Char('\n'));
    if (r.text.size() > 60000)
        r.text = r.text.left(60000)
            + QStringLiteral("\n… (diff truncated)");
    return r;
}

// ---- Hashing -----------------------------------------------------
inline QString hashHex(const QString& text, const QString& algorithm) {
    const auto algo = algorithm == QStringLiteral("md5")
        ? QCryptographicHash::Md5
        : algorithm == QStringLiteral("sha1")
            ? QCryptographicHash::Sha1
            : QCryptographicHash::Sha256;
    return QString::fromLatin1(
        QCryptographicHash::hash(text.toUtf8(), algo).toHex());
}

// ---- Session snapshot (open tabs + cursors) ----------------------
struct SessionEntry {
    QString path;
    int cursor = 0;
    bool current = false;
};
inline constexpr int kMaxSessionEntries = 32;
inline QByteArray encodeSession(const QList<SessionEntry>& entries) {
    QJsonArray array;
    QSet<QString> seen;
    for (const SessionEntry& e : entries) {
        if (e.path.trimmed().isEmpty() || seen.contains(e.path))
            continue;
        seen.insert(e.path);
        array.append(QJsonObject{
            {QStringLiteral("path"), e.path},
            {QStringLiteral("cursor"), std::max(0, e.cursor)},
            {QStringLiteral("current"), e.current}});
        if (array.size() >= kMaxSessionEntries) break;
    }
    return QJsonDocument(array).toJson(QJsonDocument::Compact);
}
// Security batch461: same drift rules as recovery snapshots --
// a bidi/control or oversize path spoofs the restored tab, and
// string-coerced cursor/current invent a position/focus the
// snapshot never held. Reject the entry, never rewrite it.
inline bool sessionPathSpoofing(const QString& s) {
    for (const QChar c : s) {
        const ushort u = c.unicode();
        if (u < 0x20 || (u >= 0x7F && u <= 0x9F)
            || (u >= 0x202A && u <= 0x202E)
            || (u >= 0x2066 && u <= 0x2069)
            || u == 0x200E || u == 0x200F || u == 0x061C
            || u == 0xFEFF)
            return true;
    }
    return false;
}
inline QList<SessionEntry> decodeSession(const QByteArray& bytes) {
    QList<SessionEntry> out;
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError || !doc.isArray())
        return out; // corrupt snapshot: restore nothing
    QSet<QString> seen;
    bool haveCurrent = false;
    for (const QJsonValue& v : doc.array()) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        const QJsonValue path = o.value(QStringLiteral("path"));
        const QJsonValue cursor = o.value(QStringLiteral("cursor"));
        const QJsonValue current = o.value(QStringLiteral("current"));
        if (!path.isString()
            || (!cursor.isUndefined()
                && (!cursor.isDouble()
                    || cursor.toDouble()
                           != std::floor(cursor.toDouble())
                    || cursor.toDouble() > 100000000.0))
            || (!current.isUndefined() && !current.isBool()))
            continue;
        SessionEntry e{path.toString(), cursor.toInt(),
                       current.toBool()};
        if (e.path.trimmed().isEmpty() || e.path.size() > 4096
            || sessionPathSpoofing(e.path) || seen.contains(e.path))
            continue;
        seen.insert(e.path);
        e.cursor = std::max(0, e.cursor);
        if (e.current && haveCurrent) e.current = false;
        if (e.current) haveCurrent = true;
        out.append(e);
        if (out.size() >= kMaxSessionEntries) break;
    }
    return out;
}

// ---- Spell-check word extraction ---------------------------------
struct WordUse {
    QString word;   // first-seen surface form
    int count = 0;
    int offset = 0; // first occurrence
};
// Unique alphabetic words (apostrophes kept inside), skipping
// one-letter words and anything glued to digits/underscores
// (identifiers, versions) so code does not flood the checker.
inline QList<WordUse> extractWords(const QString& text) {
    static const QRegularExpression re(QStringLiteral(
        "[\\p{L}][\\p{L}\\p{M}'\\x{2019}-]*[\\p{L}]|[\\p{L}]"));
    QHash<QString, int> index;
    QList<WordUse> out;
    auto it = re.globalMatch(text);
    while (it.hasNext()) {
        const auto m = it.next();
        const QString word = m.captured();
        const int start = int(m.capturedStart());
        const int end = start + int(word.size());
        if (word.size() < 2) continue;
        auto glued = [&](int at) {
            return at >= 0 && at < text.size()
                && (text.at(at).isDigit()
                    || text.at(at) == QLatin1Char('_'));
        };
        if (glued(start - 1) || glued(end)) continue;
        const QString key = word.toCaseFolded();
        auto found = index.constFind(key);
        if (found == index.constEnd()) {
            index.insert(key, int(out.size()));
            out.append({word, 1, start});
        } else {
            out[found.value()].count++;
        }
    }
    return out;
}

// ---- Word frequency (Statistics sheet) ---------------------------
struct WordFreq {
    QString word;
    int count = 0;
};
inline QList<WordFreq> wordFrequency(const QString& text, int limit) {
    QList<WordFreq> out;
    for (const WordUse& w : extractWords(text))
        out.append({w.word.toCaseFolded(), w.count});
    std::stable_sort(out.begin(), out.end(),
                     [](const WordFreq& a, const WordFreq& b) {
                         if (a.count != b.count) return a.count > b.count;
                         return a.word < b.word;
                     });
    if (limit > 0 && out.size() > limit) out.resize(limit);
    return out;
}

} // namespace textdepth
