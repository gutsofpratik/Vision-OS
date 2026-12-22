// Security batch113: a feed server must not stream an unbounded
// body into memory (reply->readAll() with no cap and no transfer
// timeout meant a hostile/broken feed could grow Podcasts until
// OOM and leave it busy forever). Oversized feed = honest
// too-large error, nothing subscribed; a normal feed still works.
#include "backend.h"
#include <QCoreApplication>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const char* label) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", label);
    if (!ok) ++failures;
}
static bool waitUntil(const std::function<bool()>& pred, int ms) {
    QTimer t; t.setSingleShot(true); t.start(ms);
    while (!pred() && t.isActive())
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return pred();
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("GlassOS"));
    QCoreApplication::setApplicationName(QStringLiteral("glass-podcasts-test113"));

    QByteArray big = QByteArrayLiteral(
        "<?xml version=\"1.0\"?><rss version=\"2.0\"><channel>"
        "<title>Big</title><item><title>Ep1</title></item><!--");
    big += QByteArray(17 * 1024 * 1024, 'x');
    big += QByteArrayLiteral("--></channel></rss>");
    const QByteArray small = QByteArrayLiteral(
        "<?xml version=\"1.0\"?><rss version=\"2.0\"><channel>"
        "<title>Small</title><item><title>Ep1</title></item>"
        "</channel></rss>");

    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost, 0)) return 2;
    QObject::connect(&server, &QTcpServer::newConnection, [&] {
        QTcpSocket* s = server.nextPendingConnection();
        QObject::connect(s, &QTcpSocket::readyRead, [s, big, small] {
            const QByteArray req = s->readAll();
            if (!req.contains("\r\n\r\n")) return;
            const QByteArray& body = req.contains("/big") ? big : small;
            s->write("HTTP/1.1 200 OK\r\nContent-Type: application/rss+xml\r\n"
                     "Content-Length: " + QByteArray::number(body.size())
                     + "\r\nConnection: close\r\n\r\n" + body);
            s->disconnectFromHost();
        });
    });
    const QString base = QStringLiteral("http://127.0.0.1:%1")
                             .arg(server.serverPort());

    PodcastsBackend b;
    b.subscribe(base + QStringLiteral("/big"));
    check(waitUntil([&] { return !b.busy(); }, 30000),
          "batch113 oversized feed fetch finishes (not busy forever)");
    check(b.error().contains(QStringLiteral("too large")),
          "batch113 oversized feed honest too-large error");
    check(b.episodes().isEmpty() && b.subscriptions().isEmpty(),
          "batch113 oversized feed adds nothing");

    b.subscribe(base + QStringLiteral("/small"));
    check(waitUntil([&] { return !b.busy(); }, 30000),
          "batch113 normal feed fetch finishes");
    check(b.error().isEmpty() && b.episodes().size() == 1
              && b.subscriptions().size() == 1,
          "batch113 normal feed still subscribes");

    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
