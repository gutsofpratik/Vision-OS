// Harness: Weather response body cap (security batch119). Every
// reply (Open-Meteo, NWS alerts, reverse-geocode, OSM tiles) was
// readAll()ed with a transfer timeout but no size cap, so a
// hostile/broken endpoint could stream an unbounded body into
// memory inside the timeout (tiles even buffered fully before
// their 2 MB stored-size check). Oversized replies must abort;
// normal replies pass through unchanged. On a tree without
// bodylimit.h the guard is a no-op (tip behaviour) and the
// oversized checks FAIL -- that is the red proof.
#include <QCoreApplication>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <cstdio>
#if __has_include("bodylimit.h")
#include "bodylimit.h"
#else
namespace weatherbody {
constexpr qint64 kMaxBodyBytes = 16 * 1024 * 1024;
constexpr qint64 kMaxTileBytes = 2 * 1024 * 1024;
inline void guardReply(QNetworkReply*, qint64 = kMaxBodyBytes) {}
} // namespace weatherbody
#endif

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost, 0)) {
        std::printf("FAIL listen\n"); return 1;
    }
    QObject::connect(&server, &QTcpServer::newConnection, [&] {
        QTcpSocket* s = server.nextPendingConnection();
        auto* buf = new QByteArray;
        QObject::connect(s, &QTcpSocket::readyRead, [s, buf] {
            *buf += s->readAll();
            if (!buf->contains("\r\n\r\n")) return;
            const qint64 total = buf->contains("/big")
                ? 17LL * 1024 * 1024
                : buf->contains("/tile") ? 3LL * 1024 * 1024 : 5;
            buf->clear();
            s->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                     "Content-Length: " + QByteArray::number(total)
                     + "\r\nConnection: close\r\n\r\n");
            if (total == 5) { s->write("hello"); s->disconnectFromHost(); return; }
            auto* sent = new qint64(0);
            auto pump = [s, sent, total] {
                while (*sent < total && s->bytesToWrite() < 4 * 1024 * 1024) {
                    const qint64 n = qMin<qint64>(1024 * 1024, total - *sent);
                    s->write(QByteArray(int(n), 'x'));
                    *sent += n;
                }
                if (*sent >= total) s->disconnectFromHost();
            };
            QObject::connect(s, &QTcpSocket::bytesWritten, pump);
            pump();
        });
    });
    const QString base = QStringLiteral("http://127.0.0.1:%1")
                             .arg(server.serverPort());
    QNetworkAccessManager net;
    auto run = [&](const QString& path, qint64 cap,
                   QNetworkReply::NetworkError& err, QByteArray& body) {
        QNetworkReply* reply = net.get(QNetworkRequest(QUrl(base + path)));
        weatherbody::guardReply(reply, cap);
        bool done = false;
        QObject::connect(reply, &QNetworkReply::finished, [&] {
            err = reply->error(); body = reply->readAll(); done = true;
        });
        QTimer deadline; deadline.setSingleShot(true); deadline.start(30000);
        while (!done && deadline.isActive())
            app.processEvents(QEventLoop::WaitForMoreEvents, 100);
        reply->deleteLater();
        return done;
    };
    QNetworkReply::NetworkError err; QByteArray body;
    check(run(QStringLiteral("/big"), weatherbody::kMaxBodyBytes, err, body),
          "batch119 oversized weather reply completes");
    check(err != QNetworkReply::NoError,
          "batch119 oversized weather reply aborted, not accepted");
    check(body.size() <= weatherbody::kMaxBodyBytes,
          QStringLiteral("batch119 oversized body not retained whole (%1 bytes)")
              .arg(body.size()));
    check(run(QStringLiteral("/tile"), weatherbody::kMaxTileBytes, err, body),
          "batch119 oversized tile reply completes");
    check(err != QNetworkReply::NoError
              && body.size() <= weatherbody::kMaxTileBytes,
          "batch119 oversized tile aborted at tile cap");
    check(run(QStringLiteral("/small"), weatherbody::kMaxBodyBytes, err, body),
          "batch119 normal reply completes");
    check(err == QNetworkReply::NoError && body == "hello",
          "batch119 normal reply unchanged");
    std::printf(failures ? "FAILURES %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
