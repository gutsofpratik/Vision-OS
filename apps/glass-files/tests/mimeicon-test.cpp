// Icon-theme mimetype artwork harness: candidate-name rules
// (pure), resolve() against an available set, and — where the
// environment actually has an icon theme — the image provider
// rendering a real theme pixmap. Run via
// tests/run-mimeicon-test.sh (offscreen platform).
#include "mimeicon.h"
#include "mimeiconprovider.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static bool startsWith(const QStringList& l, const QString& first) {
    return !l.isEmpty() && l.first() == first;
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    // Offscreen has no platform theme; pick an installed theme
    // the way a session would, so the provider render below is
    // proven against real artwork where one exists.
    if (QIcon::themeName().isEmpty()) {
        QStringList bases = QIcon::themeSearchPaths();
        bases << QStringLiteral("/usr/share/icons")
              << QDir::homePath()
                     + QStringLiteral("/.local/share/icons");
        QIcon::setThemeSearchPaths(bases);
        for (const QString& theme :
             {QStringLiteral("Adwaita"),
              QStringLiteral("hicolor")}) {
            if (!QIcon::themeName().isEmpty()) break;
            for (const QString& base : bases)
                if (QDir(base + QLatin1Char('/') + theme).exists())
                    QIcon::setThemeName(theme);
        }
    }

    check(startsWith(MimeIcon::candidates(
                         QStringLiteral("inode/directory"), false),
                     QStringLiteral("folder")),
          "directory mime -> folder first");
    check(startsWith(MimeIcon::candidates(
                         QStringLiteral("application/pdf"), true),
                     QStringLiteral("folder")),
          "isDir wins over mime");
    check(startsWith(MimeIcon::candidates(
                         QStringLiteral("application/pdf"), false),
                     QStringLiteral("application-pdf")),
          "pdf -> application-pdf first");
    {
        const QStringList c = MimeIcon::candidates(
            QStringLiteral("image/png"), false);
        check(startsWith(c, QStringLiteral("image-png"))
                  && c.contains(QStringLiteral("image-x-generic"))
                  && !c.contains(
                         QStringLiteral("application-octet-stream")),
              "image: exact then image generic, no binary fallback ("
                  + c.join(",") + ")");
    }
    {
        const QStringList c = MimeIcon::candidates(
            QStringLiteral("application/zip"), false);
        check(startsWith(c, QStringLiteral("application-zip"))
                  && c.contains(QStringLiteral("package-x-generic")),
              "zip: exact then package generic (" + c.join(",")
                  + ")");
    }
    {
        const QStringList c = MimeIcon::candidates(
            QStringLiteral(
                "application/vnd.oasis.opendocument.text"),
            false);
        check(c.contains(QStringLiteral(
                  "application-vnd.oasis.opendocument.text"))
                  && c.contains(QStringLiteral(
                         "application-vnd-oasis-opendocument-text"))
                  && c.contains(QStringLiteral("x-office-document")),
              "odt: dotted + flattened + office alias ("
                  + c.join(",") + ")");
    }
    {
        const QStringList c = MimeIcon::candidates(
            QStringLiteral("application/x-tar"), false);
        check(c.contains(QStringLiteral("application-tar"))
                  && c.contains(QStringLiteral("package-x-generic")),
              "x-tar: de-x'd alias + package generic ("
                  + c.join(",") + ")");
    }
    check(startsWith(MimeIcon::candidates(
                         QStringLiteral("text/plain; charset=utf-8"),
                         false),
                     QStringLiteral("text-plain")),
          "mime parameters stripped");
    check(MimeIcon::candidates(QString(), false)
              == QStringList{QStringLiteral(
                     "application-octet-stream")},
          "empty mime -> octet-stream only");
    check(MimeIcon::candidates(QStringLiteral("bogus"), false)
              == QStringList{QStringLiteral(
                     "application-octet-stream")},
          "malformed mime -> octet-stream only");
    {
        const QStringList c = MimeIcon::candidates(
            QStringLiteral("audio/mpeg"), false);
        check(c.contains(QStringLiteral("audio-x-generic"))
                  && MimeIcon::resolve(
                         c, {QStringLiteral("audio-x-generic")})
                         == QStringLiteral("audio-x-generic")
                  && MimeIcon::resolve(c, {}).isEmpty()
                  && MimeIcon::resolve(
                         c, {QStringLiteral("audio-mpeg"),
                             QStringLiteral("audio-x-generic")})
                         == QStringLiteral("audio-mpeg"),
              "resolve picks first available, empty when none");
    }
    // Provider: a name the theme has renders; junk names and
    // path-ish ids serve nothing (drawn fallback shows).
    {
        MimeIconProvider provider;
        QSize size;
        check(provider.requestPixmap(
                  QStringLiteral("../etc/passwd"), &size,
                  QSize(64, 64)).isNull()
                  && provider.requestPixmap(QString(), &size,
                                            QSize(64, 64))
                         .isNull(),
              "provider refuses non-icon-name ids");
        // Find any candidate the installed theme really has.
        QString found;
        for (const QString& name :
             {QStringLiteral("folder"),
              QStringLiteral("application-pdf"),
              QStringLiteral("text-x-generic"),
              QStringLiteral("image-x-generic")}) {
            if (QIcon::hasThemeIcon(name)) { found = name; break; }
        }
        if (found.isEmpty()) {
            std::printf("SKIP no icon theme in this environment "
                        "(theme=%s); provider render unproven "
                        "here\n",
                        qPrintable(QIcon::themeName()));
        } else {
            const QPixmap pix = provider.requestPixmap(
                found, &size, QSize(64, 64));
            check(!pix.isNull() && pix.width() > 0,
                  "provider renders theme artwork for " + found
                      + " (theme=" + QIcon::themeName() + ")");
        }
    }

    // Open With app candidates: Icon key forms real desktop
    // entries carry, desktop-id stem, generic last.
    {
        const QStringList c = MimeIcon::appCandidates(
            QStringLiteral("firefox"),
            QStringLiteral("org.mozilla.firefox.desktop"));
        check(startsWith(c, QStringLiteral("firefox"))
                  && c.contains(
                         QStringLiteral("org.mozilla.firefox"))
                  && c.last() == QStringLiteral(
                         "application-x-executable"),
              "app: icon name first, id stem, generic last ("
                  + c.join(",") + ")");
    }
    {
        const QStringList c = MimeIcon::appCandidates(
            QStringLiteral("My App.png"),
            QStringLiteral("myapp.desktop"));
        check(c.contains(QStringLiteral("My-App"))
                  && c.contains(QStringLiteral("my-app"))
                  && !c.contains(QStringLiteral("My App")),
              "app: extension stripped, spaces folded ("
                  + c.join(",") + ")");
    }
    check(startsWith(MimeIcon::appCandidates(
                         QStringLiteral(
                             "/usr/share/pixmaps/foo.svg"),
                         QStringLiteral("bar.desktop")),
                     QStringLiteral("foo")),
          "app: absolute path falls back to basename stem");
    {
        const QStringList c = MimeIcon::appCandidates(
            QString(), QStringLiteral("org.glassos.Files.desktop"));
        check(c.size() >= 3
                  && c[0] == QStringLiteral("org.glassos.Files")
                  && c[1] == QStringLiteral("org.glassos.files"),
              "app: no Icon key -> reverse-DNS stem, then lower ("
                  + c.join(",") + ")");
    }
    {
        const QStringList c = MimeIcon::appCandidates(
            QStringLiteral("weird!name"),
            QStringLiteral("x.desktop"));
        check(!c.contains(QStringLiteral("weird!name"))
                  && c.contains(QStringLiteral("x")),
              "app: non-icon-name characters dropped ("
                  + c.join(",") + ")");
    }
    // Provider id forms: junk still refused, including a
    // smuggled extra segment.
    {
        MimeIconProvider provider;
        QSize size;
        check(provider.requestPixmap(QStringLiteral("a/b/c"),
                                     &size, QSize(64, 64)).isNull()
                  && provider.requestPixmap(
                         QStringLiteral("Theme/bad name"),
                         &size, QSize(64, 64)).isNull()
                  && provider.requestPixmap(
                         QStringLiteral("Theme/"),
                         &size, QSize(64, 64)).isNull(),
              "provider refuses junk theme-segment ids");
    }
    // Theme switch mid-session, against two fixture themes
    // with the same icon name in different colours: the
    // theme-stamped URL re-renders from the new theme (the
    // segment is what defeats QML's pixmap cache), and an
    // uppercase reverse-DNS app name renders.
    {
        QTemporaryDir tmp;
        auto writeTheme = [&](const QString& theme,
                              const QColor& colour) {
            const QString dir = tmp.filePath(
                theme + QStringLiteral("/48x48/apps"));
            QDir().mkpath(dir);
            QFile index(tmp.filePath(
                theme + QStringLiteral("/index.theme")));
            if (!index.open(QIODevice::WriteOnly)) return;
            index.write(QStringLiteral(
                "[Icon Theme]\nName=%1\nDirectories=48x48/apps\n"
                "[48x48/apps]\nSize=48\nContext=Applications\n"
                "Type=Fixed\n").arg(theme).toUtf8());
            index.close();
            QImage img(48, 48, QImage::Format_ARGB32);
            img.fill(colour);
            img.save(dir + QStringLiteral("/myapp.png"));
            // batch433: planted so a ".." request would serve
            // it if the provider let path segments through.
            img.save(dir + QStringLiteral("/...png"));
            img.save(dir
                     + QStringLiteral("/org.glassos.Files.png"));
        };
        writeTheme(QStringLiteral("GlassTestA"), Qt::red);
        writeTheme(QStringLiteral("GlassTestB"), Qt::blue);
        QIcon::setThemeSearchPaths({tmp.path()});
        QIcon::setThemeName(QStringLiteral("GlassTestA"));
        MimeIconProvider provider;
        QSize size;
        const QPixmap a = provider.requestPixmap(
            QStringLiteral("GlassTestA/myapp"), &size,
            QSize(48, 48));
        check(!a.isNull()
                  && a.toImage().pixelColor(24, 24) == Qt::red
                  && QIcon::hasThemeIcon(
                         QStringLiteral("org.glassos.Files")),
              "provider renders fixture theme A artwork");
        const QPixmap upper = provider.requestPixmap(
            QStringLiteral("GlassTestA/org.glassos.Files"),
            &size, QSize(48, 48));
        check(!upper.isNull()
                  && upper.toImage().pixelColor(24, 24) == Qt::red,
              "provider renders uppercase reverse-DNS app icon");
        QIcon::setThemeName(QStringLiteral("GlassTestB"));
        const QPixmap b = provider.requestPixmap(
            QStringLiteral("GlassTestB/myapp"), &size,
            QSize(48, 48));
        check(!b.isNull()
                  && b.toImage().pixelColor(24, 24) == Qt::blue,
              "theme switch: same name renders new theme");
        // batch433: requested side is clamped (a scalable theme
        // icon otherwise renders side^2 toward OOM; the caller
        // asks 192), and path-segment / overlong names are not
        // icon names FilesModel issued -- serve nothing.
        const QPixmap huge = provider.requestPixmap(
            QStringLiteral("GlassTestB/myapp"), &size,
            QSize(4096, 4096));
        check(!huge.isNull() && huge.width() <= 512
                  && huge.height() <= 512,
              "provider clamps huge requested side");
        check(provider.requestPixmap(
                  QStringLiteral("GlassTestB/.."), &size,
                  QSize(48, 48)).isNull()
                  && provider.requestPixmap(
                         QStringLiteral("GlassTestB/."), &size,
                         QSize(48, 48)).isNull()
                  && provider.requestPixmap(
                         QStringLiteral("GlassTestB/")
                             + QString(300, QLatin1Char('a')),
                         &size, QSize(48, 48)).isNull(),
              "provider refuses dot/overlong names");
    }

    std::printf("%s (%d failure(s))\n",
                failures == 0 ? "ALL PASS" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
