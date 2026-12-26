#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
class QProcess;

// Records WAV files to ~/Recordings using pw-record (PipeWire) if present,
// else arecord (ALSA). If neither tool exists, or recording fails, the
// error is shown verbatim -- never a fake recording state. Playback is
// not built yet (no QtMultimedia in this build) and the UI says so.
class RecorderBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Recorder)
    QML_SINGLETON
    Q_PROPERTY(bool recording READ recording NOTIFY changed)
    // True between stop pressed and the tool actually exiting,
    // so the UI can show "Stopping…" instead of a live-looking
    // recording with a still-clickable circle (testing584 F7).
    Q_PROPERTY(bool stopping READ stopping NOTIFY changed)
    // NOT CONSTANT: startRecording()/refresh() re-probe, so a
    // backend installed after launch must repaint (F8).
    Q_PROPERTY(QString tool READ tool NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString folder READ folder CONSTANT)
    Q_PROPERTY(QVariantList recordings READ recordings NOTIFY changed)
public:
    explicit RecorderBackend(QObject* parent = nullptr);
    ~RecorderBackend() override;
    bool recording() const { return m_recording; }
    bool stopping() const { return m_recording && m_stopRequested; }
    QString tool() const { return m_tool; }
    QString error() const { return m_error; }
    QString folder() const;
    QVariantList recordings() const { return m_recordings; }
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void startRecording();
    Q_INVOKABLE void stopRecording();
    Q_INVOKABLE void removeRecording(const QString& path);
    // Open with the default player / reveal the folder / copy
    // the path -- the list's only actions besides delete (F3).
    // Folder-prefix guarded like removeRecording; xdg-open is
    // trusted-dir resolved and scrubbed, never PATH-resolved.
    Q_INVOKABLE void openRecording(const QString& path);
    Q_INVOKABLE void revealRecording(const QString& path);
    Q_INVOKABLE void copyPath(const QString& path);
signals: void changed();
private:
    // List-only refresh that preserves a just-set error; the
    // public refresh() is the user action (re-probe + clear).
    void refreshList();
    bool inFolder(const QString& path, QString& clean) const;
    QProcess* m_proc = nullptr;
    bool m_recording = false;
    // True only between the user pressing stop and the recorder
    // actually exiting: a spontaneous exit (mic gone, server
    // down, crash) must be reported, a user stop must not --
    // even when the tool dies by SIGTERM/SIGKILL on the way out.
    bool m_stopRequested = false;
    QString m_tool, m_error, m_currentPath;
    QVariantList m_recordings;
};
