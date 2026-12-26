#pragma once
// Backend batch538: RSS/Atom feed parsing, split out of
// PodcastsBackend::fetch so tests/feedparse-test.cpp can pin it
// through the real backend. Semantics are the old parser's except
// where it was wrong:
//  - Atom <link> rel is honoured: absent/alternate is the episode
//    page, enclosure is the audio, self/replies/etc. are neither
//    (the old parser let the last <link> win, so "Open page" opened
//    the feed itself and enclosures never became audio).
//  - Relative link/enclosure URLs resolve against the feed URL
//    (the old parser stored them raw; openLink() then saw no
//    http(s) scheme and the visible button silently did nothing).
//    Non-http(s) absolute URLs are dropped for the same reason:
//    no dead "Open audio"/"Open page" button is shown.
//  - The feed title is the channel/feed <title> only, never an
//    RSS <image><title> that happens to come first.
//  - Atom <published> (RSS <pubDate>) wins over <updated>
//    regardless of element order.
//  - Extension-namespace elements sharing a local name with a
//    core field (itunes:title/summary/subtitle, media:title/
// Backend batch1003: enclosure type is honoured when choosing the
// episode audio. Feeds carry cover-image (and video/transcript)
// enclosures beside the episode file; ignoring type made Open
// audio open the cover (RSS last-wins) or lose the episode file
// behind an earlier cover link (Atom first-wins). Ranking: typed
// audio > untyped/octet-stream (legacy feeds) > video/HLS >
// never (image/text/pdf/...); first enclosure wins within a rank.
// Security batch781 consumer contract: feed/episode titles and
// dates are feed-controlled verbatim strings (XML entities
// decode, so &lt;img ...&gt; arrives as a literal <img ...>),
// and the feed title persists as the subscription title. Every
// QML sink for them (Main.qml, SidebarItem label) must pin
// textFormat: Text.PlainText -- QML's AutoText default would
// parse the title as rich text and fetch an <img> URL.
//    description, dc:title) never beat the core RSS/Atom field
//    whatever their order (batch618: the parser matched local
//    names only, so a later itunes:title replaced the episode
//    title, an earlier itunes:summary blocked the description,
//    and an empty core title erased an itunes one and dropped
//    the episode). Extension values are a fallback only, used
//    when the core field is absent or empty; an empty core
//    summary likewise does not block a later real one.
// Episode cap (100), title-required and summary strip/truncate
// are unchanged. Harness NOT VM.
// Backend batch868: episode notes that live only in
// <content:encoded> (WordPress-style feeds), Atom <content>, or
// <itunes:subtitle> never reached the summary row, and an empty
// <description> blocked every fallback (blank row shown). A
// non-empty description/summary wins regardless of element
// order; content, then subtitle, fill in only when it is absent
// or empty; all-empty notes carry no summary key, so QML hides
// the row instead of showing a blank one.
#include <QHash>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QXmlStreamReader>

namespace FeedParse {

struct Result {
    QString feedTitle;
    QVariantList episodes; // maps: title, date, summary, link, audio
    bool hasError = false;
    QString errorString;
};

// Backend batch723: summaries are HTML, commonly double-encoded
// (the XML layer turns &lt;p&gt;/&amp;amp; into <p>/&amp;, CDATA
// carries the HTML verbatim), so after tag stripping the text
// still held entities and episodes read "Tom &amp; Jerry&nbsp;—
// it&#8217;s &quot;great&quot;". Decode once, after stripping, so
// a literal &lt;b&gt; mention survives as text and &amp;amp;
// becomes &amp; (never double-decoded to &). Unknown or invalid
// entities (bad hex, NUL, surrogates, out of range) stay verbatim.
inline QString decodeHtmlEntities(const QString& in) {
    static const QHash<QString, QString> named = {
        {QStringLiteral("amp"), QStringLiteral("&")},
        {QStringLiteral("lt"), QStringLiteral("<")},
        {QStringLiteral("gt"), QStringLiteral(">")},
        {QStringLiteral("quot"), QStringLiteral("\"")},
        {QStringLiteral("apos"), QStringLiteral("'")},
        {QStringLiteral("nbsp"), QStringLiteral(" ")},
        {QStringLiteral("hellip"), QStringLiteral("…")},
        {QStringLiteral("mdash"), QStringLiteral("—")},
        {QStringLiteral("ndash"), QStringLiteral("–")},
        {QStringLiteral("lsquo"), QStringLiteral("‘")},
        {QStringLiteral("rsquo"), QStringLiteral("’")},
        {QStringLiteral("ldquo"), QStringLiteral("“")},
        {QStringLiteral("rdquo"), QStringLiteral("”")},
        {QStringLiteral("copy"), QStringLiteral("©")},
        {QStringLiteral("reg"), QStringLiteral("®")},
        {QStringLiteral("trade"), QStringLiteral("™")},
        {QStringLiteral("deg"), QStringLiteral("°")},
        {QStringLiteral("middot"), QStringLiteral("·")},
    QString summaryText;
    QString contentSummary;
    QString subtitleSummary;
        {QStringLiteral("bull"), QStringLiteral("•")},
        {QStringLiteral("laquo"), QStringLiteral("«")},
        {QStringLiteral("raquo"), QStringLiteral("»")},
        {QStringLiteral("eacute"), QStringLiteral("é")},
        {QStringLiteral("egrave"), QStringLiteral("è")},
        {QStringLiteral("agrave"), QStringLiteral("à")},
        {QStringLiteral("ccedil"), QStringLiteral("ç")},
        {QStringLiteral("uuml"), QStringLiteral("ü")},
        {QStringLiteral("ouml"), QStringLiteral("ö")},
        {QStringLiteral("auml"), QStringLiteral("ä")},
        {QStringLiteral("szlig"), QStringLiteral("ß")},
        {QStringLiteral("ntilde"), QStringLiteral("ñ")},
                summaryText.clear();
                contentSummary.clear();
                subtitleSummary.clear();
    };
    QString out;
    out.reserve(in.size());
    for (int i = 0; i < in.size();) {
        if (in[i] != QLatin1Char('&')) { out += in[i++]; continue; }
        const int semi = in.indexOf(QLatin1Char(';'), i + 1);
        // Longest valid entity here is &#x10FFFF; / &hellip; --
        // anything longer or unterminated is plain text.
        if (semi < 0 || semi - i > 10) { out += in[i++]; continue; }
        const QString body = in.mid(i + 1, semi - i - 1);
        QString decoded;
        if (body.startsWith(QLatin1Char('#'))) {
            bool ok = false;
            const uint cp = (body.size() > 1
                             && (body[1] == QLatin1Char('x')
                                 || body[1] == QLatin1Char('X')))
                ? body.mid(2).toUInt(&ok, 16)
                : body.mid(1).toUInt(&ok, 10);
            if (ok && cp > 0 && cp <= 0x10FFFF
                && !(cp >= 0xD800 && cp <= 0xDFFF)) {
                const char32_t c32 = char32_t(cp);
                decoded = QString::fromUcs4(&c32, 1);
            }
        } else {
            decoded = named.value(body);
        }
        if (decoded.isEmpty()) { out += in[i++]; continue; }
        out += decoded;
        i = semi + 1;
    }
    return out;
}

inline QString stripHtml(const QString& in) {
    QString s = in;
    // Backend batch924: every tag was removed with no separator,
    // so block markup glued words together ("<p>First para.</p>
    // <p>Second</p>" read "First para.Second", "line<br>next"
    // read "linenext"). Block-level tags are word boundaries;
    // inline tags (<b>, <i>, <a>) are not and stay glued.
    s.replace(QRegularExpression(
                  QStringLiteral(
                      "</?(?:p|br|div|li|ul|ol|tr|td|th|table|thead|tbody|"
                      "h[1-6]|blockquote|pre|hr|section|article|header|"
                      "footer|figure|figcaption)(?:\\s[^>]*)?/?>"),
                  QRegularExpression::CaseInsensitiveOption),
              QStringLiteral(" "));
    s.remove(QRegularExpression(QStringLiteral("<[^>]*>")));
    s = decodeHtmlEntities(s).simplified();
    if (s.size() > 280) {
        s = s.left(280);
        if (!s.isEmpty() && s.back().isHighSurrogate()) s.chop(1);
        s += QStringLiteral("…");
    }
    return s;
}

// Absolute http(s) URL for a feed-supplied link, or empty when the
// link cannot be opened by openLink() (non-http scheme, invalid).
inline QString openableUrl(const QUrl& base, const QString& raw) {
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) return QString();
    const QUrl resolved = base.resolved(QUrl(trimmed));
    if (!resolved.isValid()
        || (resolved.scheme() != QStringLiteral("http")
            && resolved.scheme() != QStringLiteral("https")))
        return QString();
    return resolved.toString(QUrl::FullyEncoded);
}

// How strongly an enclosure type claims to be the episode audio
// (batch1003); 0 means never audio, however it is ordered.
inline int enclosureRank(const QString& typeIn) {
    const QString type = typeIn.section(QLatin1Char(';'), 0, 0)
                             .trimmed().toLower();
    if (type.startsWith(QStringLiteral("audio/"))) return 3;
    if (type.isEmpty()
        || type == QStringLiteral("application/octet-stream"))
        return 2;
    if (type.startsWith(QStringLiteral("video/"))
        || type == QStringLiteral("application/x-mpegurl")
        || type == QStringLiteral("application/vnd.apple.mpegurl"))
        return 1;
    return 0;
}

inline Result parse(const QByteArray& body, const QUrl& feedUrl) {
    Result result;
    QXmlStreamReader xml(body);
    QStringList stack;
    bool inItem = false;
    QVariantMap ep;
    QString publishedDate;
    QString updatedDate;
    int audioRank = 0;
    // Offer one enclosure as the episode audio: only a strictly
    // better rank replaces the current pick, so the first of a
    // rank wins and a cover can never displace (or become) audio.
    auto offerAudio = [&](const QString& raw, const QString& type) {
        const int rank = enclosureRank(type);
        if (rank == 0 || rank <= audioRank) return;
        const QString audio = openableUrl(feedUrl, raw);
        if (audio.isEmpty()) return;
        ep[QStringLiteral("audio")] = audio;
        audioRank = rank;
    };
    // Extension-namespace fallbacks (batch618), per episode and
    // for the feed title; core fields always win over these.
    QString epFallbackTitle;
    QString epFallbackSummary;
    QString feedFallbackTitle;
                const QString summary = !summaryText.isEmpty()
                    ? summaryText
                    : !contentSummary.isEmpty() ? contentSummary
                                                : subtitleSummary;
                if (!summary.isEmpty())
                    ep[QStringLiteral("summary")] = summary;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            const QString name = xml.name().toString();
            const QString parent =
                stack.isEmpty() ? QString() : stack.last();
            // Core = no namespace (RSS 2.0), Atom, or RSS 1.0.
            // Anything else (itunes/media/dc/...) is an extension
            // whose local names collide with core fields.
            const QString ns = xml.namespaceUri().toString();
            const bool core = ns.isEmpty()
                || ns == QStringLiteral("http://www.w3.org/2005/Atom")
                || ns == QStringLiteral("http://purl.org/rss/1.0/");
            if (name == QStringLiteral("item")
                || name == QStringLiteral("entry")) {
                inItem = true;
                ep.clear();
                publishedDate.clear();
                updatedDate.clear();
                epFallbackTitle.clear();
                epFallbackSummary.clear();
                audioRank = 0;
            } else if (name == QStringLiteral("enclosure") && inItem) {
                offerAudio(
                    xml.attributes().value(QStringLiteral("url")).toString(),
                    xml.attributes().value(QStringLiteral("type")).toString());
            } else if (name == QStringLiteral("link") && inItem) {
                const QString rel =
                    xml.attributes().value(QStringLiteral("rel")).toString();
                const QString href =
                    xml.attributes().value(QStringLiteral("href")).toString();
                const QString type =
                    xml.attributes().value(QStringLiteral("type")).toString();
                const QString text = xml.readElementText().trimmed();
                // readElementText consumed this element; do not push.
                const QString raw = href.isEmpty() ? text : href;
                if (rel.isEmpty()
                    || rel == QStringLiteral("alternate")) {
                    const QString link = openableUrl(feedUrl, raw);
                    if (!link.isEmpty()
                        && !ep.contains(QStringLiteral("link")))
                        ep[QStringLiteral("link")] = link;
                } else if (rel == QStringLiteral("enclosure")) {
                    offerAudio(raw, type);
                }
                continue;
            } else if (name == QStringLiteral("title")) {
                const QString text = xml.readElementText().trimmed();
                if (inItem
                    && (parent == QStringLiteral("item")
                        || parent == QStringLiteral("entry"))) {
                    if (core) {
                        if (!text.isEmpty())
                            ep[QStringLiteral("title")] = text;
                    } else if (epFallbackTitle.isEmpty()) {
                        epFallbackTitle = text;
                    }
                } else if (!inItem
                           && (parent == QStringLiteral("channel")
                               || parent == QStringLiteral("feed"))) {
                    if (core) {
                        if (result.feedTitle.isEmpty())
                            result.feedTitle = text;
                    } else if (feedFallbackTitle.isEmpty()) {
                        feedFallbackTitle = text;
                    }
                }
                continue;
            } else if ((name == QStringLiteral("pubDate")
                        || name == QStringLiteral("published"))
                       && inItem) {
                if (publishedDate.isEmpty())
                    publishedDate = xml.readElementText().trimmed();
                continue;
            } else if (name == QStringLiteral("updated") && inItem) {
                if (updatedDate.isEmpty())
                    updatedDate = xml.readElementText().trimmed();
                continue;
            } else if (((name == QStringLiteral("description")
                         || name == QStringLiteral("summary"))
                        || (!core
                            && name == QStringLiteral("subtitle")))
                       && inItem) {
                const QString text =
                    stripHtml(xml.readElementText());
                if (core) {
                    // First non-empty core summary wins; an empty
                    // one must not block a later real description.
                    if (!text.isEmpty()
                        && ep.value(QStringLiteral("summary"))
                               .toString().isEmpty())
                        ep[QStringLiteral("summary")] = text;
                } else if (epFallbackSummary.isEmpty()) {
                    epFallbackSummary = text;
                }
                continue;
            }
            stack << name;
        } else if (xml.isEndElement()) {
            const QString name = xml.name().toString();
            if (!stack.isEmpty() && stack.last() == name)
                stack.removeLast();
            if ((name == QStringLiteral("item")
                 || name == QStringLiteral("entry"))
                && inItem) {
                inItem = false;
                const QString date = !publishedDate.isEmpty()
                    ? publishedDate : updatedDate;
                if (!date.isEmpty())
                    ep[QStringLiteral("date")] = date;
                if (ep.value(QStringLiteral("title"))
                        .toString().isEmpty()
                    && !epFallbackTitle.isEmpty())
                    ep[QStringLiteral("title")] = epFallbackTitle;
                if (ep.value(QStringLiteral("summary"))
                        .toString().isEmpty()
                    && !epFallbackSummary.isEmpty())
                    ep[QStringLiteral("summary")] = epFallbackSummary;
                if (!ep.value(QStringLiteral("title")).toString().isEmpty())
                    result.episodes << ep;
                if (result.episodes.size() >= 100) break;
            }
        }
    }
    if (result.feedTitle.isEmpty())
        result.feedTitle = feedFallbackTitle;
    result.hasError = xml.hasError();
    result.errorString = xml.errorString();
    return result;
}

} // namespace FeedParse
