#include "docview.h"
#include "archivebrowse.h"
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QXmlStreamReader>
#include <algorithm>
#include <sys/stat.h>

namespace DocView {
namespace {

// Caps: a hostile or merely huge document must not hang or OOM
// the viewer (same discipline as Files preview / ArchiveBrowse).
constexpr qint64 kMaxFileBytes = 512LL * 1024 * 1024;
constexpr qint64 kMaxXmlBytes = 32LL * 1024 * 1024;
constexpr qint64 kMaxTextBytes = 4LL * 1024 * 1024;
constexpr int kMaxSections = 512;
constexpr int kMaxLines = 20000;
constexpr int kMaxChars = 2000000;
constexpr int kToolTimeoutMs = 15000;

bool isRegularFile(const QString& path) {
    struct stat st {};
    return ::stat(path.toUtf8().constData(), &st) == 0
        && S_ISREG(st.st_mode);
}

QString suffixOf(const QString& path) {
    return QFileInfo(path).suffix().toLower();
}

Document fail(const QString& kind, const QString& title,
              const QString& error) {
    Document d;
    d.kind = kind;
    d.title = title;
    d.error = error;
    return d;
}

// Trusted tool resolution, mirroring archivebrowse/filesmodel:
// a ~/.local/bin shadow named pdftoppm must never run as the
// system renderer. Harness fixtures under /tmp may append PATH
// only through the same trusted dirs (tests install real tools).
QString trustedExe(const QString& name) {
    for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                          "/usr/sbin", "/usr/bin", "/sbin", "/bin"}) {
        const QString cand = QLatin1String(d) + QLatin1Char('/') + name;
        if (QFileInfo(cand).isExecutable()) return cand;
    }
    return {};
}

struct ToolResult {
    bool ok = false;
    QByteArray out;
    QString error;
};

ToolResult runTool(const QString& name, const QStringList& args,
                   int maxOut = 4 * 1024 * 1024) {
    ToolResult r;
    const QString exe = trustedExe(name);
    if (exe.isEmpty()) {
        r.error = QStringLiteral(
            "%1 is not installed, so this document cannot be "
            "rendered. Reinstall or update Vision OS to restore "
            "the built-in viewer.").arg(name);
        return r;
    }
    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    for (const QString& key : env.keys())
        if (key.startsWith(QStringLiteral("LD_"))
            || key.startsWith(QStringLiteral("DYLD_")))
            env.remove(key);
    env.insert(QStringLiteral("PATH"),
               QStringLiteral("/usr/local/sbin:/usr/local/bin:"
                              "/usr/sbin:/usr/bin:/sbin:/bin"));
    proc.setProcessEnvironment(env);
    proc.setProgram(exe);
    proc.setArguments(args);
    proc.start(QIODevice::ReadOnly);
    if (!proc.waitForStarted(5000)) {
        r.error = QStringLiteral("Could not start %1.").arg(name);
        return r;
    }
    // Drain both channels; kill on timeout so a malformed PDF
    // can never wedge the viewer.
    QByteArray err;
    const qint64 deadline = QDateTime::currentMSecsSinceEpoch()
        + kToolTimeoutMs;
    while (proc.state() != QProcess::NotRunning) {
        if (QDateTime::currentMSecsSinceEpoch() > deadline) {
            proc.kill();
            proc.waitForFinished(2000);
            r.error = QStringLiteral(
                "This document took too long to render and was "
                "stopped. It may be damaged.");
            return r;
        }
        proc.waitForReadyRead(100);
        if (r.out.size() <= maxOut) r.out += proc.readAllStandardOutput();
        else proc.readAllStandardOutput();
        if (err.size() < 65536) err += proc.readAllStandardError();
        else proc.readAllStandardError();
    }
    r.out += proc.readAllStandardOutput();
    err += proc.readAllStandardError();
    if (proc.exitStatus() != QProcess::NormalExit
        || proc.exitCode() != 0) {
        const QString detail = QString::fromUtf8(err).trimmed()
                                   .section(QLatin1Char('\n'), 0, 0)
                                   .left(200);
        r.error = detail.isEmpty()
            ? QStringLiteral("This document could not be read. "
                             "It may be damaged or password-"
                             "protected.")
            : QStringLiteral("This document could not be read: %1")
                  .arg(detail);
        return r;
    }
    r.ok = true;
    return r;
}

// ---- zip payload access (OOXML / ODF / EPUB) ----------------

struct ZipDoc {
    bool ok = false;
    QString error;
    QHash<QString, ArchiveBrowse::Entry> entries;
};

ZipDoc openZip(const QString& path) {
    ZipDoc z;
    const auto listing = ArchiveBrowse::listZipArchive(path, 20000);
    if (!listing.ok) {
        z.error = listing.error;
        return z;
    }
    for (const auto& e : listing.entries)
        if (!e.isDir) z.entries.insert(e.path, e);
    z.ok = true;
    return z;
}

QByteArray zipEntry(const QString& path, const ZipDoc& z,
                    const QString& name, QString* error) {
    const auto it = z.entries.constFind(name);
    if (it == z.entries.constEnd()) {
        if (error) *error = QStringLiteral("missing %1").arg(name);
        return {};
    }
    if (it->size > kMaxXmlBytes) {
        if (error)
            *error = QStringLiteral("%1 is too large to preview "
                                    "safely.").arg(name);
        return {};
    }
    const auto got = ArchiveBrowse::extractEntry(path, *it,
                                                 kMaxXmlBytes);
    if (!got.ok) {
        if (error) *error = got.error;
        return {};
    }
    return got.data;
}

// Reject DTD entity declarations outright: QXmlStreamReader
// does not fetch external entities, but internal-entity
// expansion ("billion laughs") must not reach the parser.
bool xmlSafe(const QByteArray& xml) {
    const QByteArray head = xml.left(65536).toLower();
    return !head.contains("<!entity");
}

QString cleanLine(QString s) {
    s.replace(QChar(0x00A0), QLatin1Char(' '));
    return s.simplified();
}

struct Accumulator {
    Document doc;
    int lines = 0;
    int chars = 0;
    void section(const QString& heading) {
        if (doc.sections.size() >= kMaxSections) {
            doc.truncated = true;
            return;
        }
        doc.sections.append({heading, {}});
    }
    void line(const QString& text) {
        const QString t = text.trimmed();
        if (t.isEmpty()) return;
        if (doc.sections.isEmpty()) section(QString());
        if (lines >= kMaxLines || chars >= kMaxChars) {
            doc.truncated = true;
            return;
        }
        doc.sections.last().lines.append(t.left(10000));
        ++lines;
        chars += t.size();
    }
};

// Generic OOXML/ODF paragraph walk: collect text of the named
// paragraph elements, honouring tab/break child elements.
// `paraNames`/`textNames` are local names (namespace-agnostic:
// w:p/a:p/text:p all read as "p" via name()).
void walkParagraphs(const QByteArray& xml, Accumulator& acc,
                    const QSet<QString>& paraNames,
                    const QSet<QString>& textNames,
                    const QString& headingPrefix = QString()) {
    QXmlStreamReader r(xml);
    int paraDepth = -1;
    QString cur;
    bool inHeading = false;
    while (!r.atEnd()) {
        const auto tok = r.readNext();
        if (tok == QXmlStreamReader::StartElement) {
            const QString n = r.name().toString();
            if (paraDepth < 0 && paraNames.contains(n)) {
                paraDepth = 0;
                cur.clear();
                inHeading = n == QStringLiteral("h");
                // docx heading style: w:pStyle w:val="Heading1"
                continue;
            }
            if (paraDepth >= 0) {
                ++paraDepth;
                if (n == QStringLiteral("tab")) cur += QLatin1Char('\t');
                else if (n == QStringLiteral("br")
                         || n == QStringLiteral("line-break"))
                    cur += QLatin1Char('\n');
                else if (n == QStringLiteral("s")) cur += QLatin1Char(' ');
                else if (n == QStringLiteral("pStyle")) {
                    const QString v = r.attributes()
                        .value(QStringLiteral("val")).toString();
                    if (v.startsWith(QStringLiteral("Heading"),
                                     Qt::CaseInsensitive)
                        || v.startsWith(QStringLiteral("Title"),
                                        Qt::CaseInsensitive))
                        inHeading = true;
                }
            }
        } else if (tok == QXmlStreamReader::Characters) {
            if (paraDepth >= 0) cur += r.text().toString();
        } else if (tok == QXmlStreamReader::EndElement) {
            if (paraDepth == 0
                && paraNames.contains(r.name().toString())) {
                const QString t = cleanLine(cur);
                if (!t.isEmpty()) {
                    if (inHeading) acc.section(headingPrefix + t);
                    else acc.line(t);
                }
                paraDepth = -1;
            } else if (paraDepth > 0) {
                --paraDepth;
            }
        }
    }
    (void)textNames;
}

QString coreTitle(const QString& path, const ZipDoc& z) {
    QString err;
    const QByteArray xml = zipEntry(path, z,
        QStringLiteral("docProps/core.xml"), &err);
    if (xml.isEmpty() || !xmlSafe(xml)) return {};
    QXmlStreamReader r(xml);
    while (!r.atEnd()) {
        if (r.readNext() == QXmlStreamReader::StartElement
            && r.name() == QStringLiteral("title"))
            return cleanLine(r.readElementText());
    }
    return {};
}

Document loadDocx(const QString& path, const QString& title) {
    const ZipDoc z = openZip(path);
    if (!z.ok) return fail(QStringLiteral("word"), title, z.error);
    QString err;
    const QByteArray xml = zipEntry(path, z,
        QStringLiteral("word/document.xml"), &err);
    if (xml.isEmpty() || !xmlSafe(xml))
        return fail(QStringLiteral("word"), title,
            QStringLiteral("This Word document could not be read "
                           "(%1). It may be damaged.").arg(err));
    Accumulator acc;
    acc.doc.ok = true;
    acc.doc.kind = QStringLiteral("word");
    acc.doc.title = coreTitle(path, z);
    if (acc.doc.title.isEmpty()) acc.doc.title = title;
    acc.doc.note = QStringLiteral(
        "Reading view — text, headings and tables; original "
        "layout and fonts are not reproduced.");
    walkParagraphs(xml, acc, {QStringLiteral("p")}, {});
    if (acc.lines == 0 && acc.doc.sections.isEmpty())
        acc.line(QStringLiteral("(This document contains no "
                                "readable text.)"));
    return acc.doc;
}

int slideNumber(const QString& name) {
    static const QRegularExpression re(
        QStringLiteral("slide(\\d+)\\.xml$"));
    const auto m = re.match(name);
    return m.hasMatch() ? m.captured(1).toInt() : 0;
}

Document loadPptx(const QString& path, const QString& title) {
    const ZipDoc z = openZip(path);
    if (!z.ok) return fail(QStringLiteral("slides"), title, z.error);
    QStringList slides;
    for (const QString& name : z.entries.keys())
        if (name.startsWith(QStringLiteral("ppt/slides/slide"))
            && name.endsWith(QStringLiteral(".xml")))
            slides.append(name);
    std::sort(slides.begin(), slides.end(),
              [](const QString& a, const QString& b) {
                  return slideNumber(a) < slideNumber(b);
              });
    if (slides.isEmpty())
        return fail(QStringLiteral("slides"), title,
            QStringLiteral("This presentation contains no slides "
                           "the viewer can read. It may be "
                           "damaged."));
    Accumulator acc;
    acc.doc.ok = true;
    acc.doc.kind = QStringLiteral("slides");
    acc.doc.title = coreTitle(path, z);
    if (acc.doc.title.isEmpty()) acc.doc.title = title;
    acc.doc.note = QStringLiteral(
        "Reading view — slide text in order; design, images "
        "and animations are not reproduced.");
    int n = 0;
    for (const QString& name : slides) {
        ++n;
        QString err;
        const QByteArray xml = zipEntry(path, z, name, &err);
        acc.section(QStringLiteral("Slide %1").arg(n));
        if (xml.isEmpty() || !xmlSafe(xml)) {
            acc.line(QStringLiteral("(Slide could not be read.)"));
            continue;
        }
        // First paragraph is conventionally the slide title:
        // promote it into the heading.
        Accumulator one;
        one.lines = acc.lines;
        one.chars = acc.chars;
        one.section(QString());
        walkParagraphs(xml, one, {QStringLiteral("p")}, {});
        QStringList lines;
        for (const auto& s : one.doc.sections) lines += s.lines;
        if (!lines.isEmpty()) {
            acc.doc.sections.last().heading =
                QStringLiteral("Slide %1 — %2").arg(n).arg(lines.first());
            lines.removeFirst();
        }
        for (const QString& l : lines) acc.line(l);
        if (lines.isEmpty())
            acc.line(QStringLiteral("(No text on this slide.)"));
    }
    return acc.doc;
}

QStringList sharedStrings(const QString& path, const ZipDoc& z) {
    QStringList out;
    QString err;
    const QByteArray xml = zipEntry(path, z,
        QStringLiteral("xl/sharedStrings.xml"), &err);
    if (xml.isEmpty() || !xmlSafe(xml)) return out;
    QXmlStreamReader r(xml);
    int depth = -1;
    QString cur;
    while (!r.atEnd()) {
        const auto tok = r.readNext();
        if (tok == QXmlStreamReader::StartElement) {
            if (depth < 0 && r.name() == QStringLiteral("si")) {
                depth = 0; cur.clear();
            } else if (depth >= 0) ++depth;
        } else if (tok == QXmlStreamReader::Characters && depth >= 0) {
            cur += r.text().toString();
        } else if (tok == QXmlStreamReader::EndElement && depth >= 0) {
            if (depth == 0 && r.name() == QStringLiteral("si")) {
                out.append(cleanLine(cur));
                depth = -1;
                if (out.size() >= 100000) break;
            } else --depth;
        }
    }
    return out;
}

Document loadXlsx(const QString& path, const QString& title) {
    const ZipDoc z = openZip(path);
    if (!z.ok) return fail(QStringLiteral("sheet"), title, z.error);
    // Sheet order + names from workbook.xml, targets via rels.
    QString err;
    const QByteArray wb = zipEntry(path, z,
        QStringLiteral("xl/workbook.xml"), &err);
    if (wb.isEmpty() || !xmlSafe(wb))
        return fail(QStringLiteral("sheet"), title,
            QStringLiteral("This spreadsheet could not be read "
                           "(%1). It may be damaged.").arg(err));
    QHash<QString, QString> relTarget;
    const QByteArray rels = zipEntry(path, z,
        QStringLiteral("xl/_rels/workbook.xml.rels"), &err);
    if (!rels.isEmpty() && xmlSafe(rels)) {
        QXmlStreamReader r(rels);
        while (!r.atEnd()) {
            if (r.readNext() == QXmlStreamReader::StartElement
                && r.name() == QStringLiteral("Relationship")) {
                const auto a = r.attributes();
                QString target = a.value(QStringLiteral("Target"))
                                     .toString();
                if (!target.startsWith(QStringLiteral("xl/"))
                    && !target.startsWith(QLatin1Char('/')))
                    target = QStringLiteral("xl/") + target;
                target.remove(0, target.startsWith(QLatin1Char('/'))
                                     ? 1 : 0);
                relTarget.insert(
                    a.value(QStringLiteral("Id")).toString(), target);
            }
        }
    }
    struct SheetRef { QString name; QString target; };
    QList<SheetRef> sheets;
    {
        QXmlStreamReader r(wb);
        while (!r.atEnd()) {
            if (r.readNext() == QXmlStreamReader::StartElement
                && r.name() == QStringLiteral("sheet")) {
                const auto a = r.attributes();
                QString rid;
                for (const auto& at : a)
                    if (at.name() == QStringLiteral("id"))
                        rid = at.value().toString();
                sheets.append({a.value(QStringLiteral("name"))
                                   .toString(),
                               relTarget.value(rid)});
            }
        }
    }
    if (sheets.isEmpty()) { // fall back to worksheet parts
        QStringList parts;
        for (const QString& name : z.entries.keys())
            if (name.startsWith(QStringLiteral("xl/worksheets/"))
                && name.endsWith(QStringLiteral(".xml")))
                parts.append(name);
        std::sort(parts.begin(), parts.end());
        for (const QString& p : parts)
            sheets.append({QFileInfo(p).completeBaseName(), p});
    }
    if (sheets.isEmpty())
        return fail(QStringLiteral("sheet"), title,
            QStringLiteral("This spreadsheet contains no sheets "
                           "the viewer can read."));
    const QStringList shared = sharedStrings(path, z);
    Accumulator acc;
    acc.doc.ok = true;
    acc.doc.kind = QStringLiteral("sheet");
    acc.doc.title = coreTitle(path, z);
    if (acc.doc.title.isEmpty()) acc.doc.title = title;
    acc.doc.note = QStringLiteral(
        "Reading view — cell values as last saved; formulas are "
        "shown only where no saved value exists.");
    for (const SheetRef& sheet : sheets) {
        acc.section(sheet.name.isEmpty()
                        ? QStringLiteral("Sheet") : sheet.name);
        const QByteArray xml = zipEntry(path, z, sheet.target, &err);
        if (xml.isEmpty() || !xmlSafe(xml)) {
            acc.line(QStringLiteral("(Sheet could not be read.)"));
            continue;
        }
        QXmlStreamReader r(xml);
        QStringList row;
        QString cellType, cellRef, cellText, formula;
        bool inCell = false, inValue = false, inFormula = false;
        int rows = 0;
        auto flushRow = [&] {
            while (!row.isEmpty() && row.last().isEmpty())
                row.removeLast();
            if (!row.isEmpty()) {
                if (rows < 2000) acc.line(row.join(QLatin1Char('\t')));
                else acc.doc.truncated = true;
                ++rows;
            }
            row.clear();
        };
        while (!r.atEnd()) {
            const auto tok = r.readNext();
            if (tok == QXmlStreamReader::StartElement) {
                const QString n = r.name().toString();
                if (n == QStringLiteral("c")) {
                    inCell = true;
                    cellType = r.attributes()
                        .value(QStringLiteral("t")).toString();
                    cellRef = r.attributes()
                        .value(QStringLiteral("r")).toString();
                    cellText.clear(); formula.clear();
                } else if (inCell && n == QStringLiteral("v")) {
                    inValue = true;
                } else if (inCell && n == QStringLiteral("f")) {
                    inFormula = true;
                } else if (inCell && n == QStringLiteral("t")) {
                    inValue = true; // inlineStr text
                }
            } else if (tok == QXmlStreamReader::Characters) {
                if (inFormula) formula += r.text().toString();
                else if (inValue) cellText += r.text().toString();
            } else if (tok == QXmlStreamReader::EndElement) {
                const QString n = r.name().toString();
                if (n == QStringLiteral("v")
                    || n == QStringLiteral("t")) inValue = false;
                else if (n == QStringLiteral("f")) inFormula = false;
                else if (n == QStringLiteral("c") && inCell) {
                    inCell = false;
                    QString value = cleanLine(cellText);
                    if (cellType == QStringLiteral("s")) {
                        bool okNum = false;
                        const int idx = value.toInt(&okNum);
                        value = okNum && idx >= 0
                                        && idx < shared.size()
                                    ? shared.at(idx) : QString();
                    } else if (value.isEmpty()
                               && !formula.trimmed().isEmpty()) {
                        value = QLatin1Char('=') + formula.trimmed();
                    }
                    // Column from the cell reference (B3 -> 1)
                    // so sparse rows keep their shape.
                    int col = 0;
                    for (const QChar ch : cellRef) {
                        if (!ch.isLetter()) break;
                        col = col * 26
                            + (ch.toUpper().unicode() - 'A' + 1);
                    }
                    col = qMax(0, col - 1);
                    if (col < 64) {
                        while (row.size() <= col) row.append(QString());
                        row[col] = value;
                    }
                } else if (n == QStringLiteral("row")) {
                    flushRow();
                }
            }
        }
        flushRow();
        if (rows == 0)
            acc.line(QStringLiteral("(Empty sheet.)"));
    }
    return acc.doc;
}

// ODF (odt/odp/ods): one content.xml. Slides are draw:page,
// sheets are table:table, body text is text:h / text:p with
// table rows flattened tab-joined.
Document loadOdf(const QString& path, const QString& title,
                 const QString& kind) {
    const ZipDoc z = openZip(path);
    if (!z.ok) return fail(kind, title, z.error);
    QString err;
    const QByteArray xml = zipEntry(path, z,
        QStringLiteral("content.xml"), &err);
    if (xml.isEmpty() || !xmlSafe(xml))
        return fail(kind, title,
            QStringLiteral("This document could not be read "
                           "(%1). It may be damaged.").arg(err));
    Accumulator acc;
    acc.doc.ok = true;
    acc.doc.kind = kind;
    acc.doc.title = title;
    acc.doc.note = QStringLiteral(
        "Reading view — text in document order; original "
        "layout and fonts are not reproduced.");
    QXmlStreamReader r(xml);
    int page = 0;
    QStringList row;
    QString cell, para;
    int paraDepth = -1, cellDepth = -1;
    bool inRow = false;
    while (!r.atEnd()) {
        const auto tok = r.readNext();
        const QString n = r.name().toString();
        const QString prefix = r.prefix().toString();
        if (tok == QXmlStreamReader::StartElement) {
            if (prefix == QStringLiteral("draw")
                && n == QStringLiteral("page")) {
                acc.section(QStringLiteral("Slide %1").arg(++page));
            } else if (prefix == QStringLiteral("table")
                       && n == QStringLiteral("table")) {
                const QString name = r.attributes()
                    .value(QStringLiteral("name")).toString();
                if (kind == QStringLiteral("sheet"))
                    acc.section(name.isEmpty()
                                    ? QStringLiteral("Sheet") : name);
            } else if (prefix == QStringLiteral("table")
                       && n == QStringLiteral("table-row")) {
                inRow = true; row.clear();
            } else if (inRow && prefix == QStringLiteral("table")
                       && n == QStringLiteral("table-cell")) {
                cellDepth = 0; cell.clear();
            } else if (paraDepth < 0 && prefix == QStringLiteral("text")
                       && (n == QStringLiteral("p")
                           || n == QStringLiteral("h"))) {
                paraDepth = 0; para.clear();
            } else if (paraDepth >= 0) {
                ++paraDepth;
                if (n == QStringLiteral("tab")) para += QLatin1Char('\t');
                else if (n == QStringLiteral("line-break"))
                    para += QLatin1Char('\n');
                else if (n == QStringLiteral("s")) para += QLatin1Char(' ');
            }
            if (cellDepth > 0) ++cellDepth;
        } else if (tok == QXmlStreamReader::Characters) {
            if (paraDepth >= 0) para += r.text().toString();
        } else if (tok == QXmlStreamReader::EndElement) {
            if (paraDepth == 0 && prefix == QStringLiteral("text")
                && (n == QStringLiteral("p")
                    || n == QStringLiteral("h"))) {
                const QString t = cleanLine(para);
                if (cellDepth >= 0) {
                    if (!cell.isEmpty() && !t.isEmpty())
                        cell += QLatin1Char(' ');
                    cell += t;
                } else if (!t.isEmpty()) {
                    if (n == QStringLiteral("h")) acc.section(t);
                    else acc.line(t);
                }
                paraDepth = -1;
            } else if (paraDepth > 0) {
                --paraDepth;
            }
            if (cellDepth == 0 && prefix == QStringLiteral("table")
                && n == QStringLiteral("table-cell")) {
                row.append(cleanLine(cell));
                cellDepth = -1;
            } else if (cellDepth > 0) {
                --cellDepth;
            }
            if (inRow && prefix == QStringLiteral("table")
                && n == QStringLiteral("table-row")) {
                while (!row.isEmpty() && row.last().isEmpty())
                    row.removeLast();
                if (!row.isEmpty())
                    acc.line(row.join(QLatin1Char('\t')));
                inRow = false;
            }
        }
    }
    if (acc.lines == 0 && acc.doc.sections.isEmpty())
        acc.line(QStringLiteral("(This document contains no "
                                "readable text.)"));
    return acc.doc;
}

Document loadEpub(const QString& path, const QString& title) {
    const ZipDoc z = openZip(path);
    if (!z.ok) return fail(QStringLiteral("book"), title, z.error);
    QStringList chapters;
    for (const QString& name : z.entries.keys())
        if (name.endsWith(QStringLiteral(".xhtml"))
            || name.endsWith(QStringLiteral(".html"))
            || name.endsWith(QStringLiteral(".htm")))
            chapters.append(name);
    std::sort(chapters.begin(), chapters.end());
    if (chapters.isEmpty())
        return fail(QStringLiteral("book"), title,
            QStringLiteral("This book contains no chapters the "
                           "viewer can read."));
    Accumulator acc;
    acc.doc.ok = true;
    acc.doc.kind = QStringLiteral("book");
    acc.doc.title = title;
    acc.doc.note = QStringLiteral(
        "Reading view — chapter text in file order.");
    for (const QString& name : chapters) {
        QString err;
        const QByteArray xml = zipEntry(path, z, name, &err);
        if (xml.isEmpty() || !xmlSafe(xml)) continue;
        acc.section(QFileInfo(name).completeBaseName());
        walkParagraphs(xml, acc,
                       {QStringLiteral("p"), QStringLiteral("h1"),
                        QStringLiteral("h2"), QStringLiteral("h3"),
                        QStringLiteral("li")}, {});
    }
    if (acc.lines == 0)
        return fail(QStringLiteral("book"), title,
            QStringLiteral("This book contains no readable text."));
    return acc.doc;
}

Document loadPdf(const QString& path, const QString& title) {
    const ToolResult info = runTool(
        QStringLiteral("pdfinfo"), {path});
    if (!info.ok)
        return fail(QStringLiteral("pdf"), title, info.error);
    Document doc;
    doc.ok = true;
    doc.kind = QStringLiteral("pdf");
    doc.title = title;
    for (const QString& line :
         QString::fromUtf8(info.out).split(QLatin1Char('\n'))) {
        if (line.startsWith(QStringLiteral("Pages:")))
            doc.pageCount = line.section(QLatin1Char(':'), 1)
                                .trimmed().toInt();
        else if (line.startsWith(QStringLiteral("Title:"))) {
            const QString t = line.section(QLatin1Char(':'), 1)
                                  .trimmed();
            if (!t.isEmpty()) doc.title = t;
        }
    }
    if (doc.pageCount <= 0)
        return fail(QStringLiteral("pdf"), title,
            QStringLiteral("This PDF could not be read. It may "
                           "be damaged or password-protected."));
    doc.note = QStringLiteral("%1 page%2")
                   .arg(doc.pageCount)
                   .arg(doc.pageCount == 1 ? QString()
                                           : QStringLiteral("s"));
    // First-pages text for Quick Look / copy; rendering is the
    // real view (renderPdfPage).
    const ToolResult text = runTool(
        QStringLiteral("pdftotext"),
        {QStringLiteral("-f"), QStringLiteral("1"),
         QStringLiteral("-l"), QStringLiteral("3"), path,
         QStringLiteral("-")});
    if (text.ok && !text.out.trimmed().isEmpty()) {
        Accumulator acc;
        acc.doc = doc;
        for (const QString& line :
             QString::fromUtf8(text.out).split(QLatin1Char('\n')))
            acc.line(line);
        doc = acc.doc;
    }
    return doc;
}

Document loadText(const QString& path, const QString& title,
                  const QString& suffix) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return fail(QStringLiteral("text"), title,
                    QStringLiteral("This file could not be opened."));
    const QByteArray head = f.read(kMaxTextBytes);
    Accumulator acc;
    acc.doc.ok = true;
    acc.doc.kind = QStringLiteral("text");
    acc.doc.title = title;
    acc.doc.truncated = f.size() > head.size();
    QString text;
    if (suffix == QStringLiteral("rtf")) {
        // Minimal RTF: drop groups' control words, keep text.
        text = QString::fromUtf8(head);
        text.remove(QRegularExpression(
            QStringLiteral("\\\\[a-zA-Z]+-?\\d* ?")));
        text.remove(QLatin1Char('{'));
        text.remove(QLatin1Char('}'));
        acc.doc.note = QStringLiteral(
            "Reading view — RTF formatting is not reproduced.");
    } else {
        if (head.contains('\0'))
            return fail(QStringLiteral("text"), title,
                QStringLiteral("This file is not readable text. "
                               "It may be a binary format the "
                               "viewer does not support."));
        text = QString::fromUtf8(head);
    }
    for (const QString& line : text.split(QLatin1Char('\n')))
        acc.line(line);
    if (acc.lines == 0)
        acc.line(QStringLiteral("(Empty file.)"));
    return acc.doc;
}

Document loadArchive(const QString& path, const QString& title) {
    const auto listing = ArchiveBrowse::listArchive(path, 2000);
    if (!listing.ok)
        return fail(QStringLiteral("archive"), title, listing.error);
    Accumulator acc;
    acc.doc.ok = true;
    acc.doc.kind = QStringLiteral("archive");
    acc.doc.title = title;
    acc.doc.note = QStringLiteral(
        "Archive contents — open it in Files to browse inside, "
        "or in Archive to extract.");
    acc.doc.truncated = listing.truncated;
    for (const auto& e : listing.entries) {
        if (e.isDir) continue;
        acc.line(QStringLiteral("%1\t%2")
                     .arg(e.path,
                          QLocale().formattedDataSize(e.size)));
    }
    if (acc.lines == 0)
        acc.line(QStringLiteral("(Empty archive.)"));
    return acc.doc;
}

} // namespace

bool isDocumentPath(const QString& path) {
    static const QSet<QString> exts = {
        QStringLiteral("pdf"), QStringLiteral("docx"),
        QStringLiteral("docm"), QStringLiteral("odt"),
        QStringLiteral("pptx"), QStringLiteral("pptm"),
        QStringLiteral("odp"), QStringLiteral("xlsx"),
        QStringLiteral("xlsm"), QStringLiteral("ods"),
        QStringLiteral("epub"), QStringLiteral("rtf"),
        QStringLiteral("txt"), QStringLiteral("md"),
        QStringLiteral("markdown"), QStringLiteral("csv"),
        QStringLiteral("tsv"), QStringLiteral("json"),
        QStringLiteral("log"), QStringLiteral("png"),
        QStringLiteral("jpg"), QStringLiteral("jpeg"),
        QStringLiteral("gif"), QStringLiteral("webp"),
        QStringLiteral("bmp"), QStringLiteral("svg"),
        QStringLiteral("tiff"), QStringLiteral("tif"),
        QStringLiteral("avif"), QStringLiteral("heic"),
        QStringLiteral("zip"), QStringLiteral("tar"),
        QStringLiteral("tgz"), QStringLiteral("gz"),
        QStringLiteral("xz"), QStringLiteral("bz2"),
        QStringLiteral("7z"), QStringLiteral("rar")};
    return exts.contains(suffixOf(path));
}

Document load(const QString& path) {
    const QFileInfo fi(path);
    const QString title = fi.fileName();
    if (!fi.exists())
        return fail(QString(), title,
                    QStringLiteral("“%1” could not be found.")
                        .arg(title));
    if (!isRegularFile(path))
        return fail(QString(), title,
                    QStringLiteral("“%1” is not a regular file.")
                        .arg(title));
    if (fi.size() > kMaxFileBytes)
        return fail(QString(), title,
            QStringLiteral("“%1” is too large for the built-in "
                           "viewer (%2).")
                .arg(title, QLocale().formattedDataSize(fi.size())));
    if (fi.size() == 0)
        return fail(QString(), title,
                    QStringLiteral("“%1” is empty.").arg(title));
    const QString suffix = suffixOf(path);
    // Magic wins over suffix for PDF (a renamed PDF still opens;
    // a fake .pdf fails in pdfinfo with an exact reason).
    {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)
            && f.read(5) == QByteArrayLiteral("%PDF-"))
            return loadPdf(path, title);
    }
    if (suffix == QStringLiteral("pdf"))
        return loadPdf(path, title);
    if (suffix == QStringLiteral("docx")
        || suffix == QStringLiteral("docm"))
        return loadDocx(path, title);
    if (suffix == QStringLiteral("pptx")
        || suffix == QStringLiteral("pptm"))
        return loadPptx(path, title);
    if (suffix == QStringLiteral("xlsx")
        || suffix == QStringLiteral("xlsm"))
        return loadXlsx(path, title);
    if (suffix == QStringLiteral("odt"))
        return loadOdf(path, title, QStringLiteral("word"));
    if (suffix == QStringLiteral("odp"))
        return loadOdf(path, title, QStringLiteral("slides"));
    if (suffix == QStringLiteral("ods"))
        return loadOdf(path, title, QStringLiteral("sheet"));
    if (suffix == QStringLiteral("epub"))
        return loadEpub(path, title);
    if (suffix == QStringLiteral("doc")
        || suffix == QStringLiteral("xls")
        || suffix == QStringLiteral("ppt"))
        return fail(QString(), title,
            QStringLiteral("“%1” is a legacy binary Office "
                           "format (.%2). The built-in viewer "
                           "opens .docx/.xlsx/.pptx and "
                           ".odt/.ods/.odp; convert this file "
                           "to one of those, or open it with an "
                           "office app from Open With.")
                .arg(title, suffix));
    static const QSet<QString> images = {
        QStringLiteral("png"), QStringLiteral("jpg"),
        QStringLiteral("jpeg"), QStringLiteral("gif"),
        QStringLiteral("webp"), QStringLiteral("bmp"),
        QStringLiteral("svg"), QStringLiteral("tiff"),
        QStringLiteral("tif"), QStringLiteral("avif"),
        QStringLiteral("heic")};
    if (images.contains(suffix)) {
        Document d;
        d.ok = true;
        d.kind = QStringLiteral("image");
        d.title = title;
        return d;
    }
    if (ArchiveBrowse::isArchiveName(fi.fileName()))
        return loadArchive(path, title);
    return loadText(path, title, suffix);
}

bool renderPdfPage(const QString& path, int page, int dpi,
                   const QString& outPng, QString* error) {
    const QString prefix = outPng.endsWith(QStringLiteral(".png"))
        ? outPng.chopped(4) : outPng;
    const ToolResult r = runTool(
        QStringLiteral("pdftoppm"),
        {QStringLiteral("-png"), QStringLiteral("-singlefile"),
         QStringLiteral("-r"), QString::number(qBound(36, dpi, 400)),
         QStringLiteral("-f"), QString::number(qMax(1, page)),
         QStringLiteral("-l"), QString::number(qMax(1, page)),
         path, prefix});
    if (!r.ok) {
        if (error) *error = r.error;
        return false;
    }
    if (!QFileInfo::exists(prefix + QStringLiteral(".png"))) {
        if (error)
            *error = QStringLiteral("That page could not be "
                                    "rendered.");
        return false;
    }
    return true;
}

QString plainText(const Document& doc, int maxChars) {
    QStringList out;
    if (!doc.ok) return doc.error;
    for (const Section& s : doc.sections) {
        if (!s.heading.isEmpty()) out.append(s.heading);
        out += s.lines;
    }
    QString text = out.join(QLatin1Char('\n'));
    if (text.size() > maxChars)
        text = text.left(maxChars)
            + QStringLiteral("\n…");
    return text;
}

} // namespace DocView
