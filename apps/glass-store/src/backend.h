#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QProcess>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include "appstream.h"
// Store backend: real Flatpak remote search / remote-info / dry-run /
// per-user install / uninstall (with leftover scan) / update, streamed
// progress and exact stderr. No fake catalogue, no fake installs.
// Compatibility: local verdict (lane/score/blockers) from file type, then
// universal routing to the real lane tool when present (flatpak, Wine,
// Waydroid, Darling-experimental); missing tools are named, never faked.
class StoreBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Store)
    QML_SINGLETON
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QVariantList installed READ installed NOTIFY changed)
    Q_PROPERTY(QVariantList results READ results NOTIFY changed)
    Q_PROPERTY(QVariantList updates READ updates NOTIFY changed)
    Q_PROPERTY(QVariantList categories READ categories CONSTANT)
    Q_PROPERTY(QVariantList lanes READ lanes NOTIFY changed)
    Q_PROPERTY(QString jobOutput READ jobOutput NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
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
    Q_PROPERTY(bool snapshotAvailable READ snapshotAvailable NOTIFY changed)
    Q_PROPERTY(bool rebootRecommended READ rebootRecommended NOTIFY changed)
    Q_PROPERTY(QString appStreamStatus READ appStreamStatus NOTIFY changed)
    Q_PROPERTY(int appStreamCount READ appStreamCount NOTIFY changed)
public:
    explicit StoreBackend(QObject* parent = nullptr);
    QString status() const { return m_status; }
    QVariantList installed() const { return m_installed; }
    QVariantList results() const { return m_results; }
    QVariantList updates() const { return m_updates; }
    QVariantList categories() const;
    QVariantList lanes() const;
    QString jobOutput() const { return m_output; }
    bool busy() const { return m_busy; }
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
    bool snapshotAvailable() const;
    bool rebootRecommended() const { return m_rebootRecommended; }
    QString appStreamStatus() const { return m_appStream.status(); }
    int appStreamCount() const { return m_appStream.componentCount(); }
    Q_INVOKABLE void refresh();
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
signals: void changed();
private:
    void run(const QStringList& args, const QString& what,
             const QString& exe = QString(), const QStringList& env = {});
    QString m_exe, m_pacman, m_aur, m_status, m_output, m_parseOutput, m_job, m_jobExe;
    QString m_chainQuery; bool m_appendStage = false;
    QVariantList m_installed, m_updates, m_results, m_remotes;
    QVariantList m_systemUpdates;
    QStringList m_archRepos;
    QString m_snapshotStatus = QStringLiteral("Snapshot status not checked yet.");
    bool m_rebootRecommended = false;
    bool m_pendingSystemCheck = false, m_pendingUpdateCheck = false;
    QString systemStatusLine() const;
    // Enrich rows with AppStream metadata (lazy first scan).
    QVariantList enrichRows(const QVariantList& rows);
    // After a search/category chain finishes: category-matching rows
    // first (when browsing) + honest metadata coverage in the status.
    void finishResults();
    AppStreamIndex m_appStream;
    QStringList m_pendingCategoryCats; // AppStream cats being browsed
    void noteReboot(const QVariantList& rows);
    void finishSystemCheck();
    bool m_busy = false;
    int m_progress = -1;
    QProcess m_proc;
};
