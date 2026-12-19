#include "glassicontint.h"

#include <QFile>
#include <QUrl>

namespace {
// Loud failure glyph: magenta box + "?", readable at 13px, impossible
// to mistake for a real icon on either appearance.
const QString kLoudFallback = QStringLiteral(
    "data:image/svg+xml;utf8,"
    "%3Csvg%20xmlns%3D%22http%3A%2F%2Fwww.w3.org%2F2000%2Fsvg%22%20"
    "viewBox%3D%220%200%20256%20256%22%3E"
    "%3Crect%20x%3D%2216%22%20y%3D%2216%22%20width%3D%22224%22%20"
    "height%3D%22224%22%20fill%3D%22none%22%20stroke%3D%22%23ff00ff%22%20"
    "stroke-width%3D%2224%22%2F%3E"
    "%3Ctext%20x%3D%22128%22%20y%3D%22178%22%20font-size%3D%22160%22%20"
    "font-weight%3D%22bold%22%20text-anchor%3D%22middle%22%20"
    "fill%3D%22%23ff00ff%22%3E%3F%3C%2Ftext%3E%3C%2Fsvg%3E");

bool validHex(const QString& hex)
{
    if (hex.size() != 7 || hex.at(0) != QLatin1Char('#'))
        return false;
    for (int i = 1; i < 7; ++i) {
        const QChar c = hex.at(i);
        if (!c.isDigit() && !(c >= QLatin1Char('a') && c <= QLatin1Char('f'))
            && !(c >= QLatin1Char('A') && c <= QLatin1Char('F')))
            return false;
    }
    return true;
}
} // namespace

QString GlassIconTint::tintedSource(const QString& url, const QString& hex)
{
    const QString key = url + QLatin1Char('|') + hex;
    const auto hit = m_cache.constFind(key);
    if (hit != m_cache.constEnd())
        return hit.value();

    QString out = kLoudFallback;
    // Only our own embedded icon set is readable through here; a
    // caller bug must not turn this into a general file reader.
    static const QString kPrefix =
        QStringLiteral("qrc:/glass-ui/system-icons/");
    if (validHex(hex) && url.startsWith(kPrefix)
        && !url.contains(QStringLiteral(".."))) {
        QFile file(url.mid(3)); // qrc:/x -> :/x resource path
        if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QString svg = QString::fromUtf8(file.readAll());
            // Placeholder spellings in the vendored set: #ffffff
            // fills and currentColor paths whose .ColorScheme-Text
            // class carries color:#ffffff. Replace both (plus the
            // uppercase hex) so a glyph can never keep a white
            // path the placeholder check happened to miss -- that
            // is exactly how light-mode icons stayed near-white.
            if (svg.contains(QStringLiteral("#ffffff"))
                || svg.contains(QStringLiteral("#FFFFFF"))
                || svg.contains(QStringLiteral("currentColor"))) {
                svg.replace(QStringLiteral("#ffffff"), hex);
                svg.replace(QStringLiteral("#FFFFFF"), hex);
                svg.replace(QStringLiteral("currentColor"), hex);
                out = QStringLiteral("data:image/svg+xml;utf8,")
                    + QString::fromLatin1(
                          QUrl::toPercentEncoding(svg));
            }
        }
    }
    // Bounded like the JS cache it replaces: accent cycling must not
    // grow full-SVG entries forever.
    if (m_cache.size() >= 512)
        m_cache.clear();
    m_cache.insert(key, out);
    return out;
}
