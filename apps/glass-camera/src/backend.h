#pragma once
#include <QElapsedTimer>
#include <QImage>
#include <QSet>
#include <QObject>
#include <QPointer>
#include <atomic>
#include <functional>
#include <memory>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class QAudioInput;
class QCamera;
class QImage;
class QImageCapture;
class QMediaCaptureSession;
class QMediaDevices;
class QMediaPlayer;
class QProcess;
class QMediaRecorder;
class QTimer;
class QVideoSink;

// Real device state, nothing simulated:
//  * Enumeration reads /dev/video* and probes each node with V4L2
//    VIDIOC_QUERYCAP + VIDIOC_ENUM_FMT, so name/driver/formats shown in
//    the UI are what the kernel reports. A node that cannot be opened
//    or is not a capture device is reported as such, not hidden.
//    QtMultimedia's QMediaDevices list is merged in: each entry gains
//    the matching Qt camera id (qtId) when one can be matched by id or
//    description, and Qt-only devices are appended, never hidden.
//  * Live preview is real QtMultimedia: selectDevice() opens the
//    QCamera, a QMediaCaptureSession routes it to the QML VideoOutput
//    sink (attachPreview) and to a QImageCapture. previewActive /
//    previewError say exactly what happened; no camera, no match or a
//    camera error leaves the stage dark with the reason on it.
//  * The shutter captures through QImageCapture when the Qt camera is
//    live (saved by hand into ~/Pictures so mirror/format/naming match
//    the fallback), and falls back to the original V4L2 mmap stream
//    (MJPEG preferred, YUYV converted by hand) when Qt has no usable
//    device for the selected node. Either way failures land in
//    `status` verbatim instead of a fake success, and the status
//    reports the size actually saved.
//  * Burst mode captures 2..30 stills in a row (rules in burst.h):
//    chained QImageCapture shots on the live Qt camera, or one V4L2
//    stream saving consecutive frames on the fallback route. Frames
//    save as "… Burst 03" so they sort in capture order; progress
//    (burstDone/burstTotal/burstSaved) is live, cancelBurst() stops
//    after the frame in flight, and the final status always says
//    how many of the requested frames actually saved.
//  * Photo effects (None/Mono/Sepia/Vivid, maths in effects.h)
//    apply to the saved still on both routes; the live preview
//    stays unfiltered and the panel says so. The same effects
//    export onto a recorded video in the viewer
//    (videoeffect.h): a new "… Mono/Sepia/Vivid" file beside
//    the original via ffmpeg, re-encoded and stated as such.
//  * Video recording is real QtMultimedia: a QMediaRecorder on
//    the same capture session (MPEG4 into ~/Pictures, naming in
//    videorec.h), fed by the default microphone when one exists
//    and honestly video-only when none does. It needs the live
//    Qt camera -- the V4L2 fallback captures stills only, and
//    the UI/status say so instead of faking a recording. Mirror
//    does not apply to video, and effects are not baked into a
//    recording (they export onto it afterwards, above).
//    Pause/resume rides
//    QMediaRecorder::pause()/record() (recordingPaused mirrors
//    the recorder's real state -- a platform that cannot pause
//    leaves it false and says so), and the quality choice
//    (low/normal/high/very-high, persisted, videorec.h ladder)
//    applies to the next recording when changed mid-recording.
//  * Filmstrip poster frames are real decoded frames: one per
//    recent video, extracted with a silent QMediaPlayer +
//    QVideoSink (no audio output, so a live microphone never
//    hears it; extraction also waits out a recording), scaled
//    and cached as JPEGs under the app cache dir keyed by
//    path+size+mtime (rules in poster.h). A video that cannot
//    be decoded keeps the plain Video badge and a failure
//    marker that suppresses retries for a day; no frame is
//    ever invented. recentPhotos entries carry the cached
//    poster path ("" until extracted) as "poster".
//  * Trim/export (src/trim.h) cuts a recorded video to a new
//    file beside the original via ffmpeg -- lossless stream
//    copy (keyframe cut, stated) or frame-accurate re-encode.
//    The original is never touched, the export is built under
//    a partial name and renamed only on success, and a system
//    without ffmpeg refuses honestly instead of faking it.
//    Effect export shares this one-ffmpeg-at-a-time machinery:
//    exportActive/exportKind say which export is running.
class CameraBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Camera)
    QML_SINGLETON
    Q_PROPERTY(QStringList devices READ devices NOTIFY changed)
    Q_PROPERTY(QVariantList deviceDetails READ deviceDetails NOTIFY changed)
    Q_PROPERTY(QString devicesText READ devicesText NOTIFY changed)
    Q_PROPERTY(QVariantList recentPhotos READ recentPhotos NOTIFY changed)
    Q_PROPERTY(QString recentPhotosNote READ recentPhotosNote NOTIFY changed)
    Q_PROPERTY(QString picturesDir READ picturesDir CONSTANT)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QString lastCapture READ lastCapture NOTIFY changed)
    Q_PROPERTY(bool capturing READ capturing NOTIFY changed)
    Q_PROPERTY(bool previewActive READ previewActive NOTIFY changed)
    Q_PROPERTY(QString previewError READ previewError NOTIFY changed)
    Q_PROPERTY(QString selectedDevice READ selectedDevice NOTIFY changed)
    Q_PROPERTY(bool burstActive READ burstActive NOTIFY changed)
    Q_PROPERTY(int burstDone READ burstDone NOTIFY changed)
    Q_PROPERTY(int burstTotal READ burstTotal NOTIFY changed)
    Q_PROPERTY(int burstSaved READ burstSaved NOTIFY changed)
    Q_PROPERTY(QStringList burstPaths READ burstPaths NOTIFY changed)
    Q_PROPERTY(bool recording READ recording NOTIFY changed)
    Q_PROPERTY(qint64 recordingDurationMs READ recordingDurationMs
               NOTIFY changed)
    Q_PROPERTY(QString recordingDurationText
               READ recordingDurationText NOTIFY changed)
    Q_PROPERTY(bool recordingWithAudio READ recordingWithAudio
               NOTIFY changed)
    Q_PROPERTY(bool recordingPaused READ recordingPaused
               NOTIFY changed)
    Q_PROPERTY(QString recordingQuality READ recordingQuality
               NOTIFY changed)
    Q_PROPERTY(QString recordingFormat READ recordingFormat
               NOTIFY changed)
    Q_PROPERTY(QStringList supportedRecordingFormats
               READ supportedRecordingFormats NOTIFY changed)
    Q_PROPERTY(QString lastVideo READ lastVideo NOTIFY changed)
    // Viewer playback level + mute, persisted across launches
    // (QSettings camera/viewerVolume + camera/viewerMuted,
    // like videoQuality/videoFormat). Mute is separate from
    // the level, so unmuting returns to the chosen volume;
    // raising the level above zero unmutes.
    Q_PROPERTY(double viewerVolume READ viewerVolume
               NOTIFY changed)
    Q_PROPERTY(bool viewerMuted READ viewerMuted NOTIFY changed)
    // ffmpeg export state (trim + effect share one process):
    // trimAvailable/exportAvailable is whether ffmpeg was
    // found on this system (checked live, not cached at
    // startup, so installing it mid-session counts).
    // trimActive/effectExportActive are kind-specific;
    // exportActive is either, exportKind "" | "trim" | "effect".
    Q_PROPERTY(bool trimActive READ trimActive NOTIFY changed)
    Q_PROPERTY(bool effectExportActive READ effectExportActive
               NOTIFY changed)
    Q_PROPERTY(bool exportActive READ exportActive NOTIFY changed)
    Q_PROPERTY(QString exportKind READ exportKind NOTIFY changed)
    Q_PROPERTY(double trimProgress READ trimProgress NOTIFY changed)
    Q_PROPERTY(double exportProgress READ exportProgress
               NOTIFY changed)
    Q_PROPERTY(bool trimAvailable READ trimAvailable NOTIFY changed)
    Q_PROPERTY(bool exportAvailable READ exportAvailable
               NOTIFY changed)
public:
    explicit CameraBackend(QObject* parent = nullptr);
    QStringList devices() const { return m_devices; }
    QVariantList deviceDetails() const { return m_details; }
    QString devicesText() const { return m_devices.join(QStringLiteral(", ")); }
    QVariantList recentPhotos() const { return m_photos; }
    QString recentPhotosNote() const { return m_photosNote; }
    QString picturesDir() const;
    QString status() const { return m_status; }
    QString lastCapture() const { return m_lastCapture; }
    bool capturing() const { return m_capturing; }
    bool previewActive() const { return m_previewActive; }
    QString previewError() const { return m_previewError; }
    QString selectedDevice() const { return m_selectedDevice; }
    bool burstActive() const { return m_burstActive; }
    int burstDone() const { return m_burstDone; }
    int burstTotal() const { return m_burstTotal; }
    int burstSaved() const { return int(m_burstPaths.size()); }
    QStringList burstPaths() const { return m_burstPaths; }
    bool recording() const { return m_recording; }
    qint64 recordingDurationMs() const { return m_recordingMs; }
    QString recordingDurationText() const;
    bool recordingWithAudio() const { return m_recordingWithAudio; }
    bool recordingPaused() const { return m_recordingPaused; }
    QString recordingQuality() const { return m_recordingQuality; }
    QString recordingFormat() const { return m_recordingFormat; }
    QStringList supportedRecordingFormats() const {
        return m_supportedFormats;
    }
    QString lastVideo() const { return m_lastVideo; }
    double viewerVolume() const { return m_viewerVolume; }
    bool viewerMuted() const { return m_viewerMuted; }
    bool trimActive() const {
        return m_trimActive
            && m_exportKind == QStringLiteral("trim");
    }
    bool effectExportActive() const {
        return m_trimActive
            && m_exportKind == QStringLiteral("effect");
    }
    bool exportActive() const { return m_trimActive; }
    QString exportKind() const {
        return m_trimActive ? m_exportKind : QString();
    }
    double trimProgress() const { return m_trimProgress; }
    double exportProgress() const { return m_trimProgress; }
    bool trimAvailable() const;
    bool exportAvailable() const { return trimAvailable(); }
    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool openPictures();
    Q_INVOKABLE bool openPhoto(const QString& path);
    // Open (or, for an empty/unknown path, close) the Qt camera for
    // the selected deviceDetails entry: `devicePath` is its "path"
    // (/dev/videoN, or "" for a Qt-only device identified by qtId).
    Q_INVOKABLE void selectDevice(const QString& devicePath,
                                  const QString& qtId = QString());
    // Hand the QML VideoOutput's videoSink to the capture session
    // (nullptr on teardown). Safe before or after selectDevice.
    Q_INVOKABLE void attachPreview(QObject* videoSink);
    // Resolution request: picks the closest QCameraFormat the device
    // offers. The granted size is whatever the camera runs at; the
    // saved photo's real size is reported in `status`.
    Q_INVOKABLE void setRequestedResolution(int width, int height);
    // Capture one still into ~/Pictures: `capturing` flips true at
    // once, then `changed` fires with lastCapture/status when it
    // lands. width/height are a request — the camera may grant
    // another size.
    // effect: "" / "mono" / "sepia" / "vivid" (unknown = none),
    // applied to the saved photo; preview is not filtered.
    Q_INVOKABLE void captureStill(const QString& devicePath,
                                  int width = 1280, int height = 720,
                                  bool mirror = false,
                                  const QString& format = QStringLiteral("jpg"),
                                  const QString& effect = QString());
    // Capture `count` stills in a row (clamped to 2..30) with the
    // same device/mirror/format rules as captureStill(). intervalMs
    // snaps to the burst.h ladder (0 = fastest, up to 10 s; the minimum
    // spacing between frame starts). burstActive stays true (and
    // `capturing` with it) until the burst finishes, is cancelled,
    // or stops after repeated failures; the filmstrip refreshes once
    // at the end, not per frame.
    Q_INVOKABLE void captureBurst(const QString& devicePath, int count,
                                  int width = 1280, int height = 720,
                                  bool mirror = false,
                                  const QString& format = QStringLiteral("jpg"),
                                  const QString& effect = QString(),
                                  int intervalMs = 0);
    // Stop the running burst after the frame in flight; frames
    // already saved stay in Pictures. No-op when no burst runs.
    Q_INVOKABLE void cancelBurst();
    // Start/stop video recording into ~/Pictures. Start needs
    // the live Qt camera (previewActive); without it, or while a
    // still/burst capture runs, it refuses in `status` and
    // records nothing. Stop finalises asynchronously: `recording`
    // clears and lastVideo/status land when the recorder reports
    // Stopped, with the file's real name and duration.
    Q_INVOKABLE void startRecording();
    Q_INVOKABLE void stopRecording();
    Q_INVOKABLE void toggleRecording();
    // Pause/resume the running recording (same file). Idle calls
    // are no-ops; resume is record() from the paused state.
    Q_INVOKABLE void pauseRecording();
    Q_INVOKABLE void resumeRecording();
    Q_INVOKABLE void togglePauseRecording();
    // Quality for recordings (videorec.h ladder, persisted).
    // Changed mid-recording it applies to the next recording;
    // the saved summary names the quality that actually ran.
    Q_INVOKABLE void setRecordingQuality(const QString& quality);
    // Container for recordings (videorec.h ladder, persisted).
    // A container this system cannot encode refuses in `status`
    // and keeps the old one; changed mid-recording it applies
    // to the next recording.
    Q_INVOKABLE void setRecordingFormat(const QString& format);
    Q_INVOKABLE QString recordingFormatLabel(
        const QString& format) const;
    // Viewer playback arithmetic (videoplay.h) + a correctly
    // encoded file URL for the QML MediaPlayer (paths with
    // spaces or # must not break the source).
    Q_INVOKABLE QString formatPlaybackTime(qint64 ms) const;
    Q_INVOKABLE qint64 clampPlaybackSeek(qint64 positionMs,
                                         qint64 durationMs) const;
    Q_INVOKABLE qint64 skipPlaybackTarget(qint64 positionMs,
                                          qint64 deltaMs,
                                          qint64 durationMs) const;
    Q_INVOKABLE bool playbackEnded(qint64 positionMs,
                                   qint64 durationMs) const;
    Q_INVOKABLE double nextPlaybackRate(double rate) const;
    // Persisted viewer level/mute (videoplay.h clampVolume
    // owns the range). setViewerVolume above zero unmutes,
    // matching the slider/keys grammar in the viewer.
    Q_INVOKABLE void setViewerVolume(double volume);
    Q_INVOKABLE void setViewerMuted(bool muted);
    Q_INVOKABLE QString fileUrl(const QString& path) const;
    // Cached poster frame for a video path, or "" when none
    // has been extracted (yet, or extraction failed).
    Q_INVOKABLE QString posterFor(const QString& path) const;
    // Trim/export the video at `path` between startMs/endMs
    // (trim.h rules; mode "copy" | "accurate") into a new
    // "… Trim" file beside it. Refusals (no ffmpeg, bad range,
    // the file is the live recording, an export already
    // running) land in `status` and export nothing. Progress
    // rides ffmpeg -progress; cancelTrim() kills the export
    // and removes the partial, original untouched.
    Q_INVOKABLE void trimVideo(const QString& path, qint64 startMs,
                               qint64 endMs, qint64 durationMs,
                               const QString& mode);
    Q_INVOKABLE void cancelTrim();
    // Export the video at `path` with a Mono/Sepia/Vivid effect
    // (videoeffect.h) into a new "… Mono" (etc.) file beside
    // it. Always a re-encode (a filter cannot stream-copy),
    // stated in the viewer and the status. Same refusals and
    // cancel/progress machinery as trim; durationMs (the
    // viewer's, 0 = unknown) only scales the progress.
    Q_INVOKABLE void exportVideoEffect(const QString& path,
                                       const QString& effect,
                                       qint64 durationMs);
    Q_INVOKABLE void cancelExport() { cancelTrim(); }
    // In/out point arithmetic for the viewer (trim.h): each
    // returns [startMs, endMs] with the range kept valid.
    Q_INVOKABLE QVariantList trimWithStart(qint64 startMs,
                                           qint64 endMs,
                                           qint64 pointMs,
                                           qint64 durationMs) const;
    Q_INVOKABLE QVariantList trimWithEnd(qint64 startMs,
                                         qint64 endMs,
                                         qint64 pointMs,
                                         qint64 durationMs) const;
    Q_INVOKABLE QString trimModeLabel(const QString& mode) const;
    // Move a recent photo to the system trash. True only if it moved.
    Q_INVOKABLE bool moveToTrash(const QString& path);
signals: void changed();
private:
    struct CaptureResult { QString path; QString status; };
    static CaptureResult doCapture(const QString& devicePath, int width, int height,
                            bool mirror, const QString& format,
                            const QString& picturesDir,
                            const QString& effect);
    // V4L2 burst: one stream, consecutive frames. Runs on a worker
    // thread; reports each landed frame through `onFrame` (called on
    // that thread — the caller queues it to the UI thread) and polls
    // `cancel` between frames. Returns the saved paths in order.
    struct BurstResult { QStringList paths; QString status; };
    static BurstResult doCaptureBurst(
        const QString& devicePath, int width, int height, bool mirror,
        const QString& format, const QString& picturesDir, int count,
        const QString& effect, int intervalMs,
        const std::shared_ptr<std::atomic<bool>>& cancel,
        const std::function<void(const QString& savedPath, int attempted)>& onFrame);
    // Qt-route burst chaining: fire the next frame, or close the
    // burst out with its honest summary.
    void burstNextQtFrame();
    // Recorder reached Stopped: report the file that really
    // landed (actualLocation, size checked), or say none did.
    void finishRecording();
    void finishBurst(int ended); // BurstPlan::Next, as int for the header
    void beginBurstState(int count, int intervalMs);
    void applyCameraFormat();
    void stopCamera();
    // Poster extraction (poster.h rules): queue from refresh,
    // one silent decode at a time, cache + failure markers
    // under posterCacheDir(), stale entries pruned to the
    // current strip.
    QString posterCacheDir() const;
    void queuePoster(const QString& path, const QString& key);
    void startNextPoster();
    void finishPoster(bool ok, const QImage& frame);
    // Shared ffmpeg export start (trim + effect): refusals,
    // deduped final name, partial name, process wiring.
    // `outputName(n)` names the export, `ffmpegArgs(partial)`
    // builds the argument list once the partial is known.
    void beginExport(
        const QString& kind, const QString& path,
        qint64 progressTotalMs,
        const std::function<QString(int)>& outputName,
        const std::function<QStringList(const QString&)>&
            ffmpegArgs);
    // ffmpeg exited (or failed to start): rename the partial
    // into place on real success, delete it otherwise, and
    // state exactly what happened in `status`.
    void finishExport(int exitCode, bool crashed);
    void prunePosterCache(const QSet<QString>& keepNames);
    QStringList m_devices;
    QVariantList m_details, m_photos;
    QString m_photosNote;
    QString m_status, m_lastCapture;
    bool m_capturing = false;
    QMediaDevices* m_mediaDevices = nullptr;
    QMediaCaptureSession* m_session = nullptr;
    QCamera* m_camera = nullptr;
    QImageCapture* m_imageCapture = nullptr;
    QMediaRecorder* m_recorder = nullptr;
    QAudioInput* m_audioInput = nullptr;
    bool m_recording = false;
    bool m_recordingPaused = false;
    QString m_recordingQuality = QStringLiteral("very-high");
    QString m_activeQuality; // quality the running recording uses
    QString m_recordingFormat = QStringLiteral("mpeg4");
    QString m_activeFormat; // container the running recording uses
    QStringList m_supportedFormats;
    bool m_recordingWithAudio = false;
    bool m_recordingFailed = false; // error text already in status
    qint64 m_recordingMs = 0;
    QString m_recordingPath; // requested output location
    QString m_lastVideo;
    double m_viewerVolume = 0.9;
    bool m_viewerMuted = false;
    QPointer<QVideoSink> m_sink;
    QString m_selectedDevice; // deviceDetails "path" (may be "")
    QString m_selectedQtId;
    QString m_previewError;
    bool m_previewActive = false;
    int m_reqWidth = 1280, m_reqHeight = 720;
    // Pending QImageCapture save settings (one capture at a time).
    bool m_pendingMirror = false;
    QString m_pendingFormat = QStringLiteral("jpg");
    QString m_pendingEffect; // "" = no effect
    QString m_pendingSuffix; // burst frame suffix, "" for a still
    // Burst state (both routes). m_burstCancel is shared with the
    // V4L2 worker thread; the Qt route reads it between frames.
    bool m_burstActive = false;
    int m_burstDone = 0;   // frames attempted
    int m_burstTotal = 0;  // frames requested (clamped)
    int m_burstFailures = 0; // consecutive failures
    QStringList m_burstPaths;
    std::shared_ptr<std::atomic<bool>> m_burstCancel;
    int m_burstReadyRetries = 0; // Qt route: waiting for readyForCapture
    int m_burstIntervalMs = 0;   // snapped frame spacing, 0 = fastest
    QElapsedTimer m_burstFrameClock; // since the last frame started
    bool m_burstWaiting = false; // Qt route: spacing wait, no frame
                                 // in flight (cancel closes at once)
    quint64 m_burstGeneration = 0; // stale spacing timers drop out
    // Poster extraction state: one decode at a time, FIFO.
    QMediaPlayer* m_posterPlayer = nullptr;
    QVideoSink* m_posterSink = nullptr;
    QTimer* m_posterTimer = nullptr;
    QStringList m_posterQueue;      // video paths waiting
    QSet<QString> m_posterKeys;     // queued + running keys
    QString m_posterCurrentPath;    // "" when idle
    QString m_posterCurrentKey;
    qint64 m_posterTargetMs = -1;   // -1 until duration known
    bool m_posterSeekSent = false;
    QImage m_posterLastFrame;       // latest decoded frame
    // ffmpeg export state: one at a time, trim or effect
    // (m_exportKind says which; the m_trim* names predate the
    // sharing and now hold either export's state).
    QProcess* m_trimProcess = nullptr;
    bool m_trimActive = false;
    bool m_trimCancelled = false;
    double m_trimProgress = 0.0;
    QString m_trimPartialPath;
    QString m_trimFinalPath;
    QString m_trimMode;
    QString m_trimStderr; // capped tail for the refusal text
    qint64 m_trimStartMs = 0;
    qint64 m_trimEndMs = 0;
    QString m_exportKind;   // "trim" | "effect" while active
    QString m_exportEffect; // effect name, for the summary
    qint64 m_exportTotalMs = 0; // progress denominator
};
