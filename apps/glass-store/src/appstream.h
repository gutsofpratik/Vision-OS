#pragma once
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QHash>
#include <QList>

// AppStream metadata index (read-only, local files only — no network
// catalogue is fetched and nothing is invented when metadata is absent).
//
// Sources, in the order they are scanned:
//   * $GLASS_STORE_APPSTREAM_DIRS (colon-separated, QA/fixture override:
//     each entry may be a file or a directory scanned non-recursively)
//   * per-user + system metainfo/appdata dirs (XDG_DATA_HOME,
//     XDG_DATA_DIRS, /usr/share/metainfo, /usr/share/appdata,
//     Flatpak exports share/metainfo) — one <component> per file
//   * Flatpak appstream catalogs:
//     {~/.local/share,/var/lib}/flatpak/appstream/<remote>/<arch>/active/
//       appstream.xml[.gz]  (+ icons/ next to it)
//   * app-info caches (Arch appstream-data, appstream-glib):
//     {/var/cache,/usr/share}/app-info/{xmls,yaml}/*.{xml,yml}[.gz]
// XML catalogs/metainfo and DEP-11 YAML catalogs are both parsed.
// Gzip catalogs need zlib at build time (CMake defines
// GLASS_HAVE_ZLIB when found); without it they are counted and named
// in status() as skipped, never silently ignored.
class AppStreamIndex {
public:
    // Scan once (lazy). force=true rescans from disk.
    void load(bool force = false);
    bool loaded() const { return m_loaded; }
    int componentCount() const { return m_components.size(); }
    // Human, honest summary: counts, sources, parse errors, gaps.
    QString status() const;

    // Merge metadata into a pacman/Flatpak/AUR row (keys: name, appId,
    // version, remotes, description, source). Adds, when found:
    //   hasAppStream, appstreamId, packageName (original row name),
    //   name (AppStream display name), summary, longDescription,
    //   developer, license, homepage, categories, keywords,
    //   iconSource (file:// or https://, "" when unresolved),
    //   iconName (stock name, "" when none), screenshots
    //   [{url, thumbnail, caption, width, height}], screenshot (first
    //   url or ""), releaseVersion, metadataSource (file path),
    //   metadataOrigin (catalog origin / "metainfo").
    // When not found: hasAppStream=false and metadataNote explains
    // that only package data is shown. Existing row fields are never
    // overwritten with empty metadata.
    // Real catalogue rows for Discover: components with a name
    // and summary, catalogue (Flatpak remote) entries first,
    // then icon-bearing, then name order. Row keys match search
    // results (name/appId/version/remotes/description/source +
    // the enrich() metadata keys) so Get/install routing works
    // unchanged. Nothing is seeded: an empty index returns [].
    QVariantList catalogRows(int limit) const;
    QVariantMap enrich(const QVariantMap& row) const;
    QVariantList enrichAll(const QVariantList& rows) const;

    // True when the row's merged categories intersect `wanted`
    // (case-insensitive). Rows without metadata never match.
    static bool rowInCategories(const QVariantMap& row,
                                const QStringList& wanted);

private:
    struct Icon { QString type, name; int width = 0, height = 0; };
    struct Shot { QString url, thumbnail, caption; int width = 0, height = 0; };
    struct Component {
        QString id, type, name, summary, description, developer, license;
        QString homepage, pkgname, desktopId, bundleId, releaseVersion;
        QString sourceFile, origin; // origin: catalog origin or "metainfo"
        bool fromCatalog = false;
        QStringList categories, keywords, binaries;
        QList<Icon> icons;
        QList<Shot> screenshots;
        QString iconSource; // resolved at load: file:// / https:// / ""
        QString iconName;   // stock icon name when declared
    };
    void scanDir(const QString& dir, const QString& kind);
    void scanFile(const QString& path, const QString& kind);
    void parseXml(const QByteArray& raw, const QString& path, const QString& kind);
    void parseYaml(const QByteArray& raw, const QString& path, const QString& kind);
    void addComponent(Component c);
    void resolveIcon(Component& c) const;
    QList<int> candidatesFor(const QVariantMap& row) const;

    QList<Component> m_components;
    // lowercased lookup key (id / id without .desktop / pkgname /
    // binary / desktop-id) -> component indexes
    QHash<QString, QList<int>> m_byKey;
    QStringList m_iconDirs;
    bool m_loaded = false;
    int m_filesScanned = 0, m_catalogs = 0, m_metainfoFiles = 0;
    int m_parseErrors = 0, m_skippedGzip = 0, m_skippedType = 0;
    QStringList m_errorSamples; // first few, for status()
};
