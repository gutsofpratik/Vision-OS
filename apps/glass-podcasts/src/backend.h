#pragma once
#include <QNetworkAccessManager>
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QString>
#include <QVariantList>

// Podcast subscriptions by RSS feed URL. The feed is fetched over
// HTTP(S) and parsed with QXmlStreamReader; episodes are listed with
// their real titles/dates/links. In-app playback is NOT built yet —
// episodes open via their enclosure (audio) or page link in the
// browser, and the UI says so. Subscriptions persist as JSON in the
// app data folder; nothing is seeded.
class PodcastsBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Podcasts)
    QML_SINGLETON
    Q_PROPERTY(QVariantList subscriptions READ subscriptions NOTIFY changed)
    Q_PROPERTY(QVariantList episodes READ episodes NOTIFY changed)
    Q_PROPERTY(QString feedTitle READ feedTitle NOTIFY changed)
    Q_PROPERTY(QString currentUrl READ currentUrl NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString warning READ warning NOTIFY changed)
    Q_PROPERTY(bool episodesTruncated READ episodesTruncated NOTIFY changed)
public:
    explicit PodcastsBackend(QObject* parent = nullptr);
    QVariantList subscriptions() const { return m_subs; }
    QVariantList episodes() const { return m_episodes; }
    QString feedTitle() const { return m_feedTitle; }
    QString currentUrl() const { return m_currentUrl; }
    bool busy() const { return m_pending > 0; }
    QString error() const { return m_error; }
    QString warning() const { return m_warning; }
    bool episodesTruncated() const { return m_truncated; }
    Q_INVOKABLE void subscribe(const QString& url);
    Q_INVOKABLE void unsubscribe(const QString& url);
    Q_INVOKABLE void openFeed(const QString& url);
    Q_INVOKABLE void openLink(const QString& url);
signals:
    void changed();
private:
    QString storePath() const;
    void load();
    bool save();
    void fetch(const QString& url, bool addIfNew);
    QVariantList m_subs;     // maps: url, title
    QVariantList m_episodes; // maps: title, date, summary, link, audio
    QString m_feedTitle;
    QString m_currentUrl;
    QString m_error;
    QString m_warning;
    bool m_truncated = false;
    int m_pending = 0;
    // F7: only the latest fetch may land; unsubscribe bumps it too.
    quint64 m_generation = 0;
    QNetworkAccessManager m_net;
};
