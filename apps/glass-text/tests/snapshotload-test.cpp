// Security batch461: readRecovery()/readSession() QFile-opened
// and readAll()ed recovery.json/session.json (AppData) with no
// regular-file or size bound, and decode coerced drifted entries.
// A planted FIFO (or symlink to one / to /dev/zero) hung Text on
// launch forever; a huge snapshot streamed whole into memory;
// bidi/control/oversize paths and wrong-type fields were kept
// (a numeric "text" invented an empty recovered document).
// Non-regular/oversize snapshots must read as none, promptly;
// a normal snapshot still loads exactly. Phases run as separate
// processes (runner wraps each in timeout) so a hang is a FAIL,
// not a stuck suite. XDG_DATA_HOME points at a temp dir.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0, checks = 0;
static void check(bool ok, const char* label) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", label);
    std::fflush(stdout);
    if (!ok) ++failures;
}
static bool writeBytes(const QString& path, const QByteArray& b) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(b) == b.size();
}

int main(int argc, char** argv) {
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 2;
    qputenv("XDG_DATA_HOME", (tmp.path() + "/data").toUtf8());
    qputenv("HOME", tmp.path().toUtf8());
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("GlassOS"));
    QCoreApplication::setApplicationName(QStringLiteral("glass-text"));
    const QString phase = argc > 1 ? QString::fromUtf8(argv[1])
                                   : QStringLiteral("normal");
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QString rec = dir + QStringLiteral("/recovery.json");
    const QString ses = dir + QStringLiteral("/session.json");
    TextBackend doc;

    if (phase == QStringLiteral("normal")) {
        check(writeBytes(rec, "[{\"path\":\"/home/u/a.txt\","
                              "\"text\":\"draft\",\"savedText\":\"old\","
                              "\"format\":\"UTF-8 \\u00b7 LF\","
                              "\"savedFormat\":\"UTF-8 \\u00b7 LF\"}]"),
              "plant normal recovery.json");
        const QVariantList r = doc.readRecovery();
        check(r.size() == 1
                  && r.at(0).toMap().value("path").toString()
                         == "/home/u/a.txt"
                  && r.at(0).toMap().value("text").toString() == "draft",
              "normal recovery loads exactly");
        check(writeBytes(ses, "[{\"path\":\"/home/u/a.txt\",\"cursor\":7,"
                              "\"current\":true},{\"path\":\"/home/u/b.txt\","
                              "\"cursor\":0,\"current\":false}]"),
              "plant normal session.json");
        const QVariantList s = doc.readSession();
        check(s.size() == 2
                  && s.at(0).toMap().value("cursor").toInt() == 7
                  && s.at(0).toMap().value("current").toBool(),
              "normal session loads exactly");
    } else if (phase == QStringLiteral("drift")) {
        const QString bigPath = "/" + QString(5000, QLatin1Char('a'));
        const QByteArray recJson =
            QStringLiteral(
                "[{\"path\":\"/ok.txt\",\"text\":\"new\",\"savedText\":\"old\"},"
                "{\"path\":\"/evil\\u202etxt.txt\",\"text\":\"new\",\"savedText\":\"old\"},"
                "{\"path\":\"/ctl\\u0007.txt\",\"text\":\"new\",\"savedText\":\"old\"},"
                "{\"path\":\"%1\",\"text\":\"new\",\"savedText\":\"old\"},"
                "{\"path\":\"/num.txt\",\"text\":123,\"savedText\":\"old\"},"
                "{\"path\":123,\"text\":\"new\",\"savedText\":\"old\"},"
                "{\"path\":\"/fmt.txt\",\"text\":\"new\",\"savedText\":\"old\","
                "\"format\":\"%2\"}]")
                .arg(bigPath, QString(500, QLatin1Char('f')))
                .toUtf8();
        check(writeBytes(rec, recJson), "plant drifted recovery.json");
        const QVariantList r = doc.readRecovery();
        check(r.size() == 1
                  && r.at(0).toMap().value("path").toString() == "/ok.txt",
              "drifted recovery entries dropped, valid kept");
        const QByteArray sesJson =
            QStringLiteral(
                "[{\"path\":\"/ok.txt\",\"cursor\":3,\"current\":true},"
                "{\"path\":\"/evil\\u2066.txt\",\"cursor\":0,\"current\":false},"
                "{\"path\":\"/strcur.txt\",\"cursor\":\"7\",\"current\":false},"
                "{\"path\":\"/strcur2.txt\",\"cursor\":0,\"current\":\"true\"},"
                "{\"path\":\"/huge.txt\",\"cursor\":1e20,\"current\":false},"
                "{\"path\":\"%1\",\"cursor\":0,\"current\":false}]")
                .arg(bigPath)
                .toUtf8();
        check(writeBytes(ses, sesJson), "plant drifted session.json");
        const QVariantList s = doc.readSession();
        check(s.size() == 1
                  && s.at(0).toMap().value("path").toString() == "/ok.txt"
                  && s.at(0).toMap().value("cursor").toInt() == 3,
              "drifted session entries dropped, valid kept");
    } else if (phase == QStringLiteral("fifo-recovery")) {
        check(::mkfifo(rec.toUtf8().constData(), 0600) == 0,
              "plant FIFO recovery.json");
        check(doc.readRecovery().isEmpty(),
              "FIFO recovery refused promptly, none recovered");
    } else if (phase == QStringLiteral("fifo-session")) {
        check(::mkfifo(ses.toUtf8().constData(), 0600) == 0,
              "plant FIFO session.json");
        check(doc.readSession().isEmpty(),
              "FIFO session refused promptly, none restored");
    } else if (phase == QStringLiteral("device")) {
        check(QFile::link(QStringLiteral("/dev/zero"), rec),
              "plant /dev/zero symlink recovery.json");
        check(doc.readRecovery().isEmpty(),
              "device recovery refused promptly");
        check(QFile::link(QStringLiteral("/dev/zero"), ses),
              "plant /dev/zero symlink session.json");
        check(doc.readSession().isEmpty(),
              "device session refused promptly");
    } else if (phase == QStringLiteral("oversize")) {
        // Valid JSON, but past the snapshot caps (recovery 64 MiB,
        // session 1 MiB): must read as none, not stream whole.
        QByteArray big = "[{\"path\":\"/big.txt\",\"text\":\"";
        big += QByteArray(65 * 1024 * 1024, 'a');
        big += "\",\"savedText\":\"old\"}]";
        check(writeBytes(rec, big), "plant oversize recovery.json");
        check(doc.readRecovery().isEmpty(),
              "oversize recovery refused, none recovered");
        QByteArray bigSes = "[{\"path\":\"/";
        bigSes += QByteArray(2 * 1024 * 1024, 'a');
        bigSes += ".txt\",\"cursor\":0,\"current\":true}]";
        check(writeBytes(ses, bigSes), "plant oversize session.json");
        check(doc.readSession().isEmpty(),
              "oversize session refused, none restored");
    } else {
        std::printf("FAIL unknown phase\n");
        return 2;
    }
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
