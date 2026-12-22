// Harness: CalDAV response body cap (security batch114). A hostile
// or broken server must not stream an unbounded body into memory:
// oversized replies abort with an honest too-large error and an
// empty body; normal replies pass through unchanged.
#include "caldav.h"
#include <QCoreApplication>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <cstdio>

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
    const qint64 kBig = 65LL * 1024 * 1024; // over the 64 MiB cap
    QObject::connect(&server, &QTcpServer::newConnection, [&] {
        QTcpSocket* s = server.nextPendingConnection();
        auto* buf = new QByteArray;
        QObject::connect(s, &QTcpSocket::readyRead, [s, buf, kBig] {
            *buf += s->readAll();
            if (!buf->contains("\r\n\r\n")) return;
            const bool big = buf->contains("/big");
            buf->clear();
            const qint64 total = big ? kBig : 5;
            s->write("HTTP/1.1 207 Multi-Status\r\nContent-Type: "
                     "application/xml\r\nContent-Length: "
                     + QByteArray::number(total)
                     + "\r\nConnection: close\r\n\r\n");
            if (!big) { s->write("hello"); s->disconnectFromHost(); return; }
            auto* sent = new qint64(0);
            auto pump = [s, sent, total] {
                while (*sent < total && s->bytesToWrite() < 4*1024*1024) {
                    const qint64 n = qMin<qint64>(1024*1024, total - *sent);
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
    CalDavClient client;
    auto run = [&](const QString& path, CalDavClient::Response& out) {
        bool done = false;
        client.request("GET", QUrl(base + path), {}, {}, -1, {},
                       [&](const CalDavClient::Response& r) {
                           out = r; done = true;
                       });
        QTimer deadline; deadline.setSingleShot(true);
        deadline.start(30000);
        while (!done && deadline.isActive())
            app.processEvents(QEventLoop::WaitForMoreEvents, 100);
        return done;
    };
    CalDavClient::Response big;
    check(run(QStringLiteral("/big"), big), "oversized reply completes");
    check(big.error.contains(QStringLiteral("too large"),
                             Qt::CaseInsensitive),
          "oversized reply honest too-large error: " + big.error);
    check(big.body.isEmpty(), "oversized body discarded, not retained");
    CalDavClient::Response small;
    check(run(QStringLiteral("/small"), small), "normal reply completes");
    check(small.status == 207 && small.body == "hello"
              && small.error.isEmpty(),
          "normal reply unchanged");
    std::printf(failures ? "FAILURES %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
