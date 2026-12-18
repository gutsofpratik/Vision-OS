#pragma once
#include <QObject>
#include <QPointer>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class QCamera;
class QImage;
class QImageCapture;
class QMediaCaptureSession;
class QMediaDevices;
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
//  * Video recording is not wired yet; the UI labels that plainly.
class CameraBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Camera)
    QML_SINGLETON
    Q_PROPERTY(QStringList devices READ devices NOTIFY changed)
    Q_PROPERTY(QVariantList deviceDetails READ deviceDetails NOTIFY changed)
    Q_PROPERTY(QString devicesText READ devicesText NOTIFY changed)
    Q_PROPERTY(QVariantList recentPhotos READ recentPhotos NOTIFY changed)
    Q_PROPERTY(QString picturesDir READ picturesDir CONSTANT)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QString lastCapture READ lastCapture NOTIFY changed)
    Q_PROPERTY(bool capturing READ capturing NOTIFY changed)
    Q_PROPERTY(bool previewActive READ previewActive NOTIFY changed)
    Q_PROPERTY(QString previewError READ previewError NOTIFY changed)
    Q_PROPERTY(QString selectedDevice READ selectedDevice NOTIFY changed)
public:
    explicit CameraBackend(QObject* parent = nullptr);
    QStringList devices() const { return m_devices; }
    QVariantList deviceDetails() const { return m_details; }
    QString devicesText() const { return m_devices.join(QStringLiteral(", ")); }
    QVariantList recentPhotos() const { return m_photos; }
    QString picturesDir() const;
    QString status() const { return m_status; }
    QString lastCapture() const { return m_lastCapture; }
    bool capturing() const { return m_capturing; }
    bool previewActive() const { return m_previewActive; }
    QString previewError() const { return m_previewError; }
    QString selectedDevice() const { return m_selectedDevice; }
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
    Q_INVOKABLE void captureStill(const QString& devicePath,
                                  int width = 1280, int height = 720,
                                  bool mirror = false,
                                  const QString& format = QStringLiteral("jpg"));
    // Move a recent photo to the system trash. True only if it moved.
    Q_INVOKABLE bool moveToTrash(const QString& path);
signals: void changed();
private:
    struct CaptureResult { QString path; QString status; };
    static CaptureResult doCapture(const QString& devicePath, int width, int height,
                            bool mirror, const QString& format,
                            const QString& picturesDir);
    void applyCameraFormat();
    void stopCamera();
    QStringList m_devices;
    QVariantList m_details, m_photos;
    QString m_status, m_lastCapture;
    bool m_capturing = false;
    QMediaDevices* m_mediaDevices = nullptr;
    QMediaCaptureSession* m_session = nullptr;
    QCamera* m_camera = nullptr;
    QImageCapture* m_imageCapture = nullptr;
    QPointer<QVideoSink> m_sink;
    QString m_selectedDevice; // deviceDetails "path" (may be "")
    QString m_selectedQtId;
    QString m_previewError;
    bool m_previewActive = false;
    int m_reqWidth = 1280, m_reqHeight = 720;
    // Pending QImageCapture save settings (one capture at a time).
    bool m_pendingMirror = false;
    QString m_pendingFormat = QStringLiteral("jpg");
};
