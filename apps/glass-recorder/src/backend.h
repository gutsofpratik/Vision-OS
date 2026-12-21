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
    Q_PROPERTY(QString tool READ tool CONSTANT)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString folder READ folder CONSTANT)
    Q_PROPERTY(QVariantList recordings READ recordings NOTIFY changed)
public:
    explicit RecorderBackend(QObject* parent = nullptr);
    ~RecorderBackend() override;
    bool recording() const { return m_recording; }
    QString tool() const { return m_tool; }
    QString error() const { return m_error; }
    QString folder() const;
    QVariantList recordings() const { return m_recordings; }
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void startRecording();
    Q_INVOKABLE void stopRecording();
    Q_INVOKABLE void removeRecording(const QString& path);
signals: void changed();
private:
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
