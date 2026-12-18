#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QProcess>
#include <QStringList>
#include <QVariantList>
// List / extract / create via the real tools (unzip+zip, tar, 7z).
// Contents are parsed into table rows (name / kind / size) from each
// tool's verbose listing. Create refuses to overwrite an existing
// archive; extract first lists entries and refuses absolute, drive-
// letter, backslash or ".." component paths, device/fifo entries, and
// link entries that point outside or that later entries write through.
// Jobs are async with line/percent progress and a real cancel; a failed
// or cancelled create removes its partial archive, a failed extract
// says partial files may remain. Missing tool or non-zero exit is
// reported with the tool's own stderr — never a silent success.
// Password-protected archives are not supported and are not faked.
class ArchiveBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Arc)
    QML_SINGLETON
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool isError READ isError NOTIFY changed)
    Q_PROPERTY(QStringList entries READ entries NOTIFY changed)
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString jobLabel READ jobLabel NOTIFY changed)
    Q_PROPERTY(int progressLines READ progressLines NOTIFY changed)
    Q_PROPERTY(int progressPercent READ progressPercent NOTIFY changed)
    Q_PROPERTY(QString archiveName READ archiveName NOTIFY changed)
    Q_PROPERTY(QString archiveInfo READ archiveInfo NOTIFY changed)
    Q_PROPERTY(QString totalText READ totalText NOTIFY changed)
    Q_PROPERTY(int unsafeCount READ unsafeCount NOTIFY changed)
    Q_PROPERTY(QVariantList sources READ sources NOTIFY changed)
    Q_PROPERTY(QString sourcesTotalText READ sourcesTotalText NOTIFY changed)
public:
    explicit ArchiveBackend(QObject* parent = nullptr);
    QString status() const { return m_status; }
    bool isError() const { return m_isError; }
    QStringList entries() const { return m_entries; }
    QVariantList rows() const { return m_rows; }
    bool busy() const { return m_busy; }
    QString jobLabel() const { return m_job; }
    int progressLines() const { return m_progressLines; }
    int progressPercent() const { return m_progressPercent; }
    QString archiveName() const { return m_archiveName; }
    QString archiveInfo() const { return m_archiveInfo; }
    QString totalText() const { return m_totalText; }
    int unsafeCount() const { return m_unsafeCount; }
    QVariantList sources() const { return m_sourceRows; }
    QString sourcesTotalText() const { return m_sourcesTotalText; }
    Q_INVOKABLE void list(const QString& path);
    Q_INVOKABLE void extract(const QString& path, bool intoNewFolder);
    // Integrity test with the format's own tool (unzip -t / tar read
    // through / 7z t); on success the status carries the SHA-256.
    Q_INVOKABLE void verify(const QString& path);
    // Format from extension: .zip, .tar, .tar.gz/.tgz, .tar.xz, .tar.bz2, .7z
    Q_INVOKABLE void create(const QString& archivePath, const QStringList& sources);
    Q_INVOKABLE void createFromSources(const QString& archivePath);
    Q_INVOKABLE void addSources(const QStringList& paths); // paths or file:// URLs
    Q_INVOKABLE void removeSource(int index);
    Q_INVOKABLE void clearSources();
    Q_INVOKABLE bool isArchivePath(const QString& path) const;
    // Exact folder extract() would write into (new-folder suffix
    // resolved against the real filesystem), for an honest preview.
    Q_INVOKABLE QString extractDestination(const QString& path,
                                           bool intoNewFolder) const;
    Q_INVOKABLE bool destinationExists(const QString& path) const;
    Q_INVOKABLE void cancel();
signals: void changed();
private:
    enum class Job { None, List, Extract, Create, Verify };
    QString expand(const QString& p) const;
    QString formatOf(const QString& path) const; // zip | tar | 7z
    bool toolFor(const QString& path, QString& exe, QStringList& listArgs,
                 QStringList& extractArgs, const QString& dest) const;
    // Parse a verbose listing into rows/entries; returns unsafe count.
    int parseListing(const QString& format, const QString& output,
                     QVariantList& rows, QStringList& names,
                     qint64& totalBytes) const;
    QString unsafeReason(const QVariantList& rows) const; // "" when safe
    void setStatus(const QString& text, bool error);
    void runJob(Job job, const QString& exe, const QStringList& args,
                const QString& what, const QString& successStatus);
    void rebuildSourceRows();
    QString m_status, m_job, m_success, m_archiveName, m_archiveInfo;
    QString m_totalText, m_sourcesTotalText, m_pendingArchive;
    QString m_partialPath; // create target to remove on failure/cancel
    QString m_outBuffer, m_errBuffer;
    QStringList m_entries, m_sourcePaths;
    QVariantList m_rows, m_sourceRows;
    bool m_busy = false, m_isError = false, m_cancelled = false;
    int m_progressLines = 0, m_progressPercent = -1, m_unsafeCount = 0;
    Job m_jobKind = Job::None;
    QProcess m_proc;
};
