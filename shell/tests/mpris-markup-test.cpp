// Security batch701: MPRIS title/artist/album/playerName are
// player-controlled text (batch441). cleanMetaText bounds and
// de-bidis them but deliberately keeps literal '<'/'>' (real
// titles contain them), so the QML consumer must render them
// as plain text. QML Text defaults to AutoText: a title like
// <img src="http://127.0.0.1:8080/x.png">Song was parsed as
// rich text and the shell fetched that loopback URL when
// Control Centre opened -- exactly the fetch batch441 blocked
// for artUrl, re-opened through the title. This test pins
// textFormat: Text.PlainText on both Now Playing Text items
// in ControlCentre.qml and proves with a real QML Text +
// loopback server that AutoText fetches the img while
// PlainText shows it literally and fetches nothing.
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

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    const QString qmlPath = argc > 1
        ? QString::fromLocal8Bit(argv[1])
        : QStringLiteral("shell/qml/ControlCentre.qml");
    QFile f(qmlPath);
    if (!f.open(QIODevice::ReadOnly)) {
        std::printf("FAIL cannot read %s\n", qPrintable(qmlPath));
        return 1;
    }
    const QString qml = QString::fromUtf8(f.readAll());
    const QString titleBlock =
        textBlockContaining(qml, QStringLiteral("? Mpris.title\n"));
    const QString artistBlock =
        textBlockContaining(qml, QStringLiteral("text: win.clean(Mpris.artist"));
    check("Now Playing title Text found", !titleBlock.isEmpty());
    check("Now Playing artist Text found", !artistBlock.isEmpty());
    check("title renders PlainText (no markup/img fetch)",
          titleBlock.contains(QStringLiteral("textFormat: Text.PlainText")));
    check("artist/album/player renders PlainText",
          artistBlock.contains(QStringLiteral("textFormat: Text.PlainText")));

    // Real QML Text: AutoText (the old default) fetches a
    // player-supplied <img> on loopback; PlainText does not.
    QTcpServer server;
    int hits = 0;
    QObject::connect(&server, &QTcpServer::newConnection, [&] {
        while (QTcpSocket* s = server.nextPendingConnection()) {
            QObject::connect(s, &QTcpSocket::readyRead, [s, &hits] {
                s->readAll();
                ++hits;
                s->write("HTTP/1.1 404 Not Found\r\n"
                         "Content-Length: 0\r\n\r\n");
                s->disconnectFromHost();
            });
        }
    });
    if (!server.listen(QHostAddress::LocalHost, 0)) {
        std::printf("FAIL loopback listen\n");
        return 1;
    }
    const QString title = QStringLiteral(
        "<img src=\"http://127.0.0.1:%1/tracker.png\">Song")
        .arg(server.serverPort());
    QQmlEngine engine;
    auto makeText = [&](const QString& format) -> QQuickItem* {
        QString esc = title;
        esc.replace(QLatin1Char('\\'), QStringLiteral("\\\\"))
           .replace(QLatin1Char('"'), QStringLiteral("\\\""));
        QQmlComponent c(&engine);
        c.setData(QStringLiteral(
                      "import QtQuick\nText { width: 400; "
                      "textFormat: %1; text: \"%2\" }")
                      .arg(format, esc).toUtf8(), QUrl());
        return qobject_cast<QQuickItem*>(c.create());
    };
    QQuickItem* autoText = makeText(QStringLiteral("Text.AutoText"));
    check("AutoText probe item created", autoText != nullptr);
    QTimer::singleShot(2500, [&] {
        check("AutoText title fetched loopback img (hazard real)",
              hits >= 1);
        const int before = hits;
        QQuickItem* plain = makeText(QStringLiteral("Text.PlainText"));
        check("PlainText probe item created", plain != nullptr);
        check("PlainText shows markup literally (wider)",
              plain && autoText
                  && plain->implicitWidth() > autoText->implicitWidth());
        QTimer::singleShot(1500, [&, before] {
            check("PlainText title fetched nothing", hits == before);
            std::printf("%d checks, %d failure(s)\n", checks, failures);
            app.exit(failures ? 1 : 0);
        });
    });
    return app.exec();
}
