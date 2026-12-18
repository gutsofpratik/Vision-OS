#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QProcess>
#include <QString>
#include <QVariantList>

// Volumes from /proc/mounts + statvfs (mounted) merged with lsblk
// (labels, removable/transport, unmounted filesystems). Mount,
// unmount and eject go through udisksctl when present, else gio /
// eject, and report the tool's own error verbatim — nothing is
// faked. System volumes (/, /usr, /home, …) are refused in the
// backend itself, not just greyed out in QML. SMART is only ever
// reported from a real smartctl run; when smartctl is missing or the
// device cannot answer, the UI says exactly that. This app never
// formats or repartitions anything.
class DisksBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Disks)
    QML_SINGLETON
    Q_PROPERTY(QVariantList mounts READ mounts NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool isError READ isError NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString smartStatus READ smartStatus NOTIFY changed)
    Q_PROPERTY(QString smartDetail READ smartDetail NOTIFY changed)
    Q_PROPERTY(QString smartDevice READ smartDevice NOTIFY changed)
public:
    explicit DisksBackend(QObject* parent = nullptr);
    QVariantList mounts() const { return m_mounts; }
    QString error() const { return m_error; }
    QString status() const { return m_status; }
    bool isError() const { return m_isError; }
    bool busy() const { return m_busy; }
    QString smartStatus() const { return m_smartStatus; }
    QString smartDetail() const { return m_smartDetail; }
    QString smartDevice() const { return m_smartDevice; }
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void mountVolume(const QString& device);
    Q_INVOKABLE void unmountVolume(const QString& device);
    Q_INVOKABLE void ejectVolume(const QString& device);
    Q_INVOKABLE void checkSmart(const QString& device);
    // Destructive Disk Utility actions are never executed by this app:
    // system volumes are refused outright, and other volumes get an
    // honest not-implemented refusal after QML confirmation.
    Q_INVOKABLE void destructiveAction(const QString& action,
                                       const QString& device);
signals:
    void changed();
private:
    QVariantMap findVolume(const QString& device) const;
    bool guardRemovable(const QVariantMap& vol, const QString& action);
    void runAction(const QString& exe, const QStringList& args,
                   const QString& what, const QString& success,
                   const QString& thenEjectDevice = QString());
    void setStatus(const QString& text, bool error);
    QVariantList m_mounts; // maps: name, group, device, mountPoint, …
    QString m_error, m_status, m_smartStatus, m_smartDetail, m_smartDevice;
    QString m_job, m_success, m_thenEject;
    bool m_busy = false, m_isError = false, m_smartJob = false;
    QProcess m_proc;
    QMetaObject::Connection m_finishedConn;
};
