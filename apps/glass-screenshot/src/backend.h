#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QProcess>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QFileInfo>
#include "captureoptions.h"
// Capture via spectacle when installed (portal capture is the planned
// native path, labelled as such — never faked). Capture is async so
// the delay countdown stays live and can be cancelled; a cancelled or
// failed capture removes any partial file. Full-screen and
// active-window captures are bounded (the chosen delay, at most
// 60 s, plus the capture itself), so a hung spectacle is
// watchdog-killed instead of wedging busy forever; region capture
// legitimately waits for the user's selection and carries no
// watchdog; window-under-cursor and on-click captures likewise
// wait for the user. Annotation is native QML
// Canvas over the captured file and saves a separate "-annotated" PNG
// — the capture itself is never modified. Recent captures are the
// real files in the chosen save folder, newest first. Capture
// Options (Save to / Include Mouse Pointer / Copy after capture,
// macOS Options-menu grammar) live in captureoptions.* and persist
// in QSettings; annotated/cropped copies always land beside their
// source image, wherever that is.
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
    // Capture Options (persisted; see captureoptions.h).
    Q_PROPERTY(QString saveLocation READ saveLocation NOTIFY changed)
    Q_PROPERTY(QString saveLocationLabel READ saveLocationLabel NOTIFY changed)
    Q_PROPERTY(bool includePointer READ includePointer NOTIFY changed)
    Q_PROPERTY(bool copyAfter READ copyAfter NOTIFY changed)
    Q_PROPERTY(bool includeDecorations READ includeDecorations NOTIFY changed)
    Q_PROPERTY(bool onClick READ onClick NOTIFY changed)
    Q_PROPERTY(bool includePopupParents READ includePopupParents NOTIFY changed)
    Q_PROPERTY(QVariantList locations READ locations NOTIFY changed)
    // Human folder name only -- the full path never reaches QML.
    Q_PROPERTY(QString customDirLabel READ customDirLabel NOTIFY changed)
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
    QString saveLocation() const { return m_options.saveLocation; }
    QString saveLocationLabel() const;
    QString saveDir() const;
    bool includePointer() const { return m_options.includePointer; }
    bool copyAfter() const { return m_options.copyAfter; }
    bool includeDecorations() const { return m_options.includeDecorations; }
    bool onClick() const { return m_options.onClick; }
    bool includePopupParents() const { return m_options.includePopupParents; }
    QVariantList locations() const; // [{key,label,checked}] menu order
    QString customDirLabel() const {
        return QFileInfo(m_options.customDir).fileName();
    }
    Q_INVOKABLE void setSaveLocation(const QString& key);
    // Options > Other Folder…: validate + create the folder, then
    // make it the save location. False (status says why) for a
    // file, an uncreatable or unwritable folder -- the previous
    // location stays in force, nothing is silently redirected.
    Q_INVOKABLE bool setCustomSaveFolder(const QString& url);
    Q_INVOKABLE void setIncludePointer(bool on);
    Q_INVOKABLE void setCopyAfter(bool on);
    Q_INVOKABLE void setIncludeDecorations(bool on);
    Q_INVOKABLE void setOnClick(bool on);
    Q_INVOKABLE void setIncludePopupParents(bool on);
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
    Q_INVOKABLE void openSaveFolder();
    Q_INVOKABLE void openPictures(); // alias of openSaveFolder (old QML)
    // Copy an image file to the system clipboard (real QClipboard).
    Q_INVOKABLE bool copyToClipboard(const QString& path);
    Q_INVOKABLE bool revealInFolder(const QString& path);
    Q_INVOKABLE bool moveToTrash(const QString& path);
signals:
    void changed();
    // One capture attempt settled (saved / cancelled / failed).
    // QML hides this window while spectacle works (so the pill and
    // dim are never captured and the previous window is active),
    // and re-shows the markup window on this signal.
    void captureFinished(bool ok);
private:
    QString expand(const QString& p) const;
    void setStatus(const QString& text, bool error);
    void describeLast();
    QString m_status, m_lastFile, m_lastInfo, m_pendingFile;
    QVariantList m_recents;
    bool m_busy = false, m_isError = false, m_available = false;
    bool m_cancelled = false;
    bool m_timedOut = false; // watchdog killed the capture tool
    bool m_copyAfter = false; // snapshot for the in-flight capture
    shotoptions::Options m_options;
    void persistOptions();
    QProcess m_proc;
    // Hang watchdog for bounded (full/window) captures only;
    // stopped on finished, FailedToStart and cancel so it can
    // never fire into a later capture.
    QTimer m_captureTimeout;
};
