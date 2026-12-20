#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QProcess>

// Vision Installer engine. Custom (NOT Calamares/archinstall).
// Safety contract:
//  - Dry-run/preview is dev/QA only, one backend-parsed switch
//    (VISION_INSTALLER_DRY_RUN, safety.h): env on means this
//    process writes nothing — real runs are refused; env off
//    means simulation is refused. QML only reads dryRunAllowed.
//    The shipped root installer never sees the variable
//    (pkexec scrubs env; glass-installer-root refuses it).
//  - A real install requires: root, an explicitly selected whole disk,
//    the typed confirmation token, and a fresh re-check that the disk
//    is not the live/system disk (resolved through LUKS/LVM mapper
//    layers to the physical disk), has no mounted partition or
//    active swap outside the installer's own /mnt tree, is not
//    read-only, and >= 16 GiB. Cancel/failure unmounts /mnt so a
//    retry never wipefs a still-mounted disk.
//  - Every command is an argv list (no shell anywhere), logged
//    before it runs; file contents and the password travel on
//    stdin only. Input validation lives in safety.h.
class InstallerBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Installer)
    QML_SINGLETON
    Q_PROPERTY(QVariantList disks READ disks NOTIFY disksChanged)
    Q_PROPERTY(bool isRoot READ isRoot CONSTANT)
    // Dry-run simulation is dev/QA only (single env opt-in,
    // backend-enforced); the shipped installer never exposes it.
    Q_PROPERTY(bool dryRunAllowed READ dryRunAllowed CONSTANT)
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
public:
    explicit InstallerBackend(QObject* parent = nullptr);
    QVariantList disks() const { return m_disks; }
    bool isRoot() const;
    bool dryRunAllowed() const;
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
    Q_INVOKABLE void refreshDisks();
    // Human-readable plan for the summary screen (also the dry-run log).
    Q_INVOKABLE QStringList planFor(const QString& diskPath,
                                    const QString& username) const;
    Q_INVOKABLE bool validUsername(const QString& u) const;
    // dryRun must match the backend preview state (dryRunGate);
    // a real run needs root + confirmToken "ERASE".
    Q_INVOKABLE bool startInstall(const QString& diskPath,
                                  const QString& fullName,
                                  const QString& username,
                                  const QString& password,
                                  const QString& timezone,
                                  const QString& language,
                                  bool dryRun,
                                  const QString& confirmToken);
    // Disk Utility operations. op: erase|add|delete|resize|merge.
    // Guarded exactly like install: preview gate first; real needs root +
    // typed ERASE + fresh protected-disk re-check. Merge deletes the
    // selected partition and grows the previous one into its space.
    Q_INVOKABLE bool diskOp(const QString& op, const QString& diskPath,
                            const QString& partPath, double sizeGiB,
                            const QString& name, bool dryRun,
                            const QString& confirmToken);
    Q_INVOKABLE bool startInstall2(const QString& diskPath,
                                  const QString& fullName,
                                  const QString& username,
                                  const QString& password,
                                  const QString& hint,
                                  const QString& avatarColor,
                                  const QString& timezone,
                                  const QString& language,
                                  const QString& keyboard,
                                  bool dryRun,
                                  const QString& confirmToken);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void restartNow();
signals:
    void disksChanged();
    void stateChanged();
private:
    struct Step { QString label; QStringList argv; QString stdinData;
                  QString stdoutPath; // genfstab > fstab, no shell
                  double weight = 1; };
    QList<Step> buildSteps(const QString& disk, const QString& fullName,
                           const QString& username, const QString& password,
                           const QString& timezone, const QString& language,
                           const QString& hint = {},
                           const QString& avatarColor = {},
                           const QString& keyboard = {}) const;
    // True when the dry-run gate (safety.h) refuses this run;
    // finish() has already reported why. Checked first in every
    // destructive entry point.
    bool dryRunRefused(bool dryRun);
    QString diskRefusal(const QString& diskPath) const; // "" = allowed
    QString accountError(const QString& fullName,
                         const QString& username,
                         const QString& password) const; // "" = ok
    void appendLog(const QString& line);
    void runNextStep();
    void finish(bool ok, const QString& message);
    // Prepend "umount -R /mnt" when a previous attempt left the
    // target tree mounted; runs before any destructive step and
    // aborts the run if the tree is busy.
    void prependMntUnmount();
    bool diskMntMounted(const QString& diskPath) const;
    QVariantList m_disks;
    QList<Step> m_steps;
    int m_stepIndex = 0;
    bool m_dryRun = true;
    // This run mounted the target tree under /mnt (real install
    // only): finish() must unmount it on cancel/failure.
    bool m_targetMounted = false;
    bool m_running = false, m_finished = false, m_failed = false;
    double m_progress = 0;
    QString m_status, m_log;
    qint64 m_startedMs = 0;
    QProcess* m_proc = nullptr;
};
