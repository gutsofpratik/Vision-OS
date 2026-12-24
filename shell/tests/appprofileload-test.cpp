// Security batch476: first-run app-profile load/write must not
// hang on a planted FIFO, stream a device/huge file unbounded,
// or write through a planted symlink onto its victim.
// writeFirstRunProfile() runs on focus publish in the shell.
#include "focusedapp.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static void expect(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) ++failures;
}
static bool writeBytes(const QString& path, const QByteArray& bytes) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size();
}
static QByteArray readBytes(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QString phase = argc > 1 ? QString::fromUtf8(argv[1]) : QString();
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 2;
    qputenv("XDG_CONFIG_HOME", (tmp.path() + "/config").toUtf8());
    qputenv("HOME", tmp.path().toUtf8());
    const QString dir = tmp.path() + "/config/glassos/app-profiles";
    const QString appId = QStringLiteral("org.example.batch476");
    const QString profile = dir + "/" + appId + ".json";
    const QString victim = tmp.path() + "/victim.json";
    const QByteArray victimBytes = "{\"victim\":true}\n";
    QByteArray oversizeBytes;

    if (phase == "dir-symlink") {
        QDir().mkpath(tmp.path() + "/config/glassos");
        QDir().mkpath(tmp.path() + "/victimdir");
        if (::symlink((tmp.path() + "/victimdir").toUtf8().constData(),
                      dir.toUtf8().constData()) != 0) return 2;
    } else if (phase != "normal" && phase != "traversal") {
        QDir().mkpath(dir);
        if (phase == "fifo") {
            if (::mkfifo(profile.toUtf8().constData(), 0600) != 0) return 2;
        } else if (phase == "dangling") {
            if (::symlink(victim.toUtf8().constData(),
                          profile.toUtf8().constData()) != 0) return 2;
        } else if (phase == "symlink-victim") {
            if (!writeBytes(victim, victimBytes)) return 2;
            if (::symlink(victim.toUtf8().constData(),
                          profile.toUtf8().constData()) != 0) return 2;
        } else if (phase == "symlink-zero") {
            if (::symlink("/dev/zero", profile.toUtf8().constData()) != 0)
                return 2;
        } else if (phase == "oversize") {
            QByteArray big = "{\"pad\":\"";
            big += QByteArray(2 * 1024 * 1024, 'x');
            big += "\"}";
            oversizeBytes = big;
            if (!writeBytes(profile, big)) return 2;
        } else if (phase == "user-edit") {
            if (!writeBytes(profile,
                    "{\"origin\":\"linux\",\"runtime\":\"linux\","
                    "\"decoration\":\"mine\"}\n")) return 2;
        } else if (phase == "pre-origin") {
            if (!writeBytes(profile,
                    "{\"appId\":\"org.example.batch476\","
                    "\"decoration\":\"glass\"}\n")) return 2;
        } else {
            std::printf("unknown phase\n");
            return 2;
        }
    }

    {
        FocusedApp fa;
        fa.SetFocusedApp(phase == "traversal"
                             ? QStringLiteral("../evil476") : appId,
                         QStringLiteral("Batch476"), QStringLiteral("t"),
                         QStringLiteral("[]"), false, false);
    }

    const QFileInfo fi(profile);
    const QJsonObject obj =
        QJsonDocument::fromJson(readBytes(profile)).object();
    if (phase == "normal" || phase == "fifo" || phase == "dangling"
        || phase == "symlink-victim" || phase == "symlink-zero"
        || phase == "dir-symlink") {
        expect(fi.isFile() && !fi.isSymLink(),
               "profile is a regular file, not a planted link/FIFO");
        expect(obj.value("origin").isString()
                   && !obj.value("origin").toString().isEmpty(),
               "profile carries origin");
    }
    if (phase == "dangling")
        expect(!QFileInfo::exists(victim), "dangling target never created");
    if (phase == "symlink-victim")
        expect(readBytes(victim) == victimBytes, "victim byte-exact");
    if (phase == "dir-symlink") {
        expect(QDir(tmp.path() + "/victimdir").entryList(
                   QDir::NoDotAndDotDot | QDir::AllEntries).isEmpty(),
               "victim dir untouched");
        expect(!QFileInfo(dir).isSymLink(), "app-profiles is a real dir");
    }
    if (phase == "oversize")
        expect(readBytes(profile) == oversizeBytes,
               "oversize regular profile left byte-exact");
    if (phase == "user-edit")
        expect(readBytes(profile).contains("mine")
                   && !readBytes(profile).contains("glassKind"),
               "origin+runtime user edit preserved byte-exact-ish");
    if (phase == "pre-origin")
        expect(obj.contains("origin") && obj.contains("runtime"),
               "pre-origin profile migrated");
    if (phase == "traversal")
        expect(!QFileInfo::exists(tmp.path()
                                  + "/config/glassos/evil476.json")
                   && !QFileInfo::exists(dir + "/../evil476.json"),
               "traversal appId writes nothing outside app-profiles");
    std::printf("phase %s %s\n", qPrintable(phase),
                failures ? "FAIL" : "PASS");
    return failures ? 1 : 0;
}
