// Icon-theme mimetype artwork harness: candidate-name rules
// (pure), resolve() against an available set, and — where the
// environment actually has an icon theme — the image provider
// rendering a real theme pixmap. Run via
// tests/run-mimeicon-test.sh (offscreen platform).
#include "mimeicon.h"
#include "mimeiconprovider.h"
#include <QDir>
#include <QGuiApplication>
#include <QIcon>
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

    std::printf("%s (%d failure(s))\n",
                failures == 0 ? "ALL PASS" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
