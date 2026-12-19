#include "backend.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStringConverter>
#include <QStringDecoder>
#include <QStringEncoder>
TextBackend::TextBackend(QObject* parent) : QObject(parent),
    m_path(QStringLiteral("~/Documents/untitled.txt")), m_status(QStringLiteral("new document")) {}
QString TextBackend::expand(const QString& p) const {
    return p.startsWith(QStringLiteral("~/")) ? QDir::homePath() + p.mid(1) : p;
}
QString TextBackend::defaultPath() const { return QStringLiteral("~/Documents/untitled.txt"); }
QString TextBackend::formatKey(const QString& full) const {
    return QDir::cleanPath(QFileInfo(full).absoluteFilePath());
}
namespace {
// The file a save must actually write: a symlink's target (resolved
// even when the link is broken, so saving recreates the target and
// leaves the link standing), else the path itself.
QString saveTarget(const QString& full, bool& throughLink) {
    QFileInfo fi(full);
    throughLink = fi.isSymLink();
    if (!throughLink) return full;
    QString canonical = fi.canonicalFilePath();
    if (!canonical.isEmpty()) return canonical;
    QString target = fi.symLinkTarget();
    if (QFileInfo(target).isRelative())
        target = fi.absolutePath() + QLatin1Char('/') + target;
    return QDir::cleanPath(target);
}
} // namespace
QVariant TextBackend::loadFile(const QString& path) {
    QString full = expand(path.trimmed());
    if (full.isEmpty()) return QVariant(QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("no path given")}});
    auto fail = [this, &path](const QString& e) {
        m_status = e; emit changed();
        return QVariant(QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("path"), path},
                {QStringLiteral("error"), e}});
    };
    QFile f(full);
    if (!f.open(QIODevice::ReadOnly))
        return fail(QStringLiteral("could not open: ") + f.errorString());
    QByteArray bytes = f.readAll();
    if (f.error() != QFileDevice::NoError)
        return fail(QStringLiteral("read failed: ") + f.errorString());

    // Sniff the BOM: UTF-16 only with one (without it, NUL bytes are
    // indistinguishable from binary and stay refused below).
    FileFormat format;
    QStringConverter::Encoding encoding = QStringConverter::Utf8;
    int bomBytes = 0;
    auto startsWith = [&bytes](std::initializer_list<unsigned char> bom) {
        if (bytes.size() < int(bom.size())) return false;
        int i = 0;
        for (unsigned char b : bom)
            if (uchar(bytes.at(i++)) != b) return false;
        return true;
    };
    if (startsWith({0xFF, 0xFE, 0x00, 0x00})
        || startsWith({0x00, 0x00, 0xFE, 0xFF}))
        return fail(QStringLiteral("UTF-32 text is not supported — refusing to open it so it cannot be damaged by saving"));
    if (startsWith({0xFF, 0xFE})) {
        format.encoding = QStringLiteral("UTF-16LE");
        encoding = QStringConverter::Utf16LE; bomBytes = 2;
    } else if (startsWith({0xFE, 0xFF})) {
        format.encoding = QStringLiteral("UTF-16BE");
        encoding = QStringConverter::Utf16BE; bomBytes = 2;
    } else if (startsWith({0xEF, 0xBB, 0xBF})) {
        format.encoding = QStringLiteral("UTF-8 BOM");
        bomBytes = 3;
    }
    QByteArray body = bytes.mid(bomBytes);
    if (encoding != QStringConverter::Utf8 && body.size() % 2 != 0)
        return fail(QStringLiteral("truncated UTF-16 file (odd byte count) — refusing to open it so it cannot be damaged by saving"));
    // Refuse binary / undecodable: decoding with replacement
    // characters and then saving would silently destroy the bytes.
    QStringDecoder decoder(encoding);
    QString decoded = decoder.decode(body);
    if (decoded.contains(QChar('\0')) || decoder.hasError())
        return fail(QStringLiteral("not a UTF-8 or UTF-16 text file — refusing to open it so it cannot be damaged by saving"));

    // Dominant line ending wins; the editor always sees LF and save
    // re-applies the file's own ending.
    int crlf = 0, lf = 0, cr = 0;
    for (int i = 0; i < decoded.size(); ++i) {
        if (decoded.at(i) == QLatin1Char('\r')) {
            if (i + 1 < decoded.size()
                && decoded.at(i + 1) == QLatin1Char('\n')) { ++crlf; ++i; }
            else ++cr;
        } else if (decoded.at(i) == QLatin1Char('\n')) ++lf;
    }
    format.lineEnding = crlf >= lf && crlf >= cr && crlf > 0
                            ? QStringLiteral("\r\n")
                        : cr > lf ? QStringLiteral("\r")
                                  : QStringLiteral("\n");
    decoded.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    decoded.replace(QLatin1Char('\r'), QLatin1Char('\n'));

    m_formats.insert(formatKey(full), format);
    bool throughLink = false;
    m_formats.insert(formatKey(saveTarget(full, throughLink)), format);
    m_path = path; m_status = QStringLiteral("opened %1").arg(path); emit changed();
    return QVariant(QVariantMap{{QStringLiteral("ok"), true}, {QStringLiteral("path"), path},
            {QStringLiteral("text"), decoded},
            {QStringLiteral("format"), format.label()}});
}
QVariant TextBackend::saveFile(const QString& path, const QString& text) {
    QString full = expand(path.trimmed());
    if (full.isEmpty()) return QVariant(QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("no path given")}});
    auto fail = [this, &path](const QString& e) {
        m_status = QStringLiteral("could not save: ") + e; emit changed();
        return QVariant(QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("path"), path},
                {QStringLiteral("error"), e}});
    };
    bool throughLink = false;
    QString target = saveTarget(full, throughLink);
    if (!QDir().mkpath(QFileInfo(target).absolutePath()))
        return fail(QStringLiteral("could not create folder ")
                    + QFileInfo(target).absolutePath());

    // Re-apply the loaded file's encoding + line ending; a brand-new
    // path (never loaded) is plain UTF-8/LF.
    FileFormat format = m_formats.value(formatKey(full),
                                        m_formats.value(formatKey(target)));
    QString body = text;
    body.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    body.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    if (format.lineEnding != QStringLiteral("\n"))
        body.replace(QLatin1Char('\n'), format.lineEnding);
    QByteArray bytes;
    if (format.encoding == QStringLiteral("UTF-8 BOM"))
        bytes = QByteArray("\xEF\xBB\xBF", 3) + body.toUtf8();
    else if (format.encoding.startsWith(QStringLiteral("UTF-16"))) {
        const bool le = format.encoding == QStringLiteral("UTF-16LE");
        QStringEncoder encoder(le ? QStringConverter::Utf16LE
                                  : QStringConverter::Utf16BE);
        bytes = le ? QByteArray("\xFF\xFE", 2) : QByteArray("\xFE\xFF", 2);
        bytes += encoder.encode(body);
        if (encoder.hasError())
            return fail(QStringLiteral("text cannot be encoded as ")
                        + format.encoding + QStringLiteral(" — nothing written"));
    } else bytes = body.toUtf8();

    const bool existed = QFileInfo::exists(target);
    const QFileDevice::Permissions perms = QFile::permissions(target);
    QSaveFile f(target);
    if (!f.open(QIODevice::WriteOnly)) return fail(f.errorString());
    // Atomic replace must not widen or drop the file's permissions
    // (a 0600 notes file stays 0600 after every save).
    if (existed) f.setPermissions(perms);
    if (f.write(bytes) != bytes.size() || !f.commit()) {
        QString e = f.errorString();
        f.cancelWriting();
        return fail(e);
    }
    m_formats.insert(formatKey(full), format);
    m_formats.insert(formatKey(target), format);
    m_path = path; m_status = QStringLiteral("saved %1").arg(path); emit changed();
    return QVariant(QVariantMap{{QStringLiteral("ok"), true}, {QStringLiteral("path"), path},
            {QStringLiteral("format"), format.label()},
            {QStringLiteral("throughLink"), throughLink}});
}
QString TextBackend::load(const QString& path) {
    QVariantMap r = loadFile(path).toMap();
    return r.value(QStringLiteral("ok")).toBool() ? r.value(QStringLiteral("text")).toString() : QString();
}
bool TextBackend::save(const QString& path, const QString& text) {
    return saveFile(path, text).toMap().value(QStringLiteral("ok")).toBool();
}

// ---- Basic syntax tint -------------------------------------------------
#include <QColor>
#include <QRegularExpression>
#include <QSettings>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QtQuick/qquicktextdocument.h>

namespace {
class GlassHighlighter : public QSyntaxHighlighter {
public:
    QString language = QStringLiteral("plain"); // markdown | code | plain
    bool dark = true;
    explicit GlassHighlighter(QTextDocument* doc) : QSyntaxHighlighter(doc) {}
protected:
    void highlightBlock(const QString& text) override {
        auto fmt = [](const QColor& c, bool bold = false, bool italic = false) {
            QTextCharFormat f; f.setForeground(c);
            if (bold) f.setFontWeight(QFont::Bold);
            f.setFontItalic(italic); return f;
        };
        const QColor keyword = dark ? QColor("#c792ea") : QColor("#7c3aed");
        const QColor string  = dark ? QColor("#9ece6a") : QColor("#3f7d1e");
        const QColor comment = dark ? QColor(255, 255, 255, 110) : QColor(0, 0, 0, 120);
        const QColor number  = dark ? QColor("#ff9e64") : QColor("#b45309");
        const QColor heading = dark ? QColor("#7aa2f7") : QColor("#0a5cff");
        const QColor type    = dark ? QColor("#2ac3de") : QColor("#0e7490");
        const QColor warn    = dark ? QColor("#e0af68") : QColor("#92400e");
        auto apply = [this, &text](const QRegularExpression& re, const QTextCharFormat& f,
                                   int group = 0) {
            auto it = re.globalMatch(text);
            while (it.hasNext()) {
                auto m = it.next();
                if (m.capturedStart(group) >= 0)
                    setFormat(m.capturedStart(group), m.capturedLength(group), f);
            }
        };
        // Multi-line state: 1 = /* comment */, 2 = ``` fence
        int state = previousBlockState();
        if (language == QStringLiteral("markdown")
            && text.trimmed().startsWith(QStringLiteral("```"))) {
            setFormat(0, text.size(), fmt(comment));
            setCurrentBlockState(state == 2 ? 0 : 2);
            return;
        }
        if (state == 2) { setFormat(0, text.size(), fmt(string)); setCurrentBlockState(2); return; }
        if (language == QStringLiteral("code") && state == 1) {
            int end = text.indexOf(QStringLiteral("*/"));
            setFormat(0, end < 0 ? text.size() : end + 2, fmt(comment, false, true));
            setCurrentBlockState(end < 0 ? 1 : 0);
            if (end < 0) return;
        } else setCurrentBlockState(0);

        if (language == QStringLiteral("markdown")) {
            static const QRegularExpression head(R"(^\s{0,3}#{1,6}\s.*$)");
            static const QRegularExpression bold(R"(\*\*[^*]+\*\*|__[^_]+__)");
            static const QRegularExpression ital(R"((?<!\*)\*[^*\n]+\*(?!\*))");
            static const QRegularExpression code(R"(`[^`\n]+`)");
            static const QRegularExpression link(R"(\[[^\]]*\]\([^)]*\))");
            static const QRegularExpression quote(R"(^\s*>.*$)");
            static const QRegularExpression list(R"(^\s*(?:[-*+]|\d+[.)])\s)");
            apply(quote, fmt(comment, false, true));
            apply(head, fmt(heading, true));
            apply(bold, fmt(heading, true));
            apply(ital, fmt(type, false, true));
            apply(code, fmt(string));
            apply(link, fmt(heading));
            apply(list, fmt(keyword, true));
        } else if (language == QStringLiteral("code")) {
            static const QRegularExpression kw(
                R"(\b(?:import|from|export|default|function|return|if|else|for|while|do|switch|case|break|continue|class|struct|enum|namespace|public|private|protected|static|const|let|var|new|delete|this|self|def|lambda|pass|raise|try|except|finally|with|as|in|of|typeof|instanceof|void|int|double|float|bool|char|auto|template|typename|virtual|override|signal|slot|property|readonly|signal|component|pragma|async|await|yield|fn|mut|impl|match|use|pub|echo|then|fi|done|esac)\b)");
            static const QRegularExpression str(
                R"("(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|`(?:\\.|[^`\\])*`)");
            static const QRegularExpression num(R"(\b\d[\d_]*(?:\.\d+)?(?:[eE][+-]?\d+)?\b|#[0-9a-fA-F]{3,8}\b)");
            static const QRegularExpression typ(R"(\b[A-Z][A-Za-z0-9_]+\b)");
            static const QRegularExpression lineComment(R"((//|#).*$)");
            apply(kw, fmt(keyword, true));
            apply(typ, fmt(type));
            apply(num, fmt(number));
            apply(str, fmt(string));
            int blockStart = text.indexOf(QStringLiteral("/*"));
            if (blockStart >= 0 && text.indexOf(QStringLiteral("*/"), blockStart) < 0) {
                setFormat(blockStart, text.size() - blockStart, fmt(comment, false, true));
                setCurrentBlockState(1);
            }
            apply(lineComment, fmt(comment, false, true));
        } else {
            static const QRegularExpression head(R"(^\s{0,3}#{1,6}\s.*$)");
            static const QRegularExpression url(R"(https?://\S+)");
            apply(head, fmt(heading, true));
            apply(url, fmt(heading));
        }
        static const QRegularExpression todo(R"(\b(TODO|FIXME|XXX|NOTE)\b:?)");
        apply(todo, fmt(warn, true));
    }
};
QString languageFor(const QString& path) {
    QString ext = QFileInfo(path).suffix().toLower();
    if (ext == QStringLiteral("md") || ext == QStringLiteral("markdown"))
        return QStringLiteral("markdown");
    static const QStringList code = {QStringLiteral("qml"), QStringLiteral("js"),
        QStringLiteral("ts"), QStringLiteral("cpp"), QStringLiteral("cc"),
        QStringLiteral("c"), QStringLiteral("h"), QStringLiteral("hpp"),
        QStringLiteral("py"), QStringLiteral("sh"), QStringLiteral("bash"),
        QStringLiteral("json"), QStringLiteral("css"), QStringLiteral("html"),
        QStringLiteral("xml"), QStringLiteral("rs"), QStringLiteral("go"),
        QStringLiteral("java"), QStringLiteral("kt"), QStringLiteral("swift")};
    return code.contains(ext) ? QStringLiteral("code") : QStringLiteral("plain");
}
} // namespace

QString TextBackend::attachHighlighter(QObject* quickDocument,
                                       const QString& path, bool dark) {
    auto* qd = qobject_cast<QQuickTextDocument*>(quickDocument);
    if (!qd || !qd->textDocument()) return QStringLiteral("plain text");
    auto* hl = static_cast<GlassHighlighter*>(m_highlighter);
    if (!hl || hl->document() != qd->textDocument()) {
        delete m_highlighter;
        hl = new GlassHighlighter(qd->textDocument());
        m_highlighter = hl;
    }
    hl->language = languageFor(path);
    hl->dark = dark;
    hl->rehighlight();
    return hl->language == QStringLiteral("markdown") ? QStringLiteral("Markdown")
         : hl->language == QStringLiteral("code")
             ? QFileInfo(path).suffix().toUpper() + QStringLiteral(" · syntax tint")
             : QStringLiteral("plain text");
}
namespace {
// Non-overlapping match offsets, left to right — the one search
// behind both the match count and Replace All. Case-insensitive
// matching is QString's Unicode-aware fold, not toLower() on both
// sides (which can change lengths and shift every later offset).
QList<int> matchOffsets(const QString& haystack, const QString& needle,
                        bool matchCase) {
    QList<int> offsets;
    if (needle.isEmpty()) return offsets;
    const Qt::CaseSensitivity cs =
        matchCase ? Qt::CaseSensitive : Qt::CaseInsensitive;
    for (int at = haystack.indexOf(needle, 0, cs); at >= 0;
         at = haystack.indexOf(needle, at + needle.size(), cs))
        offsets.append(at);
    return offsets;
}
QTextDocument* documentOf(QObject* quickDocument) {
    // QML passes the editor's QQuickTextDocument; a plain
    // QTextDocument is accepted too (the test harness drives one
    // directly — a standalone QQuickTextDocument has no TextEdit
    // parent and cannot be constructed safely).
    if (auto* td = qobject_cast<QTextDocument*>(quickDocument)) return td;
    auto* qd = qobject_cast<QQuickTextDocument*>(quickDocument);
    return qd ? qd->textDocument() : nullptr;
}
QVariant replaceResult(bool ok, int count, const QString& error = {}) {
    return QVariant(QVariantMap{{QStringLiteral("ok"), ok},
                                {QStringLiteral("count"), count},
                                {QStringLiteral("error"), error}});
}
} // namespace

int TextBackend::countMatches(QObject* quickDocument, const QString& needle,
                              bool matchCase) {
    QTextDocument* doc = documentOf(quickDocument);
    if (!doc) return 0;
    // toPlainText() joins blocks with '\n', one char per paragraph
    // break — the same offsets QTextCursor positions use.
    return int(matchOffsets(doc->toPlainText(), needle, matchCase).size());
}

int TextBackend::findMatch(QObject* quickDocument, const QString& needle,
                           int from, bool backwards, bool matchCase) {
    QTextDocument* doc = documentOf(quickDocument);
    if (!doc || needle.isEmpty()) return -1;
    const QList<int> offsets =
        matchOffsets(doc->toPlainText(), needle, matchCase);
    if (offsets.isEmpty()) return -1;
    if (!backwards) {
        for (int at : offsets)
            if (at >= from) return at;
        return offsets.first(); // wrap to the top
    }
    for (int i = offsets.size() - 1; i >= 0; --i)
        if (offsets.at(i) < from) return offsets.at(i);
    return offsets.last(); // wrap to the bottom
}

QVariant TextBackend::replaceAll(QObject* quickDocument,
                                 const QString& needle,
                                 const QString& replacement, bool matchCase) {
    QTextDocument* doc = documentOf(quickDocument);
    if (!doc) return replaceResult(false, 0, QStringLiteral("no document"));
    if (needle.isEmpty())
        return replaceResult(false, 0, QStringLiteral("nothing to find"));
    const QList<int> offsets =
        matchOffsets(doc->toPlainText(), needle, matchCase);
    if (offsets.isEmpty()) return replaceResult(true, 0);
    QTextCursor cursor(doc);
    cursor.beginEditBlock();
    // Back to front: earlier offsets stay valid whatever the
    // replacement length, and precomputed matches are never rescanned.
    for (int i = offsets.size() - 1; i >= 0; --i) {
        cursor.setPosition(offsets.at(i));
        cursor.setPosition(offsets.at(i) + needle.size(),
                           QTextCursor::KeepAnchor);
        cursor.insertText(replacement);
    }
    cursor.endEditBlock();
    return replaceResult(true, int(offsets.size()));
}

QVariant TextBackend::replaceRange(QObject* quickDocument, int start,
                                   int end, const QString& replacement) {
    QTextDocument* doc = documentOf(quickDocument);
    if (!doc) return replaceResult(false, 0, QStringLiteral("no document"));
    const int length = doc->characterCount() - 1; // trailing block mark
    if (start < 0 || end < start || end > length)
        return replaceResult(false, 0,
                             QStringLiteral("selection out of range"));
    QTextCursor cursor(doc);
    cursor.beginEditBlock();
    cursor.setPosition(start);
    cursor.setPosition(end, QTextCursor::KeepAnchor);
    cursor.insertText(replacement);
    cursor.endEditBlock();
    return replaceResult(true, 1);
}

QVariantList TextBackend::recents() const {
    QVariantList out;
    for (const QString& p : QSettings().value(QStringLiteral("recentFiles")).toStringList())
        out.append(QVariantMap{{QStringLiteral("name"), QFileInfo(p).fileName()},
                               {QStringLiteral("path"), p}});
    return out;
}
void TextBackend::noteRecent(const QString& path) {
    QString clean = path.trimmed();
    if (clean.isEmpty()) return;
    QSettings s;
    QStringList list = s.value(QStringLiteral("recentFiles")).toStringList();
    list.removeAll(clean);
    list.prepend(clean);
    while (list.size() > 12) list.removeLast();
    s.setValue(QStringLiteral("recentFiles"), list);
    s.sync();
}
QVariantList TextBackend::folderFiles(const QString& docPath) const {
    QVariantList out;
    QString full = expand(docPath.trimmed());
    QDir dir = QFileInfo(full).absoluteDir();
    static const QStringList exts = {QStringLiteral("*.txt"), QStringLiteral("*.md"),
        QStringLiteral("*.markdown"), QStringLiteral("*.qml"), QStringLiteral("*.js"),
        QStringLiteral("*.ts"), QStringLiteral("*.json"), QStringLiteral("*.py"),
        QStringLiteral("*.sh"), QStringLiteral("*.cpp"), QStringLiteral("*.h"),
        QStringLiteral("*.css"), QStringLiteral("*.html"), QStringLiteral("*.xml"),
        QStringLiteral("*.csv"), QStringLiteral("*.log"), QStringLiteral("*.ini"),
        QStringLiteral("*.toml"), QStringLiteral("*.yaml"), QStringLiteral("*.yml")};
    for (const QFileInfo& fi : dir.entryInfoList(exts, QDir::Files, QDir::Name)) {
        out.append(QVariantMap{{QStringLiteral("name"), fi.fileName()},
                               {QStringLiteral("path"), fi.absoluteFilePath()}});
        if (out.size() >= 100) break;
    }
    return out;
}
void TextBackend::historyRecord(int tabId, const QString& beforeText,
                                int beforeCursor, bool force) {
    m_histories[tabId].record({beforeText, beforeCursor},
                              QDateTime::currentMSecsSinceEpoch(),
                              force);
}
static QVariant historyResult(
        const std::optional<texthistory::Snapshot>& s) {
    if (!s) return QVariant(QVariantMap{{QStringLiteral("ok"), false}});
    return QVariant(QVariantMap{{QStringLiteral("ok"), true},
        {QStringLiteral("text"), s->text},
        {QStringLiteral("cursor"), s->cursor}});
}
QVariant TextBackend::historyUndo(int tabId, const QString& currentText,
                                  int currentCursor) {
    auto it = m_histories.find(tabId);
    if (it == m_histories.end()) return historyResult(std::nullopt);
    return historyResult(it->undo({currentText, currentCursor}));
}
QVariant TextBackend::historyRedo(int tabId, const QString& currentText,
                                  int currentCursor) {
    auto it = m_histories.find(tabId);
    if (it == m_histories.end()) return historyResult(std::nullopt);
    return historyResult(it->redo({currentText, currentCursor}));
}
bool TextBackend::historyCanUndo(int tabId) const {
    auto it = m_histories.constFind(tabId);
    return it != m_histories.constEnd() && it->canUndo();
}
bool TextBackend::historyCanRedo(int tabId) const {
    auto it = m_histories.constFind(tabId);
    return it != m_histories.constEnd() && it->canRedo();
}
void TextBackend::historyBreakGroup(int tabId) {
    auto it = m_histories.find(tabId);
    if (it != m_histories.end()) it->breakGroup();
}
void TextBackend::historyReset(int tabId) { m_histories[tabId].clear(); }
void TextBackend::historyForget(int tabId) { m_histories.remove(tabId); }
QVariant TextBackend::goToLineTarget(const QString& text,
                                     const QString& input,
                                     int cursorOffset) const {
    const textgoto::Target t = textgoto::resolve(input, text, cursorOffset);
    return QVariant(QVariantMap{
        {QStringLiteral("ok"), t.ok},
        {QStringLiteral("error"), t.error},
        {QStringLiteral("line"), t.line},
        {QStringLiteral("column"), t.column},
        {QStringLiteral("hasColumn"), t.hasColumn},
        {QStringLiteral("clamped"), t.clamped},
        {QStringLiteral("offset"), t.offset},
        {QStringLiteral("lineStart"), t.lineStart},
        {QStringLiteral("lineEnd"), t.lineEnd},
        {QStringLiteral("totalLines"), t.totalLines}});
}
QVariant TextBackend::dialogSeed(const QString& path) const {
    const textdialog::Seed s = textdialog::seedFor(
        path, QDir::homePath(),
        QDir::homePath() + QStringLiteral("/Documents"));
    return QVariant(QVariantMap{
        {QStringLiteral("folderUrl"), s.folderUrl},
        {QStringLiteral("fileUrl"), s.fileUrl},
        {QStringLiteral("name"), s.name}});
}
QString TextBackend::localPathFromUrl(const QString& url) const {
    return textdialog::localPathFromUrl(url);
}
QStringList TextBackend::dialogNameFilters() const {
    return textdialog::nameFilters();
}
bool TextBackend::samePath(const QString& a, const QString& b) const {
    return textdialog::samePath(a, b, QDir::homePath());
}
QVariant TextBackend::sortLines(const QString& text, int selectionStart,
                                int selectionEnd, bool descending) const {
    const textsort::Result r =
        textsort::sortLines(text, selectionStart, selectionEnd, descending);
    return QVariant(QVariantMap{
        {QStringLiteral("changed"), r.changed},
        {QStringLiteral("lineCount"), r.lineCount},
        {QStringLiteral("rangeStart"), r.rangeStart},
        {QStringLiteral("rangeEnd"), r.rangeEnd},
        {QStringLiteral("replacement"), r.replacement},
        {QStringLiteral("selectionStart"), r.selectionStart},
        {QStringLiteral("selectionEnd"), r.selectionEnd}});
}
QVariant TextBackend::moveLines(const QString& text, int selectionStart,
                                int selectionEnd, const QString& op) const {
    const textmove::Op parsed =
        op == QStringLiteral("down") ? textmove::Op::Down
        : op == QStringLiteral("duplicate-up")
            ? textmove::Op::DuplicateUp
        : op == QStringLiteral("duplicate-down")
            ? textmove::Op::DuplicateDown
            : textmove::Op::Up;
    const textmove::Result r =
        textmove::moveLines(text, selectionStart, selectionEnd, parsed);
    return QVariant(QVariantMap{
        {QStringLiteral("changed"), r.changed},
        {QStringLiteral("lineCount"), r.lineCount},
        {QStringLiteral("rangeStart"), r.rangeStart},
        {QStringLiteral("rangeEnd"), r.rangeEnd},
        {QStringLiteral("replacement"), r.replacement},
        {QStringLiteral("selectionStart"), r.selectionStart},
        {QStringLiteral("selectionEnd"), r.selectionEnd}});
}
QString TextBackend::setting(const QString& key, const QString& fallback) const {
    return QSettings().value(key, fallback).toString();
}
void TextBackend::setSetting(const QString& key, const QString& value) {
    QSettings s; s.setValue(key, value); s.sync();
}
