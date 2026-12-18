#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QProcess>

// Vision Installer engine. Custom (NOT Calamares/archinstall).
// Safety contract:
//  - Dry-run is the default and touches nothing.
//  - A real install requires: root, an explicitly selected whole disk,
//    the typed confirmation token, and a fresh re-check that the disk
//    is not the live/system disk, not read-only, and >= 16 GiB.
//  - Every command is an argv list (no shell), logged before it runs.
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
    Q_INVOKABLE void refreshDisks();
    // Human-readable plan for the summary screen (also the dry-run log).
    Q_INVOKABLE QStringList planFor(const QString& diskPath,
                                    const QString& username) const;
    Q_INVOKABLE bool validUsername(const QString& u) const;
    // dryRun=true simulates. Real run: confirmToken must be "ERASE".
    Q_INVOKABLE bool startInstall(const QString& diskPath,
                                  const QString& fullName,
                                  const QString& username,
                                  const QString& password,
                                  const QString& timezone,
                                  const QString& language,
                                  bool dryRun,
                                  const QString& confirmToken);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void restartNow();
signals:
    void disksChanged();
    void stateChanged();
private:
    struct Step { QString label; QStringList argv; QString stdinData; };
    QList<Step> buildSteps(const QString& disk, const QString& fullName,
                           const QString& username, const QString& password,
                           const QString& timezone, const QString& language) const;
    QString diskRefusal(const QString& diskPath) const; // "" = allowed
    void appendLog(const QString& line);
    void runNextStep();
    void finish(bool ok, const QString& message);
    QVariantList m_disks;
    QList<Step> m_steps;
    int m_stepIndex = 0;
    bool m_dryRun = true;
    bool m_running = false, m_finished = false, m_failed = false;
    double m_progress = 0;
    QString m_status, m_log;
    QProcess* m_proc = nullptr;
};
