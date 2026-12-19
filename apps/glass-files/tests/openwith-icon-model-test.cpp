// Integration harness: Open With chooser app icons end to
// end — FilesModel::openWithApps iconUrl resolution against
// fixture desktop entries and fixture icon themes: a theme
// name, an absolute-path Icon file, a missing absolute path
// falling back to theme artwork, no Icon key (desktop-id
// stem), and a theme with nothing ("" = drawn initial tile).
// Also proves a mid-session theme switch re-resolves both
// app icons and cached mime icons on the same model instance
// (theme-keyed cache + theme-stamped URL), instead of serving
// the old theme's answer. Throwaway HOME/XDG via the run
// script; fixture XDG dirs are set here before any lookup.
#include "filesmodel.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QMimeDatabase>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    ++checks;
    if (!ok) { ++failures; std::printf("FAIL: %s\n", what); }
}
static void writeFile(const QString& path, const QString& text) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(text.toUtf8());
    f.close();
}
static void writeIcon(const QString& path, const QColor& c) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QImage img(48, 48, QImage::Format_ARGB32);
    img.fill(c);
    img.save(path);
}
static void writeTheme(const QString& base, const QString& theme,
                       const QStringList& appIcons,
                       const QStringList& mimeIcons) {
    writeFile(base + QLatin1Char('/') + theme
                  + QStringLiteral("/index.theme"),
              QStringLiteral(
                  "[Icon Theme]\nName=%1\n"
                  "Directories=48x48/apps,48x48/mimetypes\n"
                  "[48x48/apps]\nSize=48\nContext=Applications\n"
                  "Type=Fixed\n"
                  "[48x48/mimetypes]\nSize=48\n"
                  "Context=MimeTypes\nType=Fixed\n")
                  .arg(theme));
    for (const QString& n : appIcons)
        writeIcon(base + QLatin1Char('/') + theme
                      + QStringLiteral("/48x48/apps/") + n
                      + QStringLiteral(".png"),
                  Qt::red);
    for (const QString& n : mimeIcons)
        writeIcon(base + QLatin1Char('/') + theme
                      + QStringLiteral("/48x48/mimetypes/") + n
                      + QStringLiteral(".png"),
                  Qt::green);
}
static QHash<QString, QString> iconUrls(FilesModel& m,
                                        const QString& path) {
    QHash<QString, QString> out;
    for (const QVariant& v : m.openWithApps(path)) {
        const QVariantMap app = v.toMap();
        out[app.value(QStringLiteral("id")).toString()] =
            app.value(QStringLiteral("iconUrl")).toString();
    }
    return out;
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("no temp dir\n"); return 1; }
    const QString dataHome = tmp.filePath(QStringLiteral("share"));
    const QString apps = dataHome + QStringLiteral("/applications");
    const QString artPath = tmp.filePath(QStringLiteral("art.png"));
    writeIcon(artPath, Qt::magenta);
    auto desktop = [&](const QString& id, const QString& iconLine) {
        writeFile(apps + QLatin1Char('/') + id,
                  QStringLiteral("[Desktop Entry]\n"
                                 "Type=Application\nName=%1\n"
                                 "Exec=/bin/true %f\n"
                                 "MimeType=text/plain;\n%2")
                      .arg(id, iconLine));
    };
    desktop(QStringLiteral("themed.desktop"),
            QStringLiteral("Icon=myapp\n"));
    desktop(QStringLiteral("abspath.desktop"),
            QStringLiteral("Icon=") + artPath + QLatin1Char('\n'));
    desktop(QStringLiteral("missingpath.desktop"),
            QStringLiteral("Icon=/nonexistent/zzz.png\n"));
    desktop(QStringLiteral("noicon.desktop"), QString());
    desktop(QStringLiteral("ghost.desktop"),
            QStringLiteral("Icon=ghost-not-in-theme\n"));
    const QString note = tmp.filePath(QStringLiteral("note.txt"));
    writeFile(note, QStringLiteral("hello\n"));

    const QString themes = tmp.filePath(QStringLiteral("icons"));
    writeTheme(themes, QStringLiteral("GlassTestA"),
               {QStringLiteral("myapp"), QStringLiteral("noicon"),
                QStringLiteral("application-x-executable")},
               {QStringLiteral("text-plain")});
    writeTheme(themes, QStringLiteral("GlassTestB"),
               {QStringLiteral("application-x-executable")},
               {QStringLiteral("text-x-generic")});
    writeTheme(themes, QStringLiteral("GlassTestC"), {}, {});

    // QMimeDatabase reads the shared-mime-info database from
    // the XDG data dirs; pointing them at fixtures alone
    // would make note.txt application/octet-stream. Link the
    // system mime database in (applications/ stays fixture-
    // only, so no real app pollutes the chooser list).
    QFile::link(QStringLiteral("/usr/share/mime"),
                dataHome + QStringLiteral("/mime"));
    qputenv("XDG_DATA_HOME", dataHome.toUtf8());
    qputenv("XDG_DATA_DIRS",
            tmp.filePath(QStringLiteral("empty")).toUtf8());
    qputenv("XDG_CONFIG_HOME",
            tmp.filePath(QStringLiteral("config")).toUtf8());
    qputenv("XDG_CONFIG_DIRS",
            tmp.filePath(QStringLiteral("empty")).toUtf8());
    QIcon::setThemeSearchPaths({themes});
    QIcon::setThemeName(QStringLiteral("GlassTestA"));

    FilesModel model;
    QHash<QString, QString> urls = iconUrls(model, note);
    if (urls.size() != 5)
        std::printf("debug: apps=[%s] all=%d theme=%s "
                    "hasMyapp=%d hasTextPlain=%d mime=%s "
                    "iconUrl=%s dir=[%s]\n",
                    qPrintable(QStringList(urls.keys())
                                   .join(QLatin1Char(','))),
                    int(model.allOpenWithApps(note).size()),
                    qPrintable(QIcon::themeName()),
                    int(QIcon::hasThemeIcon(
                        QStringLiteral("myapp"))),
                    int(QIcon::hasThemeIcon(
                        QStringLiteral("text-plain"))),
                    qPrintable(QMimeDatabase()
                                   .mimeTypeForFile(note)
                                   .name()),
                    qPrintable(model.iconUrlFor(
                        QStringLiteral("note.txt"), false)),
                    qPrintable(QDir(apps)
                                   .entryList(QDir::Files)
                                   .join(QLatin1Char(','))));
    check(urls.size() == 5, "five chooser apps listed");
    check(urls.value(QStringLiteral("themed.desktop"))
              == QStringLiteral("image://mimeicon/GlassTestA/myapp"),
          "theme Icon name resolves to theme artwork");
    check(urls.value(QStringLiteral("abspath.desktop"))
              .startsWith(QStringLiteral("file://"))
              && urls.value(QStringLiteral("abspath.desktop"))
                     .endsWith(QStringLiteral("/art.png")),
          "absolute-path Icon file is the artwork");
    check(urls.value(QStringLiteral("missingpath.desktop"))
              == QStringLiteral("image://mimeicon/GlassTestA/"
                                "application-x-executable"),
          "missing icon file falls back to theme generic");
    check(urls.value(QStringLiteral("noicon.desktop"))
              == QStringLiteral("image://mimeicon/GlassTestA/noicon"),
          "no Icon key resolves via desktop-id stem");
    check(model.iconUrlFor(QStringLiteral("note.txt"), false)
              == QStringLiteral(
                     "image://mimeicon/GlassTestA/text-plain"),
          "mime icon URL is theme-stamped");

    // Theme switch mid-session, same model instance: cached
    // answers must not survive. Theme B has no myapp, so the
    // themed app drops to the generic; the mime icon drops
    // from text-plain to text-x-generic; URLs carry the new
    // theme so QML cannot serve the old pixmap.
    QIcon::setThemeName(QStringLiteral("GlassTestB"));
    urls = iconUrls(model, note);
    check(urls.value(QStringLiteral("themed.desktop"))
              == QStringLiteral("image://mimeicon/GlassTestB/"
                                "application-x-executable"),
          "theme switch re-resolves app icon (no stale cache)");
    check(model.iconUrlFor(QStringLiteral("note.txt"), false)
              == QStringLiteral(
                     "image://mimeicon/GlassTestB/text-x-generic"),
          "theme switch re-resolves cached mime icon");
    check(urls.value(QStringLiteral("abspath.desktop"))
              .startsWith(QStringLiteral("file://")),
          "absolute-path icon survives theme switch");

    // A theme with nothing: "" and the drawn initial tile,
    // never a broken URL. The absolute-path app keeps its
    // real file.
    QIcon::setThemeName(QStringLiteral("GlassTestC"));
    urls = iconUrls(model, note);
    check(urls.value(QStringLiteral("themed.desktop")).isEmpty()
              && urls.value(QStringLiteral("ghost.desktop"))
                     .isEmpty()
              && urls.value(QStringLiteral("noicon.desktop"))
                     .isEmpty(),
          "empty theme -> no iconUrl, drawn fallback");
    check(urls.value(QStringLiteral("abspath.desktop"))
              .startsWith(QStringLiteral("file://")),
          "absolute-path icon independent of theme");

    std::printf("%s: %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
