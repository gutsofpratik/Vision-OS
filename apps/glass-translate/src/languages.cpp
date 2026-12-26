#include "languages.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QUrl>
#include <QUrlQuery>
#include <algorithm>

namespace GlassLanguages {

// code|English name|native name — the languages the online
// service actually accepts, alphabetical by English name.
const QVector<Language>& catalog() {
    static const QVector<Language> list = [] {
        QVector<Language> v;
        const QString raw = QStringLiteral(R"LANG(
af|Afrikaans|Afrikaans
sq|Albanian|Shqip
am|Amharic|አማርኛ
ar|Arabic|العربية
hy|Armenian|Հայերեն
as|Assamese|অসমীয়া
ay|Aymara|Aymar aru
az|Azerbaijani|Azərbaycan
bm|Bambara|Bamanankan
eu|Basque|Euskara
be|Belarusian|Беларуская
bn|Bengali|বাংলা
bho|Bhojpuri|भोजपुरी
bs|Bosnian|Bosanski
bg|Bulgarian|Български
ca|Catalan|Català
ceb|Cebuano|Cebuano
ny|Chichewa|Chichewa
zh-CN|Chinese (Simplified)|简体中文
zh-TW|Chinese (Traditional)|繁體中文
co|Corsican|Corsu
hr|Croatian|Hrvatski
cs|Czech|Čeština
da|Danish|Dansk
dv|Divehi|ދިވެހި
doi|Dogri|डोगरी
nl|Dutch|Nederlands
en|English|English
eo|Esperanto|Esperanto
et|Estonian|Eesti
ee|Ewe|Eʋegbe
fil|Filipino|Filipino
fi|Finnish|Suomi
fr|French|Français
fy|Frisian|Frysk
gl|Galician|Galego
ka|Georgian|ქართული
de|German|Deutsch
el|Greek|Ελληνικά
gn|Guarani|Guarani
gu|Gujarati|ગુજરાતી
ht|Haitian Creole|Kreyòl ayisyen
ha|Hausa|Hausa
haw|Hawaiian|ʻŌlelo Hawaiʻi
he|Hebrew|עברית
hi|Hindi|हिंदी
hmn|Hmong|Hmong
hu|Hungarian|Magyar
is|Icelandic|Íslenska
ig|Igbo|Igbo
ilo|Ilocano|Ilocano
id|Indonesian|Bahasa Indonesia
ga|Irish|Gaeilge
it|Italian|Italiano
ja|Japanese|日本語
jv|Javanese|Basa Jawa
kn|Kannada|ಕನ್ನಡ
kk|Kazakh|Қазақша
km|Khmer|ខ្មែរ
rw|Kinyarwanda|Kinyarwanda
ko|Korean|한국어
kri|Krio|Krio
ku|Kurdish (Kurmanji)|Kurdî
ckb|Kurdish (Sorani)|کوردیی ناوەندی
ky|Kyrgyz|Кыргызча
lo|Lao|ລາວ
la|Latin|Latina
lv|Latvian|Latviešu
ln|Lingala|Lingála
lt|Lithuanian|Lietuvių
lg|Luganda|Luganda
lb|Luxembourgish|Lëtzebuergesch
mk|Macedonian|Македонски
mai|Maithili|मैथिली
mg|Malagasy|Malagasy
ms|Malay|Bahasa Melayu
ml|Malayalam|മലയാളം
mt|Maltese|Malti
mi|Maori|Te reo Māori
mr|Marathi|मराठी
mni|Meiteilon (Manipuri)|মৈতৈলোন্
lus|Mizo|Mizo ṭawng
mn|Mongolian|Монгол
my|Myanmar (Burmese)|မြန်မာ
ne|Nepali|नेपाली
no|Norwegian|Norsk
or|Odia|ଓଡ଼ିଆ
om|Oromo|Afaan Oromoo
ps|Pashto|پښتو
fa|Persian|فارسی
pl|Polish|Polski
pt|Portuguese|Português
pa|Punjabi|ਪੰਜਾਬੀ
qu|Quechua|Runasimi
ro|Romanian|Română
ru|Russian|Русский
sm|Samoan|Gagana Samoa
sa|Sanskrit|संस्कृतम्
gd|Scots Gaelic|Gàidhlig
nso|Sepedi|Sesotho sa Leboa
sr|Serbian|Српски
st|Sesotho|Sesotho
sn|Shona|ChiShona
sd|Sindhi|سنڌي
si|Sinhala|සිංහල
sk|Slovak|Slovenčina
sl|Slovenian|Slovenščina
so|Somali|Soomaali
es|Spanish|Español
su|Sundanese|Basa Sunda
sw|Swahili|Kiswahili
sv|Swedish|Svenska
tg|Tajik|Тоҷикӣ
ta|Tamil|தமிழ்
tt|Tatar|Татарча
te|Telugu|తెలుగు
th|Thai|ไทย
ti|Tigrinya|ትግርኛ
tr|Turkish|Türkçe
tk|Turkmen|Türkmen
ak|Twi|Twi
uk|Ukrainian|Українська
ur|Urdu|اردو
ug|Uyghur|ئۇيغۇرچە
uz|Uzbek|Oʻzbek
vi|Vietnamese|Tiếng Việt
cy|Welsh|Cymraeg
xh|Xhosa|isiXhosa
yi|Yiddish|ייִדיש
yo|Yoruba|Yorùbá
zu|Zulu|isiZulu
)LANG");
        for (const QString& line :
             raw.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            const QStringList f = line.split(QLatin1Char('|'));
            if (f.size() != 3) continue;
            v.push_back({f[0], f[1], f[2],
                         f[0] == QStringLiteral("en")
                             || f[0] == QStringLiteral("hi")
                             || f[0] == QStringLiteral("mr")});
        }
        return v;
    }();
    return list;
}

bool isKnown(const QString& code) {
    for (const Language& l : catalog())
        if (l.code == code) return true;
    return false;
}
bool isOffline(const QString& code) {
    return code == QStringLiteral("en") || code == QStringLiteral("hi")
        || code == QStringLiteral("mr");
}
bool validPair(const QString& from, const QString& to) {
    if (!isKnown(to) || from == to) return false;
    return from == QStringLiteral("auto") || isKnown(from);
}
QString nameFor(const QString& code) {
    if (code == QStringLiteral("auto"))
        return QStringLiteral("Detect language");
    for (const Language& l : catalog())
        if (l.code == code) return l.name;
    return code;
}
QString nativeFor(const QString& code) {
    for (const Language& l : catalog())
        if (l.code == code) return l.native;
    return QString();
}

// Backend batch959 (testing339 P2, never taken): search was
// toLower-only and whole-query-only, so typing a native name
// without its accents found nothing ("espanol" vs Español,
// "francais" vs Français -- the English names do not contain
// them either), "simplified chinese" missed "Chinese
// (Simplified)", and code fragments "cn"/"tw" found neither
// Chinese variant. Fold both sides the way the other app
// searches do: case-fold, decompose (NFD) and drop combining
// marks after Latin letters only (a Hindi/Thai mark is part
// of the word, never stripped), expand the Latin letters
// that have no decomposition, and require every whitespace
// token of the query to appear across code+name+native.
QString languageSearchKey(const QString& in) {
    const QString decomposed =
        in.toCaseFolded().normalized(QString::NormalizationForm_D);
    QString out;
    out.reserve(decomposed.size());
    ushort lastBase = 0;
    for (const QChar c : decomposed) {
        const QChar::Category cat = c.category();
        if (cat == QChar::Mark_NonSpacing
            || cat == QChar::Mark_SpacingCombining
            || cat == QChar::Mark_Enclosing) {
            const bool latinBase =
                (lastBase >= 0x41 && lastBase <= 0x5a)
                || (lastBase >= 0x61 && lastBase <= 0x7a)
                || (lastBase >= 0xc0 && lastBase <= 0x24f)
                || (lastBase >= 0x1e00 && lastBase <= 0x1eff)
                || (lastBase >= 0xff21 && lastBase <= 0xff5a);
            if (latinBase) continue;
            out += c;
            continue;
        }
        lastBase = c.unicode();
        switch (c.unicode()) {
        case 0x00e6: out += QStringLiteral("ae"); break; // æ
        case 0x0153: out += QStringLiteral("oe"); break; // œ
        case 0x00df: out += QStringLiteral("ss"); break; // ß
        case 0x00f8: out += QLatin1Char('o'); break;     // ø
        case 0x0111: out += QLatin1Char('d'); break;     // đ
        case 0x0142: out += QLatin1Char('l'); break;     // ł
        case 0x00fe: out += QStringLiteral("th"); break; // þ
        case 0x00f0: out += QLatin1Char('d'); break;     // ð
        case 0x0131: out += QLatin1Char('i'); break;     // ı
        default: out += c; break;
        }
    }
    return out;
}

QVariantList search(const QString& query) {
    const QString q = languageSearchKey(query.simplified());
    const QStringList tokens =
        q.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    struct Scored { int rank; int order; const Language* lang; };
    QVector<Scored> hits;
    int order = 0;
    for (const Language& l : catalog()) {
        ++order;
        if (tokens.isEmpty()) {
            // A query of only combining marks folds to nothing:
            // it matches nothing, never the whole catalog.
            if (query.trimmed().isEmpty())
                hits.push_back({3, order, &l});
            continue;
        }
        const QString code = languageSearchKey(l.code);
        const QString name = languageSearchKey(l.name);
        const QString native = languageSearchKey(l.native);
        const QString haystack = code + QLatin1Char(' ') + name
            + QLatin1Char(' ') + native;
        bool allTokens = true;
        for (const QString& token : tokens)
            if (!haystack.contains(token)) { allTokens = false; break; }
        int rank = -1;
        if (code == q || name == q || native == q) rank = 0;
        else if (name.startsWith(q) || native.startsWith(q)
                 || code.startsWith(q)) rank = 1;
        else if (allTokens) rank = 2;
        if (rank >= 0) hits.push_back({rank, order, &l});
    }
    std::sort(hits.begin(), hits.end(),
              [](const Scored& a, const Scored& b) {
                  return a.rank != b.rank ? a.rank < b.rank
                                          : a.order < b.order;
              });
    QVariantList out;
    for (const Scored& h : hits)
        out << QVariantMap{
            {QStringLiteral("code"), h.lang->code},
            {QStringLiteral("name"), h.lang->name},
            {QStringLiteral("native"), h.lang->native},
            {QStringLiteral("offline"), h.lang->offline}};
    return out;
}

QString onlineUrl(const QString& text, const QString& from,
                  const QString& to) {
    QUrl url(QStringLiteral(
        "https://translate.google.com/translate_a/single"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("client"), QStringLiteral("gtx"));
    query.addQueryItem(QStringLiteral("sl"), from);
    query.addQueryItem(QStringLiteral("tl"), to);
    query.addQueryItem(QStringLiteral("dt"), QStringLiteral("t"));
    query.addQueryItem(QStringLiteral("q"), text);
    url.setQuery(query);
    return url.toString(QUrl::FullyEncoded);
}

QVariantMap parseOnlineResponse(const QByteArray& body) {
    if (body.size() > kMaxOnlineBodyBytes)
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("result"), QString()},
                {QStringLiteral("detected"), QString()},
                {QStringLiteral("error"),
                 QStringLiteral("The online translation service "
                                "sent an unreadable reply.")}};
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (!doc.isArray() || doc.array().isEmpty()
        || !doc.array().at(0).isArray())
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("result"), QString()},
                {QStringLiteral("detected"), QString()},
                {QStringLiteral("error"),
                 QStringLiteral("The online translation service "
                                "sent an unreadable reply.")}};
    // Every segment must carry its translated text as a string.
    // A null/empty/non-array segment, or one whose text is not a
    // string, means a piece of the translation is missing or
    // garbled: refuse the whole reply instead of joining the
    // survivors and presenting a partial translation as complete
    // (batch553).
    auto unreadable = [] {
        return QVariantMap{
            {QStringLiteral("ok"), false},
            {QStringLiteral("result"), QString()},
            {QStringLiteral("detected"), QString()},
            {QStringLiteral("error"),
             QStringLiteral("The online translation service "
                            "sent an unreadable reply.")}};
    };
    QString result;
    const QJsonArray segments = doc.array().at(0).toArray();
    if (segments.size() > kMaxOnlineSegments)
        return unreadable();
    for (const QJsonValue& seg : segments) {
        if (!seg.isArray() || seg.toArray().isEmpty()
            || !seg.toArray().at(0).isString())
            return unreadable();
        const QString piece = seg.toArray().at(0).toString();
        if (piece.size() > kMaxOnlineResultChars - result.size())
            return unreadable();
        result += piece;
    }
    QString detected;
    if (doc.array().size() > 2) {
        const QJsonValue reported = doc.array().at(2);
        if (!reported.isString() && !reported.isNull())
            return unreadable();
        detected = reported.toString();
    }
    if (result.trimmed().isEmpty())
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("result"), QString()},
                {QStringLiteral("detected"), detected},
                {QStringLiteral("error"),
                 QStringLiteral("The online translation service "
                                "returned no translation.")}};
    return {{QStringLiteral("ok"), true},
            {QStringLiteral("result"), result},
            {QStringLiteral("detected"), detected},
            {QStringLiteral("error"), QString()}};
}

} // namespace GlassLanguages
