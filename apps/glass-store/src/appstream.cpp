#include "appstream.h"
#include "storeimageurl.h"
#include <algorithm>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>
#include <QXmlStreamReader>
#include <utility>
#include <vector>
#ifdef GLASS_HAVE_ZLIB
#include <zlib.h>
#endif

namespace {
// Caps: a hostile/corrupt catalog must not hang or OOM the Store.
constexpr qint64 kMaxFileBytes = 64LL * 1024 * 1024;   // decompressed
constexpr int kMaxComponents = 30000;
constexpr int kMaxScreenshots = 12;
constexpr int kMaxDescriptionChars = 6000;

QString stripDesktop(const QString& id) {
    return id.endsWith(QStringLiteral(".desktop"))
        ? id.left(id.size() - 8) : id;
}
QString cleanText(QString s) {
    s.replace(QRegularExpression(QStringLiteral("<[^>]+>")), QStringLiteral(" "));
    s.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    s.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
    s.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
    s.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
    s.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
    s.replace(QRegularExpression(QStringLiteral("[ \\t]+")), QStringLiteral(" "));
    return s.trimmed();
}
// Localisation preference: exact locale > same language > untranslated
// ("C"/no xml:lang) > anything else (rejected by callers scoring 0).
int langScore(const QString& lang) {
    if (lang.isEmpty() || lang == QStringLiteral("C")) return 1;
    const QString locale = QLocale().name();           // e.g. en_GB
    const QString language = locale.left(2);
    const QString l = QString(lang).replace(QLatin1Char('-'), QLatin1Char('_'));
    if (l == locale) return 3;
    if (l == language || l.startsWith(language + QLatin1Char('_'))) return 2;
    return 0;
}

// Read a file, transparently gunzipping .gz when zlib is available.
// Returns empty + sets *error on failure; *skippedGzip when the file
// is gzip but this build has no zlib (honest gap, counted upstream).
QByteArray readMaybeGzip(const QString& path, QString* error, bool* skippedGzip) {
    *skippedGzip = false;
    // Security batch346: regular files only, judged before the
    // open. A FIFO catalog blocks open() until a writer appears
    // and a catalog symlinked to a device (e.g. /dev/zero)
    // reports size 0, so the size check below passed and
    // readAll() streamed unbounded into memory -- the exact
    // hang/OOM the caps above promise to prevent. The bounded
    // read also stops a regular file that grows (or lies about
    // its size) after the check.
    if (!QFileInfo(path).isFile()) {
        *error = QStringLiteral("not a regular file");
        return {};
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("cannot open");
        return {};
    }
    if (f.size() > kMaxFileBytes * 2) {
        *error = QStringLiteral("file too large");
        return {};
    }
    const QByteArray raw = f.read(kMaxFileBytes * 2 + 1);
    if (raw.size() > kMaxFileBytes * 2) {
        *error = QStringLiteral("file too large");
        return {};
    }
    if (!path.endsWith(QStringLiteral(".gz"), Qt::CaseInsensitive))
        return raw;
#ifdef GLASS_HAVE_ZLIB
    // zlib's gzread needs a path; use inflate with windowBits 31
    // (gzip header/trailer handled by zlib) on the in-memory bytes.
    z_stream zs{};
    zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(raw.constData()));
    zs.avail_in = static_cast<uInt>(raw.size());
    if (inflateInit2(&zs, 31) != Z_OK) {
        *error = QStringLiteral("gzip init failed");
        return {};
    }
    QByteArray out;
    char buf[65536];
    int rc = Z_OK;
    while (rc == Z_OK) {
        zs.next_out = reinterpret_cast<Bytef*>(buf);
        zs.avail_out = sizeof(buf);
        rc = inflate(&zs, Z_NO_FLUSH);
        const int produced = int(sizeof(buf)) - int(zs.avail_out);
        if (produced > 0) out.append(buf, produced);
        if (out.size() > kMaxFileBytes) {
            inflateEnd(&zs);
            *error = QStringLiteral("decompressed catalog too large");
            return {};
        }
    }
    inflateEnd(&zs);
    if (rc != Z_STREAM_END) {
        *error = QStringLiteral("gzip inflate failed (%1)").arg(rc);
        return {};
    }
    return out;
#else
    *skippedGzip = true;
    *error = QStringLiteral("gzip catalog, no zlib in this build");
    return {};
#endif
}

bool isCatalogFile(const QString& name) {
    const QString n = name.toLower();
    return n.endsWith(QStringLiteral(".xml")) || n.endsWith(QStringLiteral(".xml.gz"))
        || n.endsWith(QStringLiteral(".yml")) || n.endsWith(QStringLiteral(".yaml"))
        || n.endsWith(QStringLiteral(".yml.gz")) || n.endsWith(QStringLiteral(".yaml.gz"));
}
bool isYamlFile(const QString& name) {
    const QString n = name.toLower();
    return n.contains(QStringLiteral(".yml")) || n.contains(QStringLiteral(".yaml"));
}
} // namespace

// ------------------------------------------------------------------
// Minimal YAML subset parser for DEP-11 catalogs. Supports block
// maps/lists by indentation, flow lists/maps, single/double-quoted
// and plain scalars, block scalars (| > with chomping), multi-
// document streams and comments. Anchors/aliases/tags are not used
// by appstream-generator output and are treated as plain text.
// ------------------------------------------------------------------
namespace yaml {
struct Node {
    enum Type { Null, Scalar, List, Map } type = Null;
    QString scalar;
    // std::vector, not QList: Node is incomplete inside itself and
    // only std::vector guarantees support for that.
    std::vector<Node> list;
    std::vector<std::pair<QString, Node>> map;
    const Node* find(const QString& key) const {
        for (const auto& kv : map)
            if (kv.first == key) return &kv.second;
        return nullptr;
    }
    QString str(const QString& key) const {
        const Node* n = find(key);
        return (n && n->type == Scalar) ? n->scalar : QString();
    }
};

QString stripComment(const QString& line) {
    bool single = false, dbl = false;
    for (int i = 0; i < line.size(); ++i) {
        const QChar c = line[i];
        if (c == QLatin1Char('\'') && !dbl) single = !single;
        else if (c == QLatin1Char('"') && !single) dbl = !dbl;
        else if (c == QLatin1Char('#') && !single && !dbl
                 && (i == 0 || line[i - 1].isSpace()))
            return line.left(i);
    }
    return line;
}
int indentOf(const QString& line) {
    int n = 0;
    while (n < line.size() && line[n] == QLatin1Char(' ')) ++n;
    return n;
}
QString unquote(QString s) {
    s = s.trimmed();
    if (s.size() >= 2 && s.startsWith(QLatin1Char('\'')) && s.endsWith(QLatin1Char('\'')))
        return s.mid(1, s.size() - 2).replace(QStringLiteral("''"), QStringLiteral("'"));
    if (s.size() >= 2 && s.startsWith(QLatin1Char('"')) && s.endsWith(QLatin1Char('"'))) {
        QString inner = s.mid(1, s.size() - 2);
        inner.replace(QStringLiteral("\\n"), QStringLiteral("\n"));
        inner.replace(QStringLiteral("\\t"), QStringLiteral("\t"));
        inner.replace(QStringLiteral("\\\""), QStringLiteral("\""));
        inner.replace(QStringLiteral("\\\\"), QStringLiteral("\\"));
        return inner;
    }
    return s;
}
// Split "a, b, 'c, d'" at top level (flow collections).
QStringList splitFlow(const QString& s) {
    QStringList out;
    int depth = 0; bool single = false, dbl = false; QString cur;
    for (const QChar c : s) {
        if (c == QLatin1Char('\'') && !dbl) single = !single;
        else if (c == QLatin1Char('"') && !single) dbl = !dbl;
        else if (!single && !dbl && (c == QLatin1Char('[') || c == QLatin1Char('{'))) ++depth;
        else if (!single && !dbl && (c == QLatin1Char(']') || c == QLatin1Char('}'))) --depth;
        if (c == QLatin1Char(',') && depth == 0 && !single && !dbl) {
            out.append(cur.trimmed()); cur.clear();
        } else cur += c;
    }
    if (!cur.trimmed().isEmpty()) out.append(cur.trimmed());
    return out;
}
Node parseFlowOrScalar(const QString& raw) {
    const QString s = raw.trimmed();
    Node n;
    if (s.startsWith(QLatin1Char('[')) && s.endsWith(QLatin1Char(']'))) {
        n.type = Node::List;
        for (const QString& item : splitFlow(s.mid(1, s.size() - 2)))
            n.list.push_back(parseFlowOrScalar(item));
        return n;
    }
    if (s.startsWith(QLatin1Char('{')) && s.endsWith(QLatin1Char('}'))) {
        n.type = Node::Map;
        for (const QString& item : splitFlow(s.mid(1, s.size() - 2))) {
            const int colon = item.indexOf(QLatin1Char(':'));
            if (colon > 0)
                n.map.push_back({unquote(item.left(colon)),
                                 parseFlowOrScalar(item.mid(colon + 1))});
        }
        return n;
    }
    n.type = Node::Scalar;
    n.scalar = unquote(s);
    return n;
}
// Index of the ": " (or trailing ':') separating key from value,
// outside quotes/flow; -1 when the line is not a mapping entry.
int keyColon(const QString& s) {
    bool single = false, dbl = false; int depth = 0;
    for (int i = 0; i < s.size(); ++i) {
        const QChar c = s[i];
        if (c == QLatin1Char('\'') && !dbl) single = !single;
        else if (c == QLatin1Char('"') && !single) dbl = !dbl;
        else if (!single && !dbl && (c == QLatin1Char('[') || c == QLatin1Char('{'))) ++depth;
        else if (!single && !dbl && (c == QLatin1Char(']') || c == QLatin1Char('}'))) --depth;
        else if (c == QLatin1Char(':') && !single && !dbl && depth == 0
                 && (i + 1 == s.size() || s[i + 1].isSpace()))
            return i;
    }
    return -1;
}

struct Parser {
    QStringList lines; // comment-stripped, tabs expanded
    int pos = 0;
    QString peekTrimmed() const {
        return pos < lines.size() ? lines[pos].trimmed() : QString();
    }
    void skipBlank() {
        while (pos < lines.size() && lines[pos].trimmed().isEmpty()) ++pos;
    }
    // Parse a block whose entries sit at `indent` (or deeper for the
    // first line). Consumes lines while they belong to the block.
    Node parseBlock(int indent) {
        skipBlank();
        if (pos >= lines.size()) return Node();
        const int ind = indentOf(lines[pos]);
        if (ind < indent) return Node();
        const QString trimmed = lines[pos].trimmed();
        if (trimmed == QStringLiteral("-") || trimmed.startsWith(QStringLiteral("- ")))
            return parseList(ind);
        if (keyColon(trimmed) >= 0)
            return parseMap(ind);
        // Bare scalar (possibly wrapped over deeper-indented lines).
        Node n; n.type = Node::Scalar; n.scalar = unquote(trimmed);
        ++pos;
        while (pos < lines.size() && !lines[pos].trimmed().isEmpty()
               && indentOf(lines[pos]) > ind) {
            n.scalar += QLatin1Char(' ') + lines[pos].trimmed();
            ++pos;
        }
        return n;
    }
    Node parseList(int indent) {
        Node n; n.type = Node::List;
        while (true) {
            skipBlank();
            if (pos >= lines.size() || indentOf(lines[pos]) != indent) break;
            const QString trimmed = lines[pos].trimmed();
            if (trimmed != QStringLiteral("-")
                && !trimmed.startsWith(QStringLiteral("- "))) break;
            // Rewrite "- rest" as an indented line so the item parses
            // as a block aligned after the dash (DEP-11 style).
            QString& line = lines[pos];
            const int dash = line.indexOf(QLatin1Char('-'));
            line[dash] = QLatin1Char(' ');
            if (trimmed == QStringLiteral("-")) {
                ++pos;
                n.list.push_back(parseBlock(indent + 1));
            } else {
                n.list.push_back(parseBlock(indent + 2));
            }
        }
        return n;
    }
    Node parseMap(int indent) {
        Node n; n.type = Node::Map;
        while (true) {
            skipBlank();
            if (pos >= lines.size() || indentOf(lines[pos]) != indent) break;
            const QString trimmed = lines[pos].trimmed();
            const int colon = keyColon(trimmed);
            if (colon < 0) break;
            const QString key = unquote(trimmed.left(colon));
            const QString rest = trimmed.mid(colon + 1).trimmed();
            ++pos;
            Node value;
            if (rest.startsWith(QLatin1Char('|')) || rest.startsWith(QLatin1Char('>'))) {
                value.type = Node::Scalar;
                value.scalar = parseBlockScalar(indent, rest.startsWith(QLatin1Char('>')));
            } else if (!rest.isEmpty()) {
                value = parseFlowOrScalar(rest);
                // Wrapped plain scalar continuation lines.
                if (value.type == Node::Scalar
                    && !rest.startsWith(QLatin1Char('\'')) && !rest.startsWith(QLatin1Char('"'))) {
                    while (pos < lines.size() && !lines[pos].trimmed().isEmpty()
                           && indentOf(lines[pos]) > indent
                           && keyColon(lines[pos].trimmed()) < 0) {
                        value.scalar += QLatin1Char(' ') + lines[pos].trimmed();
                        ++pos;
                    }
                }
            } else {
                skipBlank();
                if (pos < lines.size() && indentOf(lines[pos]) > indent) {
                    value = parseBlock(indent + 1);
                } else if (pos < lines.size() && indentOf(lines[pos]) == indent
                           && (peekTrimmed() == QStringLiteral("-")
                               || peekTrimmed().startsWith(QStringLiteral("- ")))) {
                    // Sequence at the same indent as its key (valid YAML,
                    // common in DEP-11: "Screenshots:\n- ...").
                    value = parseList(indent);
                }
            }
            n.map.push_back({key, value});
        }
        return n;
    }
    QString parseBlockScalar(int parentIndent, bool folded) {
        QStringList parts;
        int blockIndent = -1;
        while (pos < lines.size()) {
            const QString& line = lines[pos];
            if (line.trimmed().isEmpty()) { parts.append(QString()); ++pos; continue; }
            const int ind = indentOf(line);
            if (ind <= parentIndent) break;
            if (blockIndent < 0) blockIndent = ind;
            parts.append(line.mid(qMin(blockIndent, ind)));
            ++pos;
        }
        while (!parts.isEmpty() && parts.last().isEmpty()) parts.removeLast();
        return folded ? parts.join(QLatin1Char(' ')).trimmed()
                      : parts.join(QLatin1Char('\n')).trimmed();
    }
};

// Split a multi-document stream; returns one Node per document.
QList<Node> parseDocuments(const QByteArray& raw) {
    QString text = QString::fromUtf8(raw);
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\t'), QStringLiteral("  "));
    QList<QStringList> docs;
    QStringList cur;
    for (const QString& line : text.split(QLatin1Char('\n'))) {
        const QString t = line.trimmed();
        if (t == QStringLiteral("---") || t == QStringLiteral("...")) {
            if (!cur.isEmpty()) { docs.append(cur); cur.clear(); }
            continue;
        }
        cur.append(stripComment(line));
    }
    if (!cur.isEmpty()) docs.append(cur);
    QList<Node> out;
    for (const QStringList& doc : docs) {
        Parser p;
        p.lines = doc;
        Node n = p.parseBlock(0);
        if (n.type != Node::Null) out.append(n);
    }
    return out;
}
// Localised DEP-11 value: either a scalar or a {C: ..., en: ...} map.
QString localised(const Node* n) {
    if (!n) return QString();
    if (n->type == Node::Scalar) return n->scalar;
    if (n->type != Node::Map) return QString();
    QString best; int bestScore = 0;
    for (const auto& kv : n->map) {
        if (kv.second.type != Node::Scalar) continue;
        const int score = langScore(kv.first);
        if (score > bestScore) { bestScore = score; best = kv.second.scalar; }
    }
    return best;
}
QStringList stringList(const Node* n) {
    QStringList out;
    if (!n) return out;
    if (n->type == Node::Scalar && !n->scalar.isEmpty()) out.append(n->scalar);
    if (n->type == Node::List)
        for (const Node& item : n->list)
            if (item.type == Node::Scalar && !item.scalar.isEmpty())
                out.append(item.scalar);
    return out;
}
} // namespace yaml

// ------------------------------------------------------------------
// Component extraction
// ------------------------------------------------------------------

void AppStreamIndex::parseXml(const QByteArray& raw, const QString& path,
                              const QString& kind,
                              const QString& flatpakRemote) {
    QXmlStreamReader xml(raw);
    QString catalogOrigin;
    Component cur;
    bool inComponent = false;
    QHash<QString, QPair<int, QString>> loc; // field -> (score, text)
    auto setLoc = [&loc](const QString& field, const QString& lang,
                         const QString& text) {
        const int score = langScore(lang);
        if (score == 0 || text.trimmed().isEmpty()) return;
        if (!loc.contains(field) || score > loc[field].first)
            loc[field] = {score, text.trimmed()};
    };
    struct Frame { QString el, lang, type; int width = 0, height = 0; };
    QList<Frame> stack;
    QString textBuf, description;
    int descriptionDepth = -1;
    int descriptionScore = -1; bool captureDescription = false;
    Shot shot; bool inShot = false, shotDefault = false;
    QString shotCaption;
    QString releaseDate;
    auto attr = [&xml](const char* name) {
        return xml.attributes().value(QLatin1String(name)).toString();
    };
    while (!xml.atEnd() && m_components.size() < kMaxComponents) {
        const auto token = xml.readNext();
        if (token == QXmlStreamReader::StartElement) {
            const QString el = xml.name().toString();
            Frame frame;
            frame.el = el;
            frame.lang = xml.attributes().value(
                QStringLiteral("http://www.w3.org/XML/1998/namespace"),
                QStringLiteral("lang")).toString();
            if (frame.lang.isEmpty())
                frame.lang = xml.attributes()
                    .value(QLatin1String("xml:lang")).toString();
            frame.type = attr("type");
            frame.width = attr("width").toInt();
            frame.height = attr("height").toInt();
            stack.append(frame);
            textBuf.clear();
            if (el == QStringLiteral("components")) {
                catalogOrigin = attr("origin");
            } else if (el == QStringLiteral("component") && !inComponent) {
                inComponent = true;
                cur = Component();
                cur.type = attr("type");
                cur.sourceFile = path;
                cur.fromCatalog = kind != QStringLiteral("metainfo");
                cur.flatpakRemote = flatpakRemote;
                // The configured remote name (its appstream dir)
                // is the install source, never the catalog's own
                // origin string, which need not match a remote
                // this device actually has.
                cur.origin = !flatpakRemote.isEmpty() ? flatpakRemote
                    : !catalogOrigin.isEmpty() ? catalogOrigin
                    : kind;
                loc.clear(); description.clear(); releaseDate.clear();
                descriptionScore = -1; captureDescription = false;
            } else if (inComponent && el == QStringLiteral("description")) {
                descriptionDepth = stack.size();
                // Keep only the best-localised <description> block.
                const int score = langScore(frame.lang);
                captureDescription = score > descriptionScore;
                if (captureDescription) {
                    descriptionScore = score;
                    description.clear();
                }
            } else if (inComponent && el == QStringLiteral("screenshot")) {
                inShot = true; shot = Shot(); shotCaption.clear();
                shotDefault = attr("type") == QStringLiteral("default");
            } else if (inComponent && el == QStringLiteral("icon")) {
                Icon icon;
                icon.type = attr("type");
                if (icon.type.isEmpty()) icon.type = QStringLiteral("stock");
                icon.width = attr("width").toInt();
                icon.height = attr("height").toInt();
                cur.icons.append(icon); // name filled on end element
            } else if (inComponent && el == QStringLiteral("release")) {
                const QString date = attr("date");
                if (date >= releaseDate && !attr("version").isEmpty()) {
                    releaseDate = date;
                    cur.releaseVersion = attr("version");
                }
            }
            // Attributes that carry the value (url type, bundle id...).
            if (inComponent && el == QStringLiteral("url")
                && attr("type") == QStringLiteral("homepage"))
                cur.homepage = QStringLiteral("\x01homepage"); // marker
            if (inComponent && el == QStringLiteral("bundle"))
                cur.bundleId = QStringLiteral("\x01bundle");
        } else if (token == QXmlStreamReader::Characters) {
            const QString text = xml.text().toString();
            textBuf += text;
            if (descriptionDepth > 0 && captureDescription
                && description.size() < kMaxDescriptionChars)
                description += text;
        } else if (token == QXmlStreamReader::EndElement) {
            const QString el = xml.name().toString();
            const Frame frame = stack.isEmpty() ? Frame() : stack.last();
            const QString parent = stack.size() >= 2
                ? stack[stack.size() - 2].el : QString();
            const QString text = textBuf.trimmed();
            if (inComponent) {
                if (el == QStringLiteral("name")
                    && parent == QStringLiteral("component"))
                    setLoc(QStringLiteral("name"), frame.lang, text);
                else if (el == QStringLiteral("summary"))
                    setLoc(QStringLiteral("summary"), frame.lang, text);
                else if (el == QStringLiteral("developer_name")
                         || (el == QStringLiteral("name")
                             && parent == QStringLiteral("developer")))
                    setLoc(QStringLiteral("developer"), frame.lang, text);

                if (el == QStringLiteral("id") && parent == QStringLiteral("component"))
                    cur.id = text;
                else if (el == QStringLiteral("pkgname"))
                    cur.pkgname = text;
                else if (el == QStringLiteral("project_license"))
                    cur.license = text;
                else if (el == QStringLiteral("launchable"))
                    cur.desktopId = text;
                else if (el == QStringLiteral("category"))
                    cur.categories.append(text);
                else if (el == QStringLiteral("keyword"))
                    cur.keywords.append(text);
                else if (el == QStringLiteral("binary"))
                    cur.binaries.append(text);
                else if (el == QStringLiteral("icon") && !cur.icons.isEmpty())
                    cur.icons.last().name = text;
                else if (el == QStringLiteral("url")
                         && cur.homepage.startsWith(QLatin1Char('\x01')))
                    cur.homepage = text;
                else if (el == QStringLiteral("bundle")
                         && cur.bundleId.startsWith(QLatin1Char('\x01')))
                    cur.bundleId = text;
                else if (el == QStringLiteral("image") && inShot) {
                    if (frame.type == QStringLiteral("thumbnail")) {
                        if (shot.thumbnail.isEmpty()
                            || frame.width > shot.width)
                            shot.thumbnail = text;
                    } else { // source (or untyped)
                        shot.url = text;
                        shot.width = frame.width;
                        shot.height = frame.height;
                    }
                } else if (el == QStringLiteral("caption") && inShot
                           && langScore(frame.lang) > 0)
                    shotCaption = text;
                else if (el == QStringLiteral("screenshot") && inShot) {
                    inShot = false;
                    shot.caption = shotCaption;
                    if (shot.url.isEmpty()) shot.url = shot.thumbnail;
                    if (!shot.url.isEmpty()
                        && cur.screenshots.size() < kMaxScreenshots) {
                        if (shotDefault) cur.screenshots.prepend(shot);
                        else cur.screenshots.append(shot);
                    }
                }
                if (descriptionDepth > 0 && captureDescription
                    && (el == QStringLiteral("p") || el == QStringLiteral("li")))
                    description += QStringLiteral("\n\n");
                if (el == QStringLiteral("description"))
                    descriptionDepth = -1;
                if (el == QStringLiteral("component")) {
                    cur.name = loc.value(QStringLiteral("name")).second;
                    cur.summary = loc.value(QStringLiteral("summary")).second;
                    cur.developer = loc.value(QStringLiteral("developer")).second;
                    cur.description = cleanText(description);
                    if (cur.description.size() > kMaxDescriptionChars)
                        cur.description = cur.description.left(kMaxDescriptionChars);
                    cur.categories.removeDuplicates();
                    cur.keywords.removeDuplicates();
                    addComponent(cur);
                    inComponent = false;
                }
            }
            if (!stack.isEmpty()) stack.removeLast();
            textBuf.clear();
        }
    }
    if (xml.hasError()) {
        ++m_parseErrors;
        if (m_errorSamples.size() < 3)
            m_errorSamples.append(QStringLiteral("%1: %2")
                .arg(QFileInfo(path).fileName(), xml.errorString()));
    }
}

void AppStreamIndex::parseYaml(const QByteArray& raw, const QString& path,
                               const QString& kind,
                               const QString& flatpakRemote) {
    using namespace yaml;
    const QList<Node> docs = parseDocuments(raw);
    if (docs.isEmpty()) {
        ++m_parseErrors;
        if (m_errorSamples.size() < 3)
            m_errorSamples.append(QStringLiteral("%1: no YAML documents")
                                      .arg(QFileInfo(path).fileName()));
        return;
    }
    QString origin;
    for (const Node& doc : docs) {
        if (doc.type != Node::Map) continue;
        // Header document: File: DEP-11 / Origin: <remote>
        if (doc.str(QStringLiteral("File")) == QStringLiteral("DEP-11")
            || (doc.find(QStringLiteral("Origin"))
                && !doc.find(QStringLiteral("ID")))) {
            origin = doc.str(QStringLiteral("Origin"));
            continue;
        }
        if (m_components.size() >= kMaxComponents) break;
        Component c;
        c.sourceFile = path;
        c.fromCatalog = kind != QStringLiteral("metainfo");
        c.flatpakRemote = flatpakRemote;
        c.origin = !flatpakRemote.isEmpty() ? flatpakRemote
            : !origin.isEmpty() ? origin : kind;
        c.type = doc.str(QStringLiteral("Type"));
        c.id = doc.str(QStringLiteral("ID"));
        c.pkgname = doc.str(QStringLiteral("Package"));
        c.name = localised(doc.find(QStringLiteral("Name")));
        c.summary = localised(doc.find(QStringLiteral("Summary")));
        c.description = cleanText(localised(doc.find(QStringLiteral("Description"))));
        if (c.description.size() > kMaxDescriptionChars)
            c.description = c.description.left(kMaxDescriptionChars);
        c.license = doc.str(QStringLiteral("ProjectLicense"));
        if (const Node* dev = doc.find(QStringLiteral("Developer")))
            c.developer = localised(dev->find(QStringLiteral("name")));
        if (c.developer.isEmpty())
            c.developer = localised(doc.find(QStringLiteral("DeveloperName")));
        if (const Node* url = doc.find(QStringLiteral("Url")))
            c.homepage = url->str(QStringLiteral("homepage"));
        c.categories = stringList(doc.find(QStringLiteral("Categories")));
        c.keywords = stringList(doc.find(QStringLiteral("Keywords")));
        if (const Node* launch = doc.find(QStringLiteral("Launchable"))) {
            const QStringList ids =
                stringList(launch->find(QStringLiteral("desktop-id")));
            if (!ids.isEmpty()) c.desktopId = ids.first();
        }
        if (const Node* provides = doc.find(QStringLiteral("Provides")))
            c.binaries = stringList(provides->find(QStringLiteral("binaries")));
        if (const Node* bundle = doc.find(QStringLiteral("Bundle")))
            c.bundleId = bundle->str(QStringLiteral("id"));
        if (const Node* icon = doc.find(QStringLiteral("Icon"))) {
            for (const QString& type : {QStringLiteral("cached"),
                                        QStringLiteral("local"),
                                        QStringLiteral("remote"),
                                        QStringLiteral("stock")}) {
                const Node* v = icon->find(type);
                if (!v) continue;
                if (v->type == Node::Scalar) {
                    c.icons.append({type, v->scalar, 0, 0});
                } else if (v->type == Node::List) {
                    for (const Node& item : v->list) {
                        if (item.type == Node::Scalar)
                            c.icons.append({type, item.scalar, 0, 0});
                        else if (item.type == Node::Map)
                            c.icons.append({type,
                                            item.str(QStringLiteral("name")),
                                            item.str(QStringLiteral("width")).toInt(),
                                            item.str(QStringLiteral("height")).toInt()});
                    }
                } else if (v->type == Node::Map) {
                    c.icons.append({type, v->str(QStringLiteral("name")),
                                    v->str(QStringLiteral("width")).toInt(),
                                    v->str(QStringLiteral("height")).toInt()});
                }
            }
        }
        if (const Node* shots = doc.find(QStringLiteral("Screenshots"));
            shots && shots->type == Node::List) {
            for (const Node& item : shots->list) {
                if (item.type != Node::Map
                    || c.screenshots.size() >= kMaxScreenshots) continue;
                Shot shot;
                shot.caption = localised(item.find(QStringLiteral("caption")));
                if (const Node* src = item.find(QStringLiteral("source-image"))) {
                    shot.url = src->str(QStringLiteral("url"));
                    shot.width = src->str(QStringLiteral("width")).toInt();
                    shot.height = src->str(QStringLiteral("height")).toInt();
                }
                if (const Node* thumbs = item.find(QStringLiteral("thumbnails"));
                    thumbs && thumbs->type == Node::List) {
                    int bestWidth = -1;
                    for (const Node& t : thumbs->list) {
                        const int w = t.str(QStringLiteral("width")).toInt();
                        if (w > bestWidth) {
                            bestWidth = w;
                            shot.thumbnail = t.str(QStringLiteral("url"));
                        }
                    }
                }
                if (shot.url.isEmpty()) shot.url = shot.thumbnail;
                if (shot.url.isEmpty()) continue;
                const QString def = item.str(QStringLiteral("default"));
                if (def == QStringLiteral("true") || def == QStringLiteral("yes"))
                    c.screenshots.prepend(shot);
                else
                    c.screenshots.append(shot);
            }
        }
        if (const Node* releases = doc.find(QStringLiteral("Releases"));
            releases && releases->type == Node::List) {
            QString bestDate;
            for (const Node& r : releases->list) {
                const QString date = r.str(QStringLiteral("date"));
                const QString version = r.str(QStringLiteral("version"));
                if (!version.isEmpty() && date >= bestDate) {
                    bestDate = date;
                    c.releaseVersion = version;
                }
            }
        }
        c.categories.removeDuplicates();
        c.keywords.removeDuplicates();
        addComponent(c);
    }
}

void AppStreamIndex::addComponent(Component c) {
    if (c.id.isEmpty() && c.pkgname.isEmpty()) return;
    // Store rows are installable apps; addons/fonts/runtimes/drivers
    // in catalogs are counted, not merged into app rows.
    static const QStringList keep = {
        QStringLiteral("desktop-application"),
        QStringLiteral("console-application"),
        QStringLiteral("desktop"), QString()};
    if (!keep.contains(c.type)) { ++m_skippedType; return; }
    resolveIcon(c);
    const int index = m_components.size();
    m_components.append(c);
    QSet<QString> keys;
    auto addKey = [&keys](const QString& k) {
        if (!k.isEmpty()) keys.insert(k.toLower());
    };
    addKey(c.id);
    addKey(stripDesktop(c.id));
    addKey(c.pkgname);
    addKey(c.desktopId);
    addKey(stripDesktop(c.desktopId));
    addKey(c.bundleId);
    for (const QString& b : c.binaries) addKey(b);
    for (const QString& k : keys) m_byKey[k].append(index);
}

void AppStreamIndex::resolveIcon(Component& c) const {
    const QString catalogDir = QFileInfo(c.sourceFile).absolutePath();
    auto fileUrl = [](const QString& p) {
        return QFileInfo::exists(p)
            ? QUrl::fromLocalFile(QFileInfo(p).absoluteFilePath()).toString()
            : QString();
    };
    // Prefer a real local file (cached/local/stock-resolved), then a
    // remote https icon; a stock name alone stays unresolved so the
    // UI shows its honest fallback tile instead of a broken image.
    QString remote;
    for (const Icon& icon : c.icons) {
        if (icon.name.isEmpty()) continue;
        if (icon.type == QStringLiteral("stock") && c.iconName.isEmpty())
            c.iconName = icon.name;
        if (icon.type == QStringLiteral("remote")) {
            // batch611: public https only — a catalog icon must
            // not aim the Store at loopback/LAN/link-local.
            remote = storeimageurl::glassStoreImageUrl(icon.name);
            continue;
        }
        if (icon.type == QStringLiteral("local")) {
            for (const QString& p : {icon.name,
                                     catalogDir + QLatin1Char('/') + icon.name,
                                     QStringLiteral("/usr/share/") + icon.name}) {
                c.iconSource = fileUrl(p);
                if (!c.iconSource.isEmpty()) return;
            }
            continue;
        }
        if (icon.type == QStringLiteral("cached")) {
            const QStringList sizes = icon.width > 0
                ? QStringList{QStringLiteral("%1x%2").arg(icon.width).arg(icon.height),
                              QStringLiteral("128x128"), QStringLiteral("64x64")}
                : QStringList{QStringLiteral("128x128"), QStringLiteral("64x64")};
            for (const QString& size : sizes) {
                for (const QString& base : {
                         catalogDir + QStringLiteral("/icons/") + size,
                         catalogDir + QStringLiteral("/../icons/") + size,
                         QStringLiteral("/var/cache/app-info/icons/")
                             + c.origin + QLatin1Char('/') + size,
                         QStringLiteral("/usr/share/app-info/icons/")
                             + c.origin + QLatin1Char('/') + size}) {
                    c.iconSource = fileUrl(base + QLatin1Char('/') + icon.name);
                    if (!c.iconSource.isEmpty()) return;
                }
            }
            continue;
        }
    }
    if (c.iconSource.isEmpty() && !c.iconName.isEmpty()) {
        // Stock names are reverse-DNS (org.glassos.Store): strip
        // only a real image extension. completeBaseName() turned
        // org.glassos.Store into org.glassos, so the hicolor
        // lookup below could never hit a Vision app icon.
        QString base = QFileInfo(c.iconName).fileName();
        for (const QString& ext : {QStringLiteral(".svg"),
                                   QStringLiteral(".png"),
                                   QStringLiteral(".xpm")})
            if (base.endsWith(ext)) base.chop(ext.size());
        const QStringList sizes = {QStringLiteral("scalable"),
            QStringLiteral("512x512"), QStringLiteral("256x256"),
            QStringLiteral("128x128"), QStringLiteral("96x96"),
            QStringLiteral("64x64"), QStringLiteral("48x48")};
        // hicolor first (org.glassos.* aliases land in
        // hicolor/scalable/apps), then the installed themes in
        // their apps/scalable layout for stock names that only
        // the theme ships.
        for (const QString& dir : m_iconDirs) {
            for (const QString& size : sizes) {
                for (const QString& ext : {QStringLiteral(".svg"),
                                           QStringLiteral(".png")}) {
                    c.iconSource = fileUrl(dir + QLatin1Char('/') + size
                                           + QStringLiteral("/apps/") + base + ext);
                    if (!c.iconSource.isEmpty()) return;
                }
            }
            const QString iconsRoot = QFileInfo(dir).absolutePath();
            for (const QString& theme : {QStringLiteral("MacTahoe-dark"),
                                         QStringLiteral("MacTahoe"),
                                         QStringLiteral("MacTahoe-light"),
                                         QStringLiteral("breeze-dark"),
                                         QStringLiteral("breeze")}) {
                for (const QString& sub : {QStringLiteral("/apps/scalable/"),
                                           QStringLiteral("/scalable/apps/")}) {
                    for (const QString& ext : {QStringLiteral(".svg"),
                                               QStringLiteral(".png")}) {
                        c.iconSource = fileUrl(iconsRoot + QLatin1Char('/')
                                               + theme + sub + base + ext);
                        if (!c.iconSource.isEmpty()) return;
                    }
                }
            }
        }
    }
    if (c.iconSource.isEmpty()) c.iconSource = remote;
}

void AppStreamIndex::scanFile(const QString& path, const QString& kind,
                              const QString& flatpakRemote) {
    ++m_filesScanned;
    if (kind != QStringLiteral("metainfo")) ++m_catalogs;
    else ++m_metainfoFiles;
    QString error; bool skippedGzip = false;
    const QByteArray raw = readMaybeGzip(path, &error, &skippedGzip);
    if (raw.isEmpty()) {
        if (skippedGzip) ++m_skippedGzip;
        else ++m_parseErrors;
        if (m_errorSamples.size() < 3)
            m_errorSamples.append(QStringLiteral("%1: %2")
                .arg(QFileInfo(path).fileName(), error));
        return;
    }
    if (isYamlFile(path)) parseYaml(raw, path, kind, flatpakRemote);
    else parseXml(raw, path, kind, flatpakRemote);
}

void AppStreamIndex::scanDir(const QString& dir, const QString& kind,
                             const QString& flatpakRemote) {
    QDir d(dir);
    if (!d.exists()) return;
    const QFileInfoList files = d.entryInfoList(
        QDir::Files | QDir::Readable, QDir::Name);
    for (const QFileInfo& fi : files) {
        if (m_components.size() >= kMaxComponents) return;
        if (isCatalogFile(fi.fileName()))
            scanFile(fi.absoluteFilePath(), kind, flatpakRemote);
    }
}

void AppStreamIndex::load(bool force) {
    if (m_loaded && !force) return;
    m_components.clear(); m_byKey.clear();
    m_filesScanned = m_catalogs = m_metainfoFiles = 0;
    m_parseErrors = m_skippedGzip = m_skippedType = 0;
    m_errorSamples.clear();

    const QString home = QDir::homePath();
    QStringList dataDirs;
    const QString xdgDataHome = qEnvironmentVariable(
        "XDG_DATA_HOME", home + QStringLiteral("/.local/share"));
    dataDirs.append(xdgDataHome);
    const QString xdgDataDirs = qEnvironmentVariable(
        "XDG_DATA_DIRS", QStringLiteral("/usr/local/share:/usr/share"));
    dataDirs += xdgDataDirs.split(QLatin1Char(':'), Qt::SkipEmptyParts);
    dataDirs.removeDuplicates();

    m_iconDirs.clear();
    for (const QString& base : dataDirs)
        m_iconDirs.append(base + QStringLiteral("/icons/hicolor"));
    m_iconDirs.append(home + QStringLiteral("/.local/share/flatpak/exports/share/icons/hicolor"));
    m_iconDirs.append(QStringLiteral("/var/lib/flatpak/exports/share/icons/hicolor"));
    m_iconDirs.removeDuplicates();

    // QA/fixture override first (also the only way tests can point
    // the index at sample catalogs without touching system dirs).
    // Security batch666: inert unless the harness explicitly opts
    // in. Honoured unconditionally, a leaked/planted session env
    // (environment.d is user-writable) pointing at a planted
    // catalog injected fake Discover rows -- kind "override" only
    // stops Flatpak posing, a fixture <pkgname> still became an
    // installable Arch row under the fixture's chosen name/icon,
    // scanned first for enrich(). Same GLASS_STORE_TEST_HARNESS=1
    // opt-in as the other Store QA vars (batch491).
    const QString overrideDirs =
        qEnvironmentVariable("GLASS_STORE_TEST_HARNESS")
                == QStringLiteral("1")
            ? qEnvironmentVariable("GLASS_STORE_APPSTREAM_DIRS")
            : QString();
    if (!overrideDirs.isEmpty()) {
        for (const QString& entry :
             overrideDirs.split(QLatin1Char(':'), Qt::SkipEmptyParts)) {
            const QFileInfo fi(entry);
            // Fixture metadata has no configured remote behind
            // it: kind "override" keeps it from ever posing as
            // a Flatpak install source in Discover.
            if (fi.isDir()) scanDir(entry, QStringLiteral("override"));
            else if (fi.isFile()) scanFile(entry, QStringLiteral("override"));
        }
    }
    // Installed-app metainfo (describes what is on this device).
    QStringList metainfoDirs;
    for (const QString& base : dataDirs) {
        metainfoDirs.append(base + QStringLiteral("/metainfo"));
        metainfoDirs.append(base + QStringLiteral("/appdata"));
    }
    metainfoDirs.append(home + QStringLiteral("/.local/share/flatpak/exports/share/metainfo"));
    metainfoDirs.append(QStringLiteral("/var/lib/flatpak/exports/share/metainfo"));
    metainfoDirs.removeDuplicates();
    for (const QString& dir : metainfoDirs)
        scanDir(dir, QStringLiteral("metainfo"));
    // Flatpak remote catalogs: <root>/appstream/<remote>/<arch>/active/
    for (const QString& root : {
             home + QStringLiteral("/.local/share/flatpak/appstream"),
             QStringLiteral("/var/lib/flatpak/appstream")}) {
        QDir remotes(root);
        if (!remotes.exists()) continue;
        for (const QFileInfo& remote :
             remotes.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            QDir arches(remote.absoluteFilePath());
            for (const QFileInfo& arch :
                 arches.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                const QString active = arch.absoluteFilePath()
                    + QStringLiteral("/active");
                for (const QString& name : {QStringLiteral("appstream.xml.gz"),
                                            QStringLiteral("appstream.xml"),
                                            QStringLiteral("appstream.yml.gz"),
                                            QStringLiteral("appstream.yml")}) {
                    const QString p = active + QLatin1Char('/') + name;
                    if (QFileInfo::exists(p)) {
                        // The directory name IS the configured
                        // remote name — the only honest source
                        // for a Flatpak Get from this catalog.
                        scanFile(p, QStringLiteral("flatpak-catalog"),
                                 remote.fileName());
                        break; // one catalog per remote/arch
                    }
                }
            }
        }
    }
    // app-info caches (Arch appstream-data package, appstream-glib).
    for (const QString& dir : {
             QStringLiteral("/var/cache/app-info/xmls"),
             QStringLiteral("/usr/share/app-info/xmls"),
             QStringLiteral("/var/cache/app-info/yaml"),
             QStringLiteral("/usr/share/app-info/yaml")})
        scanDir(dir, QStringLiteral("app-info"));
    m_loaded = true;
}

QString AppStreamIndex::status() const {
    if (!m_loaded)
        return QStringLiteral("AppStream metadata not scanned yet — "
                              "it loads with the first results.");
    if (m_components.isEmpty()) {
        QString s = QStringLiteral(
            "No AppStream metadata found (checked metainfo/appdata dirs, "
            "Flatpak appstream catalogs and app-info caches) — names, "
            "icons and screenshots are unavailable; package data only.");
        if (m_skippedGzip > 0)
            s += QStringLiteral(" %1 gzip catalog(s) skipped: no zlib in "
                                "this build.").arg(m_skippedGzip);
        if (!m_errorSamples.isEmpty())
            s += QStringLiteral(" First error: %1.").arg(m_errorSamples.first());
        return s;
    }
    QString s = QStringLiteral(
        "AppStream: %1 app component(s) from %2 file(s) "
        "(%3 catalog(s), %4 metainfo)")
        .arg(m_components.size()).arg(m_filesScanned)
        .arg(m_catalogs).arg(m_metainfoFiles);
    if (m_skippedType > 0)
        s += QStringLiteral(", %1 non-app component(s) ignored").arg(m_skippedType);
    if (m_parseErrors > 0)
        s += QStringLiteral(", %1 parse error(s) (%2)")
                 .arg(m_parseErrors).arg(m_errorSamples.join(QStringLiteral("; ")));
    if (m_skippedGzip > 0)
        s += QStringLiteral(", %1 gzip catalog(s) skipped (no zlib)")
                 .arg(m_skippedGzip);
    return s + QLatin1Char('.');
}

QList<int> AppStreamIndex::candidatesFor(const QVariantMap& row) const {
    const QString appId = row.value(QStringLiteral("appId")).toString();
    // On re-enrichment `name` is already the display name; the
    // package name (lookup key for Arch rows) is in packageName.
    const QString name = row.contains(QStringLiteral("packageName"))
        ? row.value(QStringLiteral("packageName")).toString()
        : row.value(QStringLiteral("name")).toString();
    QSet<int> seen;
    QList<int> out;
    auto add = [&](const QString& key) {
        for (int i : m_byKey.value(key.toLower()))
            if (!seen.contains(i)) { seen.insert(i); out.append(i); }
    };
    add(appId);
    add(stripDesktop(appId));
    // Arch/AUR rows carry the package name in both name and appId;
    // Flatpak rows carry the component id. A bare display-name match
    // is deliberately NOT used: too many unrelated apps share names.
    if (row.value(QStringLiteral("source")).toString() != QStringLiteral("Flatpak"))
        add(name);
    return out;
}

QVariantList AppStreamIndex::shotRows(const Component& c) const {
    const QString catalogDir = QFileInfo(c.sourceFile).absolutePath();
    auto resolve = [&catalogDir](const QString& raw) -> QString {
        const QString value = raw.trimmed();
        if (value.isEmpty()) return QString();
        // Anything URL-shaped is judged as a remote image
        // (batch611): public https only, so http://, file://,
        // data: and loopback/LAN https are all refused.
        if (value.contains(QStringLiteral("://"))
            || value.startsWith(QStringLiteral("data:"), Qt::CaseInsensitive))
            return storeimageurl::glassStoreImageUrl(value);
        // Local path: must exist and canonicalise under the
        // catalog's own dir or a system app-info/flatpak root —
        // a remote catalog must not display arbitrary local
        // files (~/Pictures, /etc/…) as its screenshots.
        const QString local = QFileInfo(value).isAbsolute()
            ? value : catalogDir + QLatin1Char('/') + value;
        const QFileInfo fi(local);
        if (!fi.isFile()) return QString();
        const QString canon = fi.canonicalFilePath();
        if (canon.isEmpty()) return QString();
        const QStringList roots = {
            QFileInfo(catalogDir).canonicalFilePath(),
            QStringLiteral("/usr/share"),
            QStringLiteral("/usr/local/share"),
            QStringLiteral("/var/cache/app-info"),
            QStringLiteral("/var/lib/flatpak"),
            QDir::homePath()
                + QStringLiteral("/.local/share/flatpak")};
        for (const QString& root : roots) {
            if (!root.isEmpty()
                && (canon == root
                    || canon.startsWith(root + QLatin1Char('/'))))
                return QUrl::fromLocalFile(canon).toString();
        }
        return QString();
    };
    QVariantList shots;
    for (const Shot& s : c.screenshots) {
        const QString url = resolve(s.url);
        const QString thumbnail = resolve(s.thumbnail);
        if (url.isEmpty() && thumbnail.isEmpty()) continue;
        shots.append(QVariantMap{
            {QStringLiteral("url"),
             url.isEmpty() ? thumbnail : url},
            {QStringLiteral("thumbnail"), thumbnail},
            {QStringLiteral("caption"), s.caption},
            {QStringLiteral("width"), s.width},
            {QStringLiteral("height"), s.height}});
    }
    return shots;
}

QVariantList AppStreamIndex::catalogRows(
        int limit, const QStringList& categories) const {
    QList<const Component*> rows;
    for (const Component& c : m_components) {
        if (c.name.isEmpty() || c.summary.isEmpty() || c.id.isEmpty())
            continue;
        if (!categories.isEmpty()) {
            bool inCategory = false;
            for (const QString& cat : c.categories)
                for (const QString& wanted : categories)
                    if (cat.compare(wanted, Qt::CaseInsensitive) == 0)
                        inCategory = true;
            if (!inCategory) continue;
        }
        if (!c.type.isEmpty()
            && c.type != QStringLiteral("desktop-application")
            && c.type != QStringLiteral("gui-application")
            && c.type != QStringLiteral("application"))
            continue;
        rows.append(&c);
    }
    // Installable first: a real Flatpak remote, then a real Arch
    // pkgname, then metadata with no known install source. The
    // same app often appears as metainfo AND in a remote
    // catalog; dedupe after sorting so the row that can
    // actually install is the one shown.
    auto rank = [](const Component* c) {
        if (!c->flatpakRemote.isEmpty()) return 0;
        if (!c->pkgname.isEmpty()) return 1;
        return 2;
    };
    std::sort(rows.begin(), rows.end(),
              [&rank](const Component* a, const Component* b) {
        if (rank(a) != rank(b)) return rank(a) < rank(b);
        const bool ai = !a->iconSource.isEmpty();
        const bool bi = !b->iconSource.isEmpty();
        if (ai != bi) return ai;
        const bool as = !a->screenshots.isEmpty();
        const bool bs = !b->screenshots.isEmpty();
        if (as != bs) return as;
        return a->name.localeAwareCompare(b->name) < 0;
    });
    QVariantList out;
    QSet<QString> seen;
    for (const Component* cp : rows) {
        if (limit > 0 && out.size() >= limit) break;
        const Component& c = *cp;
        if (seen.contains(c.id)) continue;
        seen.insert(c.id);
        // Never fabricate a source: Flatpak only from a real
        // configured remote's catalog; Arch only from a real
        // distro pkgname (repo unknown — remotes stays empty
        // and pacman resolves the bare package name); anything
        // else is shown with no source and Get disabled.
        const bool flatpak = !c.flatpakRemote.isEmpty();
        const bool arch = !flatpak && !c.pkgname.isEmpty();
        // Remote https icons are withheld from Discover rows
        // (batch611 restores the documented behaviour): opening
        // the Store must not ping every catalog icon host.
        // Detail/install rows (enrich) keep the judged URL.
        const QString icon =
            c.iconSource.startsWith(QStringLiteral("https://"))
                ? QString() : c.iconSource;
        QVariantMap row{
            {QStringLiteral("name"), c.name},
            {QStringLiteral("appId"), arch ? c.pkgname : c.id},
            {QStringLiteral("version"), c.releaseVersion},
            {QStringLiteral("remotes"), flatpak ? c.flatpakRemote
                                                : QString()},
            {QStringLiteral("description"), c.summary},
            {QStringLiteral("source"), flatpak
                    ? QStringLiteral("Flatpak")
                    : arch ? QStringLiteral("Arch") : QString()},
            {QStringLiteral("installable"), flatpak || arch},
            {QStringLiteral("installed"), false},
            {QStringLiteral("score"), -1},
            {QStringLiteral("lane"), QStringLiteral("Linux")},
            {QStringLiteral("hasAppStream"), true},
            {QStringLiteral("appstreamId"), c.id},
            {QStringLiteral("summary"), c.summary},
            {QStringLiteral("longDescription"), c.description},
            {QStringLiteral("developer"), c.developer},
            {QStringLiteral("license"), c.license},
            {QStringLiteral("homepage"), c.homepage},
            {QStringLiteral("categories"), c.categories},
            {QStringLiteral("keywords"), c.keywords},
            {QStringLiteral("iconSource"), icon},
            {QStringLiteral("iconName"), c.iconName},
        };
        const QVariantList shots = shotRows(c);
        row[QStringLiteral("screenshots")] = shots;
        row[QStringLiteral("screenshot")] = shots.isEmpty()
            ? QString()
            : shots.first().toMap().value(QStringLiteral("url")).toString();
        out.append(row);
    }
    return out;
}
QVariantMap AppStreamIndex::enrich(const QVariantMap& row) const {
    QVariantMap out = row;
    const QString source = row.value(QStringLiteral("source")).toString();
    const QString remote = row.value(QStringLiteral("remotes")).toString()
                               .split(QLatin1Char(',')).first().trimmed();
    const QString appId = row.value(QStringLiteral("appId")).toString();
    const Component* best = nullptr;
    int bestScore = -1;
    for (int i : candidatesFor(row)) {
        const Component& c = m_components[i];
        int score = 0;
        if (c.id == appId) score += 50;
        if (!c.pkgname.isEmpty() && c.pkgname == appId) score += 50;
        if (c.bundleId == appId) score += 40;
        if (stripDesktop(c.desktopId) == appId) score += 30;
        if (c.binaries.contains(appId)) score += 20;
        if (source == QStringLiteral("Flatpak")) {
            if (!c.flatpakRemote.isEmpty() && c.flatpakRemote == remote)
                score += 25;
            else if (!c.flatpakRemote.isEmpty()) score += 10;
        } else if (c.flatpakRemote.isEmpty()) {
            score += 10; // metainfo/app-info describes the Arch package
        }
        if (!c.screenshots.isEmpty()) score += 5;
        if (!c.iconSource.isEmpty()) score += 5;
        if (!c.summary.isEmpty()) score += 2;
        if (score > bestScore) { bestScore = score; best = &c; }
    }
    if (!best) {
        out[QStringLiteral("hasAppStream")] = false;
        out[QStringLiteral("iconSource")] = QString();
        out[QStringLiteral("iconName")] = QString();
        out[QStringLiteral("categories")] = QStringList();
        out[QStringLiteral("screenshots")] = QVariantList();
        out[QStringLiteral("screenshot")] = QString();
        out[QStringLiteral("metadataNote")] = m_loaded
            ? QStringLiteral("No AppStream metadata on this device for %1 "
                             "— showing package data only (no icon, "
                             "screenshots or categories).").arg(appId)
            : QStringLiteral("AppStream metadata not scanned yet.");
        return out;
    }
    const Component& c = *best;
    out[QStringLiteral("hasAppStream")] = true;
    out[QStringLiteral("appstreamId")] = c.id;
    if (!out.contains(QStringLiteral("packageName")))
        out[QStringLiteral("packageName")] =
            row.value(QStringLiteral("name")).toString();
    if (!c.name.isEmpty()) out[QStringLiteral("name")] = c.name;
    out[QStringLiteral("summary")] = c.summary;
    if (out.value(QStringLiteral("description")).toString().isEmpty()
        && !c.summary.isEmpty())
        out[QStringLiteral("description")] = c.summary;
    out[QStringLiteral("longDescription")] = c.description;
    out[QStringLiteral("developer")] = c.developer;
    out[QStringLiteral("license")] = c.license;
    out[QStringLiteral("homepage")] = c.homepage;
    out[QStringLiteral("categories")] = c.categories;
    out[QStringLiteral("keywords")] = c.keywords;
    out[QStringLiteral("iconSource")] = c.iconSource;
    out[QStringLiteral("iconName")] = c.iconName;
    const QVariantList shots = shotRows(c);
    out[QStringLiteral("screenshots")] = shots;
    out[QStringLiteral("screenshot")] = shots.isEmpty()
        ? QString()
        : shots.first().toMap().value(QStringLiteral("url")).toString();
    out[QStringLiteral("releaseVersion")] = c.releaseVersion;
    out[QStringLiteral("metadataSource")] = c.sourceFile;
    out[QStringLiteral("metadataOrigin")] = c.origin;
    out[QStringLiteral("metadataNote")] = shots.isEmpty()
        ? QStringLiteral("AppStream metadata from %1; it lists no "
                         "screenshots for this app.").arg(c.origin)
        : QStringLiteral("AppStream metadata from %1.").arg(c.origin);
    return out;
}

QVariantList AppStreamIndex::enrichAll(const QVariantList& rows) const {
    QVariantList out;
    out.reserve(rows.size());
    for (const QVariant& v : rows) out.append(enrich(v.toMap()));
    return out;
}

bool AppStreamIndex::rowInCategories(const QVariantMap& row,
                                     const QStringList& wanted) {
    const QStringList cats =
        row.value(QStringLiteral("categories")).toStringList();
    for (const QString& cat : cats)
        for (const QString& w : wanted)
            if (cat.compare(w, Qt::CaseInsensitive) == 0) return true;
    return false;
}
