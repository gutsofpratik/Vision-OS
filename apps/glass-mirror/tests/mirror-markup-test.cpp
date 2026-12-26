// Security batch711: KDE Connect device names are LAN-peer-
// controlled text. Any nearby device running KDE Connect (or
// anything speaking its discovery protocol) chooses its own
// name and appears in --list-available before pairing, so an
// unpaired stranger on the same Wi-Fi is listed in Mirroring's
// NEARBY sidebar and hero with no user action beyond opening
// the app. parseCli keeps the name verbatim, and the QML Text
// items showing it set no textFormat, so QML's AutoText
// default parsed a name like
// <img src="http://127.0.0.1:8080/x.png">Phone as rich text
// and fetched that loopback/LAN URL on app open -- a presence
// beacon to an unpaired peer, the same fetch class batch706
// closed for SSIDs and batch701 for MPRIS titles. The status/
// error banner is the same sink: error carries kdeconnect-cli
// stderr verbatim and status embeds a sent file's name. Every
// Text showing a device name or banner message must render
// Text.PlainText. This test pins that and proves with a real
// QML Text + loopback server that AutoText fetches the img
// while PlainText shows it literally and fetches nothing.
// Harness NOT VM.
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QTcpServer>
#include <QTcpSocket>
#include <QFile>
#include <QTimer>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(const char* name, bool ok) {
    ++checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    if (!ok) ++failures;
}
static QString readAll(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly)
        ? QString::fromUtf8(f.readAll()) : QString();
}
// The Text { ... } block (brace-matched) containing needle.
static QString textBlockContaining(const QString& qml,
                                   const QString& needle) {
    const qsizetype at = qml.indexOf(needle);
    if (at < 0) return QString();
    const qsizetype start = qml.lastIndexOf(QStringLiteral("Text {"), at);
    if (start < 0) return QString();
    int depth = 0;
    for (qsizetype i = qml.indexOf(QLatin1Char('{'), start);
         i < qml.size(); ++i) {
        if (qml[i] == QLatin1Char('{')) ++depth;
        else if (qml[i] == QLatin1Char('}') && --depth == 0)
            return qml.mid(start, i - start + 1);
    }
    return QString();
}
static bool plain(const QString& qml, const QString& needle) {
    const QString b = textBlockContaining(qml, needle);
    return !b.isEmpty()
        && b.contains(QStringLiteral("textFormat: Text.PlainText"));
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    const QString root = argc > 1
        ? QString::fromLocal8Bit(argv[1]) : QStringLiteral(".");
    const QString qml = readAll(
        root + "/apps/glass-mirror/qml/Main.qml");
    const QString cpp = readAll(
        root + "/apps/glass-mirror/src/backend.cpp");
    check("sources read", !qml.isEmpty() && !cpp.isEmpty());
    check("sidebar device name PlainText",
          plain(qml, QStringLiteral(
              "text: row.device ? row.device.name")));
    check("hero device name PlainText",
          plain(qml, QStringLiteral(
              "text: win.device ? win.device.name")));
    check("status/error banner PlainText",
          plain(qml, QStringLiteral(
              "Mirror.error : Mirror.status")));
    check("backend consumer contract documented",
          cpp.contains(QStringLiteral("batch711")));

    // Hazard proof: AutoText fetches, PlainText does not.
    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost, 0)) {
        check("loopback server listens", false);
        std::printf("%d checks, %d failure(s)\n", checks, failures);
        return 1;
    }
    int hits = 0;
    QObject::connect(&server, &QTcpServer::newConnection, [&] {
        while (QTcpSocket* s = server.nextPendingConnection()) {
            ++hits;
            s->write("HTTP/1.0 200 OK\r\nContent-Type: image/png\r\n"
                     "Content-Length: 0\r\n\r\n");
            s->disconnectFromHost();
        }
    });
    const QString name = QStringLiteral(
        "<img src=\"http://127.0.0.1:%1/x.png\">Phone")
        .arg(server.serverPort());
    QQmlEngine engine;
    auto probe = [&](const QString& fmt) {
        QQmlComponent comp(&engine);
        comp.setData(QStringLiteral(
            "import QtQuick\nText { textFormat: %1; "
            "font.pixelSize: 15 }").arg(fmt).toUtf8(),
            QUrl());
        QObject* obj = comp.create();
        if (obj) obj->setProperty("text", name);
        return obj;
    };
    QObject* autoItem = probe(QStringLiteral("Text.AutoText"));
    check("AutoText probe item created", autoItem != nullptr);
    QTimer::singleShot(700, &app, [&] {
        check("AutoText device name fetched loopback img (hazard real)",
              hits > 0);
        const int before = hits;
        QObject* plainItem = probe(QStringLiteral("Text.PlainText"));
        check("PlainText probe item created", plainItem != nullptr);
        QTimer::singleShot(700, &app, [&, before] {
            check("PlainText device name fetched nothing",
                  hits == before);
            check("PlainText shows markup literally",
                  plainItem
                  && plainItem->property("text").toString() == name);
            std::printf("%d checks, %d failure(s)\n",
                        checks, failures);
            app.exit(failures ? 1 : 0);
        });
    });
    return app.exec();
}
