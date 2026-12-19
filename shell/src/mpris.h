#pragma once
#include <QHash>
#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>
class QTimer;
// MPRIS Now Playing backend for Control Centre. Watches
// org.mpris.MediaPlayer2.* names on the session bus (ListNames +
// NameOwnerChanged), reads org.mpris.MediaPlayer2.Player properties
// (PlaybackStatus / Metadata / Can*) via Properties.GetAll, and
// re-reads on PropertiesChanged. Selection: a Playing player wins,
// then Paused, then Stopped; ties keep the current player, else the
// first service name (deterministic). No player (or no session bus)
// = available false and empty strings -- the UI shows its honest
// "Nothing playing" state, never an invented track. Transport calls
// are async D-Bus method calls on the selected player only.
class MprisController : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Mpris)
    QML_SINGLETON
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString artist READ artist NOTIFY changed)
    Q_PROPERTY(QString album READ album NOTIFY changed)
    Q_PROPERTY(QString artUrl READ artUrl NOTIFY changed)
    Q_PROPERTY(QString playbackStatus READ playbackStatus NOTIFY changed)
    Q_PROPERTY(QString playerName READ playerName NOTIFY changed)
    Q_PROPERTY(bool canPlayPause READ canPlayPause NOTIFY changed)
    Q_PROPERTY(bool canNext READ canNext NOTIFY changed)
    Q_PROPERTY(bool canPrev READ canPrev NOTIFY changed)
public:
    explicit MprisController(QObject* parent = nullptr);
    bool available() const { return !m_current.isEmpty(); }
    QString title() const;
    QString artist() const;
    QString album() const;
    QString artUrl() const;
    QString playbackStatus() const; // Playing | Paused | Stopped | ""
    QString playerName() const;     // Identity, else service suffix
    bool canPlayPause() const;
    bool canNext() const;
    bool canPrev() const;
    Q_INVOKABLE void playPause();
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void refresh();
signals:
    void changed();
private slots:
    void onNameOwnerChanged(const QString& name, const QString& oldOwner,
                            const QString& newOwner);
    void onPropertiesChanged();
private:
    struct Player {
        QString status;   // PlaybackStatus
        QString identity; // org.mpris.MediaPlayer2.Identity
        QString title, artist, album, artUrl;
        bool canPlay = false, canPause = false;
        bool canNext = false, canPrev = false;
        bool loaded = false; // GetAll answered at least once
    };
    void queryPlayer(const QString& service);
    void refreshKnown(); // re-read known players, no ListNames
    const Player* currentPlayer() const;
    void applyPlayerProps(const QString& service, const QVariantMap& props);
    void applyIdentity(const QString& service, const QVariantMap& props);
    void reselect();
    void callPlayer(const QString& method);
    QHash<QString, Player> m_players; // service name -> state
    QString m_current;                // selected service, "" = none
    QTimer* m_refreshTimer = nullptr; // post-call settle re-read
};
