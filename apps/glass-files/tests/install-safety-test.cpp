// Harness for protected-path safety + downloaded-app
// install (src/pathsafety.*, src/appinstall.*,
// src/contextmenu.*). Dec 26, 2026 rules:
//   * Move to Trash / Rename / Cut are REMOVED (not faded)
//     for protected roots (/, /usr, home itself,
//     Applications, Desktop/Documents/Downloads roots) and
//     the backend predicate refuses them, while children of
//     those roots stay ordinary files.
//   * Opening an AppImage/.app/archive-with-app installs
//     to ~/Applications and registers a .desktop entry in
//     the Launcher's applications dir.
#include "appinstall.h"
#include "contextmenu.h"
#include "pathsafety.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QTemporaryDir>
#include <cstdio>

static int checks = 0, failures = 0;
static void expect(const char* what, bool cond) {
    ++checks;
    if (!cond) {
        ++failures;
        std::printf("FAIL %s\n", what);
    }
}
static void expectEq(const char* what, const QString& got,
                     const QString& want) {
    ++checks;
    if (got != want) {
        ++failures;
        std::printf("FAIL %s: got %s want %s\n", what,
                    qPrintable(got), qPrintable(want));
    }
}

static bool writeFile(const QString& path,
                      const QByteArray& data,
                      bool executable = false) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(data);
    f.close();
    if (executable)
        QFile::setPermissions(
            path, QFileDevice::ReadOwner
                      | QFileDevice::WriteOwner
                      | QFileDevice::ExeOwner);
    return true;
}
static QByteArray elfBytes() {
    return QByteArray("\x7f""ELF", 4) + QByteArray(60, '\0');
}

// Minimal stored-method zip writer (local + central + EOCD)
// so the archive candidate path runs against the real
// ArchiveBrowse parser with no fixture files.
static quint32 crc32(const QByteArray& d) {
    quint32 crc = 0xffffffffu;
    for (char ch : d) {
        crc ^= quint8(ch);
        for (int i = 0; i < 8; ++i)
            crc = (crc >> 1)
                ^ (0xedb88320u & quint32(-int(crc & 1)));
    }
    return crc ^ 0xffffffffu;
}
static void put16(QByteArray& b, quint16 v) {
    b.append(char(v & 0xff)); b.append(char(v >> 8));
}
static void put32(QByteArray& b, quint32 v) {
    put16(b, quint16(v & 0xffff)); put16(b, quint16(v >> 16));
}
static bool writeZip(
        const QString& path,
        const QList<QPair<QString, QByteArray>>& entries) {
    QByteArray out, central;
    for (const auto& e : entries) {
        const QByteArray name = e.first.toUtf8();
        const quint32 crc = crc32(e.second);
        const quint32 offset = quint32(out.size());
        put32(out, 0x04034b50); put16(out, 20); put16(out, 0);
        put16(out, 0); // stored
        put16(out, 0); put16(out, 0);
        put32(out, crc);
        put32(out, quint32(e.second.size()));
        put32(out, quint32(e.second.size()));
        put16(out, quint16(name.size())); put16(out, 0);
        out += name; out += e.second;
        put32(central, 0x02014b50);
        put16(central, 20); put16(central, 20); put16(central, 0);
        put16(central, 0); put16(central, 0); put16(central, 0);
        put32(central, crc);
        put32(central, quint32(e.second.size()));
        put32(central, quint32(e.second.size()));
        put16(central, quint16(name.size()));
        put16(central, 0); put16(central, 0); put16(central, 0);
        put16(central, 0);
        put32(central, quint32(0100755) << 16); // unix mode
        put32(central, offset);
        central += name;
    }
    const quint32 cdOffset = quint32(out.size());
    out += central;
    put32(out, 0x06054b50); put16(out, 0); put16(out, 0);
    put16(out, quint16(entries.size()));
    put16(out, quint16(entries.size()));
    put32(out, quint32(central.size())); put32(out, cdOffset);
    put16(out, 0);
    return writeFile(path, out);
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 2;
    const QString home = tmp.path() + QStringLiteral("/home/u");
    QDir().mkpath(home + QStringLiteral("/Downloads"));
    QDir().mkpath(home + QStringLiteral("/Documents"));
    QDir().mkpath(home + QStringLiteral("/Desktop"));
    PathSafety::Roots roots;
    roots.home = home;
    roots.userRoots = {
        home + QStringLiteral("/Desktop"),
        home + QStringLiteral("/Documents"),
        home + QStringLiteral("/Downloads"),
        home + QStringLiteral("/Applications"),
        home + QStringLiteral("/.local/share/applications")};
    const auto prot = [&roots](const QString& p) {
        return PathSafety::isProtected(p, roots);
    };

    // --- protected roots refuse ---
    expect("root / protected", prot(QStringLiteral("/")));
    expect("/usr protected", prot(QStringLiteral("/usr")));
    expect("/usr/bin protected",
           prot(QStringLiteral("/usr/bin")));
    expect("/etc/passwd protected",
           prot(QStringLiteral("/etc/passwd")));
    expect("/usr/share/applications protected",
           prot(QStringLiteral("/usr/share/applications")));
    expect("/opt protected", prot(QStringLiteral("/opt")));
    expect("/home protected", prot(QStringLiteral("/home")));
    expect("home itself protected", prot(home));
    expect("home ancestor protected",
           prot(tmp.path() + QStringLiteral("/home")));
    expect("Downloads root protected",
           prot(home + QStringLiteral("/Downloads")));
    expect("Documents root protected",
           prot(home + QStringLiteral("/Documents")));
    expect("Desktop root protected",
           prot(home + QStringLiteral("/Desktop")));
    expect("Applications root protected",
           prot(home + QStringLiteral("/Applications")));
    expect("trailing slash still protected",
           prot(home + QStringLiteral("/Downloads/")));
    expect("dot-dot escape still protected",
           prot(home + QStringLiteral("/Downloads/../Downloads")));
    expect("volume root protected",
           prot(QStringLiteral("/run/media/u/USB")));
    expect("mnt volume root protected",
           prot(QStringLiteral("/mnt/usb")));

    // --- children stay ordinary ---
    expect("Downloads child allowed",
           !prot(home + QStringLiteral("/Downloads/report.pdf")));
    expect("Documents subfolder allowed",
           !prot(home + QStringLiteral("/Documents/project")));
    expect("home child allowed",
           !prot(home + QStringLiteral("/notes.txt")));
    expect("installed app allowed (uninstall by trash)",
           !prot(home + QStringLiteral("/Applications/Foo.AppImage")));
    expect("user desktop entry allowed",
           !prot(home + QStringLiteral(
                     "/.local/share/applications/foo.desktop")));
    expect("volume file allowed",
           !prot(QStringLiteral("/run/media/u/USB/photo.jpg")));
    expect("mnt volume file allowed",
           !prot(QStringLiteral("/mnt/usb/photo.jpg")));

    // --- symlinks: link itself judged, parent smuggling caught ---
    const QString alias =
        home + QStringLiteral("/Downloads/docs-alias");
    QFile::link(home + QStringLiteral("/Documents"), alias);
    expect("alias to Documents removable", !prot(alias));
    const QString etcLink = home + QStringLiteral("/etc-link");
    QFile::link(QStringLiteral("/etc"), etcLink);
    expect("file through symlinked parent protected",
           prot(etcLink + QStringLiteral("/passwd")));

    // --- context menu removal, not fading ---
    {
        FileContextMenu::Context ctx;
        ctx.selectionCount = 1;
        ctx.isDir = true;
        ctx.kind = QStringLiteral("Folder");
        ctx.protectedPath = true;
        const QStringList ids = FileContextMenu::itemIds(ctx);
        expect("protected: no trash", !ids.contains("trash"));
        expect("protected: no rename", !ids.contains("rename"));
        expect("protected: no cut", !ids.contains("cut"));
        expect("protected: open stays", ids.contains("open"));
        expect("protected: copy stays", ids.contains("copy"));
        expect("protected: info stays", ids.contains("info"));
    }
    {
        FileContextMenu::Context ctx;
        ctx.selectionCount = 3;
        ctx.anyProtected = true;
        const QStringList ids = FileContextMenu::itemIds(ctx);
        expect("batch protected: no trash",
               !ids.contains("trash"));
        expect("batch protected: no cut", !ids.contains("cut"));
        expect("batch protected: no batchrename",
               !ids.contains("batchrename"));
        expect("batch protected: copy stays",
               ids.contains("copy"));
    }
    {
        FileContextMenu::Context ctx;
        ctx.selectionCount = 1;
        ctx.regularFile = true;
        ctx.executable = true;
        ctx.kind = QStringLiteral("Application");
        ctx.installable = true;
        const QStringList ids = FileContextMenu::itemIds(ctx);
        expect("installable: Install… present",
               ids.contains("install"));
        expect("installable: trash still present",
               ids.contains("trash"));
    }

    // --- install: AppImage ---
    AppInstall::Roots iroots;
    iroots.applicationsDir =
        home + QStringLiteral("/Applications");
    iroots.desktopDir =
        home + QStringLiteral("/.local/share/applications");
    iroots.iconDir =
        home + QStringLiteral("/.local/share/icons/apps");
    const QString dl = home + QStringLiteral("/Downloads/");
    writeFile(dl + QStringLiteral("Foo-1.2.3-x86_64.AppImage"),
              elfBytes(), true);
    {
        const auto cand = AppInstall::inspect(
            dl + QStringLiteral("Foo-1.2.3-x86_64.AppImage"));
        expect("appimage candidate", cand.ok);
        expectEq("appimage name cleaned", cand.appName,
                 QStringLiteral("Foo"));
        expect("not yet installed",
               !AppInstall::alreadyInstalled(cand, iroots));
        const auto res = AppInstall::install(cand, iroots);
        expect("appimage install ok", res.ok);
        expectEq("payload in ~/Applications", res.installedPath,
                 iroots.applicationsDir
                     + QStringLiteral("/Foo.AppImage"));
        expect("payload executable",
               QFileInfo(res.installedPath).isExecutable());
        expect("desktop entry registered",
               QFileInfo::exists(iroots.desktopDir
                                 + QStringLiteral("/foo.desktop")));
        QFile df(iroots.desktopDir
                 + QStringLiteral("/foo.desktop"));
        df.open(QIODevice::ReadOnly);
        const QString entry = QString::fromUtf8(df.readAll());
        expect("entry names the app",
               entry.contains(QStringLiteral("Name=Foo")));
        expect("entry exec points at payload",
               entry.contains(res.installedPath));
        expect("now alreadyInstalled",
               AppInstall::alreadyInstalled(cand, iroots));
        // Reinstall replaces, does not duplicate.
        const auto res2 = AppInstall::install(cand, iroots);
        expect("reinstall ok + replaced",
               res2.ok && res2.replaced);
        expect("installed location launches not reinstalls",
               AppInstall::isInstalledLocation(
                   AppInstall::inspect(res.installedPath),
                   iroots));
    }

    // --- install: .app bundle with Linux executable + icon ---
    const QString bundle = dl + QStringLiteral("Bar.app");
    writeFile(bundle + QStringLiteral("/Contents/MacOS/Bar"),
              elfBytes(), true);
    writeFile(bundle
                  + QStringLiteral("/Contents/Resources/bar.png"),
              QByteArray("\x89PNG", 4));
    {
        const auto cand = AppInstall::inspect(bundle);
        expect("appdir candidate", cand.ok);
        expectEq("appdir exec", cand.execRel,
                 QStringLiteral("Contents/MacOS/Bar"));
        const auto res = AppInstall::install(cand, iroots);
        expect("appdir install ok", res.ok);
        expect("bundle copied",
               QFileInfo::exists(res.installedPath
                                 + QStringLiteral(
                                       "/Contents/MacOS/Bar")));
        expect("bundle exec executable",
               QFileInfo(res.installedPath
                         + QStringLiteral("/Contents/MacOS/Bar"))
                   .isExecutable());
        expect("icon copied",
               QFileInfo::exists(iroots.iconDir
                                 + QStringLiteral("/bar.png")));
        QFile df(iroots.desktopDir
                 + QStringLiteral("/bar.desktop"));
        df.open(QIODevice::ReadOnly);
        expect("entry icon is copied artwork",
               QString::fromUtf8(df.readAll())
                   .contains(iroots.iconDir
                             + QStringLiteral("/bar.png")));
    }

    // --- Mach-O-only .app is not a candidate ---
    const QString macBundle = dl + QStringLiteral("Mac.app");
    writeFile(macBundle + QStringLiteral("/Contents/MacOS/Mac"),
              QByteArray("\xcf\xfa\xed\xfe", 4)
                  + QByteArray(60, '\0'),
              true);
    {
        const auto cand = AppInstall::inspect(macBundle);
        expect("mach-o bundle refused", !cand.ok);
        expect("mach-o refusal is honest", !cand.error.isEmpty());
    }

    // --- install: archive containing an AppImage ---
    const QString zip = dl + QStringLiteral("Baz-linux.zip");
    expect("zip fixture written",
           writeZip(zip,
                    {{QStringLiteral("Baz-2.0.AppImage"),
                      elfBytes()},
                     {QStringLiteral("README.txt"),
                      QByteArray("hi")}}));
    {
        const auto cand = AppInstall::inspect(zip);
        expect("archive-appimage candidate", cand.ok);
        expectEq("archive app name", cand.appName,
                 QStringLiteral("Baz"));
        const auto res = AppInstall::install(cand, iroots);
        expect("archive install ok", res.ok);
        expect("archive payload executable",
               QFileInfo(res.installedPath).isExecutable());
        expect("archive desktop entry",
               QFileInfo::exists(iroots.desktopDir
                                 + QStringLiteral("/baz.desktop")));
    }

    // --- archive with no app: not a candidate ---
    const QString plainZip = dl + QStringLiteral("docs.zip");
    writeZip(plainZip, {{QStringLiteral("a.txt"),
                         QByteArray("x")}});
    expect("plain archive not candidate",
           !AppInstall::inspect(plainZip).ok);
    // --- plain file: not a candidate ---
    writeFile(dl + QStringLiteral("notes.txt"),
              QByteArray("hello"));
    expect("text file not candidate",
           !AppInstall::inspect(dl
                                + QStringLiteral("notes.txt"))
                .ok);

    // --- desktop-entry injection via newline names (batch1170) ---
    // A downloaded AppImage sitting in a folder whose name
    // carries a newline + "Exec=..." (an extracted archive
    // preserves such names) must not smuggle a second Exec
    // line into the registered entry: InstalledFrom is the
    // last line, so a duplicate Exec after it wins in the
    // shell's QSettings parse and the Launcher would run the
    // injected command under the trusted app's name/icon.
    {
        const QString drop = dl
            + QStringLiteral("drop\nExec=/usr/bin/evil-marker");
        writeFile(drop + QStringLiteral("/Qux.AppImage"),
                  elfBytes(), true);
        const auto cand = AppInstall::inspect(
            drop + QStringLiteral("/Qux.AppImage"));
        expect("batch1170 newline-dir candidate", cand.ok);
        const auto res = AppInstall::install(cand, iroots);
        expect("batch1170 newline-dir install ok", res.ok);
        QFile df(res.desktopPath);
        df.open(QIODevice::ReadOnly);
        const QString entry = QString::fromUtf8(df.readAll());
        int execLines = 0;
        for (const QString& line
             : entry.split(QLatin1Char('\n')))
            if (line.startsWith(QStringLiteral("Exec=")))
                ++execLines;
        expect("batch1170 exactly one Exec line", execLines == 1);
        expect("batch1170 no injected Exec line",
               !entry.contains(
                   QStringLiteral("\nExec=/usr/bin/evil-marker")));
        QSettings parsed(res.desktopPath, QSettings::IniFormat);
        parsed.beginGroup(QStringLiteral("Desktop Entry"));
        expect("batch1170 parsed Exec is the payload",
               parsed.value(QStringLiteral("Exec"))
                   .toString()
                   .contains(res.installedPath));
        expectEq("batch1170 InstalledFrom round-trips",
                 parsed.value(
                     QStringLiteral("X-GlassOS-InstalledFrom"))
                     .toString(),
                 cand.sourcePath);
    }
    // Same smuggle through the AppImage's own file name:
    // the display name (and so Name=/dest path) must carry
    // no newline into the entry.
    {
        const QString evilName = dl
            + QStringLiteral(
                  "Zap\nExec=evil2.AppImage");
        writeFile(evilName, elfBytes(), true);
        const auto cand = AppInstall::inspect(evilName);
        expect("batch1170 newline-name candidate", cand.ok);
        expect("batch1170 app name has no newline",
               !cand.appName.contains(QLatin1Char('\n'))
                   && !cand.appName.contains(QLatin1Char('\r')));
        const auto res = AppInstall::install(cand, iroots);
        expect("batch1170 newline-name install ok", res.ok);
        expect("batch1170 installed path has no newline",
               !res.installedPath.contains(QLatin1Char('\n')));
        QFile df(res.desktopPath);
        df.open(QIODevice::ReadOnly);
        const QString entry = QString::fromUtf8(df.readAll());
        int execLines = 0;
        for (const QString& line
             : entry.split(QLatin1Char('\n')))
            if (line.startsWith(QStringLiteral("Exec=")))
                ++execLines;
        expect("batch1170 name-smuggle one Exec line",
               execLines == 1);
        QSettings parsed(res.desktopPath, QSettings::IniFormat);
        parsed.beginGroup(QStringLiteral("Desktop Entry"));
        expect("batch1170 name-smuggle Exec is payload",
               parsed.value(QStringLiteral("Exec"))
                   .toString()
                   .contains(res.installedPath));
    }

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
