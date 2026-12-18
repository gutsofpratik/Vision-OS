#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QProcess>
#include <QString>
#include <QVariantList>
// Capture via spectacle when installed (portal capture is the planned
// native path, labelled as such — never faked). Capture is async so
// the delay countdown stays live and can be cancelled; a cancelled or
// failed capture removes any partial file. Annotation is native QML
// Canvas over the captured file and saves a separate "-annotated" PNG
// — the capture itself is never modified. Recent captures are the
// real files in ~/Pictures, newest first.
class ShotBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Shot)
    QML_SINGLETON
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool isError READ isError NOTIFY changed)
    Q_PROPERTY(QString lastFile READ lastFile NOTIFY changed)
    Q_PROPERTY(QString lastName READ lastName NOTIFY changed)
    Q_PROPERTY(QString lastInfo READ lastInfo NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(QVariantList recents READ recents NOTIFY changed)
public:
    explicit ShotBackend(QObject* parent = nullptr);
    QString status() const { return m_status; }
    bool isError() const { return m_isError; }
    QString lastFile() const { return m_lastFile; }
    QString lastName() const;
    QString lastInfo() const { return m_lastInfo; }
    bool busy() const { return m_busy; }
    bool available() const { return m_available; }
    QVariantList recents() const { return m_recents; }
    Q_INVOKABLE void capture(const QString& mode, int delaySeconds,
                             bool copyAfter = false);
    Q_INVOKABLE void cancelCapture();
    Q_INVOKABLE bool openExisting(const QString& path); // annotate an existing image
    Q_INVOKABLE QString annotatedPath() const;          // free "-annotated" name beside lastFile
    Q_INVOKABLE void noteSaved(const QString& path, bool ok);
    // Crop export: free "-cropped" name beside lastFile, then crop a
    // normalised rect (0..1 of the source image) out of srcPath into
    // destPath at source resolution. The source is never modified;
    // deleteSource removes a throwaway intermediate (the annotated
    // stage grab) only after a successful crop.
    Q_INVOKABLE QString croppedPath() const;
    Q_INVOKABLE bool cropToFile(const QString& srcPath,
                                const QString& destPath,
                                double nx, double ny, double nw, double nh,
                                bool deleteSource = false);
    Q_INVOKABLE void noteCropped(const QString& path, bool ok);
    Q_INVOKABLE void refreshRecents();
    Q_INVOKABLE void openPictures();
    // Copy an image file to the system clipboard (real QClipboard).
    Q_INVOKABLE bool copyToClipboard(const QString& path);
    Q_INVOKABLE bool revealInFolder(const QString& path);
    Q_INVOKABLE bool moveToTrash(const QString& path);
signals: void changed();
private:
    QString expand(const QString& p) const;
    void setStatus(const QString& text, bool error);
    void describeLast();
    QString m_status, m_lastFile, m_lastInfo, m_pendingFile;
    QVariantList m_recents;
    bool m_busy = false, m_isError = false, m_available = false;
    bool m_cancelled = false;
    bool m_copyAfter = false;
    QProcess m_proc;
};
