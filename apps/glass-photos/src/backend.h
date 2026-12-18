#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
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
    // the Info inspector showing (screenshot verification only).
    Q_PROPERTY(QString qaState READ qaState CONSTANT)
public:
    explicit PhotosBackend(QObject* parent = nullptr);
    QStringList photos() const { return m_photos; }
    QVariantList items() const { return m_items; }
    QVariantList albums() const { return m_albums; }
    QString album() const { return m_album; }
    QString status() const { return m_status; }
    QStringList favourites() const { return m_favourites; }
    int totalCount() const { return m_all.size(); }
    QString picturesDir() const;
    QString qaState() const {
        return QString::fromLocal8Bit(qgetenv("GLASS_PHOTOS_STATE"));
    }
    Q_INVOKABLE void refresh();
    // "" = all, "favourites", "recents", otherwise an album folder path.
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
signals: void changed();
private:
    void loadFavourites();
    bool saveFavourites();
    void rebuildItems();
    QStringList m_all, m_photos, m_favourites;
    QVariantList m_albums, m_items;
    QString m_album, m_status;
};
