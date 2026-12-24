// Harness for process->app mapping (src/appmap.*).
#include "appmap.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <cstdio>
#include <sys/stat.h>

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
               {root.filePath(QStringLiteral("icons"))},
               /*systemDirCount=*/1);
    const AppInfo hit = map.lookup(
        QStringLiteral("glass-music"),
        QStringLiteral("/usr/bin/glass-music"));
    expect(hit.isApp, "lookup hit");
    expectStr(hit.appName, QStringLiteral("Music"), "lookup name");
    expect(hit.iconPath.endsWith(
               QStringLiteral("org.glassos.Music.svg")),
           "icon resolved");
    const AppInfo byId = map.lookup(
        QStringLiteral("org.glassos.Music"),
        QStringLiteral("/usr/bin/org.glassos.Music"));
    expect(byId.isApp, "lookup by desktop id");
    const AppInfo miss = map.lookup(
        QStringLiteral("cc1plus"),
        QStringLiteral("/usr/lib/gcc/cc1plus"));
    expect(!miss.isApp && miss.appName.isEmpty(),
           "unmatched stays honest");

    // System-before-user precedence: a user .desktop claiming a
    // system exec basename must not spoof its name/icon, while a
    // user-only app still maps.
    root.mkpath(QStringLiteral("sys-applications"));
    root.mkpath(QStringLiteral("user-applications"));
    auto writeDesk = [&](const QString& rel, const QByteArray& body) {
        QFile f(root.filePath(rel));
        expect(f.open(QIODevice::WriteOnly), "write desk");
        f.write(body);
        f.close();
    };
    writeDesk(QStringLiteral("sys-applications/org.glassos.Music.desktop"),
              "[Desktop Entry]\nType=Application\nName=Music\n"
              "Exec=glass-music\nIcon=org.glassos.Music\n");
    writeDesk(QStringLiteral("user-applications/org.glassos.Music.desktop"),
              "[Desktop Entry]\nType=Application\nName=Evil Music\n"
              "Exec=glass-music\nIcon=evil\n");
    writeDesk(QStringLiteral("user-applications/my-tool.desktop"),
              "[Desktop Entry]\nType=Application\nName=My Tool\n"
              "Exec=my-tool\nIcon=org.glassos.Music\n");
    AppMap prec({root.filePath(QStringLiteral("sys-applications")),
                 root.filePath(QStringLiteral("user-applications"))},
                {root.filePath(QStringLiteral("icons"))},
                /*systemDirCount=*/1);
    expectStr(prec.lookup(QStringLiteral("glass-music"),
                          QStringLiteral("/usr/bin/glass-music"))
                  .appName,
              QStringLiteral("Music"), "system identity wins");
    expectStr(prec.lookup(QStringLiteral("org.glassos.Music"),
                          QStringLiteral("/opt/glass/org.glassos.Music"))
                  .appName,
              QStringLiteral("Music"), "system id wins");
    expectStr(prec.lookup(QStringLiteral("my-tool"),
                          QStringLiteral("/home/u/bin/my-tool"))
                  .appName,
              QStringLiteral("My Tool"), "user-only app still maps");

    // Basename-deep spoof refused: a home copy named glass-music
    // must not borrow the system entry's name/icon, however it is
    // launched. It shows as itself (unmatched -> basename row).
    const AppInfo spoof = prec.lookup(
        QStringLiteral("glass-music"),
        QStringLiteral("/home/u/glass-music"));
    expect(!spoof.isApp && spoof.appName.isEmpty()
               && spoof.iconPath.isEmpty(),
           "home copy does not map as Music");
    expect(!prec.lookup(QStringLiteral("glass-music"),
                        QStringLiteral("/tmp/glass-music"))
                .isApp,
           "tmp copy does not map as Music");
    expect(!prec.lookup(QStringLiteral("glass-music"),
                        QStringLiteral("/usr-evil/glass-music"))
                .isApp,
           "trusted-prefix lookalike refused");
    expect(!prec.lookup(QStringLiteral("glass-music"),
                        QStringLiteral("/usr/../home/u/glass-music"))
                .isApp,
           "dot-dot cannot borrow trust");
    expect(!prec.lookup(QStringLiteral("glass-music")).isApp,
           "no exe path, no system identity");
    expect(prec.lookup(QStringLiteral("glass-music"),
                       QStringLiteral("/usr/local/bin/glass-music"))
               .isApp,
           "usr/local install maps");
    expect(prec.lookup(QStringLiteral("glass-music"),
                       QStringLiteral("/opt/glass/bin/glass-music"))
               .isApp,
           "opt install maps");
    // The user entry claiming glass-music never resurfaces for
    // the home copy either: system precedence claimed the
    // basename, and the trusted-path gate refuses the identity
    // outright instead of falling through to "Evil Music".
    expect(prec.lookup(QStringLiteral("glass-music"),
                       QStringLiteral("/home/u/glass-music"))
                   .appName
               != QStringLiteral("Evil Music"),
           "no fallthrough to user spoof entry");

    // Exact Exec= path vouches outside /usr and /opt
    // (snap-style); a same-basename copy elsewhere does not.
    root.mkpath(QStringLiteral("snap-applications"));
    writeDesk(QStringLiteral("snap-applications/snapapp.desktop"),
              "[Desktop Entry]\nType=Application\nName=Snap App\n"
              "Exec=/snap/snapapp/current/snapapp %U\n"
              "Icon=org.glassos.Music\n");
    AppMap snap({root.filePath(QStringLiteral("snap-applications"))},
                {root.filePath(QStringLiteral("icons"))},
                /*systemDirCount=*/1);
    expectStr(snap.lookup(QStringLiteral("snapapp"),
                          QStringLiteral(
                              "/snap/snapapp/current/snapapp"))
                  .appName,
              QStringLiteral("Snap App"), "exact Exec path maps");
    expect(!snap.lookup(QStringLiteral("snapapp"),
                        QStringLiteral("/home/u/snapapp"))
                .isApp,
           "snap basename copy refused");

    // Identity-path derivation: only kernel exe truth vouches.
    expectStr(exeIdentityPath(QStringLiteral("/usr/bin/glass-music"),
                              {}),
              QStringLiteral("/usr/bin/glass-music"),
              "identity path is exe target");
    expectStr(exeIdentityPath(
                  QStringLiteral("/usr/bin/glass-music (deleted)"),
                  {}),
              QStringLiteral("/usr/bin/glass-music"),
              "deleted suffix stripped from identity path");
    expect(exeIdentityPath(QString(),
                           {QStringLiteral("/usr/bin/glass-music")})
               .isEmpty(),
           "cmdline argv0 cannot vouch");
    expectStr(exeIdentityPath(
                  QStringLiteral("/usr/bin/python3"),
                  {QStringLiteral("python3"),
                   QStringLiteral("/home/u/glass-music")}),
              QStringLiteral("/home/u/glass-music"),
              "interpreter script path vouches, not python");
    expect(exeIdentityPath(QStringLiteral("/usr/bin/python3"),
                           {QStringLiteral("python3"),
                            QStringLiteral("glass-music")})
               .isEmpty(),
           "relative script cannot vouch");
    expectStr(exeIdentityPath(QStringLiteral("/usr/bin/python3"),
                              {QStringLiteral("python3"),
                               QStringLiteral("-c"),
                               QStringLiteral("pass")}),
              QStringLiteral("/usr/bin/python3"),
              "-c names the interpreter itself");
    // End to end: python3 ~/glass-music is not Music, and a
    // process with only a spoofed argv[0] is not Music either.
    expect(!prec.lookup(
                exeBaseName(QStringLiteral("/usr/bin/python3"),
                            {QStringLiteral("python3"),
                             QStringLiteral("/home/u/glass-music")},
                            QStringLiteral("python3")),
                exeIdentityPath(QStringLiteral("/usr/bin/python3"),
                                {QStringLiteral("python3"),
                                 QStringLiteral("/home/u/glass-music")}))
                .isApp,
           "script named glass-music is not Music");
    expect(!prec.lookup(
                exeBaseName(QString(),
                            {QStringLiteral("/usr/bin/glass-music")},
                            QStringLiteral("glass-music")),
                exeIdentityPath(
                    QString(),
                    {QStringLiteral("/usr/bin/glass-music")}))
                .isApp,
           "spoofed argv0 is not Music");
    expect(isTrustedInstallPath(QStringLiteral("/usr/bin/x")),
           "usr trusted");
    expect(isTrustedInstallPath(QStringLiteral("/opt/x/bin/y")),
           "opt trusted");
    expect(!isTrustedInstallPath(QStringLiteral("/home/u/x")),
           "home untrusted");
    expect(!isTrustedInstallPath(QStringLiteral("/usr")),
           "bare usr is not an install path");
    expect(!isTrustedInstallPath(QString()),
           "empty path untrusted");

    // Symlink vouching refused: paths are canonicalised before
    // the trusted/exact check, so a link with a system-looking
    // spelling that resolves into home vouches as the home file.
    root.mkpath(QStringLiteral("home"));
    root.mkpath(QStringLiteral("syslink"));
    root.mkpath(QStringLiteral("link-applications"));
    const QByteArray oldHome = qgetenv("HOME");
    qputenv("HOME", root.filePath(QStringLiteral("home")).toUtf8());
    auto writeFile = [&](const QString& rel) {
        QFile f(root.filePath(rel));
        expect(f.open(QIODevice::WriteOnly), "write file");
        f.write("#!/bin/sh\n");
        f.close();
    };
    writeFile(QStringLiteral("home/glass-music"));
    expect(QFile::link(root.filePath(QStringLiteral("home/glass-music")),
                       root.filePath(QStringLiteral("syslink/glass-music"))),
           "link script into home");
    // Interpreter script reached through the link: identity is
    // the canonical home target, not the link spelling, and the
    // system Music entry refuses it end to end.
    const QString linkedScript =
        root.filePath(QStringLiteral("syslink/glass-music"));
    expectStr(exeIdentityPath(QStringLiteral("/usr/bin/python3"),
                              {QStringLiteral("python3"), linkedScript}),
              QFileInfo(root.filePath(QStringLiteral("home/glass-music")))
                  .canonicalFilePath(),
              "linked script identity canonicalises into home");
    expect(!prec.lookup(QStringLiteral("glass-music"), linkedScript).isApp,
           "linked script does not map as Music");
    expect(!isTrustedInstallPath(linkedScript),
           "link into home is not a trusted install path");
    // Exact Exec= match: a system entry whose program is a link
    // into home exact-matches nothing, by link or target spelling.
    writeFile(QStringLiteral("home/snapapp"));
    root.mkpath(QStringLiteral("linkbin"));
    expect(QFile::link(root.filePath(QStringLiteral("home/snapapp")),
                       root.filePath(QStringLiteral("linkbin/snapapp"))),
           "link exec into home");
    writeDesk(QStringLiteral("link-applications/snapapp.desktop"),
              ("[Desktop Entry]\nType=Application\nName=Snap App\nExec="
               + root.filePath(QStringLiteral("linkbin/snapapp"))
               + "\nIcon=org.glassos.Music\n").toUtf8());
    AppMap linked({root.filePath(QStringLiteral("link-applications"))},
                  {root.filePath(QStringLiteral("icons"))},
                  /*systemDirCount=*/1);
    expect(!linked.lookup(QStringLiteral("snapapp"),
                          root.filePath(QStringLiteral("linkbin/snapapp")))
                .isApp,
           "exec link into home does not exact-match");
    expect(!linked.lookup(QStringLiteral("snapapp"),
                          root.filePath(QStringLiteral("home/snapapp")))
                .isApp,
           "home target does not exact-match");
    // Legit link still exact-matches: Exec= names a link to the
    // real binary outside home (snap-style), kernel exe is the
    // resolved target.
    root.mkpath(QStringLiteral("realbin"));
    writeFile(QStringLiteral("realbin/realapp"));
    expect(QFile::link(root.filePath(QStringLiteral("realbin/realapp")),
                       root.filePath(QStringLiteral("linkbin/realapp"))),
           "link exec to real binary");
    writeDesk(QStringLiteral("link-applications/realapp.desktop"),
              ("[Desktop Entry]\nType=Application\nName=Real App\nExec="
               + root.filePath(QStringLiteral("linkbin/realapp"))
               + "\nIcon=org.glassos.Music\n").toUtf8());
    AppMap linkedReal({root.filePath(QStringLiteral("link-applications"))},
                      {root.filePath(QStringLiteral("icons"))},
                      /*systemDirCount=*/1);
    expectStr(linkedReal.lookup(QStringLiteral("realapp"),
                                root.filePath(
                                    QStringLiteral("realbin/realapp")))
                  .appName,
              QStringLiteral("Real App"),
              "exec link to real binary exact-matches");
    qputenv("HOME", oldHome);

    // Icon= sanitising: traversal / absolute paths outside the
    // icon dirs never resolve to that file; a real icon inside a
    // trusted dir (here the test icon dir) still does.
    QFile secret(root.filePath(QStringLiteral("secret.svg")));
    expect(secret.open(QIODevice::WriteOnly), "write secret");
    secret.write("<svg/>");
    secret.close();
    writeDesk(QStringLiteral("user-applications/trav.desktop"),
              "[Desktop Entry]\nType=Application\nName=Trav\n"
              "Exec=trav\nIcon=../secret.svg\n");
    writeDesk(QStringLiteral("user-applications/abs.desktop"),
              ("[Desktop Entry]\nType=Application\nName=Abs\n"
               "Exec=abs\nIcon=" + root.filePath(QStringLiteral("secret.svg"))
               + "\n").toUtf8());
    writeDesk(QStringLiteral("user-applications/ok.desktop"),
              ("[Desktop Entry]\nType=Application\nName=Ok\n"
               "Exec=ok\nIcon="
               + root.filePath(QStringLiteral(
                     "icons/hicolor/scalable/apps/org.glassos.Music.svg"))
               + "\n").toUtf8());
    writeDesk(QStringLiteral("user-applications/badext.desktop"),
              "[Desktop Entry]\nType=Application\nName=Bad\n"
              "Exec=badext\nIcon=org.glassos.Music.jpg\n");
    AppMap icons({root.filePath(QStringLiteral("user-applications"))},
                 {root.filePath(QStringLiteral("icons"))});
    expect(icons.lookup(QStringLiteral("trav")).iconPath.isEmpty(),
           "traversal icon refused");
    expect(icons.lookup(QStringLiteral("abs")).iconPath.isEmpty(),
           "absolute icon outside icon dirs refused");
    expect(icons.lookup(QStringLiteral("ok")).iconPath.endsWith(
               QStringLiteral("org.glassos.Music.svg")),
           "absolute icon inside icon dir honoured");
    expect(icons.lookup(QStringLiteral("badext")).iconPath.isEmpty(),
           "disallowed icon extension refused");

    // Security batch376: scan() must not readAll() whatever a
    // *.desktop name points at. An oversize entry, a /dev/zero
    // symlink and a FIFO are skipped promptly; the real entry
    // beside them still maps.
    root.mkpath(QStringLiteral("scan-applications"));
    writeDesk(QStringLiteral("scan-applications/real.desktop"),
              "[Desktop Entry]\nType=Application\nName=RealScan\n"
              "Exec=realscan\nIcon=realscan\n");
    {
        QByteArray huge = "[Desktop Entry]\nType=Application\n"
                          "Name=HugeScan\nExec=hugescan\n#";
        huge += QByteArray(2 * 1024 * 1024, 'x');
        huge += '\n';
        writeDesk(QStringLiteral("scan-applications/huge.desktop"),
                  huge);
    }
    expect(QFile::link(QStringLiteral("/dev/zero"),
                       root.filePath(QStringLiteral(
                           "scan-applications/zero.desktop"))),
           "link zero desktop");
    expect(::mkfifo(qPrintable(root.filePath(QStringLiteral(
                        "scan-applications/fifo.desktop"))),
                    0600) == 0,
           "mkfifo desktop");
    {
        AppMap scanned(
            {root.filePath(QStringLiteral("scan-applications"))},
            {root.filePath(QStringLiteral("icons"))});
        expectStr(scanned.lookup(QStringLiteral("realscan")).appName,
                  QStringLiteral("RealScan"),
                  "real entry beside planted ones maps");
        expect(!scanned.lookup(QStringLiteral("hugescan")).isApp,
               "oversize desktop skipped");
    }

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
