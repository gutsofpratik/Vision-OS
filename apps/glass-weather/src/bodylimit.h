#pragma once
#include <QNetworkReply>
#include <QObject>

// Response body caps (security batch119): every Weather reply
// (Open-Meteo forecast/geocoding/air-quality, NWS alerts,
// reverse-geocode, OSM tiles) was readAll()ed with a 15 s
// transfer timeout but no size cap, so a hostile or broken
// endpoint could stream an unbounded body into memory inside
// the timeout -- tiles even buffered fully before their 2 MB
// stored-size check. guardReply bounds the reply read buffer
// at cap+1 (downloadProgress alone is too coarse: it can jump
// from under the cap straight to the full body) and aborts as
// soon as buffered bytes pass the cap; every finished handler
// already treats a reply error honestly (stale snapshot /
// alerts note / failed tile mark), so an aborted oversized
// body is never parsed or stored. No handler streams reads --
// all read once at finished -- so the buffer bound cannot
// stall a legitimate reply. Caps are generous: forecast/alert
// JSON is well under 1 MB, a stored tile is at most 2 MB.
namespace weatherbody {
constexpr qint64 kMaxBodyBytes = 16 * 1024 * 1024;
constexpr qint64 kMaxTileBytes = 2 * 1024 * 1024;
inline void guardReply(QNetworkReply* reply,
                       qint64 cap = kMaxBodyBytes) {
    reply->setReadBufferSize(cap + 1);
    QObject::connect(reply, &QNetworkReply::readyRead, reply,
                     [reply, cap] {
                         if (reply->bytesAvailable() > cap)
                             reply->abort();
                     });
    QObject::connect(reply, &QNetworkReply::downloadProgress, reply,
                     [reply, cap](qint64 received, qint64) {
                         if (received > cap && !reply->isFinished())
                             reply->abort();
                     });
}
} // namespace weatherbody
