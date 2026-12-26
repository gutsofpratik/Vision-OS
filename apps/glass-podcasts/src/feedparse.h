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
//    description, dc:title) never beat the core RSS/Atom field
//    whatever their order (batch618: the parser matched local
//    names only, so a later itunes:title replaced the episode
//    title, an earlier itunes:summary blocked the description,
//    and an empty core title erased an itunes one and dropped
//    the episode). Extension values are a fallback only, used
//    when the core field is absent or empty; an empty core
//    summary likewise does not block a later real one.
// Episode cap (100), title-required, summary strip/truncate and
// first-summary-wins are unchanged. Harness NOT VM.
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

inline QString stripHtml(const QString& in) {
    QString s = in;
    s.remove(QRegularExpression(QStringLiteral("<[^>]*>")));
    s = s.simplified();
    if (s.size() > 280) s = s.left(280) + QStringLiteral("…");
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

inline Result parse(const QByteArray& body, const QUrl& feedUrl) {
    Result result;
    QXmlStreamReader xml(body);
    QStringList stack;
    bool inItem = false;
    QVariantMap ep;
    QString publishedDate;
    QString updatedDate;
    // Extension-namespace fallbacks (batch618), per episode and
    // for the feed title; core fields always win over these.
    QString epFallbackTitle;
    QString epFallbackSummary;
    QString feedFallbackTitle;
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
            } else if (name == QStringLiteral("enclosure") && inItem) {
                const QString audio = openableUrl(
                    feedUrl,
                    xml.attributes().value(QStringLiteral("url")).toString());
                if (!audio.isEmpty())
                    ep[QStringLiteral("audio")] = audio;
            } else if (name == QStringLiteral("link") && inItem) {
                const QString rel =
                    xml.attributes().value(QStringLiteral("rel")).toString();
                const QString href =
                    xml.attributes().value(QStringLiteral("href")).toString();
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
                    const QString audio = openableUrl(feedUrl, raw);
                    if (!audio.isEmpty()
                        && !ep.contains(QStringLiteral("audio")))
                        ep[QStringLiteral("audio")] = audio;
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
