// Discover source honesty: catalogRows must never fabricate an
// install source/remote. Flatpak only from a real configured
// remote's catalog, Arch only from a real pkgname (bare name,
// no invented repo), otherwise source "" + installable=false.
// Remote https icons are withheld from Discover rows.
#include "../src/appstream.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}
static bool writeFile(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}
static QVariantMap rowFor(const QVariantList& rows, const QString& appstreamId) {
    for (const QVariant& v : rows) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("appstreamId")).toString() == appstreamId)
            return m;
    }
    return {};
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 2;
    const QString home = tmp.path() + QStringLiteral("/home");
    const QString data = tmp.path() + QStringLiteral("/data");
    const QString overrideDir = tmp.path() + QStringLiteral("/override");
    qputenv("HOME", home.toUtf8());
    qputenv("XDG_DATA_HOME", data.toUtf8());
    qputenv("XDG_DATA_DIRS", (tmp.path() + QStringLiteral("/xdg")).toUtf8());
    qputenv("GLASS_STORE_APPSTREAM_DIRS", overrideDir.toUtf8());

    // Real Flatpak catalog under a configured remote dir whose
    // name differs from the catalog origin string: the remote
    // dir name is the only honest install source.
    writeFile(home + QStringLiteral("/.local/share/flatpak/appstream/"
                                   "myremote/x86_64/active/appstream.xml"),
        "<?xml version=\"1.0\"?>\n"
        "<components version=\"0.8\" origin=\"not-a-remote\">\n"
        " <component type=\"desktop-application\">\n"
        "  <id>org.example.Flat</id><name>Flat App</name>\n"
        "  <summary>From a real remote</summary>\n"
        "  <icon type=\"remote\">https://icons.example/flat.png</icon>\n"
        " </component>\n"
        " <component type=\"desktop-application\">\n"
        "  <id>org.example.Dupe</id><name>Dupe App</name>\n"
        "  <summary>Also in metainfo</summary>\n"
        " </component>\n"
        "</components>\n");
    // Installed-app metainfo: one with a distro pkgname (Arch),
    // one without any package source (unknown), one dupe of the
    // Flatpak catalog entry (catalog row must win).
    writeFile(data + QStringLiteral("/metainfo/arch.metainfo.xml"),
        "<?xml version=\"1.0\"?>\n"
        "<component type=\"desktop-application\">\n"
        " <id>org.example.Archy</id><name>Archy</name>\n"
        " <summary>Arch package app</summary>\n"
        " <pkgname>archy-pkg</pkgname>\n"
        "</component>\n");
    writeFile(data + QStringLiteral("/metainfo/unknown.metainfo.xml"),
        "<?xml version=\"1.0\"?>\n"
        "<component type=\"desktop-application\">\n"
        " <id>org.example.Mystery</id><name>Mystery</name>\n"
        " <summary>No package source</summary>\n"
        "</component>\n");
    writeFile(data + QStringLiteral("/metainfo/dupe.metainfo.xml"),
        "<?xml version=\"1.0\"?>\n"
        "<component type=\"desktop-application\">\n"
        " <id>org.example.Dupe</id><name>Dupe App</name>\n"
        " <summary>Metainfo copy</summary>\n"
        "</component>\n");
    // Override/fixture catalog claiming a flathub origin with a
    // pkgname: no configured remote behind it, so Arch by
    // pkgname — never Flatpak/flathub.
    writeFile(overrideDir + QStringLiteral("/catalog.xml"),
        "<?xml version=\"1.0\"?>\n"
        "<components version=\"0.8\" origin=\"flathub\">\n"
        " <component type=\"desktop-application\">\n"
        "  <id>org.example.Fixture</id><name>Fixture</name>\n"
        "  <summary>Fixture catalog app</summary>\n"
        "  <pkgname>fixture-pkg</pkgname>\n"
        " </component>\n"
        "</components>\n");

    AppStreamIndex index;
    index.load();
    const QVariantList rows = index.catalogRows(0);

    const QVariantMap flat = rowFor(rows, QStringLiteral("org.example.Flat"));
    check(flat.value(QStringLiteral("source")).toString()
              == QStringLiteral("Flatpak"),
          "real remote catalog row is Flatpak");
    check(flat.value(QStringLiteral("remotes")).toString()
              == QStringLiteral("myremote"),
          "remote is the configured dir name, not catalog origin");
    check(flat.value(QStringLiteral("installable")).toBool(),
          "real remote row installable");
    check(flat.value(QStringLiteral("iconSource")).toString().isEmpty(),
          "remote https icon withheld from Discover row");

    const QVariantMap arch = rowFor(rows, QStringLiteral("org.example.Archy"));
    check(arch.value(QStringLiteral("source")).toString()
              == QStringLiteral("Arch"),
          "metainfo pkgname row is Arch");
    check(arch.value(QStringLiteral("appId")).toString()
              == QStringLiteral("archy-pkg"),
          "Arch row installs by real package name");
    check(arch.value(QStringLiteral("remotes")).toString().isEmpty(),
          "Arch row invents no repo/remote");
    check(arch.value(QStringLiteral("installable")).toBool(),
          "Arch row installable");
    // Complete row shape: QML LaneBadge binds score (int) and the
    // detail page binds installed -- missing keys logged
    // "Unable to assign [undefined] to int" on every Discover row.
    check(arch.contains(QStringLiteral("score"))
              && arch.value(QStringLiteral("score")).toInt() == -1
              && arch.contains(QStringLiteral("installed")),
          "catalogue row carries score + installed");

    const QVariantMap mystery =
        rowFor(rows, QStringLiteral("org.example.Mystery"));
    check(mystery.value(QStringLiteral("source")).toString().isEmpty(),
          "metainfo without pkgname has no source (not Flatpak)");
    check(mystery.value(QStringLiteral("remotes")).toString().isEmpty(),
          "unknown row has no remote (not flathub)");
    check(!mystery.value(QStringLiteral("installable")).toBool(),
          "unknown row not installable");

    const QVariantMap fixture =
        rowFor(rows, QStringLiteral("org.example.Fixture"));
    check(fixture.value(QStringLiteral("source")).toString()
              == QStringLiteral("Arch")
          && fixture.value(QStringLiteral("appId")).toString()
              == QStringLiteral("fixture-pkg")
          && fixture.value(QStringLiteral("remotes")).toString().isEmpty(),
          "fixture catalog origin flathub never becomes a remote");

    const QVariantMap dupe = rowFor(rows, QStringLiteral("org.example.Dupe"));
    check(dupe.value(QStringLiteral("source")).toString()
              == QStringLiteral("Flatpak")
          && dupe.value(QStringLiteral("remotes")).toString()
              == QStringLiteral("myremote"),
          "installable catalog row wins over metainfo dupe");

    for (const QVariant& v : rows) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("source")).toString()
                == QStringLiteral("Flatpak"))
            check(!m.value(QStringLiteral("remotes")).toString().isEmpty(),
                  "no Flatpak row without a real remote");
    }
    std::printf(failures ? "%d FAILURES\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
