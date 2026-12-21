#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QProcess>
#include <QTimer>
#include "safety.h"

// Vision Installer engine. Custom (NOT Calamares/archinstall).
// Safety contract (Pratik, Dec 20: every useless safety check
// removed):
//  - No dry-run/preview and no typed confirmation: the Summary
//    "Erase and Install" button is the confirmation.
//  - The ONLY protected disk is the actual live ISO medium
//    (/run/archiso/bootmnt backing disk, safety.h). No serial/
//    WWN/by-id identity requirement or re-verification, no
//    read-only/in-use/too-small/unresolved refusal, no
//    installed-system disk protection. A stale target disk
//    (VISION_EFI at /efi, VISION_ROOT automounted, swap active)
//    is selectable and is unmounted/swapoff'd before erasing.
//    zram/ram/loop are never listed as disks. Cancel/failure
//    unmounts /mnt so a retry never wipefs a still-mounted disk.
//  - Every command is an argv list (no shell anywhere), logged
//    before it runs; file contents and the password travel on
//    stdin only. Input validation lives in safety.h.
class InstallerBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Installer)
    QML_SINGLETON
    Q_PROPERTY(QVariantList disks READ disks NOTIFY disksChanged)
    // Non-empty when the last refreshDisks lsblk run failed
    // (missing/timeout/crash/nonzero/unreadable): the disk list
    // is empty because it could not be read, NOT because there
    // are no disks. QML shows this instead of "No disks found."
    Q_PROPERTY(QString disksError READ disksError NOTIFY disksChanged)
    Q_PROPERTY(bool isRoot READ isRoot CONSTANT)
    Q_PROPERTY(bool running READ running NOTIFY stateChanged)
    Q_PROPERTY(bool finished READ finished NOTIFY stateChanged)
    Q_PROPERTY(bool failed READ failed NOTIFY stateChanged)
    Q_PROPERTY(double progress READ progress NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
    Q_PROPERTY(QString logText READ logText NOTIFY stateChanged)
    Q_PROPERTY(QStringList timezones READ timezones CONSTANT)
    Q_PROPERTY(QStringList languages READ languages CONSTANT)
    Q_PROPERTY(QString systemTimezone READ systemTimezone CONSTANT)
    Q_PROPERTY(QString systemLanguage READ systemLanguage CONSTANT)
    // 180+ language/region choices from QLocale: [{code, native,
    // english, country, rtl}] sorted pinned-first then native name.
    Q_PROPERTY(QVariantList locales READ locales CONSTANT)
    Q_PROPERTY(QStringList keyboards READ keyboards CONSTANT)
    Q_PROPERTY(int percent READ percent NOTIFY stateChanged)
    Q_PROPERTY(QString remainingText READ remainingText NOTIFY stateChanged)
    Q_PROPERTY(int stepIndex READ stepIndex NOTIFY stateChanged)
    Q_PROPERTY(int totalSteps READ totalSteps NOTIFY stateChanged)
    Q_PROPERTY(QStringList stepLabels READ stepLabels NOTIFY stateChanged)
    // Checklist row of the current phase (index into stepLabels),
    // NOT the raw step index: many steps share one label, and
    // comparing label rows to the raw index put checkmarks ahead
    // of reality (Pratik, Dec 21: Verifying active while the
    // status line said Downloading).
    Q_PROPERTY(int phaseIndex READ phaseIndex NOTIFY stateChanged)
    Q_PROPERTY(QString restartError READ restartError NOTIFY stateChanged)
    // Installer self-update (Pratik, Dec 21 19:52 IST): on
    // launch in the live session the installer checks the
    // dependency manifest and updates ITSELF before any disk
    // work, so nobody hand-runs pacman -Syu + logout-login to
    // get a fixed installer. State: "" (not live / not run),
    // checking, updating, current, offline, failed. Offline
    // or failure NEVER blocks installing with the bundled
    // build; the text says so honestly.
    Q_PROPERTY(QString selfUpdateState READ selfUpdateState
                   NOTIFY stateChanged)
    Q_PROPERTY(QString selfUpdateText READ selfUpdateText
                   NOTIFY stateChanged)
    // A Vision system already exists on a disk (VISION_EFI +
    // VISION_ROOT labels) while booted from install media:
    // the language screen must say so instead of silently
    // starting a fresh install (Pratik, Dec 21 19:54 IST --
    // restart booted the attached ISO again).
    Q_PROPERTY(bool alreadyInstalled READ alreadyInstalled
                   NOTIFY disksChanged)
    // The live install medium is still attached: Done/restart
    // warns to remove it, or firmware may boot it again.
    Q_PROPERTY(bool liveMediumPresent READ liveMediumPresent
                   NOTIFY disksChanged)
public:
    explicit InstallerBackend(QObject* parent = nullptr);
    QVariantList disks() const { return m_disks; }
    QString disksError() const { return m_disksError; }
    bool isRoot() const;
    bool running() const { return m_running; }
    bool finished() const { return m_finished; }
    bool failed() const { return m_failed; }
    double progress() const { return m_progress; }
    QString statusText() const {
        return m_statusDetail.isEmpty()
            ? m_status
            : m_status + QStringLiteral(" · ") + m_statusDetail;
    }
    QString logText() const { return m_log; }
    QStringList timezones() const;
    QStringList languages() const;
    QString systemTimezone() const;
    QString systemLanguage() const;
    QVariantList locales() const;
    QVariantList computeLocales() const;
    QStringList keyboards() const;
    int percent() const { return int(m_progress * 100 + 0.5); }
    QString remainingText() const;
    int stepIndex() const { return m_stepIndex; }
    int totalSteps() const { return m_steps.size(); }
    QStringList stepLabels() const;
    int phaseIndex() const { return m_phaseIndex; }
    QString restartError() const { return m_restartError; }
    QString selfUpdateState() const { return m_selfUpdateState; }
    QString selfUpdateText() const { return m_selfUpdateText; }
    bool alreadyInstalled() const { return m_alreadyInstalled; }
    bool liveMediumPresent() const { return m_liveMediumPresent; }
    Q_INVOKABLE void refreshDisks();
    // Human-readable plan for the summary screen.
    Q_INVOKABLE QStringList planFor(const QString& diskPath,
                                    const QString& username) const;
    Q_INVOKABLE bool validUsername(const QString& u) const;
    // Password symbols that move between keyboard layouts:
    // QML warns before install so sign-in cannot surprise.
    Q_INVOKABLE bool passwordLayoutSensitive(
        const QString& password) const;
    // A real run needs root; the selected disk is refused only
    // if it is the live ISO medium.
    Q_INVOKABLE bool startInstall(const QString& diskPath,
                                  const QString& fullName,
                                  const QString& username,
                                  const QString& password,
                                  const QString& timezone,
                                  const QString& language);
    // Disk Utility operations. op: erase|add|delete|resize|merge.
    // Same rule as install: root + not the live ISO medium.
    // Merge deletes the selected partition and grows the
    // previous one into its space.
    Q_INVOKABLE bool diskOp(const QString& op, const QString& diskPath,
                            const QString& partPath, double sizeGiB,
                            const QString& name);
    Q_INVOKABLE bool startInstall2(const QString& diskPath,
                                  const QString& fullName,
                                  const QString& username,
                                  const QString& password,
                                  const QString& hint,
                                  const QString& avatarColor,
                                  const QString& timezone,
                                  const QString& language,
                                  const QString& keyboard);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void restartNow();
signals:
    void disksChanged();
    void stateChanged();
private:
    struct Step { QString label; QStringList argv; QString stdinData;
                  // Optional argv run when argv fails; only its
                  // failure fails the install (bootctl without
                  // EFI variables, flatpak remote-add).
                  QString stdoutPath; // genfstab > fstab, no shell
                  QString cwd; // sha256sum -c inside the install repo
                  // Manifest flow steps are handled dynamically
                  // in runNextStep: fetch -> plan downloads ->
                  // verify -> pacstrap targets, re-fetching on
                  // a generation flip (safety.h).
                  int kind = 0; // 0 normal, 1 fetch manifest,
                                // 2 download, 3 verify checksums,
                                // 4 pacstrap (package-count progress)
                                // 5 EFI BootNext/BootOrder
                                // 6 verify sign-in (in-process)
                  double weight = 1;
                  bool destructive = false; // informational only
                  QStringList fallbackArgv; };
    QList<Step> buildSteps(const QString& disk, const QString& fullName,
                           const QString& username, const QString& password,
                           const QString& timezone, const QString& language,
                           const QString& hint = {},
                           const QString& avatarColor = {},
                           const QString& keyboard = {}) const;
    QString diskRefusal(const QString& diskPath) const; // "" = allowed
    QString accountError(const QString& fullName,
                         const QString& username,
                         const QString& password) const; // "" = ok
    void appendLog(const QString& line);
    // Live-update restart: if the glass-installer binary on
    // disk is no longer the running inode (pacman replaced it
    // while this window was open), re-exec self so the user
    // never keeps driving a stale installer (autostart+flock
    // otherwise keeps the old window forever). Never while an
    // install is running or after it finished.
    void checkForUpdatedBinary();
    // Self-update on launch (live session, root, once per
    // boot): fetch manifest -> compare glass-installer
    // version -> download+verify the listed self-update set
    // -> pacman -U -> checkForUpdatedBinary re-execs. Every
    // failure path proceeds with the bundled installer.
    void startSelfUpdateCheck();
    void runSelfUpdateStep(int phase, const QString& detail);
    void setSelfUpdate(const QString& state, const QString& text);
    void refreshInstalledDetection();
    void runNextStep();
    // Prove the installed system can sign in: account,
    // password state, home ownership, display manager,
    // graphical target, greeter theme/session/keymap.
    // Returns "" when verified, else the named reasons.
    QString verifyLogin(const QString& username) const;
    // Byte/count-based intra-step progress + smoothed ETA
    // (Dec 21 frozen-2% fix): a 500 ms poll sums downloaded
    // bytes against the manifest total; verify/pacstrap
    // fractions come from parsed output lines. Progress is
    // monotonic within a run; ETA derives from the smoothed
    // progress rate, never elapsed/percent.
    void resetProgress();
    void recomputeProgress();
    void pollProgress();
    void noteOutputLines(const QString& chunk, bool flush);
    void finish(bool ok, const QString& message);
    // Detach the target disk before any destructive step:
    // /mnt tree, stale VISION automounts, ESP at /efi, other
    // target mounts, target swap. Aborts the run if busy.
    void prependMntUnmount(const QString& diskPath);
    bool diskMntMounted(const QString& diskPath) const;
    // Dependency-manifest install source (safety.h): fetch
    // the manifest fresh from GitHub at install start, install
    // exactly what it lists, re-fetch + resume on a generation
    // flip. Local ISO repo is offline fallback only.
    installer_safety::InstallSource resolveInstallSource();
    installer_safety::InstallSource m_installSource;
    QString m_localRepoDir; // verified offline fallback, or ""
    installer_safety::InstallManifest m_localManifest;
    int m_manifestAttempts = 0;
    bool m_triedMirror = false;
    installer_safety::InstallManifest m_lastManifest;
    // Insert download/verify/conf steps for a fetched (or
    // local) manifest and point pacstrap at its targets.
    void planManifestSteps(
        const installer_safety::InstallManifest& manifest,
        const QString& repoDir, bool download);
    void insertFetchManifestStep();
    QVariantList m_disks;
    QString m_disksError;
    QList<Step> m_steps;
    int m_stepIndex = 0;
    // This run mounted the target tree under /mnt (real install
    // only): finish() must unmount it on cancel/failure.
    bool m_targetMounted = false;
    bool m_running = false, m_finished = false, m_failed = false;
    double m_progress = 0;
    double m_stepFraction = 0; // intra-step, 0..1
    int m_phaseIndex = -1;     // monotonic checklist row
    qint64 m_dlBytes = 0, m_dlTotalBytes = 0;
    double m_byteRate = 0;     // EMA bytes/sec (download)
    double m_progressRate = 0; // EMA progress/sec (ETA)
    int m_rateSamples = 0;
    qint64 m_lastPollMs = 0, m_lastDlBytes = 0;
    double m_lastPollProgress = 0;
    int m_verifiedFiles = 0;
    QString m_lineBuffer;      // partial output line
    QTimer* m_pollTimer = nullptr;
    QString m_status, m_statusDetail, m_log, m_restartError;
    QString m_selfUpdateState, m_selfUpdateText;
    bool m_alreadyInstalled = false;
    bool m_liveMediumPresent = false;
    QProcess* m_selfUpdateProc = nullptr;
    // Tail of the current step's output, for surfacing the
    // real error line when a step fails.
    QString m_stepOutput;
    qint64 m_startedMs = 0;
    QProcess* m_proc = nullptr;
};
