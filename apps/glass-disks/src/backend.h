#pragma once
#include <QMap>
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QProcess>
#include <QString>
#include <QTimer>
#include <QVariantList>

// Volumes from /proc/mounts + statvfs (mounted) merged with lsblk
// (labels, removable/transport, unmounted filesystems). lsblk runs
// asynchronously: refresh() rebuilds from /proc/mounts immediately
// with the last known lsblk data, then merges fresh lsblk output
// when it lands (5 s timeout, killed and reported via `refreshing`
// clearing — the UI thread never blocks on it). Mount, unmount and
// eject go through udisksctl when present, else gio / eject, and
// report the tool's own error verbatim — nothing is faked. Action
// jobs carry a timeout (120 s; 30 s for SMART) and a real cancel;
// a timed-out or cancelled job says so and refreshes volume state
// rather than claiming success or failure it cannot know. System
// volumes (/, /usr, /home, …) are refused in the backend itself,
// not just greyed out in QML. SMART is only ever reported from a
// real smartctl run; when smartctl is missing or the device cannot
// answer, the UI says exactly that. This app never formats or
// repartitions anything.
class DisksBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Disks)
    QML_SINGLETON
    Q_PROPERTY(QVariantList mounts READ mounts NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool isError READ isError NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool refreshing READ refreshing NOTIFY changed)
    Q_PROPERTY(QString smartStatus READ smartStatus NOTIFY changed)
    Q_PROPERTY(QString smartDetail READ smartDetail NOTIFY changed)
    Q_PROPERTY(QString smartDevice READ smartDevice NOTIFY changed)
public:
    explicit DisksBackend(QObject* parent = nullptr);
    ~DisksBackend() override; // stops any running tool processes
    QVariantList mounts() const { return m_mounts; }
    QString error() const { return m_error; }
    QString status() const { return m_status; }
    bool isError() const { return m_isError; }
    bool busy() const { return m_busy; }
    bool refreshing() const { return m_lsblkRunning; }
    QString smartStatus() const { return m_smartStatus; }
    QString smartDetail() const { return m_smartDetail; }
    QString smartDevice() const { return m_smartDevice; }
    Q_INVOKABLE void refresh();
    // Kill the running mount/unmount/eject/SMART job. The tool may
    // already have acted, so the status says state was refreshed
    // instead of claiming the action did or did not happen.
    Q_INVOKABLE void cancelAction();
    // mountPoint disambiguates volumes sharing one device (btrfs
    // subvolumes / and /home): device alone would act on whichever
    // row happens to be listed first. Empty = first match (legacy).
    Q_INVOKABLE void mountVolume(const QString& device,
                                 const QString& mountPoint = QString());
    Q_INVOKABLE void unmountVolume(const QString& device,
                                   const QString& mountPoint = QString());
    Q_INVOKABLE void ejectVolume(const QString& device,
                                 const QString& mountPoint = QString());
    Q_INVOKABLE void checkSmart(const QString& device,
                                const QString& mountPoint = QString());
    // Open the mounted volume in the file manager (macOS Disk
    // Utility has no such button, Finder does the browsing — this
    // is the honest bridge). Unmounted/unknown volumes are refused
    // with the reason in status; nothing is mounted implicitly.
    Q_INVOKABLE void revealVolume(const QString& device,
                                  const QString& mountPoint = QString());
    // Copy text (mount point / device / UUID / info block) to the
    // clipboard; status confirms exactly what was copied. Without
    // a GUI clipboard it says so instead of claiming success.
    Q_INVOKABLE void copyText(const QString& text, const QString& what);
    // Plain-text volume summary for Copy Volume Info; "" if unknown.
    Q_INVOKABLE QString volumeInfoText(const QString& device,
                                       const QString& mountPoint = QString()) const;
    // Destructive Disk Utility actions are never executed by this app:
    // system volumes are refused outright, and other volumes get an
    // honest not-implemented refusal after QML confirmation.
    Q_INVOKABLE void destructiveAction(const QString& action,
                                       const QString& device,
                                       const QString& mountPoint = QString());
signals:
    void changed();
private:
    struct BlockInfo {
        QString label, fstype, model, transport, type, uuid;
        QString parentPath, parentName, mountPoint;
        qint64 size = 0;
        bool removable = false, readOnly = false;
    };
    QVariantMap findVolume(const QString& device,
                           const QString& mountPoint = QString()) const;
    bool guardRemovable(const QVariantMap& vol, const QString& action);
    void runAction(const QString& exe, const QStringList& args,
                   const QString& what, const QString& success,
                   const QString& thenEjectDevice = QString(),
                   const QString& thenEjectMount = QString());
    void setStatus(const QString& text, bool error);
    void rebuildMounts(); // /proc/mounts + cached lsblk, synchronous
    void startLsblk();    // async lsblk; merges + rebuilds on finish
    QVariantList m_mounts; // maps: name, group, device, mountPoint, …
    QMap<QString, BlockInfo> m_blocks; // last good lsblk output
    QString m_error, m_status, m_smartStatus, m_smartDetail, m_smartDevice;
    QString m_job, m_success, m_thenEject, m_thenEjectMount;
    bool m_busy = false, m_isError = false, m_smartJob = false;
    bool m_lsblkRunning = false, m_lsblkPending = false;
    bool m_jobCancelled = false, m_jobTimedOut = false;
    int m_jobTimeoutSecs = 0;
    QProcess m_proc, m_lsblkProc;
    QTimer m_lsblkTimer, m_jobTimer;
    QMetaObject::Connection m_finishedConn;
};
