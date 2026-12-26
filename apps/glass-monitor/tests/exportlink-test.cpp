// Harness for MonitorBackend::exportCsv free-name selection
// (security batch311): the predictable
// ~/Documents/activity-monitor-<yyyyMMdd-HHmmss>.csv name was
// chosen with QFileInfo::exists, which follows symlinks — a
// planted DANGLING link at that name read as "free" and the
// WriteOnly open wrote the CSV through it, creating the link's
// target outside Documents. The export must land on the next
// truly-free name and never create/write a link target.
// Runner sets HOME to a temp dir; Documents is created here.
#include "backend.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    std::printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) failures++;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QString home = QDir::homePath();
    const QString docs = home + QStringLiteral("/Documents");
    const QString outside = home + QStringLiteral("/outside");
    QDir().mkpath(docs);
    QDir().mkpath(outside);
    const QString target = outside + QStringLiteral("/victim.csv");
    const QString target2 = outside + QStringLiteral("/victim2.csv");

    // Plant dangling links at every predictable name the export
    // could pick in the next few seconds: base and -2 suffix.
    const QDateTime now = QDateTime::currentDateTime();
    for (int s = -2; s <= 20; ++s) {
        const QString stamp = now.addSecs(s).toString(
            QStringLiteral("yyyyMMdd-HHmmss"));
        QFile::link(target, docs + QStringLiteral("/activity-monitor-")
                                + stamp + QStringLiteral(".csv"));
        QFile::link(target2, docs + QStringLiteral("/activity-monitor-")
                                 + stamp + QStringLiteral("-2.csv"));
    }
    check(QFileInfo(docs).isDir() && !QFileInfo::exists(target),
          "fixture: dangling links planted, targets absent");

    MonitorBackend mon;
    mon.refresh();
    const QString path = mon.exportCsv();
    check(!path.isEmpty(), "export returns a path");
    check(!QFileInfo::exists(target),
          "base link target NOT created outside Documents");
    check(!QFileInfo::exists(target2),
          "-2 link target NOT created outside Documents");
    const QFileInfo fi(path);
    check(fi.isFile() && !fi.isSymLink(),
          "exported file is a regular file, not a link");
    check(fi.absolutePath() == docs,
          "exported file landed in Documents");
    check(fi.fileName().endsWith(QStringLiteral("-3.csv")),
          "export skipped both planted names to -3");
    QFile f(path);
    const QByteArray body = f.open(QIODevice::ReadOnly) ? f.readAll()
                                                         : QByteArray();
    check(body.startsWith("pid,name,process_name,"),
          "export content is the CSV header");
    check(body.count('\n') >= 2, "export has process rows");

    // Second export in the same window takes the next free name
    // and still touches neither target.
    const QString path2 = mon.exportCsv();
    check(!path2.isEmpty() && path2 != path
              && QFileInfo(path2).isFile()
              && !QFileInfo(path2).isSymLink(),
          "second export takes another free regular file");
    check(!QFileInfo::exists(target) && !QFileInfo::exists(target2),
          "targets still absent after second export");

    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
