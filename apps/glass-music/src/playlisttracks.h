#pragma once
#include <QHash>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

// Playlist resolution: the rows of the named playlist, in
// playlist path order. A capped library holds 5,000 tracks and
// a stored playlist up to 10,000 paths, and QML re-evaluates
// viewTracks() on the GUI thread, so this must be linear: one
// path -> rows index over the library, then one lookup per
// playlist path. (The old paths x tracks nested scan, copying a
// QVariantMap per pair, froze Music for seconds opening a large
// playlist.) Semantics match that scan exactly: every playlist
// matching the name contributes in order, duplicate paths repeat
// their rows, duplicate track rows for one path all appear in
// library order, unknown paths are skipped.
// Pure QtCore so tests/playlisttracks-test.cpp can prove it.
namespace PlaylistTracks {

inline QVariantList resolve(const QVariantList& playlists,
                            const QVariantList& tracks,
                            const QString& name) {
    QHash<QString, QVariantList> byPath;
    byPath.reserve(tracks.size());
    for (const QVariant& t : tracks)
        byPath[t.toMap().value(QStringLiteral("path")).toString()]
            << t;
    QVariantList out;
    for (const QVariant& v : playlists) {
        const QVariantMap pl = v.toMap();
        if (pl.value(QStringLiteral("name")).toString() != name)
            continue;
        for (const QString& path :
             pl.value(QStringLiteral("paths")).toStringList())
            out += byPath.value(path);
    }
    return out;
}

} // namespace PlaylistTracks
