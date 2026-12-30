// Security batch706: Wi-Fi SSIDs and Bluetooth device names
// are radio-attacker-controlled text: any nearby access point
// or Bluetooth device chooses its own name (an SSID is up to
// 32 octets, ample for <img src=http://127.0.0.1/x>), and the
// shell/Settings list them with no user action beyond opening
// Control Centre or Settings > Wi-Fi/Bluetooth. QML Text
// defaults to AutoText, so such a name was parsed as rich
// text and the loopback/LAN img fetched on panel open -- a
// presence/beacon fetch by a stranger in radio range. Every
// Text showing an SSID/device name (Control Centre DeviceRow
// label+subtitle and status lines, Settings wifi/bluetooth/
// known rows, GlassSheet/GlassDialog titles that embed the
// name) must render Text.PlainText. This test pins that and
// proves with a real QML Text + loopback server that AutoText
// fetches the img while PlainText shows it literally and
// fetches nothing. Harness NOT VM.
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
    const QString cc = readAll(root + "/shell/qml/ControlCentre.qml");
    const QString pane = readAll(
        root + "/apps/glass-settings/qml/Team1ConnectPane.qml");
    const QString sheet = readAll(
        root + "/apps/glass-ui/qml/GlassSheet.qml");
    const QString dialog = readAll(
        root + "/apps/glass-ui/qml/GlassDialog.qml");
    check("sources read", !cc.isEmpty() && !pane.isEmpty()
          && !sheet.isEmpty() && !dialog.isEmpty());
    check("CC DeviceRow label PlainText",
          plain(cc, QStringLiteral("text: win.clean(drow.label)")));
    check("CC DeviceRow subtitle PlainText",
          plain(cc, QStringLiteral("text: win.clean(drow.subtitle)")));
    check("CC status lines PlainText (embed SSID)",
          cc.count(QStringLiteral("text: win.clean(win.status)")) >= 2
          && plain(cc, QStringLiteral("text: win.clean(win.status)")));
    check("Settings wifi row PlainText",
          plain(pane, QStringLiteral("net.modelData.ssid.length > 0")));
    check("Settings bluetooth row PlainText",
          plain(pane, QStringLiteral("text: dev.modelData.name")));
    check("Settings known-network row PlainText",
          plain(pane, QStringLiteral("known.modelData.ssid.length > 0")));
    check("GlassSheet title PlainText (join SSID)",
          plain(sheet, QStringLiteral("root._hasTitle ? root.title")));
    check("GlassDialog title PlainText (forget name)",
          plain(dialog, QStringLiteral("root._hasTitle ? root.title")));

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
    const QString ssid = QStringLiteral(
        "<img src=\"http://127.0.0.1:%1/x.png\">Cafe")
        .arg(server.serverPort());
    QQmlEngine engine;
    auto probe = [&](const QString& fmt) {
        QQmlComponent comp(&engine);
        comp.setData(QStringLiteral(
            "import QtQuick\nText { textFormat: %1; "
            "font.pixelSize: 15 }").arg(fmt).toUtf8(),
            QUrl());
        QObject* obj = comp.create();
        if (obj) obj->setProperty("text", ssid);
        return obj;
    };
    QObject* autoItem = probe(QStringLiteral("Text.AutoText"));
    check("AutoText probe item created", autoItem != nullptr);
    QTimer::singleShot(700, &app, [&] {
        check("AutoText SSID fetched loopback img (hazard real)",
              hits > 0);
        const int before = hits;
        QObject* plainItem = probe(QStringLiteral("Text.PlainText"));
        check("PlainText probe item created", plainItem != nullptr);
        QTimer::singleShot(700, &app, [&, before] {
            check("PlainText SSID fetched nothing", hits == before);
            std::printf("%d checks, %d failure(s)\n",
                        checks, failures);
            app.exit(failures ? 1 : 0);
        });
    });
    return app.exec();
}
