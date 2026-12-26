#pragma once
#include "autolibrary.h"
#include "people.h"
#include <QHash>
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <atomic>
#include <memory>
class QFileSystemWatcher;
class QProcess;
class QTimer;
class QNetworkAccessManager;
// Albums are the real subfolders of ~/Pictures (plus All Photos, Recents
// and a Favourites list persisted as JSON in the app config dir).
// `items` carries real per-photo facts (pixel size from the image header,
// aspect ratio for the justified grid, size, modified time, favourite
// flag) so the UI never guesses. Edits never overwrite the original:
// rotate/flip/crop/adjust write a "-edited" PNG copy and return its path,
// or "" with status explaining the failure. Trash uses the freedesktop
// trash (QFile::moveToTrash), never a silent permanent delete.
class PhotosBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Photos)
    QML_SINGLETON
    Q_PROPERTY(QStringList photos READ photos NOTIFY changed)
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)
    Q_PROPERTY(QVariantList albums READ albums NOTIFY changed)
    Q_PROPERTY(QString album READ album NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QStringList favourites READ favourites NOTIFY changed)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY changed)
    Q_PROPERTY(QString picturesDir READ picturesDir CONSTANT)
    // QA hook: GLASS_PHOTOS_STATE=info opens the first photo with
    // the Info inspector showing (screenshot verification only;
    // batch586: armed only offscreen + GLASS_SCREENSHOT).
    Q_PROPERTY(QString qaState READ qaState CONSTANT)
    // Live Text (Settings > Language & Region, shared pref
    // customize/language-live-text, default on): OFF hides the
    // Live Text entry in Photos entirely and cancels any job.
    // Recognition is the system tesseract CLI, run async with a
    // timeout; state: idle | running | done | error, and every
    // failure (missing tesseract, no language data, timeout,
    // tesseract's own stderr) is surfaced verbatim, never faked.
    Q_PROPERTY(bool liveTextEnabled READ liveTextEnabled
               NOTIFY liveTextChanged)
    Q_PROPERTY(bool liveTextBusy READ liveTextBusy
               NOTIFY liveTextChanged)
    Q_PROPERTY(QString liveTextState READ liveTextState
               NOTIFY liveTextChanged)
    Q_PROPERTY(QString liveTextText READ liveTextText
               NOTIFY liveTextChanged)
    Q_PROPERTY(QString liveTextError READ liveTextError
               NOTIFY liveTextChanged)
    // e.g. "tesseract · eng+hin" once done; names any locale
    // language whose traineddata was missing.
    Q_PROPERTY(QString liveTextDetail READ liveTextDetail
               NOTIFY liveTextChanged)
    // Photo the current state/result belongs to ("" = none), so
    // the UI never shows one photo's text under another.
    Q_PROPERTY(QString liveTextPath READ liveTextPath
               NOTIFY liveTextChanged)
    // Audio descriptions (Settings > Accessibility, shared a11y/*
    // pref accessibility-audio-descriptions, default off): ON
    // means opening a photo speaks its embedded description, or
    // name/date/dimensions/camera when it has none
    // (src/audiodescription.h), via spd-say/espeak. Watched live
    // through the same pref watcher as Live Text.
    Q_PROPERTY(bool audioDescriptions READ audioDescriptions
               NOTIFY audioDescriptionsChanged)
    // Duplicates (Utilities > Duplicates): exact byte-for-byte
    // copies only, proven by SHA-256 in src/duplicates.* — a
    // resized or edited version of the same picture is never
    // flagged. The scan runs off the UI thread (hashing a whole
    // library must not freeze the grid) and is cancellable;
    // state: idle | scanning | done | stale (library changed
    // since the scan; the view rescans). Each group map:
    // {paths, keeper, extras, count, sizeLabel,
    //  reclaimableLabel} where keeper is the copy a merge keeps
    // (favourite first, then album member) and extras the rest.
    Q_PROPERTY(QString duplicatesState READ duplicatesState
               NOTIFY duplicatesChanged)
    Q_PROPERTY(QVariantList duplicateGroups READ duplicateGroups
               NOTIFY duplicatesChanged)
    Q_PROPERTY(int duplicateExtraCount READ duplicateExtraCount
               NOTIFY duplicatesChanged)
    Q_PROPERTY(QString duplicateReclaimable
               READ duplicateReclaimable NOTIFY duplicatesChanged)
    // Honest scan summary ("Scanned N photos · exact copies
    // only · M unreadable skipped"), never a similarity claim.
    Q_PROPERTY(QString duplicatesDetail READ duplicatesDetail
               NOTIFY duplicatesChanged)
    // Map places: photos with real GPS EXIF or a user-added
    // location grouped into ~1 km places (src/places.*). The Map
    // view is a real OpenStreetMap tile map (attribution shown,
    // tiles cached, only on-screen tiles fetched -- same policy
    // as Weather); offline it says so and pins still show.
    Q_PROPERTY(QVariantList places READ places NOTIFY changed)
    // Map option (persisted): ON shows the tile map and lets a
    // photo's location open centred on its pin; OFF keeps the
    // plain grid/pin canvas and downloads no tiles.
    Q_PROPERTY(bool mapEnabled READ mapEnabled NOTIFY mapChanged)
    Q_PROPERTY(QVariantList mapTiles READ mapTiles NOTIFY mapChanged)
    Q_PROPERTY(QVariantList mapPins READ mapPins NOTIFY mapChanged)
    Q_PROPERTY(QString mapNote READ mapNote NOTIFY mapChanged)
    // Place search (Nominatim) for Add Location.
    Q_PROPERTY(QVariantList placeResults READ placeResults
               NOTIFY placeSearchChanged)
    Q_PROPERTY(QString placeSearchState READ placeSearchState
               NOTIFY placeSearchChanged)
    Q_PROPERTY(int locatedCount READ locatedCount NOTIFY changed)
    // People & Pets: people the user named and tagged by hand
    // (src/people.*) -- no face/pet recognition exists, nothing
    // is scanned or uploaded. Each map {id, name, count,
    // missingCount, cover, coverChosen, paths}: count/paths cover
    // only tagged
    // photos still in the library; missingCount is tagged paths
    // no longer in it (trashed/moved -- the tag is kept, so
    // restoring the file brings the photo back). Persisted as
    // people.json beside favourites.json.
    Q_PROPERTY(QVariantList people READ people NOTIFY changed)
    // Distinct library photos tagged with at least one person.
    Q_PROPERTY(int peoplePhotoCount READ peoplePhotoCount
               NOTIFY changed)
public:
    explicit PhotosBackend(QObject* parent = nullptr);
    QStringList photos() const { return m_photos; }
    QVariantList places() const { return m_places; }
    int locatedCount() const { return m_locatedCount; }
    QVariantList people() const { return m_peopleCards; }
    int peoplePhotoCount() const { return m_peoplePhotoCount; }
    QVariantList items() const { return m_items; }
    QVariantList albums() const { return m_albums; }
    QString album() const { return m_album; }
    QString status() const { return m_status; }
    QStringList favourites() const { return m_favourites; }
    int totalCount() const { return m_all.size(); }
    QString picturesDir() const;
    QString qaState() const {
        // batch586: screenshot QA state is armed only offscreen
        // with GLASS_SCREENSHOT (scripts/screenshots.sh); a
        // leaked session env must never open the first photo /
        // inspector / Live Text in production.
        if (qEnvironmentVariable("QT_QPA_PLATFORM")
                != QLatin1String("offscreen")
            || qgetenv("GLASS_SCREENSHOT").isEmpty())
            return QString();
        return QString::fromLocal8Bit(qgetenv("GLASS_PHOTOS_STATE"));
    }
    Q_INVOKABLE void refresh();
    bool mapEnabled() const { return m_mapEnabled; }
    QVariantList mapTiles() const { return m_mapTiles; }
    QVariantList mapPins() const { return m_mapPins; }
    QString mapNote() const { return m_mapNote; }
    QVariantList placeResults() const { return m_placeResults; }
    QString placeSearchState() const { return m_placeSearchState; }
    Q_INVOKABLE void setMapEnabled(bool on);
    // Lay out tiles+pins for a viewport centred on lat/lon.
    Q_INVOKABLE void setMapView(double lat, double lon, int zoom,
                                int width, int height);
    Q_INVOKABLE void retryMap();
    // Viewport pixel -> {latitude, longitude} (drop a pin).
    Q_INVOKABLE QVariantMap mapLatLonAt(double x, double y) const;
    Q_INVOKABLE void searchPlaces(const QString& query);
    // User-added location for a photo (persisted locations.json;
    // wins over EXIF GPS). photoLocation returns {} when none,
    // else {latitude, longitude, label, source: user|exif}.
    Q_INVOKABLE QVariantMap photoLocation(const QString& path) const;
    Q_INVOKABLE bool setPhotoLocation(const QString& path, double lat,
                                      double lon, const QString& label);
    Q_INVOKABLE bool clearPhotoLocation(const QString& path);
    // "" = all, "favourites", "recents", "place:<key>" (a Map
    // place from `places`), "person:<id>" (a person from
    // `people`), otherwise an album folder path.
    Q_INVOKABLE void setAlbum(const QString& albumPath);
    Q_INVOKABLE QVariantMap metadata(const QString& path) const;
    Q_INVOKABLE bool isFavourite(const QString& path) const;
    Q_INVOKABLE void toggleFavourite(const QString& path);
    // op: rotate-left | rotate-right | flip-horizontal | flip-vertical |
    //     brighter | darker | more-contrast | less-contrast |
    //     centre-square | crop-4x3 | crop-3x2 | crop-16x9
    Q_INVOKABLE QString editCopy(const QString& path, const QString& op);
    // Slider edit: brightness/contrast/saturation each -100..100.
    // Writes one "-edited" PNG with all three applied; "" on failure.
    Q_INVOKABLE QString adjustCopy(const QString& path, int brightness,
                                   int contrast, int saturation);
    // Create ~/Pictures/<name> as a new album. Returns its path or "".
    Q_INVOKABLE QString createAlbum(const QString& name);
    // Rename a ~/Pictures/<album> folder; returns new path or "".
    Q_INVOKABLE QString renameAlbum(const QString& albumPath,
                                    const QString& name);
    // Move a ~/Pictures/<album> folder to system trash.
    Q_INVOKABLE bool deleteAlbum(const QString& albumPath);
    // Move to the system trash. True only when the file really moved.
    Q_INVOKABLE bool moveToTrash(const QString& path);
    // Open the containing folder in the default file manager.
    Q_INVOKABLE bool revealInFolder(const QString& path);
    // Copy image files (file:// urls or paths) into ~/Pictures,
    // never overwriting. Returns how many landed.
    Q_INVOKABLE int importFiles(const QStringList& urls);
    // Copy a photo into an album folder (original stays put).
    // Returns the new path, or "" with status explaining.
    Q_INVOKABLE QString copyToAlbum(const QString& path, const QString& albumPath);
    // --- Multi-selection (grid) -----------------------------------
    // Selection rules live in src/selection.* (one definition of
    // what Cmd/Shift-click mean); these are thin QML bridges.
    Q_INVOKABLE QStringList selectionToggle(const QStringList& selection,
                                            const QString& path) const;
    Q_INVOKABLE QStringList selectionRange(const QStringList& visibleOrder,
                                           const QString& anchor,
                                           const QString& target) const;
    Q_INVOKABLE QStringList selectionUnion(const QStringList& selection,
                                           const QStringList& extra) const;
    Q_INVOKABLE QStringList selectionPrune(const QStringList& selection,
                                           const QStringList& allowed) const;
    Q_INVOKABLE bool allFavourites(const QStringList& paths) const;
    // Batch actions over a multi-selection. Each refreshes once,
    // persists favourites once, and reports partial success
    // honestly in `status` plus the returned map:
    // {changed|copied|trashed, unchanged|alreadyThere, failed,
    //  missing, succeeded: [paths that really landed]}.
    // Missing files are counted, never silently claimed.
    Q_INVOKABLE QVariantMap setFavourites(const QStringList& paths,
                                          bool favourite);
    Q_INVOKABLE QVariantMap copyManyToAlbum(const QStringList& paths,
                                            const QString& albumPath);
    Q_INVOKABLE QVariantMap moveManyToTrash(const QStringList& paths);
    // --- People & Pets (manual tags, src/people.*) ---------------
    // Create a person; returns the new id, or "" with status
    // explaining (blank/duplicate name, unwritable people.json,
    // or an unreadable existing file that must not be clobbered).
    Q_INVOKABLE QString createPerson(const QString& name);
    Q_INVOKABLE bool renamePerson(const QString& id,
                                  const QString& name);
    // Remove the person and their tags; photo files untouched.
    Q_INVOKABLE bool removePerson(const QString& id);
    // Merge `mergeId` into `keepId`: keeper name/id stay, tags
    // union, merged record removed, photo files untouched.
    // Status states moved vs already-tagged counts.
    Q_INVOKABLE bool mergePeople(const QString& keepId,
                                 const QString& mergeId);
    // Choose the person's cover photo ("" clears the choice back
    // to first live tag). The photo must be tagged with them.
    Q_INVOKABLE bool setPersonCover(const QString& id,
                                    const QString& path);
    // Tag/untag a batch. Only photos in the library can be
    // tagged; the rest count as `missing`, never claimed. Each
    // returns {changed, unchanged, missing} and reports the same
    // counts in status. Saves once; on save failure the change
    // is rolled back and status says so.
    Q_INVOKABLE QVariantMap tagPeople(const QStringList& paths,
                                      const QString& personId);
    Q_INVOKABLE QVariantMap untagPeople(const QStringList& paths,
                                        const QString& personId);
    // [{id, name}] tagged in one photo (Info inspector chips).
    Q_INVOKABLE QVariantList peopleForPhoto(const QString& path) const;
    bool liveTextEnabled() const { return m_liveTextEnabled; }
    bool liveTextBusy() const {
        return m_liveTextState == QStringLiteral("running");
    }
    QString liveTextState() const { return m_liveTextState; }
    QString liveTextText() const { return m_liveTextText; }
    QString liveTextError() const { return m_liveTextError; }
    QString liveTextDetail() const { return m_liveTextDetail; }
    QString liveTextPath() const { return m_liveTextPath; }
    // Re-read the shared pref now (the config files are also
    // watched, so a Settings toggle lands live; this is the
    // belt-and-braces read before showing/running Live Text).
    Q_INVOKABLE void refreshLiveTextEnabled();
    // Start async OCR of `path` (no-op state=error when the pref
    // is off). A new call cancels and supersedes any running job.
    Q_INVOKABLE void recogniseLiveText(const QString& path);
    Q_INVOKABLE void cancelLiveText();
    // Copy text (the selection, or all of it) to the clipboard.
    Q_INVOKABLE bool copyText(const QString& text);
    bool audioDescriptions() const { return m_audioDescriptions; }
    // Speak the description of `path` when the row is on. False
    // when the row is off, the file carries nothing to say, or no
    // speech tool (spd-say/espeak) is installed -- never faked.
    Q_INVOKABLE bool speakDescription(const QString& path);
    QString duplicatesState() const { return m_duplicatesState; }
    QVariantList duplicateGroups() const { return m_duplicateGroups; }
    int duplicateExtraCount() const { return m_duplicateExtraCount; }
    QString duplicateReclaimable() const {
        return m_duplicateReclaimable;
    }
    QString duplicatesDetail() const { return m_duplicatesDetail; }
    // Scan the whole library (no-op while a scan is running or
    // a fresh result is already showing). rescanDuplicates
    // forces a new scan; cancelDuplicates stops one in flight
    // and drops back to idle without claiming a result.
    Q_INVOKABLE void scanDuplicates();
    Q_INVOKABLE void rescanDuplicates();
    Q_INVOKABLE void cancelDuplicates();
    // Merge one group: trash `extras`, keep `keeper`. Every
    // extra is re-hashed against the keeper at merge time, so a
    // copy edited since the scan is refused (counted `changed`),
    // never trashed on a stale result; the keeper itself is
    // never in the trash set. A favourite flag on a trashed
    // copy transfers to the keeper. Returns {trashed, failed,
    // missing, changed, favouriteTransferred, succeeded} and
    // rescans when anything really moved.
    Q_INVOKABLE QVariantMap mergeDuplicateGroup(
        const QString& keeper, const QStringList& extras);
signals:
    void changed();
    void liveTextChanged();
    void audioDescriptionsChanged();
    void duplicatesChanged();
    void mapChanged();
    void placeSearchChanged();
private:
    void loadFavourites();
    bool saveFavourites();
    void loadPeople();
    bool savePeople();
    // Persist a people mutation, rolling back to `before` on
    // save failure; rebuilds cards + current view either way and
    // leaves the outcome in status.
    bool commitPeople(const QList<GlassPeople::Person>& before,
                      const QString& message);
    QVariantMap setPeopleTagged(const QStringList& paths,
                                const QString& personId, bool tagged);
    void rebuildItems();
    void rebuildPlaces();
    QStringList libraryRoots() const;
    void watchLibrary();
    void loadTombstones();
    bool saveTombstones();
    void recordDeleted(const QString& path, bool withHash);
    void loadUserLocations();
    bool saveUserLocations();
    void refreshMapTiles();
    void rebuildPeople();
    bool readLiveTextEnabled() const;
    void watchLiveTextPref();
    void refreshAudioDescriptions();
    void startDuplicateScan();
    void liveTextFail(int generation, const QString& message);
    void liveTextCleanupProcess();
    void liveTextStartOcr(int generation, const QString& imagePath,
                          const QString& note);
    QStringList m_all, m_photos, m_favourites;
    QVariantList m_albums, m_items, m_places, m_peopleCards;
    QList<GlassPeople::Person> m_people;
    int m_locatedCount = 0;
    int m_peoplePhotoCount = 0;
    // people.json exists but could not be read as people data:
    // mutations refuse rather than overwrite it blind.
    bool m_peopleUnreadable = false;
    // path -> {stamp, has, latitude, longitude}; stamp is
    // mtime+size, so an edited file is re-read, others are not.
    QHash<QString, QVariantMap> m_gpsCache;
    QString m_album, m_status;
    bool m_liveTextEnabled = true;
    bool m_audioDescriptions = false;
    QString m_liveTextState = QStringLiteral("idle");
    QString m_liveTextText, m_liveTextError, m_liveTextDetail;
    QString m_liveTextPath;
    QProcess* m_liveTextProc = nullptr;
    QTimer* m_liveTextTimeout = nullptr;
    QFileSystemWatcher* m_prefWatcher = nullptr;
    QFileSystemWatcher* m_libraryWatcher = nullptr;
    QTimer* m_libraryDebounce = nullptr;
    QVector<GlassAutoLibrary::Tombstone> m_tombstones;
    QHash<QString, GlassAutoLibrary::UserLocation> m_userLocations;
    bool m_mapEnabled = true;
    QVariantList m_mapTiles, m_mapPins, m_placeResults;
    QString m_mapNote;
    QString m_placeSearchState = QStringLiteral("idle");
    double m_mapLat = 20.0, m_mapLon = 0.0;
    int m_mapZoom = 3, m_mapWidth = 0, m_mapHeight = 0;
    bool m_mapViewSet = false;
    QNetworkAccessManager* m_net = nullptr;
    QSet<QString> m_tileFetching, m_tileFailed;
    int m_placeSearchGeneration = 0;
    int m_liveTextGeneration = 0;
    QString m_liveTextExe, m_liveTextTempPath, m_liveTextStage;
    QStringList m_liveTextLangs;
    QString m_duplicatesState = QStringLiteral("idle");
    QVariantList m_duplicateGroups;
    int m_duplicateExtraCount = 0;
    QString m_duplicateReclaimable, m_duplicatesDetail;
    int m_duplicatesGeneration = 0;
    // Shared with the scan thread; set by cancelDuplicates /
    // a superseding scan so hashing stops between chunks.
    std::shared_ptr<std::atomic_bool> m_duplicatesCancel;
};
