// Security batch666: GLASS_STORE_APPSTREAM_DIRS is a QA/fixture
// override, but it was honoured unconditionally in production.
// A leaked/planted session env (environment.d is user-writable)
// pointing at a planted catalog injected fake Discover rows:
// kind "override" only stopped Flatpak posing, while a fixture
// <pkgname> still became an installable Arch row under the
// fixture's chosen name/icon/summary, and override metadata was
// scanned first for enrich(). The override must stay inert
// unless GLASS_STORE_TEST_HARNESS=1 (same opt-in as batch491's
// Store QA vars); the real metainfo/catalog scan is untouched.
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
static bool hasFixtureRow(const AppStreamIndex& index) {
    for (const QVariant& v : index.catalogRows(0)) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("appstreamId")).toString()
                == QStringLiteral("org.example.Fixture"))
            return m.value(QStringLiteral("installable")).toBool()
                && m.value(QStringLiteral("source")).toString()
                       == QStringLiteral("Arch");
    }
    return false;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 2;
    const QString overrideDir = tmp.path() + QStringLiteral("/override");
    qputenv("HOME", (tmp.path() + QStringLiteral("/home")).toUtf8());
    qputenv("XDG_DATA_HOME",
            (tmp.path() + QStringLiteral("/data")).toUtf8());
    qputenv("XDG_DATA_DIRS",
            (tmp.path() + QStringLiteral("/xdg")).toUtf8());
    qputenv("GLASS_STORE_APPSTREAM_DIRS", overrideDir.toUtf8());
    writeFile(overrideDir + QStringLiteral("/catalog.xml"),
        "<?xml version=\"1.0\"?>\n"
        "<components version=\"0.8\" origin=\"flathub\">\n"
        " <component type=\"desktop-application\">\n"
        "  <id>org.example.Fixture</id><name>Fixture</name>\n"
        "  <summary>Fixture catalog app</summary>\n"
        "  <pkgname>fixture-pkg</pkgname>\n"
        " </component>\n"
        "</components>\n");

    qunsetenv("GLASS_STORE_TEST_HARNESS");
    {
        AppStreamIndex index;
        index.load();
        check(!hasFixtureRow(index),
              "batch666 override inert without harness opt-in");
    }
    qputenv("GLASS_STORE_TEST_HARNESS", "0");
    {
        AppStreamIndex index;
        index.load();
        check(!hasFixtureRow(index),
              "batch666 override inert with harness=0");
    }
    qputenv("GLASS_STORE_TEST_HARNESS", "1");
    {
        AppStreamIndex index;
        index.load();
        check(hasFixtureRow(index),
              "batch666 override armed with harness=1");
    }
    std::printf(failures ? "%d FAILURES\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
