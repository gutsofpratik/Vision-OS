#pragma once
#include <QDBusAbstractAdaptor>
#include <QDBusObjectPath>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

class MusicBackend;

// MPRIS publisher: Glass Music as org.mpris.MediaPlayer2.glassmusic on
// the session bus, object /org/mpris/MediaPlayer2, so the shell's
// Control Centre Now Playing (shell/src/mpris.cpp, a reader of exactly
// this interface) and any other MPRIS client can see and drive real
// playback. Two adaptors on the backend object: the root interface
// (Identity/DesktopEntry/Raise/Quit) and the Player interface
// (PlaybackStatus/Metadata/Volume/Position + transport methods).
// Everything reads through to MusicBackend; nothing is cached here, so
// the bus can never disagree with the app. If there is no session bus
// (or the name is taken by another instance and the per-instance name
// also fails) available() is false and playback is unaffected.
class MprisRootAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ canQuit)
    Q_PROPERTY(bool CanRaise READ canRaise)
    Q_PROPERTY(bool HasTrackList READ hasTrackList)
    Q_PROPERTY(QString Identity READ identity)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry)
    Q_PROPERTY(QStringList SupportedUriSchemes READ supportedUriSchemes)
    Q_PROPERTY(QStringList SupportedMimeTypes READ supportedMimeTypes)
public:
    explicit MprisRootAdaptor(MusicBackend* backend);
    bool canQuit() const { return true; }
    bool canRaise() const { return true; }
    bool hasTrackList() const { return false; }
    QString identity() const { return QStringLiteral("Glass Music"); }
    QString desktopEntry() const { return QStringLiteral("org.glassos.Music"); }
    QStringList supportedUriSchemes() const { return {QStringLiteral("file")}; }
    QStringList supportedMimeTypes() const;
public slots:
    void Raise();
    void Quit();
private:
    MusicBackend* m_backend;
};

class MprisPlayerAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ playbackStatus)
    Q_PROPERTY(QString LoopStatus READ loopStatus WRITE setLoopStatus)
    Q_PROPERTY(double Rate READ rate WRITE setRate)
    Q_PROPERTY(bool Shuffle READ shuffle WRITE setShuffle)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(double Volume READ volume WRITE setVolume)
    Q_PROPERTY(qint64 Position READ position)
    Q_PROPERTY(double MinimumRate READ minimumRate)
    Q_PROPERTY(double MaximumRate READ maximumRate)
    Q_PROPERTY(bool CanGoNext READ canGoNext)
    Q_PROPERTY(bool CanGoPrevious READ canGoPrevious)
    Q_PROPERTY(bool CanPlay READ canPlay)
    Q_PROPERTY(bool CanPause READ canPause)
    Q_PROPERTY(bool CanSeek READ canSeek)
    Q_PROPERTY(bool CanControl READ canControl)
public:
    explicit MprisPlayerAdaptor(MusicBackend* backend);
    QString playbackStatus() const;
    QString loopStatus() const;
    void setLoopStatus(const QString& status);
    double rate() const;
    void setRate(double rate);
    bool shuffle() const;
    void setShuffle(bool shuffle);
    QVariantMap metadata() const;
    double volume() const;
    void setVolume(double volume);
    qint64 position() const; // microseconds, per spec
    double minimumRate() const { return 0.5; }
    double maximumRate() const { return 2.0; }
    bool canGoNext() const;
    bool canGoPrevious() const;
    bool canPlay() const;
    bool canPause() const;
    bool canSeek() const;
    bool canControl() const { return true; }
public slots:
    void Next();
    void Previous();
    void Pause();
    void PlayPause();
    void Stop();
    void Play();
    void Seek(qint64 offsetUs);
    void SetPosition(const QDBusObjectPath& trackId, qint64 positionUs);
    void OpenUri(const QString& uri);
signals:
    void Seeked(qint64 positionUs);
private:
    MusicBackend* m_backend;
};

class MprisPublisher : public QObject {
    Q_OBJECT
public:
    explicit MprisPublisher(MusicBackend* backend);
    bool available() const { return m_available; }
    QString serviceName() const { return m_service; }
    // Emit org.freedesktop.DBus.Properties.PropertiesChanged for the
    // Player interface with the current values. Position is excluded
    // (the spec says clients poll it; Seeked covers jumps).
    void publishPlayerChanged();
    void publishSeeked(qint64 positionMs);
private:
    MusicBackend* m_backend;
    MprisPlayerAdaptor* m_playerAdaptor = nullptr;
    QString m_service;
    bool m_available = false;
};
