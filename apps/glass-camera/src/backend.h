#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// Real device state, nothing simulated:
//  * Enumeration reads /dev/video* and probes each node with V4L2
//    VIDIOC_QUERYCAP + VIDIOC_ENUM_FMT, so name/driver/formats shown in
//    the UI are what the kernel reports. A node that cannot be opened
//    or is not a capture device is reported as such, not hidden.
//  * Still capture is a real V4L2 mmap stream (MJPEG preferred, YUYV
//    converted by hand) saved as a JPEG/PNG into ~/Pictures. It runs
//    only when the user presses the shutter; failures land in `status`
//    verbatim instead of a fake success.
//  * Live preview and video recording need QtMultimedia, which is not
//    in this build -- the UI labels that plainly and shows no fake
//    viewfinder.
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
    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool openPictures();
    Q_INVOKABLE bool openPhoto(const QString& path);
    // Capture one still from `devicePath` (e.g. /dev/video0) into
    // ~/Pictures, off the UI thread: `capturing` flips true at once,
    // then `changed` fires with lastCapture/status when it lands.
    // width/height are a request — the driver may grant another size,
    // and the status reports the size actually saved.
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
    QStringList m_devices;
    QVariantList m_details, m_photos;
    QString m_status, m_lastCapture;
    bool m_capturing = false;
};
