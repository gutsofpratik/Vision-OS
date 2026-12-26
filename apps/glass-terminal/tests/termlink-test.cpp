// Harness for TerminalBackend::saveTranscript free-name
// selection (security batch316): the predictable
// ~/Documents/<tab-title>.log name was chosen with
// QFileInfo::exists, which follows symlinks — a planted
// DANGLING link at that name read as "free" and the WriteOnly
// open wrote the transcript through it, creating the link's
// target outside Documents. The save must land on the next
// truly-free name and never create/write a link target.
// Runner sets HOME to a temp dir.
#include "backend.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QStandardPaths>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const QString& what) {
    checks++;
    std::printf("%s: %s\n", ok ? "PASS" : "FAIL",
                qPrintable(what));
    if (!ok) failures++;
}
static QByteArray slurp(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll()
                                       : QByteArray();
}
static bool writeFile(const QString& path, const QByteArray& b) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(b) == b.size();
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QString docs = QStandardPaths::writableLocation(
        QStandardPaths::DocumentsLocation);
    if (docs.isEmpty() || !QDir(docs).exists())
        docs = QDir::homePath();
    QDir().mkpath(docs);
    const QString outside =
        QDir::homePath() + QStringLiteral("/outside316");
    QDir().mkpath(outside);
    const QString target = outside + QStringLiteral("/victim.log");
    const QString target2 =
        outside + QStringLiteral("/victim2.log");

    // Plant dangling links at the base and -2 names.
    check(QFile::link(target, docs + QStringLiteral("/term316.log")),
          QStringLiteral("fixture: dangling link at base name"));
    check(QFile::link(target2,
                      docs + QStringLiteral("/term316-2.log")),
          QStringLiteral("fixture: dangling link at -2 name"));
    check(!QFileInfo::exists(target)
              && !QFileInfo::exists(target2),
          QStringLiteral("fixture: link targets absent"));

    TerminalBackend term;
    const QString path = term.saveTranscript(
        QStringLiteral("hello transcript\n"),
        QStringLiteral("term316"));
    check(!path.isEmpty(),
          QStringLiteral("save returns a path: ") + path);
    check(!QFileInfo::exists(target),
          QStringLiteral("base link target NOT created outside "
                         "Documents"));
    check(!QFileInfo::exists(target2),
          QStringLiteral("-2 link target NOT created outside "
                         "Documents"));
    const QFileInfo fi(path);
    check(fi.isFile() && !fi.isSymbolicLink(),
          QStringLiteral("saved file is regular, not a link"));
    check(fi.absolutePath() == QFileInfo(docs).absoluteFilePath(),
          QStringLiteral("saved file landed in Documents"));
    check(fi.fileName() == QStringLiteral("term316-3.log"),
          QStringLiteral("save skipped both planted names to "
                         "-3: ")
              + fi.fileName());
    check(slurp(path) == QByteArray("hello transcript\n"),
          QStringLiteral("saved content is the transcript"));

    // Second save takes the next free name, targets untouched.
    const QString path2 = term.saveTranscript(
        QStringLiteral("second\n"), QStringLiteral("term316"));
    check(QFileInfo(path2).fileName()
              == QStringLiteral("term316-4.log")
              && !QFileInfo(path2).isSymbolicLink(),
          QStringLiteral("second save takes -4 regular file: ")
              + path2);
    check(!QFileInfo::exists(target)
              && !QFileInfo::exists(target2),
          QStringLiteral("targets still absent after second save"));

    // Normal save + never overwrite an existing regular file.
    const QString p1 = term.saveTranscript(
        QStringLiteral("plain one\n"),
        QStringLiteral("plain316"));
    const QString p2 = term.saveTranscript(
        QStringLiteral("plain two\n"),
        QStringLiteral("plain316"));
    check(QFileInfo(p1).fileName()
                  == QStringLiteral("plain316.log")
              && QFileInfo(p2).fileName()
                     == QStringLiteral("plain316-2.log"),
          QStringLiteral("plain saves count up: ") + p1
              + QStringLiteral(" / ") + p2);
    check(slurp(p1) == QByteArray("plain one\n"),
          QStringLiteral("existing transcript never overwritten"));

    // Live symlink is a taken name; its target is not truncated.
    const QString liveTarget =
        outside + QStringLiteral("/live-target.log");
    check(writeFile(liveTarget, QByteArray("sentinel\n")),
          QStringLiteral("fixture: live target written"));
    check(QFile::link(liveTarget,
                      docs + QStringLiteral("/live316.log")),
          QStringLiteral("fixture: live link planted"));
    const QString lp = term.saveTranscript(
        QStringLiteral("live save\n"),
        QStringLiteral("live316"));
    check(QFileInfo(lp).fileName()
              == QStringLiteral("live316-2.log"),
          QStringLiteral("live link skipped to -2: ") + lp);
    check(slurp(liveTarget) == QByteArray("sentinel\n"),
          QStringLiteral("live link target not truncated"));

    // A hostile tab title cannot traverse out of Documents.
    const QString tp = term.saveTranscript(
        QStringLiteral("trav\n"),
        QStringLiteral("../../evil316"));
    check(!tp.isEmpty()
              && QFileInfo(tp).absolutePath()
                     == QFileInfo(docs).absoluteFilePath(),
          QStringLiteral("traversal title stays in Documents: ")
              + tp);
    check(!QFileInfo::exists(QDir::homePath()
                             + QStringLiteral("/evil316.log")),
          QStringLiteral("no file escaped to home"));

    std::printf("%d/%d checks passed\n", checks - failures,
                checks);
    return failures ? 1 : 0;
}
