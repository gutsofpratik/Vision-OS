// Discover source honesty: catalogRows must never fabricate an
// install source/remote. Flatpak only from a real configured
// remote's catalog, Arch only from a real pkgname (bare name,
// no invented repo), otherwise source "" + installable=false.
// Remote https icons are kept on Discover rows (grammar guard).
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
    // Security batch666: fixture override needs the harness opt-in.
    qputenv("GLASS_STORE_TEST_HARNESS", "1");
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
        " <categories><category>Graphics</category></categories>\n"
        " <keywords><keyword>drawing</keyword></keywords>\n"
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

    // batch611: catalog-supplied image URLs reach QML Image
    // verbatim. Hostile entries aim the Store at loopback/LAN/
    // link-local hosts, plain http, credentialed URLs and
    // arbitrary local files (thumbnail had no scheme check at
    // all); legit public https + catalog-local shots must stay.
    writeFile(overrideDir + QStringLiteral("/local-shot.png"), "png");
    writeFile(overrideDir + QStringLiteral("/hostile.xml"),
        "<?xml version=\"1.0\"?>\n"
        "<components version=\"0.8\" origin=\"hostile\">\n"
        " <component type=\"desktop-application\">\n"
        "  <id>org.example.Hostile</id><name>Hostile</name>\n"
        "  <summary>Hostile catalog app</summary>\n"
        "  <icon type=\"remote\">https://127.0.0.1:8443/i.png</icon>\n"
        "  <screenshots>\n"
        "   <screenshot><image type=\"source\">"
        "http://169.254.169.254/latest/meta-data/</image>"
        "<image type=\"thumbnail\">file:///etc/passwd</image>"
        "</screenshot>\n"
        "   <screenshot><image type=\"source\">"
        "https://[::1]/shot.png</image>"
        "<image type=\"thumbnail\">https://2130706433/t.png</image>"
        "</screenshot>\n"
        "   <screenshot><image type=\"source\">"
        "https://user:pass@cdn.example/shot.png</image>"
        "<image type=\"thumbnail\">https://router.local/t.png</image>"
        "</screenshot>\n"
        "   <screenshot><image type=\"source\">"
        "https://192.168.1.1/shot.png</image>"
        "<image type=\"thumbnail\">/etc/passwd</image>"
        "</screenshot>\n"
        "  </screenshots>\n"
        " </component>\n"
        " <component type=\"desktop-application\">\n"
        "  <id>org.example.Legit</id><name>Legit</name>\n"
        "  <summary>Legit catalog app</summary>\n"
        "  <icon type=\"remote\">"
        "https://dl.flathub.org/icon.png</icon>\n"
        "  <screenshots>\n"
        "   <screenshot><image type=\"source\">"
        "https://dl.flathub.org/shot.png</image>"
        "<image type=\"thumbnail\">"
        "https://dl.flathub.org/thumb.png</image></screenshot>\n"
        "   <screenshot><image type=\"source\">local-shot.png</image>"
        "</screenshot>\n"
        "  </screenshots>\n"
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
    check(flat.value(QStringLiteral("iconSource")).toString()
              == QStringLiteral("https://icons.example/flat.png"),
          "remote https icon kept on Discover row");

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

    // Full category load (Dec 26): catalogRows with categories
    // returns every matching component, keywords included for
    // the detail-page tags; non-matching rows are excluded.
    const QVariantList graphics = index.catalogRows(
        0, {QStringLiteral("Graphics")});
    check(graphics.size() == 1
              && rowFor(graphics, QStringLiteral("org.example.Archy"))
                     .value(QStringLiteral("keywords")).toStringList()
                     .contains(QStringLiteral("drawing")),
          "category catalogue load is full and carries keywords");
    check(index.catalogRows(0, {QStringLiteral("Game")}).isEmpty(),
          "category with no components is empty, not padded");

    for (const QVariant& v : rows) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("source")).toString()
                == QStringLiteral("Flatpak"))
            check(!m.value(QStringLiteral("remotes")).toString().isEmpty(),
                  "no Flatpak row without a real remote");
    }
    // batch611 image-URL intake, via enrich() (detail/install
    // rows) and catalogRows() (Discover).
    const QVariantMap hostile = index.enrich(QVariantMap{
        {QStringLiteral("appId"), QStringLiteral("org.example.Hostile")},
        {QStringLiteral("name"), QStringLiteral("Hostile")}});
    check(hostile.value(QStringLiteral("iconSource")).toString().isEmpty(),
          "batch611 loopback remote icon refused");
    check(hostile.value(QStringLiteral("screenshots")).toList().isEmpty()
              && hostile.value(QStringLiteral("screenshot"))
                     .toString().isEmpty(),
          "batch611 hostile screenshots/thumbnails all refused");
    const QVariantMap legit = index.enrich(QVariantMap{
        {QStringLiteral("appId"), QStringLiteral("org.example.Legit")},
        {QStringLiteral("name"), QStringLiteral("Legit")}});
    check(legit.value(QStringLiteral("iconSource")).toString()
              == QStringLiteral("https://dl.flathub.org/icon.png"),
          "batch611 public https icon kept on detail row");
    const QVariantList legitShots =
        legit.value(QStringLiteral("screenshots")).toList();
    check(legitShots.size() == 2
              && legitShots.at(0).toMap()
                         .value(QStringLiteral("url")).toString()
                     == QStringLiteral("https://dl.flathub.org/shot.png")
              && legitShots.at(0).toMap()
                         .value(QStringLiteral("thumbnail")).toString()
                     == QStringLiteral("https://dl.flathub.org/thumb.png")
              && legitShots.at(1).toMap()
                     .value(QStringLiteral("url")).toString()
                     .startsWith(QStringLiteral("file://"))
              && legitShots.at(1).toMap()
                     .value(QStringLiteral("url")).toString()
                     .endsWith(QStringLiteral("/local-shot.png")),
          "batch611 public https + catalog-local screenshots kept");
    const QVariantMap hostileRow =
        rowFor(rows, QStringLiteral("org.example.Hostile"));
    check(hostileRow.value(QStringLiteral("iconSource"))
                  .toString().isEmpty()
              && hostileRow.value(QStringLiteral("screenshots"))
                     .toList().isEmpty()
              && hostileRow.value(QStringLiteral("screenshot"))
                     .toString().isEmpty(),
          "batch611 Discover row carries no hostile image URL");
    const QVariantMap legitRow =
        rowFor(rows, QStringLiteral("org.example.Legit"));
    check(legitRow.value(QStringLiteral("iconSource"))
              .toString().isEmpty(),
          "batch611 remote icon withheld from Discover row");

    std::printf(failures ? "%d FAILURES\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
