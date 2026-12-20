// Harness for process->app mapping (src/appmap.*).
#include "appmap.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

static int checks = 0, failures = 0;
static void expect(bool cond, const char* what) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", what); }
}
static void expectStr(const QString& got, const QString& want,
                      const char* what) {
    ++checks;
    if (got != want) {
        ++failures;
        std::printf("FAIL %s: got %s want %s\n", what,
                    qPrintable(got), qPrintable(want));
    }
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    using namespace monitorapp;

    QString base;
    AppInfo info;
    expect(parseDesktopEntry(
               "[Desktop Entry]\nType=Application\nName=Music\n"
               "Exec=glass-music %U\nIcon=org.glassos.Music\n",
               &base, &info),
           "vision entry parses");
    expectStr(base, QStringLiteral("glass-music"), "exec basename");
    expectStr(info.appName, QStringLiteral("Music"), "app name");
    expectStr(info.iconName, QStringLiteral("org.glassos.Music"),
              "icon name");
    expect(info.isApp, "isApp set");

    expect(parseDesktopEntry(
               "[Desktop Entry]\nName=Install Vision\n"
               "Exec=pkexec /usr/local/bin/glass-installer-root\n"
               "Icon=org.glassos.Installer\n",
               &base, &info),
           "pkexec wrapper parses");
    expectStr(base, QStringLiteral("glass-installer-root"),
              "wrapper skipped");

    expect(parseDesktopEntry(
               "[Desktop Entry]\nName=Files\n"
               "Exec=env FOO=1 \"/opt/my apps/glass-files\" %f\n",
               &base, &info),
           "env+quoted parses");
    expectStr(base, QStringLiteral("glass-files"), "quoted basename");

    expect(!parseDesktopEntry(
               "[Desktop Entry]\nName=Hidden\nExec=secret\n"
               "NoDisplay=true\n",
               &base, &info),
           "NoDisplay rejected");
    expect(!parseDesktopEntry(
               "[Desktop Entry]\nName=Link\nType=Link\n"
               "Exec=browser\n",
               &base, &info),
           "non-Application rejected");
    expect(!parseDesktopEntry(
               "[Desktop Action new]\nName=New\nExec=thing\n",
               &base, &info),
           "action group alone rejected");

    // Localized Name must not shadow the plain Name.
    expect(parseDesktopEntry(
               "[Desktop Entry]\nName[de]=Musik\nName=Music\n"
               "Exec=glass-music\n",
               &base, &info),
           "localized name parses");
    expectStr(info.appName, QStringLiteral("Music"),
              "plain Name wins");

    expectStr(exeBaseName(QStringLiteral("/usr/bin/glass-music"),
                          {}, QStringLiteral("glass-music")),
              QStringLiteral("glass-music"), "exe basename");
    expectStr(exeBaseName(
                  QStringLiteral("/usr/bin/firefox (deleted)"), {},
                  QStringLiteral("firefox")),
              QStringLiteral("firefox"), "deleted suffix stripped");
    expectStr(exeBaseName(QString(),
                          {QStringLiteral("/usr/lib/chrome/chrome"),
                           QStringLiteral("--type=renderer")},
                          QStringLiteral("chrome")),
              QStringLiteral("chrome"), "cmdline fallback");
    expectStr(exeBaseName(
                  QStringLiteral("/usr/bin/python3.12"),
                  {QStringLiteral("python3"),
                   QStringLiteral("/home/u/tools/backup.py")},
                  QStringLiteral("python3")),
              QStringLiteral("backup.py"), "interpreter script named");
    expectStr(exeBaseName(QStringLiteral("/usr/bin/python3"),
                          {QStringLiteral("python3"),
                           QStringLiteral("-c"), QStringLiteral("pass")},
                          QStringLiteral("python3")),
              QStringLiteral("python3"), "-c keeps interpreter");
    expectStr(exeBaseName(QString(), {}, QStringLiteral("kthreadd")),
              QStringLiteral("kthreadd"), "comm last resort");

    // Directory scan + icon resolution against a temp tree.
    QTemporaryDir tmp;
    expect(tmp.isValid(), "temp dir");
    QDir root(tmp.path());
    root.mkpath(QStringLiteral("applications"));
    root.mkpath(QStringLiteral("icons/hicolor/scalable/apps"));
    QFile desk(root.filePath(QStringLiteral(
        "applications/org.glassos.Music.desktop")));
    expect(desk.open(QIODevice::WriteOnly), "write desktop");
    desk.write("[Desktop Entry]\nType=Application\nName=Music\n"
               "Exec=glass-music\nIcon=org.glassos.Music\n");
    desk.close();
    QFile icon(root.filePath(QStringLiteral(
        "icons/hicolor/scalable/apps/org.glassos.Music.svg")));
    expect(icon.open(QIODevice::WriteOnly), "write icon");
    icon.write("<svg/>");
    icon.close();

    AppMap map({root.filePath(QStringLiteral("applications"))},
               {root.filePath(QStringLiteral("icons"))});
    const AppInfo hit = map.lookup(QStringLiteral("glass-music"));
    expect(hit.isApp, "lookup hit");
    expectStr(hit.appName, QStringLiteral("Music"), "lookup name");
    expect(hit.iconPath.endsWith(
               QStringLiteral("org.glassos.Music.svg")),
           "icon resolved");
    const AppInfo byId =
        map.lookup(QStringLiteral("org.glassos.Music"));
    expect(byId.isApp, "lookup by desktop id");
    const AppInfo miss = map.lookup(QStringLiteral("cc1plus"));
    expect(!miss.isApp && miss.appName.isEmpty(),
           "unmatched stays honest");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
