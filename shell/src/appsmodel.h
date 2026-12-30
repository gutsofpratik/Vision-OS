#pragma once
#include <QAbstractListModel>
#include <QtQml/qqmlregistration.h>
#include <QFileSystemWatcher>
#include <QHash>
#include <QSet>
#include <QVector>
#include <QVariantList>
#include <QTimer>
#include <QSettings>
#include <memory>
#include <mutex>
// Integer file stamp (size/mtime/birth), compared field-wise
// instead of building a stamp QString per dock() call.
struct DockFileStamp { qint64 size=-1, mtime=-1, birth=-1;
    bool operator==(const DockFileStamp&) const = default; };
struct AppEntry { QString name, exec, icon, comment, keywords, categories;
                  QString bin; // exec basename, resolved at scan
                  QString desktopPath; qint64 addedMs = 0;
                  bool terminal=false; };
// Scans XDG .desktop files; real installed apps only, nothing seeded.
// Icon names are resolved to real files (hicolor/pixmaps/Flatpak exports)
// at scan time so QML Image elements get a loadable path or "" (letter tile).
class AppsModel : public QAbstractListModel {
    Q_OBJECT
    QML_NAMED_ELEMENT(Apps)
    QML_SINGLETON
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    // True while the async .desktop/icon scan runs on its
    // worker thread (startup + reload). Dock/Search populate
    // on countChanged when it lands; nothing blocks on it.
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QVariantList dock READ dock NOTIFY countChanged)
    // Freedesktop Trash (~/.local/share/Trash): real on-disk state so the
    // Dock can show empty/full and offer Empty Trash. trashCount counts
    // entries in Trash/files (the items a file manager would list).
    Q_PROPERTY(int trashCount READ trashCount NOTIFY trashChanged)
    Q_PROPERTY(bool trashEmpty READ trashEmpty NOTIFY trashChanged)
    Q_PROPERTY(QString trashPath READ trashPath CONSTANT)
public:
    enum Roles { NameRole=Qt::UserRole+1, ExecRole, IconRole, CommentRole, TerminalRole,
                 KeywordsRole, CategoriesRole };
    explicit AppsModel(QObject* parent=nullptr);
    ~AppsModel() override;
    bool loading() const { return m_initialScanScheduled || m_scanInFlight; }
    int trashCount() const { return m_trashCount; }
    bool trashEmpty() const { return m_trashCount <= 0; }
    QString trashPath() const;
    int rowCount(const QModelIndex& = {}) const override { return m_apps.size(); }
    QVariant data(const QModelIndex& i, int role) const override;
    QHash<int,QByteArray> roleNames() const override;
    Q_INVOKABLE void reload();
    // Launcher-open path: stats the .desktop files
    // (name+size+mtime fingerprint) and only rescans when one
    // was installed/removed/edited since the last scan. The
    // rescan itself is async (worker thread); results land
    // via countChanged. Explicit "reload-apps" actions call
    // reload() directly, also async.
    Q_INVOKABLE bool reloadIfChanged();
    // Freedesktop icon name (or absolute path) -> loadable file,
    // "" when unresolved. Notification app_icon is a NAME, not a
    // path; QML must resolve it here instead of showing a bell.
    Q_INVOKABLE QString resolveIconName(const QString& icon) { return resolveIcon(icon); }
    // Re-check running dots / recents. Emits only when the Dock
    // list actually changed, so the 3 s timer no longer rebuilds
    // QML delegates (and re-reads prefs) on every tick.
    Q_INVOKABLE void refreshRunning();
    QVariantList dock() const;
    // Snapshot for search/launcher JS: [{index,name,exec,icon,comment,keywords,categories,terminal}]
    Q_INVOKABLE QVariantList entries() const;
    // Bounded filename search under the user's document folders (f: grammar).
    // Returns [{name,path,detail,isDir}]; empty query or no matches -> [].
    Q_INVOKABLE QVariantList searchFiles(const QString& query, int limit=8) const;
    Q_INVOKABLE bool openPath(const QString& path) const;
    // Settings > Search > Web suggestions: open a web search for
    // the term in the default browser. Nothing is sent anywhere
    // until the user chooses that Search row.
    Q_INVOKABLE bool openWebSearch(const QString& term) const;
    Q_INVOKABLE bool launch(int row);
    Q_INVOKABLE bool launchExec(const QString& exec, bool terminal=false);
    // Dock stacks: open the real location in Files (trash:// for Trash,
    // the Downloads folder path for Downloads), never bare Files home.
    // Falls back to the system handler for trash:/// only when the
    // glass-files binary cannot be started at all.
    // Dock drag-reorder (macOS/DomiLuebben dock grammar, personal
    // build): persist pinned exec order; dock() honours it.
    Q_INVOKABLE bool setDockOrder(const QStringList& execs);
    // Dock context menu (mac grammar, real backends only):
    // quitApp SIGTERMs this user's processes whose /proc exe
    // canonical path is the app's resolved program (batch33:
    // never basename-only, generic interpreters/wrappers and
    // the shell/its ancestors refuse, pidfd pins the process
    // against PID reuse, never SIGKILL -- the app may
    // prompt/save); false when nothing was signalled. setDockPinned persists Keep /
    // Remove in Dock (dock/keptExecs + dock/removedExecs;
    // Files is fixed like Finder). showInFiles opens the
    // folder holding the app's .desktop file in Files.
    Q_INVOKABLE bool quitApp(const QString& exec);
    // Fresh (uncached) running check for the Dock context
    // menu: the 15 s dot timer must never decide whether
    // Quit/Hide exist -- right-clicking a just-opened app
    // showed only Open/Keep/Show (Pratik Dec 23).
    Q_INVOKABLE bool isRunningApp(const QString& exec);
    // Hide / raise every window of an app via a one-shot
    // KWin script matched by PID (integers only in the
    // generated script; identity = canonical exe path,
    // generic interpreters refuse like quitApp).
    Q_INVOKABLE bool hideApp(const QString& exec);
    Q_INVOKABLE bool raiseApp(const QString& exec);
    Q_INVOKABLE QVariantList pidsForApp(const QString& exec);
    Q_INVOKABLE bool setDockPinned(const QString& exec, bool keep);
    Q_INVOKABLE bool showInFiles(const QString& exec) const;
    // Dock Options > Open at Login (batch1017 F9): same
    // ~/.config/autostart/<desktopId>.desktop file Settings
    // > Startup lists; Hidden/X-GNOME-Autostart-enabled
    // honoured both ways, verified by re-read.
    Q_INVOKABLE bool opensAtLogin(const QString& exec) const;
    Q_INVOKABLE bool setOpensAtLogin(const QString& exec, bool on);
    // Downloads stack popover: newest items [{name,path,isDir}].
    Q_INVOKABLE QVariantList downloadsItems(int limit=12) const;
    Q_INVOKABLE bool openTrash() const;
    Q_INVOKABLE bool openDownloads() const;
    Q_INVOKABLE void refreshTrash();
    // Permanently delete everything in Trash/files + Trash/info.
    // Only ever touches those two directories; symlinks are unlinked,
    // never followed. Returns false if anything could not be removed.
    Q_INVOKABLE bool emptyTrash();
    // Vision menu > Recent Items: [{name,exec}] newest first,
    // resolved against installed apps (stale execs dropped).
    Q_INVOKABLE QVariantList recentApps() const;
    // Desktop-icon context menu: freedesktop trash via Qt
    // (recoverable), never a permanent delete.
    Q_INVOKABLE bool moveToTrash(const QString& path) const;
    // Stage strip Downloads drop (batch732 F6): move into
    // ~/Downloads under a unique name, never overwrite.
    Q_INVOKABLE bool moveToDownloads(const QString& path) const;
    // Desktop context menu > New Folder (security batch67):
    // native QDir::mkdir, never a spawned bare "mkdir" -- a
    // ~/.local/bin PATH shadow must not run (with the full
    // inherited env) for a shell-chosen coreutil. False when
    // the path is empty, already exists, or cannot be created.
    Q_INVOKABLE bool makeFolder(const QString& path) const;
signals:
    void desktopShortcut(const QString& id);
    void countChanged();
    void loadingChanged();
    void trashChanged();
private:
    QString resolveIcon(const QString& icon);
    QString trashFilesDir() const;
    QString trashInfoDir() const;
    bool launchProgram(const QString& program, const QStringList& args) const;
    // Settings > Desktop & Dock > Show suggested and recent apps:
    // execs this shell launched, newest first, shell-local store.
    void recordRecent(const QString& exec);
    // Canonical app identity: the same app arrives as
    // "/usr/bin/glass-settings" (.desktop), "glass-settings"
    // (menu bar) and "glass-settings --pane=X" (deep link).
    // Comparing raw exec strings made a pinned app launched
    // bare reappear as a duplicate "recent" with Keep in
    // Dock and no Quit (Pratik Dec 23). Resolve every form
    // to the scanned app index / its canonical exec.
    int appIndexForExec(const QString& exec) const;
    QString canonicalExec(const QString& exec) const;
    QList<long> appPids(const QString& exec) const;
    bool kwinWindowVerb(const QString& exec, bool hide);
    struct FileIndexEntry {
        QString name;
        QString nameLower;
        QString path;
        QString detail;
        bool isDir = false;
    };
    QVector<AppEntry> m_apps;
    // Persistent settings + deferred sync: recordRecent used to
    // QSettings::sync() (fsync-class write) on the click path,
    // stalling the shell GUI thread right as the app spawned.
    QSettings* m_settings = nullptr;
    QTimer* m_recentSyncTimer = nullptr;
    // Bounded filename index for Search: the same depth/entry
    // caps and traversal order as the old per-keystroke walk,
    // rebuilt at most every 15 s for a given root set. Typing
    // filters memory instead of re-walking up to 8,000 entries.
    mutable QFileSystemWatcher m_indexWatcher;
    mutable QVector<FileIndexEntry> m_fileIndex;
    mutable QString m_fileIndexRoots;
    mutable qint64 m_fileIndexBuiltMs = 0;
    QHash<QString,int> m_byExec;      // exec -> m_apps index
    QVector<int> m_pinnedIndices;     // resolved once per scan
    mutable QVariantList m_dockCache;
    mutable bool m_dockDirty = true;
    mutable DockFileStamp m_dockPrefStamp;
    mutable bool m_dockShowRecent = true;
    mutable DockFileStamp m_dockRecentStamp;
    mutable QString m_dockSettingsFile;
    mutable QStringList m_dockRecentExecs;
    mutable QStringList m_dockOrderExecs;
    mutable QStringList m_dockKeptExecs;
    mutable QStringList m_dockRemovedExecs;
    mutable QStringList m_dockPicksKey;
    mutable QSet<QString> m_dockRunning;
    mutable QVariantList m_entriesCache;
    mutable QString m_entriesSort;
    // Pref stamp as a (size, mtime) pair: entries() runs on
    // every Launcher/Search open and building a stamp QString
    // (three number conversions + concats) per call was waste.
    mutable qint64 m_entriesStampSize = -1;
    mutable qint64 m_entriesStampMs = -1;
    // searchFiles roots: standard locations are static, the
    // encrypted-volumes pref + /proc/mounts change rarely.
    // Rebuilding the root list (7 writableLocation calls, a
    // pref read, and -- pref on -- a full mounts parse) on
    // every Search keystroke was the file search's fixed cost.
    mutable QStringList m_searchRoots;
    mutable QString m_searchRootsJoined;
    mutable qint64 m_searchCfgSize = -1, m_searchCfgMs = -1;
    mutable qint64 m_searchMntSize = -1, m_searchMntMs = -1;
    mutable QString m_searchMountsPath;
    // Incremental narrowing: typing extends the query, so the
    // previous match set (all matches, not just the shown
    // limit) is the candidate pool for the next keystroke
    // instead of rescanning the whole 8,000-entry index.
    mutable QString m_fileSearchQuery;
    mutable QVector<int> m_fileSearchMatches;
    mutable QString m_fileSearchRoots;
    mutable qint64 m_fileSearchIndexMs = -1;
    QString m_appsFingerprint;
    int m_trashCount = 0;
    QFileSystemWatcher m_trashWatcher;
    QHash<QString,QString> m_iconCache;
    // One-pass icon index (name -> winning path, same size-major
    // priority as the old per-icon stat walk): resolving hundreds
    // of names at shell start was up to ~3,600 QFile::exists per
    // miss/deep hit, synchronous before first frame. Built lazily
    // on first named lookup, dropped on reload() with the cache.
    QHash<QString,QString> m_iconIndex;
    bool m_iconIndexBuilt = false;
    // Async scan state (Dec 20 23:20 lane A): scanApps runs
    // on a worker thread; applyScan lands it on the GUI
    // thread. One in flight, one queued follow-up max.
    struct ScanResult {
        QVector<AppEntry> apps;
        QHash<QString,QString> iconIndex;
        QHash<QString,QString> iconCache;
        QVector<int> pinnedIndices;
        QString fingerprint;
        bool unchanged = false;
    };
    // Security batch35: detached scan thread must never call
    // QMetaObject::invokeMethod on a destroyed AppsModel
    // (logout/teardown during the startup scan = UAF; Qt only
    // drops a queued call when invokeMethod itself ran on a
    // live context). The gate outlives both sides: worker
    // holds the mutex across invokeMethod, destructor flips
    // alive under the same mutex first.
    struct ScanGate { std::mutex mutex; bool alive = true; };
    std::shared_ptr<ScanGate> m_scanGate
        = std::make_shared<ScanGate>();
    bool m_initialScanScheduled = true;
    bool m_scanInFlight = false;
    bool m_scanPending = false;
    bool m_scanPendingForce = false;
    void startScan(bool force);
    void applyScan(const std::shared_ptr<ScanResult>& result);
    static std::shared_ptr<ScanResult> scanApps(
        bool force, const QString& knownFingerprint);
};
