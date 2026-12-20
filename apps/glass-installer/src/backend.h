#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QProcess>
#include "safety.h"

// Vision Installer engine. Custom (NOT Calamares/archinstall).
// Safety contract:
//  - No dry-run/preview and no typed confirmation (Pratik,
//    Dec 20): the Summary "Erase and Install" button is the
//    confirmation. Safety is root + protected-disk checks.
//  - A real install requires: root, an explicitly selected whole
//    disk, and a fresh re-check of the protected-disk rule
//    (safety.h): live ISO session protects ONLY the ISO medium
//    disk — stale target mounts/swap (/efi ESP, VISION_*
//    automounts, /mnt tree) are detached before erasing, never
//    a refusal; installed session protects /, /boot, ESP and
//    real-disk swap. Disk must not be read-only and >= 16 GiB.
//    zram/ram/loop are never listed as disks. The identity
//    frozen at selection (path + exact size + model, plus
//    serial/WWN/by-id when the disk reports them — VMware
//    disks often report none and must still install) is
//    re-verified at entry and again immediately before the
//    first destructive step (batch22 P1-1): a renamed/swapped
//    device is refused before anything is touched.
//    Cancel/failure unmounts /mnt so a retry never wipefs a
//    still-mounted disk.
//  - Every command is an argv list (no shell anywhere), logged
//    before it runs; file contents and the password travel on
//    stdin only. Input validation lives in safety.h.
class InstallerBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Installer)
    QML_SINGLETON
    Q_PROPERTY(QVariantList disks READ disks NOTIFY disksChanged)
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
    Q_PROPERTY(QString restartError READ restartError NOTIFY stateChanged)
public:
    explicit InstallerBackend(QObject* parent = nullptr);
    QVariantList disks() const { return m_disks; }
    bool isRoot() const;
    bool running() const { return m_running; }
    bool finished() const { return m_finished; }
    bool failed() const { return m_failed; }
    double progress() const { return m_progress; }
    QString statusText() const { return m_status; }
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
    QString restartError() const { return m_restartError; }
    Q_INVOKABLE void refreshDisks();
    // Human-readable plan for the summary screen.
    Q_INVOKABLE QStringList planFor(const QString& diskPath,
                                    const QString& username) const;
    Q_INVOKABLE bool validUsername(const QString& u) const;
    // A real run needs root + protected-disk re-check. The
    // expected* args are the identity frozen by the UI at
    // selection time: path + exact size always, model and
    // serial/WWN/by-id when reported (absent serial/WWN on a
    // virtual disk never blocks; a changed one refuses).
    Q_INVOKABLE bool startInstall(const QString& diskPath,
                                  const QString& fullName,
                                  const QString& username,
                                  const QString& password,
                                  const QString& timezone,
                                  const QString& language,
                                  const QString& expectedSerial,
                                  const QString& expectedWwn,
                                  const QString& expectedById,
                                  double expectedSizeBytes,
                                  const QString& expectedModel);
    // Disk Utility operations. op: erase|add|delete|resize|merge.
    // Guarded exactly like install: root + fresh protected-disk
    // re-check + frozen-identity re-verify. Merge deletes the
    // selected partition and grows the previous one into its space.
    Q_INVOKABLE bool diskOp(const QString& op, const QString& diskPath,
                            const QString& partPath, double sizeGiB,
                            const QString& name,
                            const QString& expectedSerial,
                            const QString& expectedWwn,
                            const QString& expectedById,
                            double expectedSizeBytes,
                            const QString& expectedModel);
    Q_INVOKABLE bool startInstall2(const QString& diskPath,
                                  const QString& fullName,
                                  const QString& username,
                                  const QString& password,
                                  const QString& hint,
                                  const QString& avatarColor,
                                  const QString& timezone,
                                  const QString& language,
                                  const QString& keyboard,
                                  const QString& expectedSerial,
                                  const QString& expectedWwn,
                                  const QString& expectedById,
                                  double expectedSizeBytes,
                                  const QString& expectedModel);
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
                  double weight = 1;
                  // wipefs/sgdisk/mkfs/resize: the frozen identity
                  // is re-verified immediately before the first
                  // such step runs (once per run).
                  bool destructive = false;
                  QStringList fallbackArgv; };
    QList<Step> buildSteps(const QString& disk, const QString& fullName,
                           const QString& username, const QString& password,
                           const QString& timezone, const QString& language,
                           const QString& hint = {},
                           const QString& avatarColor = {},
                           const QString& keyboard = {}) const;
    QString diskRefusal(const QString& diskPath) const; // "" = allowed
    // "" = the fresh probe is the selected disk. Compares the
    // identity frozen at selection against m_disks (call after
    // refreshDisks()); user-facing refusal otherwise.
    QString identityRefusal(
        const installer_safety::DiskIdentity& expected) const;
    QString accountError(const QString& fullName,
                         const QString& username,
                         const QString& password) const; // "" = ok
    void appendLog(const QString& line);
    void runNextStep();
    void finish(bool ok, const QString& message);
    // Detach the target disk before any destructive step:
    // /mnt tree, stale VISION automounts, ESP at /efi, other
    // target mounts, target swap. Aborts the run if busy.
    void prependMntUnmount(const QString& diskPath);
    bool diskMntMounted(const QString& diskPath) const;
    QVariantList m_disks;
    QList<Step> m_steps;
    int m_stepIndex = 0;
    // This run mounted the target tree under /mnt (real install
    // only): finish() must unmount it on cancel/failure.
    bool m_targetMounted = false;
    // Identity frozen at selection for the current run, and
    // whether the pre-destructive re-verify already passed.
    installer_safety::DiskIdentity m_expectedIdentity;
    bool m_identityVerified = false;
    bool m_running = false, m_finished = false, m_failed = false;
    double m_progress = 0;
    QString m_status, m_log, m_restartError;
    qint64 m_startedMs = 0;
    QProcess* m_proc = nullptr;
};
