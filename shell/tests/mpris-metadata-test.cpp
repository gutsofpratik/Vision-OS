// Security batch441: MPRIS metadata is player-controlled (any
// session-bus client can own org.mpris.MediaPlayer2.*, and a
// browser exposes web-page media metadata the same way). The
// shell must not hand a player-supplied artUrl straight to an
// Image source (loopback/LAN fetch, arbitrary local file decode,
// data:/oversize payloads), nor show unbounded/bidi-spoofed
// title/artist/album/identity/status text. Real MprisController,
// props fed exactly as Properties.GetAll delivers them.
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>
#define private public
#include "mpris.h"
#undef private

static int failures = 0, checks = 0;
static void check(const char* name, bool ok) {
    ++checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    if (!ok) ++failures;
}
static QVariantMap props(const QString& artUrl,
                         const QString& title = QStringLiteral("Song"),
                         const QString& status = QStringLiteral("Playing")) {
    QVariantMap meta;
    meta.insert(QStringLiteral("xesam:title"), title);
    meta.insert(QStringLiteral("xesam:album"), QStringLiteral("Album"));
    meta.insert(QStringLiteral("xesam:artist"),
                QStringList{QStringLiteral("Artist")});
    meta.insert(QStringLiteral("mpris:artUrl"), artUrl);
    QVariantMap p;
    p.insert(QStringLiteral("PlaybackStatus"), status);
    p.insert(QStringLiteral("CanPlay"), true);
    p.insert(QStringLiteral("CanPause"), true);
    p.insert(QStringLiteral("Metadata"), meta);
    return p;
}
static QString artAfter(MprisController& c, const QString& url) {
    c.applyPlayerProps(QStringLiteral("org.mpris.MediaPlayer2.test"),
                       props(url));
    return c.artUrl();
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    const QString png = tmp.path() + QStringLiteral("/cover.png");
    { QFile f(png); f.open(QIODevice::WriteOnly); f.write("png"); }
    const QString fifo = tmp.path() + QStringLiteral("/pipe.png");
    mkfifo(fifo.toUtf8().constData(), 0600);
    const QString big = tmp.path() + QStringLiteral("/big.png");
    { QFile f(big); f.open(QIODevice::WriteOnly);
      f.resize(64 * 1024 * 1024); }

    MprisController c;
    // Legit art survives: public https CDN, public http, local file.
    check("https CDN art kept",
          artAfter(c, QStringLiteral("https://i.scdn.co/image/abc123"))
              == QStringLiteral("https://i.scdn.co/image/abc123"));
    check("http public art kept",
          artAfter(c, QStringLiteral("http://cdn.example.com/a.jpg"))
              == QStringLiteral("http://cdn.example.com/a.jpg"));
    check("local cover file kept",
          artAfter(c, QStringLiteral("file://") + png)
              == QStringLiteral("file://") + png);
    // Shell must never fetch loopback/LAN/link-local for a player.
    for (const char* bad : {
             "http://127.0.0.1:8080/x.png", "http://127.1/x.png",
             "http://[::1]/x.png", "http://10.0.0.5/x.png",
             "http://172.16.0.9/x.png", "http://192.168.1.1/x.png",
             "http://169.254.169.254/latest/meta-data",
             "http://0.0.0.0/x.png", "http://localhost/x.png",
             "http://nas.local/x.png", "http://[fe80::1]/x.png",
             "http://[fd00::1]/x.png",
             "https://user:pass@cdn.example.com/x.png",
             "ftp://cdn.example.com/x.png",
             "data:image/png;base64,iVBORw0KGgo=",
             "javascript:alert(1)", "qrc:/shell/secret.png",
             "file:///etc/passwd", "file:///etc/hosts.png",
             "http:///x.png", "not a url",
             "http://2130706433/x.png", "http://0x7f000001/x.png",
             "http://0177.0.0.1/x.png", "http://[::ffff:127.0.0.1]/x.png",
             "http://nas/x.png", "http://localhost./x.png"}) {
        check(bad, artAfter(c, QString::fromLatin1(bad)).isEmpty());
    }
    check("FIFO art refused",
          artAfter(c, QStringLiteral("file://") + fifo).isEmpty());
    check("oversize local art refused",
          artAfter(c, QStringLiteral("file://") + big).isEmpty());
    check("oversize URL refused",
          artAfter(c, QStringLiteral("https://cdn.example.com/")
                          + QString(4096, QLatin1Char('a')))
              .isEmpty());

    // Text: bidi/control stripped, length capped, status snapped.
    const QString spoof = QStringLiteral("Real\u202Egnos\u0007\nNext");
    c.applyPlayerProps(QStringLiteral("org.mpris.MediaPlayer2.test"),
                       props(QString(), spoof));
    check("title bidi/control stripped",
          !c.title().contains(QChar(0x202E))
              && !c.title().contains(QChar(0x07))
              && !c.title().contains(QLatin1Char('\n')));
    c.applyPlayerProps(QStringLiteral("org.mpris.MediaPlayer2.test"),
                       props(QString(), QString(5000, QLatin1Char('x'))));
    check("title capped", c.title().size() <= 256);
    QVariantMap many = props(QString());
    QVariantMap meta = many.value(QStringLiteral("Metadata")).toMap();
    QStringList artists;
    for (int i = 0; i < 200; ++i)
        artists << QStringLiteral("Artist%1").arg(i);
    meta.insert(QStringLiteral("xesam:artist"), artists);
    many.insert(QStringLiteral("Metadata"), meta);
    c.applyPlayerProps(QStringLiteral("org.mpris.MediaPlayer2.test"), many);
    check("artist list capped", c.artist().size() <= 256);
    c.applyPlayerProps(QStringLiteral("org.mpris.MediaPlayer2.test"),
                       props(QString(), QStringLiteral("Song"),
                             QStringLiteral("Playing\u202Eevil")));
    check("status snapped to vocabulary", c.playbackStatus().isEmpty());
    c.applyPlayerProps(QStringLiteral("org.mpris.MediaPlayer2.test"),
                       props(QString(), QStringLiteral("Song"),
                             QStringLiteral("Paused")));
    check("real status kept", c.playbackStatus() == QStringLiteral("Paused"));
    QVariantMap id;
    id.insert(QStringLiteral("Identity"),
              QStringLiteral("Evil\u202EPlayer") + QString(1000, QLatin1Char('y')));
    c.applyIdentity(QStringLiteral("org.mpris.MediaPlayer2.test"), id);
    check("identity cleaned+capped",
          !c.playerName().contains(QChar(0x202E))
              && c.playerName().size() <= 256);
    // A flood of fake players cannot grow the map without bound,
    // and identity for an unknown service creates nothing.
    MprisController flood;
    for (int i = 0; i < 100; ++i)
        flood.applyPlayerProps(
            QStringLiteral("org.mpris.MediaPlayer2.fake%1").arg(i),
            props(QString()));
    check("player map capped", flood.m_players.size() <= 32);
    MprisController ghost;
    ghost.applyIdentity(QStringLiteral("org.mpris.MediaPlayer2.ghost"), id);
    check("unknown identity creates no player", ghost.m_players.isEmpty());

    std::printf("%d checks, %d failure(s)\n", checks, failures);
    return failures ? 1 : 0;
}
