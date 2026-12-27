#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QProcess>
#include <QTimer>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QFileSystemWatcher>
#include "appstream.h"
#include "downloadpolicy.h"
// Store backend: real Flatpak remote search / remote-info / dry-run /
// per-user install / uninstall (with leftover scan) / update, streamed
// progress and exact stderr. No fake catalogue, no fake installs.
// Permissions: display of `flatpak info --show-permissions` plus
// the user's own overrides (`flatpak override --user --show`), or
// the remote metadata's declared sandbox for not-yet-installed
// apps; Arch packages are labelled unsandboxed, never dressed up
// with a Flatpak-style list. Installed Flatpak apps also get an
// editor: toggles (src/permedit.h) applied via
// `flatpak override --user`, state read back from the effective
// permissions after every change.
// Offline: connectivity from QNetworkInformation (unknown when no
// backend answers — never guessed). There is NO offline catalogue
// cache (Pratik Dec 26): search/category/update lists are fetched
// live on every open/tap and are never persisted or restored, so
// Discover can never open on a stale partial list. Installs/updates
// requested offline (or failed on a network error) are queued on
// disk and retried when connectivity returns. A queued item is
// never reported as installed; pacman/Flatpak errors stay verbatim.
// Settings download policy (shared customize/* prefs, enforced
// here): metered-connection downloads queue instead of downloading
// when the pref is off and NetworkManager reports a metered
// connection; offload-unused reconciles a weekly systemd user
// timer running `flatpak uninstall --unused --user -y` (unused
// runtimes only). See downloadpolicy.h.
// Compatibility: local verdict (lane/score/blockers) from file type, then
// universal routing to the real lane tool when present (flatpak, Wine,
// Waydroid, Darling-experimental); missing tools are named, never faked.
class StoreBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Store)
    QML_SINGLETON
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QVariantList installed READ installed NOTIFY changed)
    // Family sharing (Settings > Family): other local
    // accounts' shared app libraries / Flatpak remotes, read
    // from /var/lib/vision/family/<user>/*.json.
    Q_PROPERTY(QVariantList familyShared READ familyShared
               NOTIFY changed)
    Q_PROPERTY(QVariantList results READ results NOTIFY changed)
    // Discover rows: the FULL on-device AppStream catalogue
    // (every installable component, no first-batch cap), shown
    // until a search/category result lands. QML paginates
    // rendering; the count is the real total.
    Q_PROPERTY(QVariantList discoverRows READ discoverRows
               NOTIFY changed)
    Q_PROPERTY(QVariantList updates READ updates NOTIFY changed)
    Q_PROPERTY(QVariantList categories READ categories CONSTANT)
    Q_PROPERTY(QVariantList lanes READ lanes NOTIFY changed)
    Q_PROPERTY(QString jobOutput READ jobOutput NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    // Update-button state machine (Dec 22): QML must not guess
    // "checking" from busy -- a refresh/search is not a check,
    // and the gap between chained check stages is still
    // checking. Partial flags: last check incomplete -> retry
    // (Check) only, never Update on a half-known list.
    Q_PROPERTY(bool checkingUpdates READ checkingUpdates NOTIFY changed)
    Q_PROPERTY(bool checkingSystem READ checkingSystem NOTIFY changed)
    Q_PROPERTY(bool systemPartial READ systemPartial NOTIFY changed)
    // Header busy cluster: Cancel only for cancellable long
    // jobs (install/update/uninstall), never routine loading;
    // busyLabel is the human job ("Checking for updates…").
    Q_PROPERTY(bool cancellable READ cancellable NOTIFY changed)
    Q_PROPERTY(QString busyLabel READ busyLabel NOTIFY changed)
    Q_PROPERTY(int progress READ progress NOTIFY changed)
    Q_PROPERTY(bool flatpakAvailable READ flatpakAvailable NOTIFY changed)
    Q_PROPERTY(bool pacmanAvailable READ pacmanAvailable NOTIFY changed)
    Q_PROPERTY(QString aurHelper READ aurHelper NOTIFY changed)
    Q_PROPERTY(QVariantList remotes READ remotes NOTIFY changed)
    Q_PROPERTY(QStringList recentSearches READ recentSearches NOTIFY changed)
    Q_PROPERTY(QVariantList systemUpdates READ systemUpdates NOTIFY changed)
    Q_PROPERTY(QStringList archRepos READ archRepos NOTIFY changed)
    Q_PROPERTY(QString archReposText READ archReposText NOTIFY changed)
    Q_PROPERTY(QString snapshotStatus READ snapshotStatus NOTIFY changed)
    // Last automatic-update run (glass-auto-update status file,
    // Lane A Dec 22): failure is bannered with Retry, not silent.
    Q_PROPERTY(QString autoUpdateStatus READ autoUpdateStatus
               NOTIFY changed)
    Q_PROPERTY(bool autoUpdateFailed READ autoUpdateFailed
               NOTIFY changed)
    Q_PROPERTY(bool snapshotAvailable READ snapshotAvailable NOTIFY changed)
    Q_PROPERTY(bool rebootRecommended READ rebootRecommended NOTIFY changed)
    Q_PROPERTY(QString appStreamStatus READ appStreamStatus NOTIFY changed)
    Q_PROPERTY(int appStreamCount READ appStreamCount NOTIFY changed)
    // Offline / cache / queue / permissions (see header comment).
    Q_PROPERTY(bool online READ online NOTIFY changed)
    Q_PROPERTY(bool connectivityKnown READ connectivityKnown NOTIFY changed)
    Q_PROPERTY(QString connectivityText READ connectivityText NOTIFY changed)
    // A search/category live fetch is in flight: QML shows a
    // loading state instead of a stale count/list.
    Q_PROPERTY(bool loadingResults READ loadingResults NOTIFY changed)
    Q_PROPERTY(bool updatesPartial READ updatesPartial NOTIFY changed)
    Q_PROPERTY(QString updatesCheckedText READ updatesCheckedText NOTIFY changed)
    Q_PROPERTY(QVariantList queuedActions READ queuedActions NOTIFY changed)
    Q_PROPERTY(QVariant permissions READ permissions NOTIFY changed)
    Q_PROPERTY(bool permissionsBusy READ permissionsBusy NOTIFY changed)
    // Settings > Apps download policy, as enforced by Store.
    Q_PROPERTY(bool meteredDownloadsAllowed READ meteredDownloadsAllowed NOTIFY changed)
    Q_PROPERTY(bool connectionMetered READ connectionMetered NOTIFY changed)
    Q_PROPERTY(bool meteredStateKnown READ meteredStateKnown NOTIFY changed)
    Q_PROPERTY(bool downloadsPausedForMetered READ downloadsPausedForMetered NOTIFY changed)
    Q_PROPERTY(QString meteredText READ meteredText NOTIFY changed)
    Q_PROPERTY(bool offloadUnusedEnabled READ offloadUnusedEnabled NOTIFY changed)
    Q_PROPERTY(bool appManagementMasterOn READ masterOn NOTIFY changed)
    Q_PROPERTY(QString offloadStatus READ offloadStatus NOTIFY changed)
public:
    explicit StoreBackend(QObject* parent = nullptr);
    QString status() const { return m_status; }
    QVariantList installed() const { return m_installed; }
    QVariantList familyShared() const { return m_familyShared; }
    QVariantList results() const { return m_results; }
    QVariantList discoverRows();
    QVariantList updates() const { return m_updates; }
    QVariantList categories() const;
    QVariantList lanes() const;
    QString jobOutput() const { return m_output; }
    bool busy() const { return m_busy; }
    bool checkingUpdates() const;
    bool checkingSystem() const;
    bool systemPartial() const { return m_systemPartial; }
    bool cancellable() const;
    QString busyLabel() const;
    int progress() const { return m_progress; }
    bool flatpakAvailable() const { return !m_exe.isEmpty(); }
    bool pacmanAvailable() const { return !m_pacman.isEmpty(); }
    QString aurHelper() const { return m_aur; }
    QVariantList remotes() const { return m_remotes; }
    QStringList recentSearches() const;
    QVariantList systemUpdates() const { return m_systemUpdates; }
    QStringList archRepos() const { return m_archRepos; }
    QString archReposText() const { return m_archRepos.join(QStringLiteral("  \u00b7  ")); }
    QString snapshotStatus() const { return m_snapshotStatus; }
    QString autoUpdateStatus() const { return m_autoUpdateStatus; }
    bool autoUpdateFailed() const { return m_autoUpdateFailed; }
    bool snapshotAvailable() const;
    // Pending kernel/core update OR latched post-update restart
    // (persisted until the boot id changes; see backend.cpp).
    bool rebootRecommended() const { return m_rebootRecommended || m_restartRequired; }
    QString appStreamStatus() const { return m_appStream.status(); }
    int appStreamCount() const { return m_appStream.componentCount(); }
    bool online() const { return m_online; }
    bool connectivityKnown() const { return m_connectivityKnown; }
    QString connectivityText() const;
    bool loadingResults() const { return m_loadingResults; }
    bool updatesPartial() const { return m_updatesPartial; }
    QString updatesCheckedText() const;
    QVariantList queuedActions() const { return m_queue; }
    QVariant permissions() const { return QVariant(m_permissions); }
    bool permissionsBusy() const { return m_permBusy; }
    bool meteredDownloadsAllowed() const { return m_allowMetered; }
    bool connectionMetered() const {
        return m_meteredState
            == StoreDownloadPolicy::MeteredState::Metered; }
    bool meteredStateKnown() const {
        return m_meteredState
            != StoreDownloadPolicy::MeteredState::Unknown; }
    bool downloadsPausedForMetered() const {
        return StoreDownloadPolicy::shouldPauseDownloads(
            m_allowMetered, m_meteredState); }
    QString meteredText() const;
    bool offloadUnusedEnabled() const { return m_offloadPref; }
    bool masterOn() const;
    QString offloadStatus() const { return m_offloadStatus; }
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void refreshFamilyShared();
    Q_INVOKABLE void search(const QString& query);
    Q_INVOKABLE void browseCategory(const QString& category);
    Q_INVOKABLE void detail(const QString& remote, const QString& appId);
    Q_INVOKABLE void dryRun(const QString& remote, const QString& appId);
    Q_INVOKABLE void install(const QString& remote, const QString& appId);
    Q_INVOKABLE QVariant leftoverScan(const QString& appId) const;
    Q_INVOKABLE void uninstall(const QString& appId);
    Q_INVOKABLE void checkUpdates();
    Q_INVOKABLE void applyUpdates();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE QVariant analyseFile(const QString& path) const;
    Q_INVOKABLE void routeFile(const QString& path);
    // Team-2: sources management, launch, per-app update, history.
    Q_INVOKABLE void refreshRemotes();
    Q_INVOKABLE void addRemote(const QString& name, const QString& url);
    Q_INVOKABLE void removeRemote(const QString& name);
    Q_INVOKABLE void launchApp(const QString& appId);
    Q_INVOKABLE void updateOne(const QString& appId);
    Q_INVOKABLE void showHistory(); // flatpak history, verbatim output
    Q_INVOKABLE void clearRecentSearches();
    // Arch lane (pacman sync DB: core/extra; AUR via yay/paru when
    // present, always labelled). source = "Arch" | "AUR" | "Flatpak".
    Q_INVOKABLE void detailApp(const QString& source, const QString& remote, const QString& appId);
    Q_INVOKABLE void dryRunApp(const QString& source, const QString& remote, const QString& appId);
    Q_INVOKABLE void installApp(const QString& source, const QString& remote, const QString& appId);
    Q_INVOKABLE void reinstallApp(const QString& source, const QString& remote, const QString& appId);
    Q_INVOKABLE void removeApp(const QString& source, const QString& appId);
    Q_INVOKABLE void updateApp(const QString& source, const QString& appId);
    // System Update: ALL Arch-related updates (pacman + AUR helper),
    // read-only check, snapshot-first apply, never a forced reboot.
    // AppStream metadata (local metainfo + catalogs; see appstream.h).
    // Rows in results/installed/updates are enriched automatically;
    // metadataFor() looks one app up on demand for detail sheets.
    Q_INVOKABLE void refreshAppStream();
    Q_INVOKABLE QVariant metadataFor(const QString& source,
                                     const QString& remote,
                                     const QString& appId);
    Q_INVOKABLE void checkSystemUpdates();
    Q_INVOKABLE void applySystemUpdate(bool allowNoSnapshot);
    Q_INVOKABLE void retryAutoUpdate();
    // Permissions sheet: installed Flatpak -> info --show-permissions
    // + user overrides; remote Flatpak -> remote-info --show-metadata
    // sandbox sections; Arch/AUR -> honest unsandboxed note.
    Q_INVOKABLE void showPermissions(const QString& source,
                                     const QString& remote,
                                     const QString& appId,
                                     bool installed);
    // Permissions editor: grant/revoke one sandbox door of the
    // installed Flatpak app whose sheet is open, via
    // `flatpak override --user`. Refused (status says why) when
    // the sheet is not an installed Flatpak app, a read/edit is
    // already running, or the key is unknown. On success the
    // sheet reloads so toggles show the effective state.
    Q_INVOKABLE void setPermission(const QString& key, bool on);
    // Offline queue: manual retry (required for Arch/system items,
    // which need admin authorisation) and removal. Flatpak items
    // also retry automatically when connectivity returns.
    Q_INVOKABLE void retryQueued(const QString& id);
    Q_INVOKABLE void removeQueued(const QString& id);
signals: void changed();
private:
    bool refuseIfMasterOff();
    bool m_appMgmtMaster = true;
    void run(const QStringList& args, const QString& what,
             const QString& exe = QString(), const QStringList& env = {});
    // Install gate (security batch1095, src/installgate.h):
    // Settings Ask to buy / store-content None are polkit rules,
    // but the Flatpak --user lane never reaches polkit. Read
    // the same rule files before every Flatpak install; None
    // refuses, Ask to buy demands administrator approval
    // (pkexec prompt, only when mayPrompt -- an automatic queue
    // retry must never pop an admin prompt unprompted).
    bool flatpakInstallGateAllows(const QString& what, bool mayPrompt);
    bool m_queueManualRetry = false;
    QString m_exe, m_pacman, m_aur, m_status, m_output, m_parseOutput, m_job, m_jobExe;
    QString m_chainQuery; bool m_appendStage = false;
    // Verbatim first line of a failed Arch stage whose Flatpak
    // fallback still ran: appended to the completion status so
    // e.g. a pacman DB permission error is never swallowed
    // behind a Flatpak-only success (Dec 22).
    QString m_stageErrorNote;
    QVariantList m_installed, m_updates, m_results, m_remotes;
    // In-memory memo of the full catalogue rows for this run
    // only (rebuilt from the on-device AppStream data on every
    // launch; never persisted, never an offline cache).
    QVariantList m_discoverRows;
    QVariantList m_familyShared;
    QVariantList m_systemUpdates;
    QStringList m_archRepos;
    QString m_snapshotStatus = QStringLiteral("Snapshot status not checked yet.");
    QString m_autoUpdateStatus;
    bool m_autoUpdateFailed = false;
    void readAutoUpdateStatus();
    bool m_rebootRecommended = false; // pending list needs restart after update
    bool m_restartRequired = false;   // latched: update applied, restart now
    bool m_parseTruncated = false;    // parse output hit the 4M cap: tail unseen
    bool m_pendingSystemCheck = false, m_pendingUpdateCheck = false;
    // Latest catalog request (refresh/search/category) made while
    // another job was running. run() drops busy jobs, so without
    // this the startup sequence refresh()->browseCategory() lost
    // the browse and Discover stayed at zero rows forever.
    QString m_pendingCatalogKind; // "refresh" | "search" | "category"
    QString m_pendingCatalogArg;
    bool m_chainPending = false; // chained stage scheduled, not yet running
    bool m_pendingCheckTimer = false;
    bool m_forceUpdateCheck = false, m_forceSystemCheck = false;
    qint64 m_lastUpdateCheckStart = 0, m_lastSystemCheckStart = 0;
    bool m_systemPartial = false;     // last system check was incomplete
    QString m_systemCheckNote;        // why (AUR stage failed, ...)
    QVariantList m_previousAurRows;   // AUR rows before the AUR stage
    void schedulePendingChecks();
    void pruneUpdateRows(const QString& source, const QString& appId = QString());
    void failActiveQueueItem(const QString& reason);
    QString systemStatusLine() const;
    // Enrich rows with AppStream metadata (lazy first scan).
    QVariantList enrichRows(const QVariantList& rows);
    // After a search/category chain finishes: when browsing a
    // category, drop live rows whose metadata places them in a
    // different category + honest metadata coverage in the status.
    void finishResults();
    // Stamp installed:true on rows matching the installed list
    // (appId, appstreamId, or exact name, case-insensitive).
    // Discover/catalogue rows hardcoded installed:false and
    // Flatpak search rows carried no flag at all, so Explore
    // offered Get for apps already on the machine (Dec 22).
    QVariantList markInstalled(const QVariantList& rows) const;
    AppStreamIndex m_appStream;
    QStringList m_pendingCategoryCats; // AppStream cats being browsed
    void noteReboot(const QVariantList& rows);
    void finishSystemCheck(bool complete = true);
    bool m_busy = false;
    int m_progress = -1;
    QProcess m_proc;
    // Read-only job watchdog: a Flatpak search whose appstream
    // fetch blackholes (VMware NAT, captive portal) used to spin
    // Discover on "Loading..." forever -- no timeout existed.
    QTimer m_jobTimer;
    bool m_jobTimedOut = false;
    // Job instance counter: cancel()'s delayed kill binds to
    // this, not the job name -- a same-name job started within
    // the grace window must not inherit the kill (batch41).
    quint64 m_jobSeq = 0;
    // --- offline / cache / queue state ---
    bool m_online = true;            // meaningful only when known
    bool m_connectivityKnown = false;
    bool m_offlineForced = false;    // GLASS_STORE_OFFLINE QA override
    QVariantList m_queue;            // persisted queued actions
    QString m_activeQueueId;         // queue item the running job serves
    // The install/update currently running, so a network failure can
    // queue it for retry with its real source/remote/id.
    QString m_pendingJobKind, m_pendingJobSource, m_pendingJobRemote, m_pendingJobAppId;
    bool m_cancelledJob = false;
    bool m_loadingResults = false;
    // Category browse seeds results with the full catalogue
    // rows for the category, then live Arch/Flatpak stages
    // MERGE into them (deduped) instead of replacing them --
    // replacing was why Create showed only the first live
    // search batch. Plain search replaces, as before.
    bool m_mergeResults = false;
    QString m_updatesCheckedAt;
    bool m_triedLocalUpdateCheck = false;
    QString m_updateCheckError; // why checkupdates failed (not just 'network')
    bool m_archUpdateCheckFailed = false;
    bool m_updatesPartial = false; // last check covered only one source
    bool knownOffline() const { return m_connectivityKnown && !m_online; }
    void initConnectivity();
    void setOnline(bool online, bool known);
    // Restart latch + one-time removal of the pre-Dec-26
    // offline cache keys. Nothing catalogue-shaped is loaded.
    void initPersistedState();
    void loadQueue();
    void saveQueue();
    // Queue an install/update; returns the item id (deduped).
    QString enqueue(const QString& kind, const QString& source,
                    const QString& remote, const QString& appId,
                    const QString& label, const QString& lastError = QString(),
                    bool countAttempt = false);
    void processQueue();
    bool startQueued(const QVariantMap& item);
    // --- Settings download policy (metered gate + offload timer) ---
    // Re-read both shared prefs; refresh the metered state via
    // nmcli (cached briefly unless forced) and reconcile the
    // offload timer when the pref changed (or on startup).
    void refreshDownloadPolicy(bool forceMetered = false,
                               bool reconcileOffload = false);
    void reconcileOffloadTimer();
    bool m_allowMetered = false;   // Settings pref, default off
    bool m_offloadPref = false;    // Settings pref, default off
    StoreDownloadPolicy::MeteredState m_meteredState =
        StoreDownloadPolicy::MeteredState::Unknown;
    QString m_meteredDetail;       // device / why-unknown, verbatim-ish
    bool m_meteredForced = false;  // GLASS_STORE_METERED QA override
    qint64 m_meteredCheckedAt = 0; // ms epoch of last nmcli probe
    bool m_meteredPauseNotified = false;
    QString m_offloadStatus =
        QStringLiteral("Offload unused apps: not checked yet.");
    QFileSystemWatcher m_prefWatcher;
    // --- permissions state (separate process: never blocks installs) ---
    QProcess m_permProc;
    // Read-only step watchdog (batch43): a hung flatpak
    // info/remote-info/override --show wedged m_permBusy
    // forever -- the sheet spun on "Reading permissions..."
    // and every later sheet/toggle was refused. Armed per
    // read step in runNextPermissionStep(), stopped on
    // finished/FailedToStart so it can never leak into the
    // next sheet or the mutating edit proc (batch41 parity).
    QTimer m_permTimer;
    bool m_permTimedOut = false;
    bool m_permBusy = false;
    QVariantMap m_permissions;
    QList<QStringList> m_permSteps;  // remaining flatpak arg lists
    QStringList m_permStepLabels;
    QString m_permRaw, m_permTitle, m_permNote;
    QVariantList m_permRows;
    bool m_permMainOk = false;
    QString m_permAppId;        // sheet's app (editor target)
    bool m_permEditable = false; // installed Flatpak only
    QString m_permEffective;    // --show-permissions output (toggle state)
    QProcess m_permEditProc;
    QString m_permEditLabel;
    void runNextPermissionStep();
};
