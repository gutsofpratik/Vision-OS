#include "backend.h"
#include <QDebug>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QUrl>
#include <QSaveFile>
#include "../../../common/glassprivatestore.h"
#include <QStringConverter>
#include <QStringDecoder>
#include <QStringEncoder>
TextBackend::TextBackend(QObject* parent) : QObject(parent),
    m_path(QStringLiteral("~/Documents/untitled.txt")), m_status(QStringLiteral("new document")) {}
QString TextBackend::expand(const QString& p) const {
    return p.startsWith(QStringLiteral("~/")) ? QDir::homePath() + p.mid(1) : p;
}
QString TextBackend::defaultPath() const { return QStringLiteral("~/Documents/untitled.txt"); }
namespace {
// Batch66 (batch65 pattern): the markdown preview's
// onLinkActivated used Qt.openUrlExternally(link), so the
// user's chosen handler (browser/mail/files) inherited
// LD_PRELOAD/BASH_ENV and a shadow-first PATH from Text.
// Trusted xdg-open resolves the same mimeapps handler and
// spawns it scrubbed; never PATH-resolved (a ~/.local/bin
// shadow could run instead and fake success). A temp-dir
// fake is accepted ONLY under GLASS_TEXT_TEST_HARNESS=1
// (harnesses cannot write /usr/bin); a home shadow never is.
QString trustedXdgTool(const QString& name) {
    if (qEnvironmentVariable("GLASS_TEXT_TEST_HARNESS")
        == QStringLiteral("1")) {
        const QString found =
            QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) {
            const QString canon = QFileInfo(found).canonicalFilePath();
            if (canon.startsWith(QStringLiteral("/tmp/"))
                || canon.startsWith(QStringLiteral("/var/tmp/"))
                || canon.startsWith(QStringLiteral("/dev/shm/")))
                return canon;
        }
    }
    for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                          "/usr/sbin", "/usr/bin", "/sbin", "/bin"}) {
        const QString cand = QLatin1String(d)
            + QLatin1Char('/') + name;
        if (QFileInfo(cand).isExecutable()) return cand;
    }
    return QString();
}
QProcessEnvironment scrubbedLinkEnv() {
    QProcessEnvironment env =
        QProcessEnvironment::systemEnvironment();
    for (const QString& key : env.keys())
        if (key.startsWith(QStringLiteral("LD_"))
            || key.startsWith(QStringLiteral("DYLD_")))
            env.remove(key);
    for (const char* key : {"BASH_ENV", "ENV", "SHELLOPTS",
                            "BASHOPTS", "IFS", "CDPATH",
                            "PYTHONPATH", "PYTHONHOME",
                            "PYTHONSTARTUP", "PERL5LIB",
                            "PERL5OPT", "RUBYLIB", "RUBYOPT",
                            "NODE_OPTIONS", "GIT_SSH",
                            "GIT_SSH_COMMAND", "SUDO_ASKPASS",
                            "SSH_ASKPASS",
                            "QT_PLUGIN_PATH", "QML_IMPORT_PATH",
                            "QML2_IMPORT_PATH",
                            "QT_QPA_PLATFORM_PLUGIN_PATH",
                            "GLIBC_TUNABLES",
                            "OPENSSL_CONF", "OPENSSL_MODULES",
                            "OPENSSL_ENGINES", "GIO_EXTRA_MODULES",
                            "GTK_MODULES", "GTK_PATH",
                            "GST_PLUGIN_PATH", "GST_PLUGIN_SYSTEM_PATH",
                            "SPA_PLUGIN_DIR", "ALSA_PLUGIN_DIR",
                            "GCONV_PATH", "LOCPATH",
                            "LIBGL_DRIVERS_PATH", "VK_ICD_FILENAMES",
                            "VK_LAYER_PATH",
                            "GLIBC_TUNABLES", "FONTCONFIG_FILE",
                            "FONTCONFIG_PATH", "SSL_CERT_FILE",
                            "SSL_CERT_DIR"})
        env.remove(QLatin1String(key));
    env.insert(QStringLiteral("PATH"), QStringLiteral(
        "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:"
        "/sbin:/bin"));
    return env;
}
} // namespace
QVariant TextBackend::openLink(const QString& link) {
    auto result = [](bool ok, const QString& error) {
        return QVariant(QVariantMap{
            {QStringLiteral("ok"), ok},
            {QStringLiteral("error"), error}});
    };
    const QString trimmed = link.trimmed();
    // In-document anchor: silent no-op, as openUrlExternally
    // treated fragment-only links.
    if (trimmed.startsWith(QLatin1Char('#')))
        return result(true, QString());
    const QUrl url(trimmed);
    // Schemeless/empty/dash links never reach xdg-open as argv
    // (a leading dash would read as its own option).
    if (trimmed.isEmpty() || url.scheme().isEmpty()
        || !url.isValid())
        return result(false, QStringLiteral(
            "That link has no address to open."));
    const QString exe =
        trustedXdgTool(QStringLiteral("xdg-open"));
    QProcess proc;
    proc.setProgram(exe);
    proc.setArguments({url.toString(QUrl::FullyEncoded)});
    proc.setProcessEnvironment(scrubbedLinkEnv());
    if (exe.isEmpty() || !proc.startDetached())
        return result(false, QStringLiteral(
            "No app answered for that link."));
    return result(true, QString());
}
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
// Bounded whole-file read for loadFile/diffAgainstDisk (security
// batch118): regular files only, 16 MB cap, read(cap+1) so a file
// growing after the size check cannot run away. Unbounded
// readAll() hung forever on a symlink to /dev/zero and OOMed on
// a huge shared/downloaded text file.
constexpr qint64 kMaxTextFileBytes = 16 * 1024 * 1024;
bool readTextFileBounded(const QString& full, QByteArray& bytes,
                         QString& error) {
    const QFileInfo info(full);
    if (!info.isFile()) {
        error = QStringLiteral("not a regular file — refusing to open it");
        return false;
    }
    if (info.size() > kMaxTextFileBytes) {
        error = QStringLiteral(
            "this file is over the 16 MB limit and was not opened");
        return false;
    }
    QFile f(full);
    if (!f.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("could not open: ") + f.errorString();
        return false;
    }
    bytes = f.read(kMaxTextFileBytes + 1);
    if (bytes.size() > kMaxTextFileBytes) {
        error = QStringLiteral(
            "this file is over the 16 MB limit and was not opened");
        return false;
    }
    if (f.error() != QFileDevice::NoError) {
        error = QStringLiteral("read failed: ") + f.errorString();
        return false;
    }
    return true;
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
    QByteArray bytes;
    QString readError;
    if (!readTextFileBounded(full, bytes, readError))
        return fail(readError);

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

    // Batch788: one cap for both directions. loadFile refuses
    // files over kMaxTextFileBytes, so saveFile must refuse
    // them too -- otherwise a >16 MiB paste saved
    // "successfully", overwrote the previous good file, and
    // the next Open failed with the 16 MB limit error,
    // trapping the document outside the app that wrote it.
    // Judge the encoded bytes (BOM/UTF-16/CRLF expansion
    // included), before QSaveFile touches the file.
    if (bytes.size() > kMaxTextFileBytes)
        return fail(QStringLiteral(
            "this document is over the 16 MB limit Text can "
            "reopen — nothing was written"));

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
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QImage>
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
    // Prune entries whose file is gone: a Recent row that can
    // only fail to open is clutter, not history. (Clearing the
    // whole list is clearRecents(), from the sidebar header.)
    QVariantList out;
    QStringList kept;
    for (const QString& p : QSettings().value(QStringLiteral("recentFiles")).toStringList()) {
        if (!QFileInfo::exists(expand(p))) continue;
        kept.append(p);
        out.append(QVariantMap{{QStringLiteral("name"), QFileInfo(p).fileName()},
                               {QStringLiteral("path"), p}});
    }
    QSettings s;
    if (kept != s.value(QStringLiteral("recentFiles")).toStringList()) {
        s.setValue(QStringLiteral("recentFiles"), kept);
        s.sync();
    }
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

// ---- Transforms / statistics / format conversion -------------------
namespace {
QVariant transformResult(const textxform::Result& r) {
    return QVariant(QVariantMap{
        {QStringLiteral("changed"), r.changed},
        {QStringLiteral("lineCount"), r.lineCount},
        {QStringLiteral("affected"), r.affected},
        {QStringLiteral("rangeStart"), r.rangeStart},
        {QStringLiteral("rangeEnd"), r.rangeEnd},
        {QStringLiteral("replacement"), r.replacement},
        {QStringLiteral("selectionStart"), r.selectionStart},
        {QStringLiteral("selectionEnd"), r.selectionEnd}});
}
} // namespace

QVariant TextBackend::transformText(const QString& text,
                                    int selectionStart,
                                    int selectionEnd,
                                    const QString& op,
                                    int tabWidth) const {
    using textxform::Op;
    static const QMap<QString, Op> ops = {
        {QStringLiteral("trim-trailing"), Op::TrimTrailing},
        {QStringLiteral("tabs-to-spaces"), Op::TabsToSpaces},
        {QStringLiteral("spaces-to-tabs"), Op::SpacesToTabs},
        {QStringLiteral("upper"), Op::Upper},
        {QStringLiteral("lower"), Op::Lower},
        {QStringLiteral("title"), Op::Title},
        {QStringLiteral("sentence"), Op::Sentence},
        {QStringLiteral("join"), Op::JoinLines},
        {QStringLiteral("unique"), Op::UniqueLines},
        {QStringLiteral("squeeze-blank"), Op::SqueezeBlank},
        {QStringLiteral("remove-blank"), Op::RemoveBlank},
        {QStringLiteral("reverse"), Op::ReverseLines},
        {QStringLiteral("indent"), Op::Indent},
        {QStringLiteral("outdent"), Op::Outdent},
        {QStringLiteral("delete-line"), Op::DeleteLine},
        {QStringLiteral("final-newline"), Op::EnsureFinalNewline}};
    auto it = ops.constFind(op);
    if (it == ops.constEnd())
        return transformResult(textxform::Result{});
    return transformResult(textxform::transform(
        text, selectionStart, selectionEnd, it.value(), tabWidth));
}

QVariant TextBackend::duplicateSelection(const QString& text,
                                         int selectionStart,
                                         int selectionEnd) const {
    return transformResult(textxform::duplicateSelection(
        text, selectionStart, selectionEnd));
}

QVariant TextBackend::selectLineRange(const QString& text,
                                      int cursor) const {
    int start = 0, end = 0;
    textxform::selectLineRange(text, cursor, start, end);
    return QVariant(QVariantMap{{QStringLiteral("start"), start},
                                {QStringLiteral("end"), end}});
}

QVariant TextBackend::textStats(const QString& text) const {
    const textxform::Stats s = textxform::stats(text);
    return QVariant(QVariantMap{
        {QStringLiteral("words"), s.words},
        {QStringLiteral("characters"), s.characters},
        {QStringLiteral("charactersNoSpaces"), s.charactersNoSpaces},
        {QStringLiteral("lines"), s.lines},
        {QStringLiteral("paragraphs"), s.paragraphs},
        {QStringLiteral("sentences"), s.sentences},
        {QStringLiteral("longestLine"), s.longestLine},
        {QStringLiteral("averageWordLength"), s.averageWordLength},
        {QStringLiteral("readingMinutes"), s.readingMinutes}});
}

QString TextBackend::setFileFormat(const QString& path,
                                   const QString& encoding,
                                   const QString& lineEnding) {
    static const QStringList encodings = {
        QStringLiteral("UTF-8"), QStringLiteral("UTF-8 BOM"),
        QStringLiteral("UTF-16LE"), QStringLiteral("UTF-16BE")};
    if (!encodings.contains(encoding)) return QString();
    FileFormat format;
    format.encoding = encoding;
    if (lineEnding == QStringLiteral("CRLF"))
        format.lineEnding = QStringLiteral("\r\n");
    else if (lineEnding == QStringLiteral("CR"))
        format.lineEnding = QStringLiteral("\r");
    else if (lineEnding == QStringLiteral("LF"))
        format.lineEnding = QStringLiteral("\n");
    else return QString();
    const QString full = expand(path.trimmed());
    if (full.isEmpty()) return QString();
    bool throughLink = false;
    m_formats.insert(formatKey(full), format);
    m_formats.insert(formatKey(saveTarget(full, throughLink)), format);
    return format.label();
}

// ---- Find options: regex / whole word / selection scope ------------
// One match engine behind count, find, preview and Replace All
// in their *Ex forms, so the four can never disagree about
// what a match is. Matches are non-overlapping, left to right;
// zero-length regex matches (e.g. ^) count and advance one
// character, like every other editor's replace.
namespace {
struct FoundMatch {
    int start = 0;
    int length = 0;
    QStringList groups; // [0] = whole match, then captures
};

bool isWordBoundaryChar(QChar c) {
    return c.isLetterOrNumber() || c == QLatin1Char('_');
}

QRegularExpression buildRegex(const QString& needle, bool matchCase,
                              bool wholeWord) {
    const QString pattern = wholeWord
        ? QStringLiteral("\\b(?:") + needle + QStringLiteral(")\\b")
        : needle;
    QRegularExpression::PatternOptions options =
        QRegularExpression::UseUnicodePropertiesOption
        | QRegularExpression::MultilineOption;
    if (!matchCase)
        options |= QRegularExpression::CaseInsensitiveOption;
    return QRegularExpression(pattern, options);
}

QList<FoundMatch> findMatchesEx(const QString& haystack,
                                const QString& needle, bool matchCase,
                                bool useRegex, bool wholeWord,
                                int scopeStart, int scopeEnd,
                                QString* error) {
    QList<FoundMatch> out;
    if (error) error->clear();
    if (needle.isEmpty()) return out;
    const int size = int(haystack.size());
    const int from = std::clamp(scopeStart, 0, size);
    const int to = scopeEnd < 0 ? size
                                : std::clamp(scopeEnd, from, size);
    if (useRegex) {
        const QRegularExpression re =
            buildRegex(needle, matchCase, wholeWord);
        if (!re.isValid()) {
            if (error) *error = re.errorString();
            return out;
        }
        auto it = re.globalMatch(haystack, from);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            const int start = int(m.capturedStart());
            const int length = int(m.capturedLength());
            if (start < from || start + length > to) {
                if (start >= to) break;
                continue;
            }
            FoundMatch f;
            f.start = start;
            f.length = length;
            for (int g = 0; g <= m.lastCapturedIndex(); ++g)
                f.groups.append(m.captured(g));
            out.append(f);
        }
        return out;
    }
    const Qt::CaseSensitivity cs =
        matchCase ? Qt::CaseSensitive : Qt::CaseInsensitive;
    for (int at = haystack.indexOf(needle, from, cs); at >= 0;
         at = haystack.indexOf(needle, at + 1, cs)) {
        if (at + needle.size() > to) break;
        if (wholeWord) {
            const bool leftOk = at == 0
                || !isWordBoundaryChar(haystack.at(at - 1));
            const int after = at + int(needle.size());
            const bool rightOk = after >= size
                || !isWordBoundaryChar(haystack.at(after));
            if (!leftOk || !rightOk) continue;
        }
        FoundMatch f;
        f.start = at;
        f.length = int(needle.size());
        f.groups = {haystack.mid(at, needle.size())};
        out.append(f);
        at += int(needle.size()) - 1; // non-overlapping
    }
    return out;
}

// $1..$9 captures, $& whole match, $$ literal $. Plain-text
// replace never expands: a literal "$1" stays "$1".
QString expandReplacement(const QString& replacement,
                          const FoundMatch& match, bool useRegex) {
    if (!useRegex) return replacement;
    QString out;
    for (int i = 0; i < replacement.size(); ++i) {
        const QChar c = replacement.at(i);
        if (c != QLatin1Char('$') || i + 1 >= replacement.size()) {
            out += c;
            continue;
        }
        const QChar next = replacement.at(i + 1);
        if (next == QLatin1Char('$')) { out += QLatin1Char('$'); ++i; }
        else if (next == QLatin1Char('&')) {
            out += match.groups.value(0);
            ++i;
        } else if (next.isDigit() && next != QLatin1Char('0')) {
            out += match.groups.value(next.digitValue());
            ++i;
        } else out += c;
    }
    return out;
}
} // namespace

QString TextBackend::findError(const QString& needle,
                               bool useRegex) const {
    if (!useRegex || needle.isEmpty()) return QString();
    const QRegularExpression re = buildRegex(needle, true, false);
    return re.isValid() ? QString() : re.errorString();
}

int TextBackend::countMatchesEx(QObject* quickDocument,
                                const QString& needle, bool matchCase,
                                bool useRegex, bool wholeWord,
                                int scopeStart, int scopeEnd) {
    QTextDocument* doc = documentOf(quickDocument);
    if (!doc) return 0;
    return int(findMatchesEx(doc->toPlainText(), needle, matchCase,
                             useRegex, wholeWord, scopeStart,
                             scopeEnd, nullptr).size());
}

int TextBackend::findMatchEx(QObject* quickDocument,
                             const QString& needle, int from,
                             bool backwards, bool matchCase,
                             bool useRegex, bool wholeWord,
                             int scopeStart, int scopeEnd) {
    QTextDocument* doc = documentOf(quickDocument);
    if (!doc || needle.isEmpty()) return -1;
    const QList<FoundMatch> matches = findMatchesEx(
        doc->toPlainText(), needle, matchCase, useRegex, wholeWord,
        scopeStart, scopeEnd, nullptr);
    if (matches.isEmpty()) return -1;
    if (!backwards) {
        for (const FoundMatch& m : matches)
            if (m.start >= from) return m.start;
        return matches.first().start; // wrap within scope
    }
    for (int i = int(matches.size()) - 1; i >= 0; --i)
        if (matches.at(i).start < from) return matches.at(i).start;
    return matches.last().start;
}

QVariant TextBackend::replaceAllEx(QObject* quickDocument,
                                   const QString& needle,
                                   const QString& replacement,
                                   bool matchCase, bool useRegex,
                                   bool wholeWord, int scopeStart,
                                   int scopeEnd) {
    QTextDocument* doc = documentOf(quickDocument);
    if (!doc) return replaceResult(false, 0, QStringLiteral("no document"));
    if (needle.isEmpty())
        return replaceResult(false, 0, QStringLiteral("nothing to find"));
    QString error;
    const QList<FoundMatch> matches = findMatchesEx(
        doc->toPlainText(), needle, matchCase, useRegex, wholeWord,
        scopeStart, scopeEnd, &error);
    if (!error.isEmpty()) return replaceResult(false, 0, error);
    if (matches.isEmpty()) return replaceResult(true, 0);
    QTextCursor cursor(doc);
    cursor.beginEditBlock();
    for (int i = int(matches.size()) - 1; i >= 0; --i) {
        cursor.setPosition(matches.at(i).start);
        cursor.setPosition(matches.at(i).start + matches.at(i).length,
                           QTextCursor::KeepAnchor);
        cursor.insertText(expandReplacement(replacement,
                                            matches.at(i), useRegex));
    }
    cursor.endEditBlock();
    return replaceResult(true, int(matches.size()));
}

QVariant TextBackend::replacePreview(QObject* quickDocument,
                                     const QString& needle,
                                     const QString& replacement,
                                     bool matchCase, bool useRegex,
                                     bool wholeWord, int scopeStart,
                                     int scopeEnd) {
    QTextDocument* doc = documentOf(quickDocument);
    if (!doc)
        return QVariant(QVariantMap{
            {QStringLiteral("ok"), false},
            {QStringLiteral("count"), 0},
            {QStringLiteral("error"), QStringLiteral("no document")},
            {QStringLiteral("sample"), QString()}});
    QString error;
    const QList<FoundMatch> matches = findMatchesEx(
        doc->toPlainText(), needle, matchCase, useRegex, wholeWord,
        scopeStart, scopeEnd, &error);
    QString sample;
    if (!matches.isEmpty()) {
        sample = expandReplacement(replacement, matches.first(),
                                   useRegex);
        sample.replace(QLatin1Char('\n'), QLatin1Char(' '));
        if (sample.size() > 60) sample = sample.left(59) + QStringLiteral("…");
    }
    return QVariant(QVariantMap{
        {QStringLiteral("ok"), error.isEmpty()},
        {QStringLiteral("count"), int(matches.size())},
        {QStringLiteral("error"), error},
        {QStringLiteral("sample"), sample}});
}

// ---- Unsaved-changes recovery ---------------------------------------
#include <QStandardPaths>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
namespace {
// Security batch461: recovery.json/session.json are local files
// that can be planted or corrupted. readRecovery()/readSession()
// QFile-opened and readAll()ed whatever sat there on launch, so
// a planted FIFO (or symlink to one / to /dev/zero) hung Text
// forever and a huge snapshot streamed whole into memory.
// Judge the opened fd itself (symlink-swap-proof): regular
// file only, bounded read; anything else reads as no snapshot.
// Caps: recovery holds up to 32 dirty documents (editor limit
// 16 MB each, text+savedText), so 64 MiB is generous; a session
// is 32 path+cursor pairs, so 1 MiB holds far more than real.
constexpr qint64 kMaxRecoveryBytes = 64 * 1024 * 1024;
constexpr qint64 kMaxSessionBytes = 1024 * 1024;
bool readBoundedSnapshot(const QString& path, qint64 cap,
                         QByteArray* out) {
    if (path.isEmpty()) return false;
    const int fd = ::open(path.toUtf8().constData(),
                          O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return false;
    struct stat st {};
    bool ok = ::fstat(fd, &st) == 0 && S_ISREG(st.st_mode)
              && st.st_size <= cap;
    QByteArray data;
    while (ok) {
        char buf[16384];
        const ssize_t n = ::read(fd, buf, sizeof buf);
        if (n > 0) {
            data.append(buf, int(n));
            if (data.size() > cap) ok = false;
        } else if (n == 0) {
            break;
        } else if (errno != EINTR) {
            ok = false;
        }
    }
    ::close(fd);
    if (ok) *out = data;
    return ok;
}
// Security batch1195: recovery.json holds the full unsaved
// text (and saved text) of every dirty document and
// session.json the open paths/cursors, yet both were written
// with a bare QSaveFile: snapshots landed default-umask 0644
// (readable by other local accounts wherever home is
// traversable), a loose pre-existing snapshot stayed loose,
// and commit wrote through a planted symlink at the snapshot
// path, overwriting its target outside AppData. Batch461
// bounded the load; the save side stayed bare. Drop a planted
// symlink first so the save lands as a regular file here (the
// atomic rename also replaces a FIFO entry instead of
// blocking on it), checked write + flush so a short write
// never commits a truncated temp, and 0600 on the open temp
// so the renamed snapshot is owner-only from birth.
bool writePrivateSnapshot(const QString& path,
                          const QByteArray& bytes) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    if (!GlassPrivateStore::prepareSave(path)) return false;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    if (f.write(bytes) != bytes.size() || !f.flush()) {
        f.cancelWriting();
        return false;
    }
    f.setPermissions(QFileDevice::ReadOwner
                     | QFileDevice::WriteOwner);
    if (!f.commit()) return false;
    QFile::setPermissions(path, QFileDevice::ReadOwner
                                    | QFileDevice::WriteOwner);
    return true;
}
QString recoveryFilePath() {
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return dir.isEmpty() ? QString()
                         : dir + QStringLiteral("/recovery.json");
}
} // namespace

void TextBackend::writeRecovery(const QVariantList& docs) {
    const QString path = recoveryFilePath();
    if (path.isEmpty()) return;
    const QByteArray bytes = textrecovery::encode(
        textrecovery::fromVariantList(docs));
    // Nothing dirty: no snapshot at all, so the next launch
    // cannot resurrect a document that was saved/discarded.
    if (bytes == QByteArray("[]")) { clearRecovery(); return; }
    writePrivateSnapshot(path, bytes);
}

QVariantList TextBackend::readRecovery() const {
    QByteArray raw;
    // Missing, non-regular or oversize snapshot: recover
    // nothing, and the editor still opens (batch461).
    if (!readBoundedSnapshot(recoveryFilePath(),
                             kMaxRecoveryBytes, &raw))
        return QVariantList();
    return textrecovery::toVariantList(textrecovery::decode(raw));
}

void TextBackend::clearRecovery() {
    const QString path = recoveryFilePath();
    if (!path.isEmpty()) QFile::remove(path);
}

void TextBackend::clearRecents() {
    QSettings s;
    s.remove(QStringLiteral("recentFiles"));
    s.sync();
}

QVariant TextBackend::findMatchRangeEx(QObject* quickDocument,
                                       const QString& needle, int from,
                                       bool backwards, bool matchCase,
                                       bool useRegex, bool wholeWord,
                                       int scopeStart, int scopeEnd) {
    auto none = QVariant(QVariantMap{{QStringLiteral("start"), -1},
                                     {QStringLiteral("length"), 0}});
    QTextDocument* doc = documentOf(quickDocument);
    if (!doc || needle.isEmpty()) return none;
    const QList<FoundMatch> matches = findMatchesEx(
        doc->toPlainText(), needle, matchCase, useRegex, wholeWord,
        scopeStart, scopeEnd, nullptr);
    if (matches.isEmpty()) return none;
    const FoundMatch* hit = nullptr;
    if (!backwards) {
        for (const FoundMatch& m : matches)
            if (m.start >= from) { hit = &m; break; }
        if (!hit) hit = &matches.first();
    } else {
        for (int i = int(matches.size()) - 1; i >= 0; --i)
            if (matches.at(i).start < from) {
                hit = &matches.at(i);
                break;
            }
        if (!hit) hit = &matches.last();
    }
    return QVariant(QVariantMap{{QStringLiteral("start"), hit->start},
                                {QStringLiteral("length"), hit->length}});
}

// ---- Depth batch: tools, bookmarks, outline, diff, spell, PDF ----
#include <QClipboard>
#include <QGuiApplication>
#include <QPainter>
#include <QPdfWriter>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryFile>
#include <cstdio>
namespace {
// Security batch336: a markdown document is untrusted input.
// QTextDocument's default loadResource() reads image files
// named by the document (file://…, relative paths) and embeds
// them, so exporting or printing a shared .md silently leaked
// local images into the PDF/printout. Export/print documents
// load no external resources at all; the text still renders.
class ExportDocument : public QTextDocument {
public:
    QVariant loadResource(int type, const QUrl&) override {
        // An invalid QVariant lets Qt's image handler fall back to
        // opening the original URL. Satisfy the request without I/O.
        if (type == QTextDocument::ImageResource) {
            QImage placeholder(1, 1, QImage::Format_ARGB32_Premultiplied);
            placeholder.fill(Qt::transparent);
            return placeholder;
        }
        return QVariant();
    }
};
QVariant depthResult(const textdepth::EditResult& r) {
    return QVariant(QVariantMap{
        {QStringLiteral("ok"), r.ok},
        {QStringLiteral("error"), r.error},
        {QStringLiteral("changed"), r.changed},
        {QStringLiteral("lineCount"), r.lineCount},
        {QStringLiteral("affected"), r.affected},
        {QStringLiteral("rangeStart"), r.rangeStart},
        {QStringLiteral("rangeEnd"), r.rangeEnd},
        {QStringLiteral("replacement"), r.replacement},
        {QStringLiteral("selectionStart"), r.selectionStart},
        {QStringLiteral("selectionEnd"), r.selectionEnd}});
}
QList<int> marksOf(const QVariantList& marks) {
    QList<int> out;
    for (const QVariant& v : marks) out.append(v.toInt());
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}
QVariantList marksVariant(const QList<int>& marks) {
    QVariantList out;
    for (int m : marks) out.append(m);
    return out;
}
QString sessionFilePath() {
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return dir.isEmpty() ? QString()
                         : dir + QStringLiteral("/session.json");
}
} // namespace

QVariant TextBackend::depthOp(const QString& text, int selectionStart,
                              int selectionEnd, const QString& op,
                              int arg) const {
    using namespace textdepth;
    if (op == QStringLiteral("json-format"))
        return depthResult(formatJson(text, selectionStart,
                                      selectionEnd, false));
    if (op == QStringLiteral("json-minify"))
        return depthResult(formatJson(text, selectionStart,
                                      selectionEnd, true));
    if (op == QStringLiteral("xml-format"))
        return depthResult(formatXml(text, selectionStart, selectionEnd));
    if (op.startsWith(QStringLiteral("base64-"))
        || op.startsWith(QStringLiteral("url-")))
        return depthResult(codec(text, selectionStart, selectionEnd, op));
    if (op == QStringLiteral("increment")
        || op == QStringLiteral("decrement")) {
        const int step = (arg == 0 ? 1 : arg)
            * (op == QStringLiteral("decrement") ? -1 : 1);
        return depthResult(bumpNumber(text, selectionStart,
                                      selectionEnd, step));
    }
    if (op == QStringLiteral("wrap-paragraph"))
        return depthResult(reflowParagraph(
            text, selectionStart, selectionEnd,
            arg > 0 ? arg : 72, false));
    if (op == QStringLiteral("unwrap-paragraph"))
        return depthResult(reflowParagraph(text, selectionStart,
                                           selectionEnd, 0, true));
    if (op == QStringLiteral("sort-unique")
        || op == QStringLiteral("sort-length"))
        return depthResult(sortVariant(text, selectionStart,
                                       selectionEnd, op));
    if (op == QStringLiteral("reverse-selection"))
        return depthResult(reverseSelection(text, selectionStart,
                                            selectionEnd));
    EditResult r;
    r.ok = false;
    r.error = QStringLiteral("unknown operation");
    return depthResult(r);
}

QVariantList TextBackend::outlineItems(const QString& text) const {
    QVariantList out;
    for (const textdepth::OutlineItem& item : textdepth::outline(text))
        out.append(QVariantMap{
            {QStringLiteral("level"), item.level},
            {QStringLiteral("title"), item.title},
            {QStringLiteral("kind"), item.kind},
            {QStringLiteral("pos"), item.pos},
            {QStringLiteral("line"), item.line}});
    return out;
}

QVariantList TextBackend::bookmarkToggle(const QVariantList& marks,
                                         int line) const {
    return marksVariant(textdepth::toggleBookmark(marksOf(marks), line));
}
int TextBackend::bookmarkNext(const QVariantList& marks, int line,
                              bool backwards) const {
    return textdepth::nextBookmark(marksOf(marks), line, backwards);
}
QVariantList TextBackend::bookmarkPrune(const QVariantList& marks,
                                        int totalLines) const {
    return marksVariant(
        textdepth::pruneBookmarks(marksOf(marks), totalLines));
}

int TextBackend::countInText(const QString& text, const QString& needle,
                             bool matchCase, bool useRegex,
                             bool wholeWord) const {
    return int(findMatchesEx(text, needle, matchCase, useRegex,
                             wholeWord, 0, -1, nullptr).size());
}

QVariant TextBackend::replaceInText(const QString& text,
                                    const QString& needle,
                                    const QString& replacement,
                                    bool matchCase, bool useRegex,
                                    bool wholeWord) const {
    auto result = [](bool ok, int count, const QString& error,
                     const QString& out) {
        return QVariant(QVariantMap{
            {QStringLiteral("ok"), ok},
            {QStringLiteral("count"), count},
            {QStringLiteral("error"), error},
            {QStringLiteral("text"), out}});
    };
    if (needle.isEmpty())
        return result(false, 0, QStringLiteral("nothing to find"), text);
    QString error;
    const QList<FoundMatch> matches = findMatchesEx(
        text, needle, matchCase, useRegex, wholeWord, 0, -1, &error);
    if (!error.isEmpty()) return result(false, 0, error, text);
    QString out;
    int at = 0;
    for (const FoundMatch& m : matches) {
        out += text.mid(at, m.start - at);
        out += expandReplacement(replacement, m, useRegex);
        at = m.start + m.length;
    }
    out += text.mid(at);
    return result(true, int(matches.size()), QString(), out);
}

QVariant TextBackend::hashText(const QString& text) const {
    return QVariant(QVariantMap{
        {QStringLiteral("sha256"),
         textdepth::hashHex(text, QStringLiteral("sha256"))},
        {QStringLiteral("md5"),
         textdepth::hashHex(text, QStringLiteral("md5"))},
        {QStringLiteral("sha1"),
         textdepth::hashHex(text, QStringLiteral("sha1"))},
        {QStringLiteral("characters"), int(text.size())}});
}

void TextBackend::copyText(const QString& text) const {
    if (QClipboard* clipboard = QGuiApplication::clipboard())
        clipboard->setText(text);
}

QVariantList TextBackend::wordFrequency(const QString& text,
                                        int limit) const {
    QVariantList out;
    for (const textdepth::WordFreq& w :
         textdepth::wordFrequency(text, limit))
        out.append(QVariantMap{{QStringLiteral("word"), w.word},
                                {QStringLiteral("count"), w.count}});
    return out;
}

bool TextBackend::fileExists(const QString& path) const {
    return QFileInfo::exists(expand(path.trimmed()));
}

QVariant TextBackend::diffAgainstDisk(const QString& path,
                                      const QString& text) const {
    auto fail = [](const QString& error) {
        return QVariant(QVariantMap{
            {QStringLiteral("ok"), false},
            {QStringLiteral("error"), error},
            {QStringLiteral("identical"), false},
            {QStringLiteral("added"), 0},
            {QStringLiteral("removed"), 0},
            {QStringLiteral("text"), QString()}});
    };
    QByteArray bytes;
    QString readError;
    if (!readTextFileBounded(expand(path.trimmed()), bytes, readError))
        return fail(readError);
    // Same BOM rules as loadFile, without touching tab state.
    QStringConverter::Encoding encoding = QStringConverter::Utf8;
    int bomBytes = 0;
    if (bytes.startsWith(QByteArray("\xFF\xFE", 2))) {
        encoding = QStringConverter::Utf16LE; bomBytes = 2;
    } else if (bytes.startsWith(QByteArray("\xFE\xFF", 2))) {
        encoding = QStringConverter::Utf16BE; bomBytes = 2;
    } else if (bytes.startsWith(QByteArray("\xEF\xBB\xBF", 3))) {
        bomBytes = 3;
    }
    QStringDecoder decoder(encoding);
    QString disk = decoder.decode(bytes.mid(bomBytes));
    if (decoder.hasError() || disk.contains(QChar('\0')))
        return fail(QStringLiteral(
            "the file on disk is not UTF-8/UTF-16 text"));
    disk.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    disk.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    const textdepth::DiffResult d = textdepth::diffLines(disk, text);
    return QVariant(QVariantMap{
        {QStringLiteral("ok"), true},
        {QStringLiteral("error"), QString()},
        {QStringLiteral("identical"), d.identical},
        {QStringLiteral("added"), d.added},
        {QStringLiteral("removed"), d.removed},
        {QStringLiteral("text"), d.text}});
}

namespace {
// Spell checker is never PATH-resolved (security batch48): a
// ~/.local/bin hunspell/aspell shadow first on PATH could run
// arbitrary code in the user session, read every document handed
// to spell check, and fake misspellings/suggestions. Trusted
// system dirs only, re-resolved at each spellCheck/spellSuggest;
// a temp-dir fake is accepted ONLY under explicit
// GLASS_TEXT_TEST_HARNESS=1 (harnesses cannot write /usr/bin);
// a home shadow never is. Absent from trusted dirs = honest
// not-installed error, never fake spellcheck.
bool exeIsHarnessFake(const QString& exe) {
    return exe.startsWith(QStringLiteral("/tmp/"))
        || exe.startsWith(QStringLiteral("/var/tmp/"))
        || exe.startsWith(QStringLiteral("/dev/shm/"));
}
QString trustedTextTool(const QString& name) {
    if (qEnvironmentVariable("GLASS_TEXT_TEST_HARNESS")
        == QStringLiteral("1")) {
        const QString found = QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) {
            const QString canon = QFileInfo(found).canonicalFilePath();
            if (exeIsHarnessFake(canon)) return canon;
        }
    }
    for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                          "/usr/sbin", "/usr/bin", "/sbin", "/bin"}) {
        const QString cand = QLatin1String(d) + QLatin1Char('/') + name;
        if (QFileInfo(cand).isExecutable()) return cand;
    }
    return QString();
}
QProcessEnvironment scrubbedEnvironment() {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    for (const QString& key : env.keys())
        if (key.startsWith(QStringLiteral("LD_"))
            || key.startsWith(QStringLiteral("DYLD_")))
            env.remove(key);
    for (const char* key : {"BASH_ENV", "ENV", "SHELLOPTS",
                            "BASHOPTS", "IFS", "CDPATH",
                            "PYTHONPATH", "PYTHONHOME",
                            "PYTHONSTARTUP", "PERL5LIB",
                            "PERL5OPT", "RUBYLIB", "RUBYOPT",
                            "NODE_OPTIONS", "GIT_SSH",
                            "GIT_SSH_COMMAND", "SUDO_ASKPASS",
                            "SSH_ASKPASS",
                            "QT_PLUGIN_PATH", "QML_IMPORT_PATH",
                            "QML2_IMPORT_PATH",
                            "QT_QPA_PLATFORM_PLUGIN_PATH",
                            "GLIBC_TUNABLES",
                            "OPENSSL_CONF", "OPENSSL_MODULES",
                            "OPENSSL_ENGINES", "GIO_EXTRA_MODULES",
                            "GTK_MODULES", "GTK_PATH",
                            "GST_PLUGIN_PATH", "GST_PLUGIN_SYSTEM_PATH",
                            "SPA_PLUGIN_DIR", "ALSA_PLUGIN_DIR",
                            "GCONV_PATH", "LOCPATH",
                            "LIBGL_DRIVERS_PATH", "VK_ICD_FILENAMES",
                            "VK_LAYER_PATH",
                            "GLIBC_TUNABLES", "FONTCONFIG_FILE",
                            "FONTCONFIG_PATH", "SSL_CERT_FILE",
                            "SSL_CERT_DIR"})
        env.remove(QLatin1String(key));
    env.insert(QStringLiteral("PATH"), QStringLiteral(
        "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:"
        "/sbin:/bin"));
    return env;
}
// Backend batch67: hunspell first (Arch's usual), aspell as
// the fallback -- but existence is not health. A present
// hunspell that cannot exec / times out / exits nonzero used
// to dead-end spellCheck/spellSuggest as unavailable even
// with a working aspell installed (speech fallback class,
// batches63/64). Each trusted checker is tried in order;
// partial output from a failed run is discarded, never
// presented as the result. All failing (or none installed)
// is the honest error, never faked with a wordlist.
struct SpellRun {
    bool ok = false;
    bool anyInstalled = false;
    QString checker;
    QString output;
    QString error;
};
SpellRun runSpellCheckers(const QByteArray& input, bool suggest) {
    SpellRun run;
    QStringList errors;
    for (const QString& name : {QStringLiteral("hunspell"),
                                QStringLiteral("aspell")}) {
        const QString exe = trustedTextTool(name);
        if (exe.isEmpty()) continue;
        run.anyInstalled = true;
        const QStringList args = suggest
            ? QStringList{QStringLiteral("-a")}
            : QStringList{name == QStringLiteral("hunspell")
                              ? QStringLiteral("-l")
                              : QStringLiteral("list")};
        QProcess process;
        process.setProcessEnvironment(scrubbedEnvironment());
        process.start(exe, args);
        QString failure;
        if (!process.waitForStarted(3000)) {
            failure = QStringLiteral("could not start %1").arg(name);
        } else {
            process.write(input);
            process.closeWriteChannel();
            if (!process.waitForFinished(10000)) {
                process.kill();
                process.waitForFinished(3000);
                failure = QStringLiteral("%1 timed out").arg(name);
            } else if (process.exitStatus() != QProcess::NormalExit
                       || process.exitCode() != 0) {
                failure = QStringLiteral("%1 failed: %2").arg(
                    name, QString::fromUtf8(
                              process.readAllStandardError())
                              .trimmed());
            }
        }
        if (!failure.isEmpty()) {
            qWarning() << "glass-text: spell checker" << name
                       << "failed, trying next checker:" << failure;
            errors << failure;
            continue;
        }
        run.ok = true;
        run.checker = name;
        run.output = QString::fromUtf8(
            process.readAllStandardOutput());
        return run;
    }
    run.error = errors.join(QStringLiteral("; "));
    return run;
}
} // namespace

QVariant TextBackend::spellCheck(const QString& text) const {
    auto unavailable = [](const QString& error) {
        return QVariant(QVariantMap{
            {QStringLiteral("available"), false},
            {QStringLiteral("checker"), QString()},
            {QStringLiteral("error"), error},
            {QStringLiteral("words"), QVariantList()},
            {QStringLiteral("truncated"), false}});
    };
    const bool truncated = text.size() > 200000;
    const QString checked = truncated ? text.left(200000) : text;
    const SpellRun run =
        runSpellCheckers(checked.toUtf8(), false);
    if (!run.anyInstalled)
        return unavailable(QStringLiteral(
            "no spell checker installed — install hunspell "
            "(plus a dictionary) to enable spell check"));
    if (!run.ok) return unavailable(run.error);
    const QString& name = run.checker;
    QSet<QString> misspelled;
    for (const QString& line : run.output.split(QLatin1Char('\n'))) {
        const QString word = line.trimmed();
        if (!word.isEmpty()) misspelled.insert(word.toCaseFolded());
    }
    // Words the user chose to ignore (remembered in settings)
    // never come back as misspellings.
    QSet<QString> ignored;
    for (const QString& w :
         QSettings().value(QStringLiteral("ignoredSpellWords"))
             .toString().split(QLatin1Char('\n'), Qt::SkipEmptyParts))
        ignored.insert(w.toCaseFolded());
    QVariantList words;
    for (const textdepth::WordUse& w : textdepth::extractWords(checked))
        if (misspelled.contains(w.word.toCaseFolded())
            && !ignored.contains(w.word.toCaseFolded()))
            words.append(QVariantMap{
                {QStringLiteral("word"), w.word},
                {QStringLiteral("count"), w.count},
                {QStringLiteral("offset"), w.offset}});
    return QVariant(QVariantMap{
        {QStringLiteral("available"), true},
        {QStringLiteral("checker"), name},
        {QStringLiteral("error"), QString()},
        {QStringLiteral("words"), words},
        {QStringLiteral("truncated"), truncated}});
}

QVariant TextBackend::exportPdf(const QString& path, const QString& text,
                                const QString& title,
                                bool markdown) const {
    const QString full = expand(path.trimmed());
    auto fail = [](const QString& error) {
        return QVariant(QVariantMap{
            {QStringLiteral("ok"), false},
            {QStringLiteral("error"), error},
            {QStringLiteral("path"), QString()}});
    };
    if (full.isEmpty()) return fail(QStringLiteral("no path given"));
    if (!QDir().mkpath(QFileInfo(full).absolutePath()))
        return fail(QStringLiteral("could not create folder"));
    // Security batch336: QPdfWriter(path) truncates in place and
    // follows a planted symlink at the chosen destination, so
    // exporting to report.pdf overwrote whatever the link
    // pointed at (QSaveFile follows links too — verified). Build
    // the PDF in a temp file in the same folder and rename(2)
    // it over the chosen name: the rename replaces a link
    // itself, never its target, and a failed export leaves any
    // existing file byte-exact.
    QTemporaryFile out(QFileInfo(full).absolutePath()
                       + QStringLiteral("/.glass-export-XXXXXX"));
    out.setAutoRemove(false);
    if (!out.open())
        return fail(QStringLiteral("could not open the PDF for writing"));
    const QString tempPath = out.fileName();
    QPdfWriter writer(&out);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setPageMargins(QMarginsF(18, 18, 18, 18),
                          QPageLayout::Millimeter);
    writer.setTitle(title);
    writer.setCreator(QStringLiteral("Vision OS Text Editor"));
    ExportDocument doc;
    if (markdown) doc.setMarkdown(text);
    else doc.setPlainText(text);
    doc.setPageSize(writer.pageLayout().paintRectPixels(
                        writer.resolution()).size());
    QPainter painter(&writer);
    if (!painter.isActive()) {
        out.close();
        QFile::remove(tempPath);
        return fail(QStringLiteral("could not open the PDF for writing"));
    }
    // drawContents alone would clip everything past page one:
    // paint page by page with a translated clip.
    const QSizeF pageSize = doc.pageSize();
    const int pages = std::max(1, doc.pageCount());
    for (int page = 0; page < pages; ++page) {
        if (page > 0) writer.newPage();
        painter.save();
        painter.translate(0, -page * pageSize.height());
        doc.drawContents(&painter,
                         QRectF(0, page * pageSize.height(),
                                pageSize.width(), pageSize.height()));
        painter.restore();
    }
    painter.end();
    const bool flushed = out.flush();
    const qint64 written = out.size();
    out.close();
    // Keep an existing regular file's permissions; a fresh
    // export (or one replacing a link) gets ordinary 0644.
    const QFileInfo destInfo(full);
    QFile::setPermissions(tempPath,
        destInfo.isFile() && !destInfo.isSymLink()
            ? QFile::permissions(full)
            : QFileDevice::ReadOwner | QFileDevice::WriteOwner
                  | QFileDevice::ReadGroup | QFileDevice::ReadOther);
    if (!flushed || written == 0
            || std::rename(tempPath.toLocal8Bit().constData(),
                           full.toLocal8Bit().constData()) != 0) {
        QFile::remove(tempPath);
        return fail(QStringLiteral("PDF was not written"));
    }
    return QVariant(QVariantMap{
        {QStringLiteral("ok"), true},
        {QStringLiteral("error"), QString()},
        {QStringLiteral("path"), full}});
}

void TextBackend::writeSession(const QVariantList& tabs) {
    const QString path = sessionFilePath();
    if (path.isEmpty()) return;
    QList<textdepth::SessionEntry> entries;
    for (const QVariant& v : tabs) {
        const QVariantMap m = v.toMap();
        entries.append({m.value(QStringLiteral("path")).toString(),
                        m.value(QStringLiteral("cursor")).toInt(),
                        m.value(QStringLiteral("current")).toBool()});
    }
    const QByteArray bytes = textdepth::encodeSession(entries);
    if (bytes == QByteArray("[]")) { clearSession(); return; }
    writePrivateSnapshot(path, bytes);
}

QVariantList TextBackend::readSession() const {
    QByteArray raw;
    // Missing, non-regular or oversize snapshot: restore
    // nothing, and the editor still opens (batch461).
    if (!readBoundedSnapshot(sessionFilePath(),
                             kMaxSessionBytes, &raw))
        return QVariantList();
    QVariantList out;
    for (const textdepth::SessionEntry& e :
         textdepth::decodeSession(raw))
        out.append(QVariantMap{
            {QStringLiteral("path"), e.path},
            {QStringLiteral("cursor"), e.cursor},
            {QStringLiteral("current"), e.current}});
    return out;
}

void TextBackend::clearSession() {
    const QString path = sessionFilePath();
    if (!path.isEmpty()) QFile::remove(path);
}

// ---- Depth batch 3: depth2 ops, navigation, extraction,
// spell suggestions, print -------------------------------------
#include <QPrintDialog>
#include <QPrinterInfo>
#include <QPrinter>
#include <QSettings>
#include <QUuid>

QVariant TextBackend::depth2Op(const QString& text, int selectionStart,
                               int selectionEnd, const QString& op,
                               int arg, const QString& argText) const {
    return depthResult(textdepth2::applyDepth2(
        text, selectionStart, selectionEnd, op, arg, argText));
}

QVariant TextBackend::expandSelection(const QString& text, int start,
                                      int end) const {
    const textdepth2::Range r =
        textdepth2::expandSelection(text, start, end);
    return QVariant(QVariantMap{{QStringLiteral("start"), r.start},
                                {QStringLiteral("end"), r.end}});
}

int TextBackend::matchingBracket(const QString& text, int pos) const {
    return textdepth2::matchingBracket(text, pos);
}

QVariant TextBackend::bracketCheck(const QString& text) const {
    const textdepth2::BracketReport r =
        textdepth2::bracketBalance(text);
    return QVariant(QVariantMap{
        {QStringLiteral("balanced"), r.balanced},
        {QStringLiteral("error"), r.error},
        {QStringLiteral("offset"), r.offset},
        {QStringLiteral("line"), r.line},
        {QStringLiteral("pairs"), r.pairs}});
}

QVariantList TextBackend::extractItems(const QString& text) const {
    QVariantList out;
    for (const textdepth2::ExtractItem& item :
         textdepth2::extractItems(text))
        out.append(QVariantMap{
            {QStringLiteral("kind"), item.kind},
            {QStringLiteral("label"), item.label},
            {QStringLiteral("offset"), item.offset},
            {QStringLiteral("line"), item.line}});
    return out;
}

QVariant TextBackend::detectIndentation(const QString& text) const {
    const textdepth2::IndentReport r =
        textdepth2::detectIndentation(text);
    return QVariant(QVariantMap{
        {QStringLiteral("kind"), r.kind},
        {QStringLiteral("width"), r.width},
        {QStringLiteral("tabLines"), r.tabLines},
        {QStringLiteral("spaceLines"), r.spaceLines}});
}

QVariant TextBackend::readability(const QString& text) const {
    const textdepth2::Readability r = textdepth2::readability(text);
    return QVariant(QVariantMap{
        {QStringLiteral("ok"), r.ok},
        {QStringLiteral("flesch"), r.flesch},
        {QStringLiteral("grade"), r.grade},
        {QStringLiteral("words"), r.words},
        {QStringLiteral("sentences"), r.sentences}});
}

QString TextBackend::commentToken(const QString& path) const {
    return textdepth2::commentTokenForPath(path);
}

QVariant TextBackend::spellSuggest(const QString& word) const {
    auto unavailable = [](const QString& error) {
        return QVariant(QVariantMap{
            {QStringLiteral("available"), false},
            {QStringLiteral("checker"), QString()},
            {QStringLiteral("error"), error},
            {QStringLiteral("suggestions"), QVariantList()}});
    };
    // Same checker choice + fallback as spellCheck (batch67);
    // pipe mode ("-a") is the ispell protocol both speak.
    const SpellRun run =
        runSpellCheckers(word.toUtf8() + "\n", true);
    if (!run.anyInstalled)
        return unavailable(QStringLiteral(
            "no spell checker installed — install hunspell "
            "(plus a dictionary) for suggestions"));
    if (!run.ok) return unavailable(run.error);
    const QString& name = run.checker;
    QVariantList suggestions;
    for (const QString& s :
         textdepth2::parseSpellSuggestions(run.output))
        suggestions.append(s);
    return QVariant(QVariantMap{
        {QStringLiteral("available"), true},
        {QStringLiteral("checker"), name},
        {QStringLiteral("error"), QString()},
        {QStringLiteral("suggestions"), suggestions}});
}

void TextBackend::ignoreSpellWord(const QString& word) {
    QSettings settings;
    QStringList ignored =
        settings.value(QStringLiteral("ignoredSpellWords"))
            .toString().split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    if (!ignored.contains(word, Qt::CaseInsensitive)) {
        ignored.append(word);
        settings.setValue(QStringLiteral("ignoredSpellWords"),
                          ignored.join(QLatin1Char('\n')));
        settings.sync();
    }
}

int TextBackend::ignoredSpellCount() const {
    return int(QSettings()
                   .value(QStringLiteral("ignoredSpellWords"))
                   .toString()
                   .split(QLatin1Char('\n'), Qt::SkipEmptyParts)
                   .size());
}

void TextBackend::clearIgnoredSpellWords() {
    QSettings settings;
    settings.remove(QStringLiteral("ignoredSpellWords"));
    settings.sync();
}

QVariant TextBackend::printDocument(const QString& text,
                                    const QString& title,
                                    bool markdown) const {
    // Real platform print dialog (CUPS queues, print-to-file);
    // cancelling is reported as cancelled, never as an error.
    QPrinter printer(QPrinter::HighResolution);
    printer.setDocName(title);
    printer.setCreator(QStringLiteral("Vision OS Text Editor"));
    QPrintDialog dialog(&printer);
    dialog.setWindowTitle(QStringLiteral("Print"));
    if (dialog.exec() != QDialog::Accepted)
        return QVariant(QVariantMap{
            {QStringLiteral("ok"), false},
            {QStringLiteral("cancelled"), true},
            {QStringLiteral("error"), QString()}});
    ExportDocument doc; // batch336: no local-image embed
    if (markdown) doc.setMarkdown(text);
    else doc.setPlainText(text);
    doc.setPageSize(printer.pageRect(QPrinter::DevicePixel).size());
    doc.print(&printer);
    return QVariant(QVariantMap{
        {QStringLiteral("ok"), true},
        {QStringLiteral("cancelled"), false},
        {QStringLiteral("error"), QString()}});
}

QVariantList TextBackend::printers() const {
    QVariantList out;
    const QString def = QPrinterInfo::defaultPrinterName();
    for (const QPrinterInfo& info : QPrinterInfo::availablePrinters()) {
        QVariantMap m;
        m[QStringLiteral("name")] = info.printerName();
        m[QStringLiteral("description")] = info.description();
        m[QStringLiteral("isDefault")] = info.printerName() == def;
        out << m;
    }
    return out;
}

QVariant TextBackend::printToPrinter(const QString& printerName,
                                     int copies, const QString& text,
                                     const QString& title,
                                     bool markdown) const {
    const QPrinterInfo info = QPrinterInfo::printerInfo(printerName);
    if (info.isNull())
        return QVariant(QVariantMap{
            {QStringLiteral("ok"), false},
            {QStringLiteral("cancelled"), false},
            {QStringLiteral("error"),
             QStringLiteral("printer not found: %1").arg(printerName)}});
    QPrinter printer(info, QPrinter::HighResolution);
    printer.setDocName(title);
    printer.setCreator(QStringLiteral("Vision OS Text Editor"));
    printer.setCopyCount(qBound(1, copies, 99));
    ExportDocument doc; // batch336: no local-image embed
    if (markdown) doc.setMarkdown(text);
    else doc.setPlainText(text);
    doc.setPageSize(printer.pageRect(QPrinter::DevicePixel).size());
    doc.print(&printer);
    return QVariant(QVariantMap{
        {QStringLiteral("ok"), true},
        {QStringLiteral("cancelled"), false},
        {QStringLiteral("error"), QString()}});
}

QString TextBackend::newUuid() const {
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QString TextBackend::loremIpsum() const {
    return textdepth2::loremIpsum();
}

// ---- Depth batch 4: depth3 ops, counting/extraction,
// character codes, checksums, password/lorem inserts ----------
#include <QRandomGenerator>

QVariant TextBackend::depth3Op(const QString& text, int selectionStart,
                               int selectionEnd, const QString& op,
                               int arg, const QString& argText) const {
    return depthResult(textdepth3::applyDepth3(
        text, selectionStart, selectionEnd, op, arg, argText));
}

QVariant TextBackend::countOccurrences(const QString& text,
                                       const QString& needle) const {
    const textdepth3::Occurrences r =
        textdepth3::countOccurrences(text, needle);
    return QVariant(QVariantMap{
        {QStringLiteral("count"), r.count},
        {QStringLiteral("firstOffset"), r.firstOffset}});
}

namespace {
QVariantList extractVariant(
    const QList<textdepth2::ExtractItem>& items) {
    QVariantList out;
    for (const textdepth2::ExtractItem& item : items)
        out.append(QVariantMap{
            {QStringLiteral("kind"), item.kind},
            {QStringLiteral("label"), item.label},
            {QStringLiteral("offset"), item.offset},
            {QStringLiteral("line"), item.line}});
    return out;
}
} // namespace

QVariantList TextBackend::extractNumbers(const QString& text) const {
    return extractVariant(textdepth3::extractNumbers(text));
}

QVariantList TextBackend::extractDates(const QString& text) const {
    return extractVariant(textdepth3::extractDates(text));
}

QVariant TextBackend::charCodes(const QString& text) const {
    if (text.isEmpty())
        return QVariant(QVariantMap{
            {QStringLiteral("ok"), false},
            {QStringLiteral("error"),
             QStringLiteral("select text first")},
            {QStringLiteral("report"), QString()},
            {QStringLiteral("count"), 0},
            {QStringLiteral("truncated"), false}});
    const textdepth3::CharCodes r = textdepth3::charCodes(text);
    return QVariant(QVariantMap{
        {QStringLiteral("ok"), true},
        {QStringLiteral("error"), QString()},
        {QStringLiteral("report"), r.report},
        {QStringLiteral("count"), r.count},
        {QStringLiteral("truncated"), r.truncated}});
}

int TextBackend::goToPercentOffset(const QString& text, int pct) const {
    return textdepth3::offsetForPercent(text, pct);
}

QString TextBackend::checksum(const QString& text,
                              const QString& algorithm) const {
    return textdepth3::checksumHex(text, algorithm);
}

QString TextBackend::generatePassword(int length) const {
    // System CSPRNG, never a seeded PRNG: a generated password
    // must not be reproducible from anything in the document.
    QRandomGenerator* rng = QRandomGenerator::system();
    return textdepth3::generatePassword(
        length, [rng](int n) { return int(rng->bounded(quint32(n))); });
}

QString TextBackend::loremParagraphs(int count) const {
    return textdepth3::loremParagraphs(count);
}

// ---- Depth batch 5: depth4 ops, paragraph jump, reports,
// clipboard comparison ----------------------------------------
QVariant TextBackend::depth4Op(const QString& text, int selectionStart,
                               int selectionEnd, const QString& op,
                               int arg, const QString& argText) const {
    return depthResult(textdepth4::applyDepth4(
        text, selectionStart, selectionEnd, op, arg, argText));
}

int TextBackend::paragraphJump(const QString& text, int pos,
                               bool forward) const {
    return textdepth4::paragraphJumpOffset(text, pos, forward);
}

QString TextBackend::wordFrequencyReport(const QString& text,
                                         int limit) const {
    return textdepth4::wordFrequencyReport(text, limit);
}

QVariant TextBackend::textInsights(const QString& text) const {
    const textdepth4::Insights r = textdepth4::textInsights(text);
    return QVariant(QVariantMap{
        {QStringLiteral("totalWords"), r.totalWords},
        {QStringLiteral("uniqueWords"), r.uniqueWords},
        {QStringLiteral("averageWordLength"), r.averageWordLength},
        {QStringLiteral("longestWord"), r.longestWord},
        {QStringLiteral("speakingMinutes"), r.speakingMinutes}});
}

QVariant TextBackend::compareWithClipboard(const QString& text) const {
    const QString clip = QGuiApplication::clipboard()
        ? QGuiApplication::clipboard()->text() : QString();
    if (clip.isEmpty())
        return QVariant(QVariantMap{
            {QStringLiteral("ok"), false},
            {QStringLiteral("error"),
             QStringLiteral("the clipboard has no text to compare")},
            {QStringLiteral("identical"), false},
            {QStringLiteral("added"), 0},
            {QStringLiteral("removed"), 0},
            {QStringLiteral("text"), QString()}});
    QString old = clip;
    old.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    old.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    const textdepth::DiffResult d = textdepth::diffLines(old, text);
    return QVariant(QVariantMap{
        {QStringLiteral("ok"), true},
        {QStringLiteral("error"), QString()},
        {QStringLiteral("identical"), d.identical},
        {QStringLiteral("added"), d.added},
        {QStringLiteral("removed"), d.removed},
        {QStringLiteral("text"), d.text}});
}

// TextEdit has no lineHeight property in QML (assigning one is a
// fatal load error -- the window never opens). Leading lives on
// the document's block formats instead: merge the proportional
// factor into every block that lacks it. No-op when already set,
// so calling this on every text change neither pollutes the undo
// stack nor flips the modified flag; a fresh paragraph inherits
// its predecessor's block format, paste/load are the cases caught.
void TextBackend::applyLineHeight(QObject* document, qreal factor) {
    auto* quickDoc = qobject_cast<QQuickTextDocument*>(document);
    if (!quickDoc || !quickDoc->textDocument() || factor <= 0) return;
    QTextDocument* doc = quickDoc->textDocument();
    bool needed = false;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        const QTextBlockFormat f = b.blockFormat();
        if (f.lineHeightType() != QTextBlockFormat::ProportionalHeight
            || qAbs(f.lineHeight() - factor * 100.0) > 0.5) {
            needed = true; break;
        }
    }
    if (!needed) return;
    const bool wasModified = doc->isModified();
    QTextCursor cursor(doc);
    cursor.beginEditBlock();
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        QTextBlockFormat fmt;
        fmt.setLineHeight(factor * 100.0,
                          QTextBlockFormat::ProportionalHeight);
        QTextCursor bc(b);
        bc.mergeBlockFormat(fmt);
    }
    cursor.endEditBlock();
    doc->setModified(wasModified);
}
