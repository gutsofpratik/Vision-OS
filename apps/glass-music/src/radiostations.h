#pragma once
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVector>

// Live radio stations (macOS Music Radio grammar): a small curated
// catalogue of real public internet streams, each with fallback
// stream URLs tried in order before the station is honestly
// reported unavailable. Pure data + rules; the backend owns the
// player, connection state and error reporting. No account, no
// copied station artwork: tiles are original Glass Music art.
namespace RadioStations {

struct Station {
    QString id;          // stable slug, never shown
    QString name;        // station name as broadcast
    QString genre;       // short shelf label
    QString description; // one honest line about the station
    QStringList urls;    // https stream URLs, primary first
};

inline const QVector<Station>& catalog() {
    static const QVector<Station> kStations = {
        {QStringLiteral("radio-paradise"),
         QStringLiteral("Radio Paradise"),
         QStringLiteral("Eclectic"),
         QStringLiteral("Listener-supported eclectic mix, DJ-curated."),
         {QStringLiteral("https://stream.radioparadise.com/mp3-192"),
          QStringLiteral("https://stream.radioparadise.com/aac-320")}},
        {QStringLiteral("radio-paradise-mellow"),
         QStringLiteral("Radio Paradise Mellow"),
         QStringLiteral("Mellow"),
         QStringLiteral("The laid-back Radio Paradise mix."),
         {QStringLiteral("https://stream.radioparadise.com/mellow-192")}},
        {QStringLiteral("kexp"),
         QStringLiteral("KEXP 90.3"),
         QStringLiteral("Alternative"),
         QStringLiteral("Seattle public radio, new and independent music."),
         {QStringLiteral("https://kexp.streamguys1.com/kexp160.aac")}},
        {QStringLiteral("wnyc"),
         QStringLiteral("WNYC 93.9 FM"),
         QStringLiteral("News & Talk"),
         QStringLiteral("New York public radio: news, talk and culture."),
         {QStringLiteral("https://fm939.wnyc.org/wnycfm")}},
        {QStringLiteral("soma-groove-salad"),
         QStringLiteral("Groove Salad"),
         QStringLiteral("Ambient / Downtempo"),
         QStringLiteral("SomaFM's chilled ambient and downtempo beats."),
         {QStringLiteral("https://ice1.somafm.com/groovesalad-128-mp3"),
          QStringLiteral("https://ice6.somafm.com/groovesalad-128-mp3"),
          QStringLiteral("https://ice3.somafm.com/groovesalad-128-mp3")}},
        {QStringLiteral("soma-drone-zone"),
         QStringLiteral("Drone Zone"),
         QStringLiteral("Ambient"),
         QStringLiteral("SomaFM deep ambient drones for focus."),
         {QStringLiteral("https://ice1.somafm.com/dronezone-128-mp3"),
          QStringLiteral("https://ice6.somafm.com/dronezone-128-mp3"),
          QStringLiteral("https://ice3.somafm.com/dronezone-128-mp3")}},
        {QStringLiteral("soma-secret-agent"),
         QStringLiteral("Secret Agent"),
         QStringLiteral("Lounge"),
         QStringLiteral("SomaFM spy-lounge and exotica soundtrack."),
         {QStringLiteral("https://ice1.somafm.com/secretagent-128-mp3"),
          QStringLiteral("https://ice6.somafm.com/secretagent-128-mp3"),
          QStringLiteral("https://ice3.somafm.com/secretagent-128-mp3")}},
        {QStringLiteral("soma-lush"),
         QStringLiteral("Lush"),
         QStringLiteral("Chill / Vocal"),
         QStringLiteral("SomaFM mellow, mostly female vocal chill."),
         {QStringLiteral("https://ice1.somafm.com/lush-128-mp3"),
          QStringLiteral("https://ice6.somafm.com/lush-128-mp3"),
          QStringLiteral("https://ice3.somafm.com/lush-128-mp3")}},
        {QStringLiteral("nightride"),
         QStringLiteral("Nightride FM"),
         QStringLiteral("Synthwave"),
         QStringLiteral("Synthwave and retro-electronic radio."),
         {QStringLiteral("https://stream.nightride.fm/nightride.mp3")}},
        {QStringLiteral("chillsynth"),
         QStringLiteral("Chillsynth"),
         QStringLiteral("Chillwave"),
         QStringLiteral("Nightride's chillwave and chill-synth channel."),
         {QStringLiteral("https://stream.nightride.fm/chillsynth.mp3")}},
        {QStringLiteral("plaza-one"),
         QStringLiteral("Plaza One"),
         QStringLiteral("Vaporwave"),
         QStringLiteral("Vaporwave and future-funk, around the clock."),
         {QStringLiteral("https://radio.plaza.one/mp3")}},
        {QStringLiteral("npo-3fm"),
         QStringLiteral("NPO 3FM"),
         QStringLiteral("Pop"),
         QStringLiteral("Dutch public pop and alternative radio."),
         {QStringLiteral("https://icecast.omroep.nl/3fm-bb-mp3")}},
        {QStringLiteral("npo-radio-2"),
         QStringLiteral("NPO Radio 2"),
         QStringLiteral("Pop / Classics"),
         QStringLiteral("Dutch public radio: pop and timeless hits."),
         {QStringLiteral("https://icecast.omroep.nl/radio2-bb-mp3")}},
        {QStringLiteral("npo-radio-4"),
         QStringLiteral("NPO Radio 4"),
         QStringLiteral("Classical"),
         QStringLiteral("Dutch public classical music radio."),
         {QStringLiteral("https://icecast.omroep.nl/radio4-bb-mp3")}},
    };
    return kStations;
}

inline const Station* find(const QString& id) {
    for (const Station& s : catalog())
        if (s.id == id) return &s;
    return nullptr;
}

// A stream URL the player may open: https only (a station list must
// never downgrade to cleartext or a local file), with a real host.
inline bool isStreamUrl(const QString& text) {
    const QUrl url(text);
    return url.isValid() && url.scheme() == QStringLiteral("https")
        && !url.host().isEmpty() && url.userInfo().isEmpty();
}

// Index of the next fallback to try after `failedIndex`, or -1 when
// every URL has failed and the station is unavailable.
inline int nextUrlIndex(const Station& station, int failedIndex) {
    const int next = failedIndex + 1;
    return next < station.urls.size() ? next : -1;
}

// Radio identity rides in currentPath as "radio:<id>" so the
// now-playing bar, MPRIS and transport share one identity; local
// tracks are plain file paths and never carry the prefix.
inline QString pathFor(const QString& id) {
    return QStringLiteral("radio:") + id;
}
inline bool isRadioPath(const QString& path) {
    return path.startsWith(QStringLiteral("radio:"))
        && find(path.mid(6)) != nullptr;
}
inline QString idFromPath(const QString& path) {
    return isRadioPath(path) ? path.mid(6) : QString();
}

// Connection states the UI may show. "playing" is only ever set
// from the player's own buffered/playing report, never optimistically.
inline bool isKnownState(const QString& state) {
    return state == QStringLiteral("idle")
        || state == QStringLiteral("connecting")
        || state == QStringLiteral("playing")
        || state == QStringLiteral("stopped")
        || state == QStringLiteral("unavailable");
}

} // namespace RadioStations
