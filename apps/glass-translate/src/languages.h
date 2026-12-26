#pragma once
#include <QString>
#include <QVariantList>
#include <QVariantMap>

// Language catalog + online-translation core for Translate.
//
// The bundled offline dictionary covers English/Hindi/Marathi
// only (backend.cpp) and stays the instant, private default for
// those three. Every other language in this catalog is translated
// by the online service (Google Translate's public endpoint) and
// the UI labels it as online — text leaves the device only for
// those pairs (or when the user explicitly asks for a full-
// sentence online translation of an offline pair). Nothing here
// invents a translation: a failed request is an error, never a
// guessed result.
namespace GlassLanguages {

struct Language {
    QString code;   // service code, e.g. "fr", "zh-CN"
    QString name;   // English name
    QString native; // name in the language itself (may equal name)
    bool offline;   // bundled dictionary covers it (en/hi/mr)
};

// Full catalog, alphabetical by English name. "auto" is NOT in
// the catalog: it is a source-only pseudo-language (detect).
const QVector<Language>& catalog();

bool isKnown(const QString& code);    // in catalog
bool isOffline(const QString& code);  // en/hi/mr
// Source may be "auto" or a catalog code; target must be a
// catalog code; the two must differ (auto differs from all).
bool validPair(const QString& from, const QString& to);
QString nameFor(const QString& code);   // "Detect language" for auto
QString nativeFor(const QString& code);

// Searchable dropdown data: [{code,name,native,offline}].
// Empty query returns the whole catalog (the dropdown scrolls);
// otherwise ranked exact-code/name, then name/native prefix,
// then every query token appearing across code+name+native —
// case- and diacritic-insensitive (batch959), so "fran",
// "francais", "Français" and "fr" all find French, and
// "simplified chinese" finds Chinese (Simplified). No match
// returns empty, never a guess.
QVariantList search(const QString& query);

// Online request URL for `text` (capped by the caller). Pure so
// the harness can check encoding without any network.
QString onlineUrl(const QString& text, const QString& from,
                  const QString& to);

// Reply bounds (security batch651): the request text is capped
// at 2000 chars by the caller, so a real reply is far below
// these. Anything larger is a hostile/broken service reply and
// is refused whole, never buffered or joined unbounded.
inline constexpr qsizetype kMaxOnlineBodyBytes = 1024 * 1024;
inline constexpr qsizetype kMaxOnlineResultChars = 64 * 1024;
inline constexpr qsizetype kMaxOnlineSegments = 8192;

// Parse the service response. Returns {ok, result, detected,
// error}: result is the joined translated segments, detected is
// the source language the service reports ("" when it reports
// none). Malformed/empty responses are ok=false with a plain
// error — a partial or invented result is never returned.
QVariantMap parseOnlineResponse(const QByteArray& body);

} // namespace GlassLanguages
