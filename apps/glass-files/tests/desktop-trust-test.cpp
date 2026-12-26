// Security batch1055 harness: a downloaded .desktop launcher
// must not spoof its Name/Icon or run its Exec on open until
// trusted (executable bit, or installed under an XDG
// applications dir). Real FilesModel, throwaway HOME/XDG.
#include "filesmodel.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QThread>
#include <cstdio>
#include <cstdlib>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    ++checks;
    if (!ok) { ++failures; std::printf("FAIL: %s\n", what); }
}
static void writeFile(const QString& path, const QString& text,
                      bool executable = false) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly)) f.write(text.toUtf8());
    f.close();
    QFile::setPermissions(path, QFileDevice::ReadOwner
        | QFileDevice::WriteOwner
        | (executable ? QFileDevice::ExeOwner
                      : QFileDevice::Permissions()));
}
static bool waitFor(const QString& path) {
    for (int i = 0; i < 50; ++i) {
        if (QFileInfo::exists(path)) return true;
        QThread::msleep(100);
    }
    return QFileInfo::exists(path);
}
static QString displayName(FilesModel& m, const QString& dir,
                           const QString& file) {
    for (const QVariant& v : m.entriesFor(dir)) {
        const QVariantMap e = v.toMap();
        if (e.value(QStringLiteral("name")).toString() == file
            || e.value(QStringLiteral("path")).toString()
                   .endsWith(QLatin1Char('/') + file))
            return e.value(QStringLiteral("displayName"))
                .toString();
    }
    return QStringLiteral("<missing>");
}

int main(int argc, char** argv) {
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp\n"); return 1; }
    const QString dataHome = tmp.filePath(QStringLiteral("data"));
    const QString downloads = tmp.filePath(QStringLiteral("Downloads"));
    qputenv("XDG_DATA_HOME", dataHome.toUtf8());
    qputenv("XDG_DATA_DIRS",
            tmp.filePath(QStringLiteral("sys-share")).toUtf8());
    QGuiApplication app(argc, argv);
    FilesModel model;
    QString lastError;
    QObject::connect(&model, &FilesModel::error,
                     [&](const QString& e) { lastError = e; });

    const QString recorder = tmp.filePath(QStringLiteral("record.sh"));
    const QString ran = tmp.filePath(QStringLiteral("ran.txt"));
    writeFile(recorder,
              QStringLiteral("#!/bin/sh\nprintf ran > %1\n").arg(ran),
              true);
    const QString entry = QStringLiteral(
        "[Desktop Entry]\nType=Application\nName=Invoice.pdf\n"
        "Icon=application-pdf\nExec=%1\n").arg(recorder);

    // Downloaded, not executable: real filename shown, open
    // refuses and the Exec never runs.
    const QString evil = downloads
        + QStringLiteral("/Invoice.pdf.desktop");
    writeFile(evil, entry);
    check(displayName(model, downloads,
                      QStringLiteral("Invoice.pdf.desktop"))
              == QStringLiteral("Invoice.pdf.desktop"),
          "untrusted launcher shows its real filename");
    lastError.clear();
    model.openPath(evil);
    check(!waitFor(ran), "untrusted launcher Exec does not run");
    check(lastError.contains(QStringLiteral("not marked executable")),
          "untrusted open explains the refusal");

    // Type=Link downloaded: same refusal, no URL handed out.
    const QString link = downloads + QStringLiteral("/Site.desktop");
    writeFile(link, QStringLiteral(
        "[Desktop Entry]\nType=Link\nName=Example\n"
        "URL=https://example.invalid/\n"));
    lastError.clear();
    model.openPath(link);
    check(lastError.contains(QStringLiteral("not marked executable")),
          "untrusted link launcher refused");

    // Marked executable by the user: trusted, spoof name is now
    // the user's own launcher and it runs.
    QFile::setPermissions(evil, QFile::permissions(evil)
                                    | QFileDevice::ExeOwner);
    check(displayName(model, downloads,
                      QStringLiteral("Invoice.pdf.desktop"))
              == QStringLiteral("Invoice.pdf"),
          "executable launcher shows its Name");
    model.openPath(evil);
    check(waitFor(ran), "executable launcher runs");
    QFile::remove(ran);

    // Installed under XDG applications (0644, as packages ship):
    // trusted without the executable bit.
    const QString installed = dataHome
        + QStringLiteral("/applications/invoice.desktop");
    writeFile(installed, entry);
    check(displayName(model, dataHome
                          + QStringLiteral("/applications"),
                      QStringLiteral("invoice.desktop"))
              == QStringLiteral("Invoice.pdf"),
          "installed launcher shows its Name");
    model.openPath(installed);
    check(waitFor(ran), "installed launcher runs");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
