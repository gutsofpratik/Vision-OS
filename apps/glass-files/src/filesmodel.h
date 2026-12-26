#pragma once
#include <QAbstractListModel>
#include <QtQml/qqmlregistration.h>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QStringList>
#include <QVariantList>
#include "archivebrowse.h"
#include "contextmenu.h"
#include "contentsniff.h"
#include "openwith.h"
// Real directory listing (nothing seeded): folders first then name.
// Views: list / columns (Miller) / gallery, persisted. Tags are real
// and travel with the file: stored in the `user.glass.tags` extended
// attribute (comma-joined), with a QSettings index of tagged paths so
// the sidebar can list/filter tags without scanning the whole disk;
// "Find Tags on This Computer" (src/tagscan.*) walks home + mounted
// volumes on demand to discover tagged items the index never saw.
// The xattr is the source of truth; the index is verified against it
// and pruned. Filesystems without user xattrs surface the exact OS
// error instead of pretending the tag saved.
class FilesModel : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QString path READ path NOTIFY pathChanged)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY pathChanged)
    Q_PROPERTY(QString viewMode READ viewMode WRITE setViewMode NOTIFY viewModeChanged)
    Q_PROPERTY(QString tagFilter READ tagFilter NOTIFY pathChanged)
    Q_PROPERTY(QStringList allTags READ allTags NOTIFY tagsChanged)
    // Disk-wide tag discovery (src/tagscan.*): true while the
    // background walk runs. One scan at a time across all panes.
    Q_PROPERTY(bool tagScanRunning READ tagScanRunning
               NOTIFY tagScanRunningChanged)
    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY pathChanged)
    Q_PROPERTY(bool canGoForward READ canGoForward NOTIFY pathChanged)
    // batch642 F4/F6: history for long-press menu + destination
    // naming, nearest first [{label,id}]; capped (trimHistory).
    Q_PROPERTY(QVariantList backHistory READ backHistory NOTIFY pathChanged)
    Q_PROPERTY(QVariantList forwardHistory READ forwardHistory NOTIFY pathChanged)
    Q_PROPERTY(QString backDestination READ backDestination NOTIFY pathChanged)
    Q_PROPERTY(QString forwardDestination READ forwardDestination NOTIFY pathChanged)
    Q_PROPERTY(QString sortKey READ sortKey WRITE setSortKey NOTIFY sortChanged)
    Q_PROPERTY(bool sortAscending READ sortAscending WRITE setSortAscending NOTIFY sortChanged)
    // Finder Group by (src/grouping.*): "none" (default) / "name" /
    // "kind" / "modified" / "added" (birth time) / "size" / "tags",
    // persisted. Entries order by
    // group first, then the active sort within the group; the
    // groupLabel role feeds the views' section headers ("" when
    // ungrouped, so no header draws).
    Q_PROPERTY(QString groupBy READ groupBy WRITE setGroupBy NOTIFY groupChanged)
    Q_PROPERTY(bool showHidden READ showHidden WRITE setShowHidden NOTIFY showHiddenChanged)
    Q_PROPERTY(bool searchRecursive READ searchRecursive WRITE setSearchRecursive NOTIFY filterChanged)
    Q_PROPERTY(QString specialMode READ specialMode NOTIFY pathChanged) // "", "recents", "saved"
    Q_PROPERTY(bool clipboardHasFiles READ clipboardHasFiles NOTIFY clipboardChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoChanged)
    Q_PROPERTY(QString undoLabel READ undoLabel NOTIFY undoChanged)
    Q_PROPERTY(bool inTrash READ inTrash NOTIFY pathChanged)
    Q_PROPERTY(bool dualPane READ dualPane WRITE setDualPane NOTIFY dualPaneChanged)
    // Saved searches (smart folders): named criteria in QSettings,
    // evaluated live on open (src/savedsearch.*). savedSearches is
    // the sidebar list (maps incl. a human summary);
    // activeSavedSearch is the open one's name ("" = none, and
    // specialMode is then "saved"); savedSearchTruncated says the
    // walk hit its result/scan cap, so the count is a floor.
    Q_PROPERTY(QVariantList savedSearches READ savedSearches NOTIFY savedSearchesChanged)
    Q_PROPERTY(QString activeSavedSearch READ activeSavedSearch NOTIFY pathChanged)
    Q_PROPERTY(bool savedSearchTruncated READ savedSearchTruncated NOTIFY pathChanged)
    Q_PROPERTY(bool searchTruncated READ searchTruncated NOTIFY pathChanged)
    // Archives browse as read-only folders (src/archivebrowse.*):
    // double-clicking a .zip/.tar walks inside it, breadcrumbs
    // show the archive name then the inner folders, Back/Up walk
    // back out. path() is then the synthetic location
    // "<archive>/<inner folder>", which navigate()/history/tabs
    // all understand. archiveTruncated: the entry cap stopped
    // the listing, so the count is a floor.
    Q_PROPERTY(bool inArchive READ inArchive NOTIFY pathChanged)
    Q_PROPERTY(QString archiveName READ archiveName NOTIFY pathChanged)
    Q_PROPERTY(bool archiveTruncated READ archiveTruncated NOTIFY pathChanged)
public:
    enum Roles { NameRole = Qt::UserRole + 1, PathRole, IsDirRole, SizeRole,
                 ModifiedRole, SuffixRole, IsImageRole, TagsRole, KindRole, SizeBytesRole,
                 GroupRole, GroupStartRole, IconUrlRole, DisplayNameRole, AddedRole };
    explicit FilesModel(QObject* parent = nullptr);
    ~FilesModel() override;
    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    QString path() const {
        if (!inArchive()) return m_dir.absolutePath();
        return m_archiveInner.isEmpty()
            ? m_archivePath
            : m_archivePath + QLatin1Char('/') + m_archiveInner;
    }
    bool inArchive() const { return !m_archivePath.isEmpty(); }
    QString archiveName() const {
        return inArchive() ? QFileInfo(m_archivePath).fileName()
                           : QString();
    }
    bool archiveTruncated() const {
        return inArchive() && m_archiveTruncated;
    }
    QString filter() const { return m_filter; }
    void setFilter(const QString& f);
    QString viewMode() const { return m_viewMode; }
    void setViewMode(const QString& mode);
    QString tagFilter() const { return m_tagFilter; }
    QStringList allTags() const { return m_allTags; }
    bool canGoBack() const { return !m_back.isEmpty() || !m_tagFilter.isEmpty() || !m_special.isEmpty() || inArchive(); }
    bool canGoForward() const { return !m_forward.isEmpty(); }
    QString sortKey() const { return m_sortKey; }
    void setSortKey(const QString& k);
    bool sortAscending() const { return m_sortAscending; }
    void setSortAscending(bool a);
    QString groupBy() const { return m_groupBy; }
    void setGroupBy(const QString& k); // unknown keys -> "none"
    bool showHidden() const { return m_showHidden; }
    void setShowHidden(bool v);
    bool searchRecursive() const { return m_searchRecursive; }
    void setSearchRecursive(bool v);
    QString specialMode() const { return m_special; }
    bool clipboardHasFiles() const;
    Q_INVOKABLE void navigate(const QString& path);
    // batch762: one batched sort change, reorders in place
    // (selection/scroll survive via entriesWillReorder pair).
    Q_INVOKABLE void applySort(const QString& key, bool ascending);
    // batch962: Columns selection is paths (nested items have no
    // row in the root listing), so rename/duplicate need path forms.
    Q_INVOKABLE bool renamePath(const QString& path, const QString& newName);
    Q_INVOKABLE bool duplicatePath(const QString& path);
    Q_INVOKABLE void openIndex(int row);   // folder -> navigate, file -> default app
    Q_INVOKABLE void openPath(const QString& path);
    Q_INVOKABLE void goUp();
    Q_INVOKABLE void goHome();
    // home/documents/downloads/desktop/pictures/music/movies/trash/computer
    Q_INVOKABLE QString standardPath(const QString& kind) const;
    Q_INVOKABLE void navigateStandard(const QString& kind);
    Q_INVOKABLE bool createFolder(const QString& name);
    // + New submenu: "text" | "markdown" | "html" -- creates
    // untitled.txt/.md/.html (uniquified) in the open folder.
    Q_INVOKABLE bool createFile(const QString& kind);
    Q_INVOKABLE bool renameIndex(int row, const QString& newName);
    // batch702 F3: path-based rename/duplicate for columns
    // selections, whose items may not be pane-model rows.
    Q_INVOKABLE bool renamePath(const QString& path, const QString& newName);
    Q_INVOKABLE bool trashIndex(int row);  // QFile::moveToTrash, never hard-delete
    Q_INVOKABLE QString infoFor(int row) const; // Get Info text, real stat only
    Q_INVOKABLE QString fileUrl(const QString& path) const;
    // Icon-theme mimetype artwork (src/mimeicon.*): an
    // image://mimeicon/<theme>/<name> URL when the installed
    // theme has
    // artwork for this name's mime type, "" when it does not —
    // QML then keeps the drawn FileIcon. Extension based, except
    // that a name saying nothing ("File" / "<EXT> File" Kind) is
    // identified from its contents (src/contentsniff.*) so an
    // extensionless PNG still reads as an image. Cached per
    // mime + theme name; sniff answers cached per path+size+
    // mtime.
    Q_INVOKABLE QString iconUrlFor(const QString& name,
                                   bool isDir) const;
    Q_INVOKABLE bool pathExists(const QString& path) const; // incl. broken links
    // Column view: one folder's entries as maps (name/path/isDir/size/
    // modified/suffix/isImage/tags), same ordering + hidden rule as list.
    Q_INVOKABLE QVariantList entriesFor(const QString& path) const;
    // Tags
    Q_INVOKABLE QStringList tagsForPath(const QString& path) const;
    Q_INVOKABLE bool setTagsForPath(const QString& path, const QStringList& tags);
    // Row of an entry by absolute path, -1 when not listed. Lets
    // a pane remap its index selection across an in-place reorder
    // (tag edit while grouped by tags) instead of losing it.
    Q_INVOKABLE int rowForPath(const QString& path) const;
    // Group sections for the Icons/Gallery headers (GridView has
    // no section delegates): [{label, start, count}] in row
    // order, one "" section when ungrouped, [] when empty.
    // entryForRow is the lightweight per-row map grouped grid
    // cells bind to (name/path/isDir/isImage/suffix/kind/tags);
    // infoMap stays the inspector's heavier stat map.
    Q_INVOKABLE QVariantList groupSections() const;
    Q_INVOKABLE QVariantMap entryForRow(int row) const;
    Q_INVOKABLE QStringList tagsForRow(int row) const;
    Q_INVOKABLE bool setTagsForRow(int row, const QStringList& tags);
    Q_INVOKABLE void showTag(const QString& tag); // model = tagged files
    Q_INVOKABLE void clearTag();
    // Find tagged items the index does not know yet: walk the home
    // folder and mounted volumes (not the root filesystem) off the
    // UI thread, reading the real xattr, then union the finds into
    // the index — known paths are never removed by a scan, however
    // incomplete, and the completion notice states the scope, any
    // cap that stopped the walk, and unreadable folders. Trash and
    // the cache are excluded. Returns false when a scan is already
    // running. tagScanFinished reports (found, newly indexed,
    // truncated) once the merge has landed.
    bool tagScanRunning() const;
    Q_INVOKABLE bool findTagsOnThisComputer();
    Q_INVOKABLE void cancelTagScan();
    // Saved searches. saveSearch scopes to the folder this pane is
    // showing (refused in Recents/tag/saved views, which have no
    // folder of their own); updateSavedSearch keeps the original
    // scope. Names are unique case-insensitively. showSavedSearch
    // runs the criteria live; a vanished scope errors exactly and
    // leaves the current view alone. minSizeBytes travels as a
    // double because QML numbers are doubles (exact below 2^53).
    QVariantList savedSearches() const;
    QString activeSavedSearch() const { return m_activeSavedSearch; }
    bool savedSearchTruncated() const { return m_savedSearchTruncated; }
    bool searchTruncated() const { return m_searchTruncated; }
    Q_INVOKABLE QVariantMap savedSearch(const QString& name) const;
    Q_INVOKABLE bool saveSearch(const QString& name, const QString& query,
                                const QString& kind, int modifiedDays,
                                double minSizeBytes, const QString& tag,
                                bool recursive);
    Q_INVOKABLE bool updateSavedSearch(const QString& oldName,
                                       const QString& name,
                                       const QString& query,
                                       const QString& kind, int modifiedDays,
                                       double minSizeBytes, const QString& tag,
                                       bool recursive);
    Q_INVOKABLE bool deleteSavedSearch(const QString& name);
    Q_INVOKABLE bool showSavedSearch(const QString& name);
    Q_INVOKABLE void goBack();
    Q_INVOKABLE void goForward();
    Q_INVOKABLE void jumpBack(int index);
    Q_INVOKABLE void jumpForward(int index);
    QVariantList backHistory() const;
    QVariantList forwardHistory() const;
    QString backDestination() const;
    QString forwardDestination() const;
    Q_INVOKABLE void showRecents();
    Q_INVOKABLE void showAllTags(); // every tagged item (Finder "All Tags…")
    Q_INVOKABLE QString uniqueName(const QString& base) const;
    Q_INVOKABLE bool duplicateIndex(int row);
    Q_INVOKABLE bool duplicatePaths(const QStringList& paths);
    Q_INVOKABLE bool trashPaths(const QStringList& paths);
    Q_INVOKABLE void copyPaths(const QStringList& paths, bool cut);
    Q_INVOKABLE bool pasteHere();
    Q_INVOKABLE QVariantMap infoMap(int row) const;
    // Sharing & Permissions: toggle one mode bit (who owner/group/
    // everyone, kind read/write/execute) via chmod, preserving all
    // other bits incl. setuid/setgid/sticky. Refused for symlinks
    // (chmod would hit the target) and items the user does not own
    // (unless root); the exact OS error is emitted otherwise.
    // infoMap carries owner/group/mode/symbolic + per-class bits.
    Q_INVOKABLE bool setPermissionForRow(int row, const QString& who,
                                         const QString& kind, bool on);
    // ACL editing: add/update a named user/group by name or
    // numeric id, change one entry's perms (named, owning
    // group or mask), or remove a named entry. Real
    // system.posix_acl_access setxattr, verified by re-reading;
    // refused for symlinks, non-owners, the owner/owning group
    // as a named principal, and unknown names — exact error
    // emitted. The Default variants edit a folder's default
    // ACL (system.posix_acl_default, inherited by new items),
    // where owner/everyone entries are editable too; removing
    // its last named entry removes the xattr. infoMap carries
    // aclEntries + aclDefaultEntries (structured, editable).
    Q_INVOKABLE bool addAclEntryForRow(int row,
                                       const QString& principalKind,
                                       const QString& name, int perms);
    Q_INVOKABLE bool setAclEntryForRow(int row, const QString& tag,
                                       int id, int perms);
    Q_INVOKABLE bool removeAclEntryForRow(int row,
                                          const QString& tag, int id);
    Q_INVOKABLE bool addDefaultAclEntryForRow(
        int row, const QString& principalKind,
        const QString& name, int perms);
    Q_INVOKABLE bool setDefaultAclEntryForRow(
        int row, const QString& tag, int id, int perms);
    Q_INVOKABLE bool removeDefaultAclEntryForRow(
        int row, const QString& tag, int id);
    // Apply to enclosed items (Finder grammar): every item
    // inside this folder takes the folder's access ACL (the
    // mode-implied base ACL when no xattr exists), and every
    // subfolder also takes the folder's default ACL — or
    // loses its own when this folder has none, so enclosed
    // items match the folder. Plain files never gain Execute
    // (capital-X rule, src/permissions.*). Aliases are never
    // followed or rewritten and items the user does not own
    // are skipped; both are counted, and per-item failures
    // are collected with their exact OS error. Synchronous;
    // applyEnclosedProgress reports progress as it goes.
    // Returns {applied, folders, files, skippedSymlinks,
    // skippedNotOwned, failed, total, refusals:[{path,
    // reason}], summary}; the summary is also emitted as a
    // notice, or an error when anything failed. The folder
    // itself is not changed. Refused (empty map + error) for
    // files, aliases and folders the user does not own.
    Q_INVOKABLE QVariantMap applyPermissionsToEnclosedForRow(
        int row);
    Q_INVOKABLE QString previewText(const QString& path) const;
    Q_INVOKABLE QString selectionSummary(const QVariantList& rows) const;
    Q_INVOKABLE QStringList pathParts() const; // alternating label,path
    // Team-2 completeness pass: every verb below is real or errors
    // exactly (archive extract names the missing tool; eject uses
    // udisksctl; undo covers rename/new-folder/trash/batch/compress).
    Q_INVOKABLE QVariantList volumes() const; // mounted, non-pseudo
    Q_INVOKABLE bool ejectVolume(const QString& device);
    Q_INVOKABLE bool compressPaths(const QStringList& paths); // store-only .zip
    // Same, with the archive base name from the Compress sheet
    // (empty = Finder default: item name, or "Archive" for many).
    Q_INVOKABLE bool compressPathsAs(const QStringList& paths,
                                     const QString& archiveName);
    Q_INVOKABLE bool extractPath(const QString& path); // zip/tar via bsdtar/unzip/tar
    // Browse Archive: list an archive's entries without
    // extracting (same tool detection as extractPath: bsdtar
    // -tf, else unzip -Z1 / tar -tf). Returns {entries:
    // [{name, dir, depth, unsafe}], total, truncated,
    Q_INVOKABLE void copyText(const QString& text);
    // unsafeCount, error}. name is the archive-internal path
    // ("./" stripped), depth its nesting level (0 = top).
    // Folder rows are synthesised for archives that store only
    // file paths, so the tree indents coherently; total counts
    // the archive's own entries, not synthesised folders. At
    // most 1000 rows are returned (truncated says more exist).
    // Traversal entries (absolute paths, ".." segments) are
    // flagged unsafe and shown as-is at depth 0, never as
    // browsable folders; extractPath refuses such archives
    // outright. error is "" on success, else the exact reason
    // (also emitted via error()).
    Q_INVOKABLE QVariantMap archiveListing(const QString& path);
    // True when this path names a browsable archive: a real
    // .zip/.tar file, or one sitting inside the open archive.
    Q_INVOKABLE bool pathIsArchive(const QString& path) const;
    // True when path points inside an archive (read-only entry).
    Q_INVOKABLE bool isArchiveEntryPath(const QString& path) const;
    Q_INVOKABLE bool batchRename(const QStringList& paths, const QString& base, int startAt);
    Q_INVOKABLE void copyPathText(const QStringList& paths);
    // Get Info MetaRow click/right-click copy (batch487):
    // full value verbatim; empty refused, no false notice.
    Q_INVOKABLE bool copyText(const QString& text);
    Q_INVOKABLE bool makeAlias(const QStringList& paths); // symlink "<name> alias"
    Q_INVOKABLE bool openTerminalHere();
    Q_INVOKABLE bool openTerminalAt(const QString& dirPath);
    Q_INVOKABLE bool emptyTrash();
    Q_INVOKABLE bool putBackPaths(const QStringList& paths); // via .trashinfo
    Q_INVOKABLE bool goToPath(const QString& text); // ~ expansion, file -> parent
    // Drag-and-drop / dual pane. A second pane is a FilesPaneModel
    // (below): same class, own path/history/filter/selection-facing
    // state, so panes never share navigation. dropActionFor is the
    // probe a DropArea runs on entry: "copy", "move", "mixed"
    // (per-item: same volume moves, other volume copies — Finder
    // grammar) or "" when the drop must be refused (into itself,
    // move within the same folder, missing destination). forceCopy
    // is Option/Alt-drag (or an external source proposing only
    // Copy); forceMove is an external source proposing only Move.
    // dropUrls performs it ("copy"/"move"/"auto"), pushes undo,
    // updates the tag index, and reloads this pane; the caller
    // refresh()es the source pane. It returns true when at least
    // one item transferred (partial failures are error-signalled
    // with a summary, so the drop is still accepted).
    bool dualPane() const { return m_dualPane; }
    void setDualPane(bool v);
    Q_INVOKABLE void refresh(); // reload after the other pane acted
    Q_INVOKABLE QString dropActionFor(const QStringList& urls,
                                      const QString& destDir,
                                      bool forceCopy, bool forceMove) const;
    Q_INVOKABLE bool dropUrls(const QStringList& urls,
                              const QString& destDir,
                              const QString& action);
    Q_INVOKABLE QVariantMap checksumPath(const QString& path) const; // SHA-256
    // Open With (src/openwith.*): real .desktop discovery +
    // mimeapps.list defaults. openWithApps lists apps declaring
    // the item's MIME type (default first, isDefault flagged);
    // allOpenWithApps lists every launchable app for the
    // chooser's "show all" mode. openWithPaths launches the
    // chosen app (%F one invocation, %f one per file, Terminal=
    // wrapped or refused exactly); always=true also records it
    // as the default for that MIME type. Folders use
    // inode/directory, so a folder can open in another file
    // manager. defaultAppName is "" when nothing is associated.
    Q_INVOKABLE QVariantList openWithApps(const QString& path) const;
    Q_INVOKABLE QVariantList allOpenWithApps(const QString& path) const;
    Q_INVOKABLE bool openWithPaths(const QStringList& paths,
                                   const QString& appId, bool always);
    Q_INVOKABLE QString defaultAppName(const QString& path) const;
    // Right-click menu construction (src/contextmenu.*): the
    // ordered ids that apply to this selection / this pane's
    // empty space. Inapplicable actions are absent from the
    // list, never present-but-disabled (Dec 23 rule). QML maps
    // ids to labels and builds the Open With / Set as
    // Wallpaper submenus from real data at open time.
    Q_INVOKABLE QStringList contextMenuIds(
        const QStringList& paths) const;
    Q_INVOKABLE QStringList backgroundMenuIds(int tabCount) const;
    // Three-dot More menu ids (Dec 26): owns Select All /
    // Show Hidden Files / Search Subfolders / Show Second
    // Pane / Go to Folder / Save Search / Find Tags so the
    // right-click menu does not duplicate them.
    Q_INVOKABLE QStringList moreMenuIds() const;
    // Protected root/system path (src/pathsafety.*): the
    // menu bar fades Move to Trash/Cut with the reason for
    // such a selection; the context menu removes them.
    Q_INVOKABLE bool pathsProtected(
        const QStringList& paths) const;
    // Downloaded-app install (src/appinstall.*, Dec 26):
    // opening an AppImage/.app bundle/archive-with-app
    // emits appInstallRequested instead of navigating or
    // launching, and Main.qml shows the drag-to-
    // Applications sheet. appInstallInfo is the same
    // recognition as a map for the sheet/menu;
    // installApp performs the install (payload to
    // ~/Applications, .desktop registration the Launcher
    // scans) and reports {ok,error,installedPath,replaced};
    // openInstalledApp launches an installed candidate.
    Q_INVOKABLE QVariantMap appInstallInfo(
        const QString& path) const;
    Q_INVOKABLE QVariantMap installApp(const QString& path);
    Q_INVOKABLE bool openInstalledApp(const QString& path);
    // Set as Wallpaper (image context menu): imports the
    // picture exactly like Settings' Wallpaper pane (copy to
    // GenericData/GlassOS/wallpapers, content-hash name, so
    // moving/deleting the original cannot break the desktop)
    // and writes the shared store the shell renders live
    // (common/glasswallpaper.h): target "desktop" ->
    // wallpaper/desktopId=custom + wallpaper/desktopCustom;
    // target "lock" -> wallpaper/lockSame=false +
    // wallpaper/lockId=custom + wallpaper/lockCustom. An
    // image inside an archive is extracted to a temp copy
    // first, then imported the same way. False + error() on
    // any failure; notice() names the surface on success.
    Q_INVOKABLE bool setAsWallpaper(const QString& path,
                                    const QString& target);
    bool canUndo() const { return !s_undo.isEmpty(); }
    QString undoLabel() const { return s_undo.isEmpty() ? QString() : s_undo.last().label; }
    bool inTrash() const;
    Q_INVOKABLE bool undoLast();
signals:
    void pathChanged(); void filterChanged(); void viewModeChanged();
    void tagsChanged(); void sortChanged(); void groupChanged();
    void showHiddenChanged();
    void clipboardChanged(); void error(const QString& message);
    void undoChanged(); void notice(const QString& message);
    void dualPaneChanged(); void savedSearchesChanged();
    void tagScanRunningChanged();
    void tagScanFinished(int found, int added, bool truncated);
    // A downloaded app was opened: show the install sheet
    // for this appInstallInfo map (Main.qml).
    void appInstallRequested(const QVariantMap& info);
    // In-place reorder (tag edit while grouped by tags): the same
    // entries, new order. A pane captures its selected paths on
    // Will and remaps them with rowForPath() on Did, so the
    // selection and inspector stay on the same files.
    void entriesWillReorder();
    void entriesReordered();
    // Recursive apply-to-enclosed progress (done of total
    // enclosed items seen, with the status words to show).
    void applyEnclosedProgress(int done, int total,
                               const QString& text);
private:
    // Shared ACL edit path: op "add"/"set"/"remove" over the
    // access ACL (defaultAcl=false) or a folder's default ACL,
    // verified by re-reading the xattr.
    bool applyAclEdit(int row, const QString& op,
                      const QString& tag, quint32 id, int perms,
                      const QString& description,
                      bool defaultAcl = false);
    bool addAclEntry(int row, const QString& principalKind,
                     const QString& name, int perms,
                     bool defaultAcl);
    void reload();
    void rebuildTagIndex(); // verify index vs xattrs, prune, recompute allTags
    static QStringList readTags(const QString& path);
    // Merge one finished scan into the shared index and report it
    // (runs on the UI thread; the walk itself does not).
    void finishTagScan(const QStringList& found, bool truncated,
                       bool cancelled, int unreadableDirs,
                       const QStringList& missingRoots);
    // Archive browsing state. m_dir stays the archive's real
    // containing folder while inside, so leaving is one step.
    // m_virtual maps a listed row's synthetic path to its real
    // archive entry (size/date/kind the QFileInfo cannot know).
    QString m_archivePath;
    QString m_archiveInner; // "" = archive root
    QList<ArchiveBrowse::Entry> m_archiveAll;
    QHash<QString, ArchiveBrowse::Entry> m_virtual;
    bool m_archiveTruncated = false;
    qint64 m_archiveStampSize = -1;
    qint64 m_archiveStampMtime = -1;
    // Breadcrumb prefix (alternating label,path) up to and
    // including the archive itself; only set for a nested
    // archive browsed from a temp extraction, where the real
    // path would show cache folders instead of the outer names.
    QStringList m_archiveCrumbs;
    // Split "<archive>/<inner>" into its parts when some prefix
    // of path is a real archive file. Inner "" = the root.
    static bool splitArchivePath(const QString& path,
                                 QString* archive,
                                 QString* inner);
    bool enterArchive(const QString& archive, const QString& inner,
                      const QStringList& crumbs = {});
    void leaveArchive();
    QString currentLocation() const; // path() for history pushes
    bool applyLocation(const QString& location); // no history push
    const ArchiveBrowse::Entry* virtualFor(
        const QFileInfo& fi) const;
    const ArchiveBrowse::Entry* archiveEntry(
        const QString& inner) const;
    bool refuseInArchive(const QString& verb);
    // Extract one archive entry to a cached temp copy (preview,
    // open, copy-out, drag-out). "" + error when refused/too big.
    QString extractEntryToTemp(const QString& archive,
                               const ArchiveBrowse::Entry& entry,
                               qint64 maxBytes,
                               QString* errorOut = nullptr) const;
    QStringList archiveBaseCrumbs(const QString& archive) const;
    bool extractArchiveTo(const QString& path,
                          const QString& destParent);
    QDir m_dir;
    QFileInfoList m_entries;
    QString m_filter;
    QString m_viewMode = QStringLiteral("list");
    QString m_tagFilter;
    QStringList m_allTags;
    QStringList m_back, m_forward;
    void trimHistory(); // batch642 F12 cap 50 each way
    QString m_sortKey = QStringLiteral("name");
    bool m_sortAscending = true;
    QString m_groupBy = QStringLiteral("none");
    bool m_showHidden = false;
    bool m_searchRecursive = false;
    QString m_special;
    bool m_clipboardCut = false;
    struct UndoEntry { QString label; QStringList from; QStringList to; };
    // One journal for every pane/window instance: a drop is performed
    // by the destination pane's model, but Ctrl+Z is pressed in the
    // (source) active pane — per-instance journals undid the wrong op.
    // from[i] currently at to[i]; undo renames back.
    static QList<UndoEntry> s_undo;
    void pushUndo(const QString& label, const QStringList& from, const QStringList& to);
    FileContextMenu::BackgroundContext
    backgroundContext(int tabCount) const;
    bool openTerminalAt(const QString& dirPath, bool here);
    void sortEntries();
    // Group header for one entry under the active groupBy. Under
    // "tags" the label comes from the real xattr, cached per path
    // (cleared on reload and on any tag edit) so sorting and
    // header painting never re-read xattrs per comparison/row.
    QString groupLabelFor(const QFileInfo& fi,
                          const QDateTime& now) const;
    // Re-sort the current entries in place (group order after a
    // tag edit) without a reload: selection remaps via the
    // entriesWillReorder/entriesReordered pair.
    void resortInPlace();
    // Recents: stable group-order-only sort, recency kept within
    // each group (used by reload and by resortInPlace).
    void sortByGroupOnly();
    mutable QHash<QString, QString> m_tagGroupCache;
    // Kind word for one entry: the name's Kind, except that a
    // generic Kind ("File" / "<EXT> File") is replaced by the
    // content-identified Kind when the magic bytes name one.
    // Known extensions are never overridden in listings.
    QString kindOf(const QFileInfo& fi) const;
    // A .desktop entry the user is browsing (Applications, a
    // launcher in a folder) presents as the app it launches --
    // Name/Icon from the entry, Kind "Application", double-click
    // launches it -- never as the raw "org.glassos.Files.desktop"
    // text file. Parsed entries are cached per path+size+mtime
    // like the sniff cache; an empty-name App means "not a usable
    // desktop entry, treat as a plain file". The real file name
    // stays in the name role / name map key so Rename and batch
    // operations still act on the actual file.
    OpenWith::App desktopAppFor(const QFileInfo& fi) const;
    QString displayNameFor(const QFileInfo& fi) const;
    mutable QHash<QString, OpenWith::App> m_desktopCache;
    // Launch one app with files (terminal wrapping, %f/%F
    // invocation splitting, recents). Shared by Open With and by
    // opening a .desktop entry itself (files empty).
    bool launchApp(const OpenWith::App& app, const QStringList& abs);
    // Default-handler launch when (and only when) the mimeapps
    // default is a first-party glass-* app: trusted scrubbed
    // launchApp instead of QDesktopServices::openUrl with the
    // full inherited env (security batch64). False = caller
    // keeps the openUrl route for genuine user defaults.
    bool launchDefaultFirstParty(const QString& path);
    // Bounded (512-byte head) content identification, cached;
    // unknown for folders, empty/unreadable files, and anything
    // without a recognised signature.
    ContentSniff::Sniffed sniffedFor(const QFileInfo& fi) const;
    QString iconUrlForEntry(const QFileInfo& fi) const;
    QString iconUrlForMime(const QString& mime, bool isDir) const;
    // Open With chooser rows: the app map QML consumes,
    // including iconUrl — real artwork for the app (an
    // absolute-path Icon that exists as a file URL, else the
    // first MimeIcon::appCandidates name the theme has),
    // "" when the theme has nothing and QML draws the
    // initial tile instead.
    QVariantMap appMap(const OpenWith::App& app) const;
    QString iconUrlForApp(const OpenWith::App& app) const;
    // image://mimeicon/<theme>/<name>: the theme segment
    // makes the URL change when the icon theme switches
    // mid-session, so QML's pixmap cache cannot keep serving
    // the old theme's artwork under the same name. Resolution
    // caches are keyed by theme for the same reason; rows
    // already on screen pick the new artwork up on their
    // next reload, the chooser on its next open.
    static QString themeIconUrl(const QString& name);
    bool isImageEntry(const QFileInfo& fi) const;
    mutable QHash<QString, ContentSniff::Sniffed> m_sniffCache;
    // isDir: folders (and aliases) keep their whole name when
    // uniquified ("v1.2" -> "v1.2 2", never "v1 2.2").
    QString uniquePathIn(const QString& dirPath, const QString& name,
                         bool isDir = false) const;
    // Copies file/dir/symlink (raw link target preserved, tags xattr
    // carried, partial trees removed on failure). taggedOut, when
    // given, collects destination paths whose tags travelled so the
    // caller can index them.
    bool copyRecursively(const QString& src, const QString& dst,
                         QStringList* taggedOut = nullptr) const;
    // Shared paste/drop transfer: mode "copy", "move" or "auto"
    // (auto = same-volume move, cross-volume copy, per item).
    // Returns true only when everything transferred; doneOut (when
    // given) counts completed items for partial-success handling.
    bool transferPaths(const QStringList& paths, const QString& destDir,
                       const QString& mode, int* doneOut = nullptr);
    bool trashPathsInternal(const QStringList& paths, int* doneOut);
    void retargetTagIndex(const QString& oldPath, const QString& newPath);
    void addToTagIndex(const QStringList& paths);
    void removeFromTagIndex(const QString& path);
    // Global state (undo journal, tag index, clipboard) is shared by
    // all instances; these keep every pane's properties honest.
    void rebuildTagIndexAll();
    void emitUndoChangedAll();
    void emitClipboardChangedAll();
    // The saved-search list is shared by every pane: after a
    // save/edit/delete, all panes re-read the sidebar list, a pane
    // showing the edited search re-runs it, and a pane showing a
    // deleted one falls back to its folder.
    void savedSearchesChangedAll(const QString& affectedName);
    QString m_activeSavedSearch;
    bool m_savedSearchTruncated = false;
    bool m_searchTruncated = false;
    bool m_dualPane = false;
    // Icon URL cache: "theme|mime|dir" for files,
    // "app|theme|icon|id" for chooser apps -> URL ("" = no
    // theme artwork, drawn icon). Keyed by theme so a
    // mid-session theme switch re-resolves instead of serving
    // the old theme's answer. Mutable: data() is const.
    mutable QHash<QString, QString> m_iconUrlCache;
};

class FilesSingletonModel : public FilesModel {
    Q_OBJECT
    QML_NAMED_ELEMENT(Files)
    QML_SINGLETON
public:
    explicit FilesSingletonModel(QObject* parent = nullptr) : FilesModel(parent) {}
};
// Instantiable twin of the Files singleton for the second pane.
// Inherits every property/verb; each instance owns its directory,
// history, filter, sort and undo journal. View/sort/hidden/dual
// preferences persist through the shared QSettings keys (last pane
// to change one wins on next launch; live panes stay independent).
class FilesPaneModel : public FilesModel {
    Q_OBJECT
    QML_NAMED_ELEMENT(FilesPane)
public:
    explicit FilesPaneModel(QObject* parent = nullptr)
        : FilesModel(parent) {}
};
