#include "backend.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStringDecoder>
TextBackend::TextBackend(QObject* parent) : QObject(parent),
    m_path(QStringLiteral("~/Documents/untitled.txt")), m_status(QStringLiteral("new document")) {}
QString TextBackend::expand(const QString& p) const {
    return p.startsWith(QStringLiteral("~/")) ? QDir::homePath() + p.mid(1) : p;
}
QString TextBackend::defaultPath() const { return QStringLiteral("~/Documents/untitled.txt"); }
QVariant TextBackend::loadFile(const QString& path) {
    QString full = expand(path.trimmed());
    if (full.isEmpty()) return QVariant(QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("no path given")}});
    QFile f(full);
    if (!f.open(QIODevice::ReadOnly)) {
        m_status = QStringLiteral("could not open: ") + f.errorString(); emit changed();
        return QVariant(QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("path"), path},
                {QStringLiteral("error"), f.errorString()}});
    }
    QByteArray bytes = f.readAll();
    // Refuse binary / non-UTF-8: decoding with replacement characters
    // and then saving would silently destroy the original bytes.
    QStringDecoder decoder(QStringDecoder::Utf8);
    QString decoded = decoder.decode(bytes);
    if (bytes.contains('\0') || decoder.hasError()) {
        QString e = QStringLiteral("not a UTF-8 text file — refusing to open it so it cannot be damaged by saving");
        m_status = e; emit changed();
        return QVariant(QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("path"), path},
                {QStringLiteral("error"), e}});
    }
    if (f.error() != QFileDevice::NoError) {
        m_status = QStringLiteral("read failed: ") + f.errorString(); emit changed();
        return QVariant(QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("path"), path},
                {QStringLiteral("error"), f.errorString()}});
    }
    m_path = path; m_status = QStringLiteral("opened %1").arg(path); emit changed();
    return QVariant(QVariantMap{{QStringLiteral("ok"), true}, {QStringLiteral("path"), path},
            {QStringLiteral("text"), decoded}});
}
QVariant TextBackend::saveFile(const QString& path, const QString& text) {
    QString full = expand(path.trimmed());
    if (full.isEmpty()) return QVariant(QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("no path given")}});
    if (!QDir().mkpath(QFileInfo(full).absolutePath())) {
        QString e = QStringLiteral("could not create folder ") + QFileInfo(full).absolutePath();
        m_status = e; emit changed();
        return QVariant(QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("path"), path}, {QStringLiteral("error"), e}});
    }
    QSaveFile f(full);
    if (!f.open(QIODevice::WriteOnly)) {
        m_status = QStringLiteral("could not save: ") + f.errorString(); emit changed();
        return QVariant(QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("path"), path},
                {QStringLiteral("error"), f.errorString()}});
    }
    QByteArray bytes = text.toUtf8();
    if (f.write(bytes) != bytes.size() || !f.commit()) {
        QString e = f.errorString();
        m_status = QStringLiteral("could not save: ") + e; emit changed();
        return QVariant(QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("path"), path}, {QStringLiteral("error"), e}});
    }
    m_path = path; m_status = QStringLiteral("saved %1").arg(path); emit changed();
    return QVariant(QVariantMap{{QStringLiteral("ok"), true}, {QStringLiteral("path"), path}});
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
QString TextBackend::setting(const QString& key, const QString& fallback) const {
    return QSettings().value(key, fallback).toString();
}
void TextBackend::setSetting(const QString& key, const QString& value) {
    QSettings s; s.setValue(key, value); s.sync();
}
